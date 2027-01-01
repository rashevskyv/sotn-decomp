// SPDX-License-Identifier: AGPL-3.0-or-later
// Kept apart from game.h, whose types conflict with libnx.
#include <switch.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <sys/iosupport.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include "preflight.h"
#include "switch_preflight.h"
#include "switch_preflight_text.h"

extern const devoptab_t* __nx_get_console_dotab(void);
static PreflightReport report;
static int report_ready;
static int early_started;
static int report_failed;
static PreflightPrevious previous_run;
static const devoptab_t* saved_stdout_device;
static int console_on;
static char current_stage[PREFLIGHT_STAGE_WIDTH + 1] = "starting";

static PreflightHeap heap_map; // filled once, before main

#ifndef __SWITCH2__ // 0.8.338 with it did not start on a Switch 2
// Replaces the weak libnx function. Stacks of threads
// that the program before left alive stay in the loader's heap, and their pages
// are inaccessible (libnx unmaps a stack only at a join). The game crashed at
// the first use of such a page, so malloc gets only the largest run without
// them. This runs before threads and malloc: no allocation, no output.
void __libnx_initheap(void) {
    extern char* fake_heap_start;
    extern char* fake_heap_end;
    extern size_t __nx_heap_size;
    void* addr = NULL;
    size_t size = 0;
    if (envHasHeapOverride()) {
        MemoryInfo info;
        u32 page;
        u64 at = heap_map.start = (u64)envGetHeapOverrideAddr();
        heap_map.end = heap_map.start + envGetHeapOverrideSize();
        while (at < heap_map.end && R_SUCCEEDED(svcQueryMemory(&info, &page, at)) && info.size) {
            Preflight_HeapRegion(&heap_map, info.addr, info.size, info.perm == Perm_Rw);
            at = info.addr + info.size;
        }
        if (!heap_map.best_size)
            diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_HeapAllocFailed));
        addr = (void*)heap_map.best;
        size = heap_map.best_size;
    } else { // as libnx does it
        size = __nx_heap_size;
        if (!size) {
            u64 available = 0, used = 0;
            svcGetInfo(&available, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
            svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
            if (available > used + 0x200000)
                size = (available - used - 0x200000) & ~0x1FFFFF;
            if (!size) size = 0x2000000 * 16;
        }
        if (R_FAILED(svcSetHeapSize(&addr, size)))
            diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_HeapAllocFailed));
        heap_map.start = heap_map.best = (u64)addr;
        heap_map.best_size = size;
    }
    fake_heap_start = (char*)addr;
    fake_heap_end = (char*)addr + size;
}
#endif
static void screen(const char* text) {
    const devoptab_t* dev;
    if (!console_on) return; // nothing to say: no console, no flash
    dev = __nx_get_console_dotab();
    dev->write_r(_impure_ptr, NULL, text, strlen(text));
    consoleUpdate(NULL);
}
static int safe_language(int language) { return language >= 0 && language < 3 ? language : 0; }
static const char* applet_name(AppletType type) {
    switch (type) {
    case AppletType_Application: return "Application";
    case AppletType_SystemApplet: return "SystemApplet";
    case AppletType_LibraryApplet: return "LibraryApplet";
    case AppletType_OverlayApplet: return "OverlayApplet";
    case AppletType_SystemApplication: return "SystemApplication";
    default: return "Unknown";
    }
}
static const char* text_for(PreflightId id, int language) {
    switch (id) {
    case PF_SD_WRITE: return pf_text_sd_write[language];
    case PF_NO_DATA: return pf_text_no_data[language];
    case PF_DATA_PART: return pf_text_data_part[language];
    case PF_NO_MUSIC: return pf_text_no_music[language];
    case PF_NO_ES: return pf_text_no_es[language];
    case PF_NO_HD: return pf_text_no_hd[language];
    case PF_APPLET:
#ifdef __SWITCH2__
        return pf_text_applet2[language];
#else
        return pf_text_applet[language];
#endif
    }
    return "";
}
void Switch_PreflightStage(const char* stage) {
    if (report_ready && Preflight_ReportStage(&report, stage))
        snprintf(current_stage, sizeof(current_stage), "%s", stage);
}
void Switch_PreflightEnd(void) {
    if (report_ready && !report_failed) Preflight_ReportEnd(&report, current_stage);
}
void Switch_PreflightFailure(const char* message) {
    report_failed = 1;
    FILE* f = report_ready ? fopen(report.path, "ab") : NULL;
    if (!f) return;
    fprintf(f, "failure=%s\n", message);
    fflush(f); fsync(fileno(f)); fclose(f);
}
void Switch_PreflightEarly(const char* base, const char* version, int checker) {
    char path[1024], details[256];
    early_started = 1;
    snprintf(path, sizeof(path), "%s/sotn-diag.txt", base);
    snprintf(details, sizeof(details), "version=%s\nbuild=%s %s\n", version, __DATE__, __TIME__);
    report_ready = Preflight_ReportBegin(&report, path, checker ? "checker" : "game", details, &previous_run);
}
static void begin_console(void) {
    static ConsoleFont font = {pf_font, 0, 256, 16, 16};
    saved_stdout_device = devoptab_list[STD_OUT];
    consoleInit(NULL);
    consoleSetFont(NULL, &font);
    console_on = 1;
}
static void end_console(void) {
    if (!console_on) return;
    console_on = 0;
    consoleExit(NULL);
    devoptab_list[STD_OUT] = saved_stdout_device;
}
// + exits. A warning (timed) lets the game start by itself.
static int wait_for_exit(int timed) {
    PadState pad;
    u64 start = armGetSystemTick();
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) return 0;
        if (timed && armTicksToNs(armGetSystemTick() - start) >= 10000000000ULL) return 1;
        consoleUpdate(NULL);
    }
    return 0;
}
static void print_heap(FILE* f, const char* prefix) {
    unsigned i;
    fprintf(f, "%sheap_usable=%lluKB at=+0x%llx\n", prefix,
            (unsigned long long)(heap_map.best_size >> 10),
            (unsigned long long)(heap_map.best - heap_map.start));
    for (i = 0; i < heap_map.blocks && i < PREFLIGHT_HEAP_BLOCKS; i++)
        fprintf(f, "%sheap_blocked at=+0x%llx size=%lluKB\n", prefix,
                (unsigned long long)(heap_map.range[i].addr - heap_map.start),
                (unsigned long long)(heap_map.range[i].size >> 10));
}
int Switch_Preflight(const char* base, int language, int romfs_ok, int logs_ok,
                     const char* version, int checker) {
    PreflightMessage messages[PREFLIGHT_MAX_MESSAGES], shown[PREFLIGHT_MAX_MESSAGES];
    u64 start = armGetSystemTick();
    unsigned warned_next = 0;
    size_t shown_n;
    PreflightNroVerdict verdict = PF_NRO_NONE; struct statvfs space; struct mallinfo heap;
    char path[1024], line[2048], details[1024];
    u64 total = 0, used = 0, sd = 0; SetSysProductModel model = 0;
    SetSysFirmwareVersion firmware = {0};
    char firmware_text[64] = "unknown";
    int applet = appletGetAppletType() != AppletType_Application;
    int model_ok = 0, firmware_ok = 0, fatal = 0, proceed = 1;
    size_t i, n;
    FILE* f;
    language = safe_language(language);
    if (!early_started) Switch_PreflightEarly(base, version, checker);
    snprintf(path, sizeof(path), "%s/sotn-diag.txt", base);
    if (checker) { begin_console(); screen(pf_text_checking[language]); screen("\n"); }
    svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
    heap = mallinfo();
    if (!statvfs("sdmc:/", &space)) sd = (u64)space.f_bavail * space.f_frsize;
    if (R_SUCCEEDED(setsysInitialize())) {
        model_ok = R_SUCCEEDED(setsysGetProductModel(&model));
        firmware_ok = R_SUCCEEDED(setsysGetFirmwareVersion(&firmware));
        setsysExit();
    }
    if (firmware_ok)
        snprintf(firmware_text, sizeof(firmware_text), "%u.%u.%u", firmware.major, firmware.minor, firmware.micro);
#ifdef __SWITCH2__
    const char* console_name = "switch2";
    const char* atmosphere = "unknown";
#else
    const char* console_name = "switch1";
    const char* atmosphere = hosversionIsAtmosphere() ? "present, version unknown" : "not detected";
#endif
    snprintf(line, sizeof(line), "[preflight] sotn-native %s %s applet=%d(%s) mem_total=%lluMB mem_used=%lluMB heap=%lluMB heap_free=%lluMB sd_free=%lluMB model=%d lang=%s log=%s\n",
             version, console_name, (int)appletGetAppletType(), applet_name(appletGetAppletType()), (unsigned long long)(total >> 20), (unsigned long long)(used >> 20),
             (unsigned long long)(envGetHeapOverrideSize() >> 20), (unsigned long long)heap.fordblks >> 20, (unsigned long long)(sd >> 20),
             model_ok ? (int)model : -1, language == 1 ? "uk" : language == 2 ? "es" : "en", checker ? "not_checked" : logs_ok ? "ok" : "fail");
    if (logs_ok && !checker) { fputs(line, stderr); fflush(stderr); fsync(fileno(stderr)); }
    screen(line);
    if (heap_map.best_size) { // 0: this console keeps the library's heap setup
        snprintf(line, sizeof(line), "[preflight] heap blocked=%lluKB in %u parts\n", (unsigned long long)(heap_map.blocked >> 10), heap_map.blocks);
        if (logs_ok && !checker) { fputs(line, stderr); print_heap(stderr, "[preflight] "); fflush(stderr); fsync(fileno(stderr)); }
        screen(line);
    }
    snprintf(details, sizeof(details), "console=%s\nmodel=%d\nfirmware=%s\nfirmware_display=%.24s\natmosphere=%s\nlog=%s\napplet=%d\nmem_total=%llu\nmem_used=%llu\nheap=%llu\nheap_free=%llu\nsd_free=%llu\n",
             console_name, model_ok ? (int)model : -1, firmware_text,
             firmware_ok ? firmware.display_version : "unknown", atmosphere,
             checker ? "not_checked" : logs_ok ? "ok" : "fail",
             (int)appletGetAppletType(), (unsigned long long)total, (unsigned long long)used, (unsigned long long)envGetHeapOverrideSize(),
             (unsigned long long)heap.fordblks, (unsigned long long)sd);
    if (report_ready) {
        f = fopen(path, "ab");
        if (!f) report_ready = 0;
        else {
            if (fputs(details, f) == EOF) report_ready = 0;
            print_heap(f, "");
            if (fclose(f)) report_ready = 0;
        }
    }
    if (!report_ready) logs_ok = 0;
    n = Preflight_Check(base, language == 2, applet, romfs_ok != 0, logs_ok, messages);
    shown_n = Preflight_Shown(messages, n, previous_run.warned, shown, &warned_next);
    for (i = 0; i < n; i++) fatal |= messages[i].level == PF_FATAL;
    if (report_ready && (f = fopen(path, "ab"))) {
        // Deep only with a problem to explain or a run that died while booting
        // (HOME then X after the first frame is not one).
        int deep = checker || shown_n ||
                   (previous_run.unclean && strcmp(previous_run.last_stage, "first_frame"));
        Preflight_WriteInventory(f, base, "sdmc:/atmosphere/crash_reports", language == 2,
                                 applet, romfs_ok, logs_ok, deep, &verdict);
        if (!checker) fprintf(f, "warned=%u\n", warned_next);
        fflush(f); fsync(fileno(f)); fclose(f);
    }
    if (report_ready && (f = fopen(path, "rb"))) {
        while (fgets(line, sizeof(line), f)) {
            int check = !strncmp(line, "check ", 6);
            int info = !strncmp(line, "sotn.ini=", 9) || !strncmp(line, "datamaker.ok=", 13);
            if (check && checker) screen(line);
            if ((check || info) && logs_ok && !checker) fprintf(stderr, "[preflight] %s", line);
        }
        fclose(f);
        if (logs_ok && !checker) { fflush(stderr); fsync(fileno(stderr)); }
    }
    if (previous_run.unclean) { // HOME then X does this: log only in the game
        snprintf(line, sizeof(line), pf_text_previous[language], previous_run.last_stage);
        Preflight_Wrap(line, 79);
        if (checker) { screen(line); screen("\n"); }
        if (logs_ok && !checker) {
            fprintf(stderr, "[preflight] Previous run did not exit cleanly: %s\n", previous_run.last_stage);
            fflush(stderr); fsync(fileno(stderr));
        }
    }
    for (i = 0; logs_ok && !checker && i < n; i++) {
        const char* en = text_for(messages[i].id, 0);
        fputs("[preflight] ", stderr);
        if (messages[i].file) fprintf(stderr, en, messages[i].file); else fputs(en, stderr);
        fputc('\n', stderr); fflush(stderr); fsync(fileno(stderr));
    }
    if (logs_ok && !checker) {
        fprintf(stderr, "[preflight] check took %llu ms\n",
                (unsigned long long)(armTicksToNs(armGetSystemTick() - start) / 1000000));
        fflush(stderr);
    }
    if (!checker && shown_n) begin_console();
    for (i = 0; i < (checker ? n : shown_n); i++) {
        const PreflightMessage* m = checker ? &messages[i] : &shown[i];
        const char* message = text_for(m->id, language);
        if (m->file) snprintf(line, sizeof(line), message, m->file);
        else snprintf(line, sizeof(line), "%s", message);
        Preflight_Wrap(line, 79);
        screen(line); screen("\n\n");
    }
    if (checker) {
        if (verdict == PF_NRO_OK) screen("NRO: OK\n");
        if (verdict & PF_NRO_NONE) screen("NRO: NO NRO\n");
        if (verdict & PF_NRO_TOO_SMALL) screen("NRO: FILE TOO SMALL\n");
        if (verdict & PF_NRO_BOTH) screen("NRO: BOTH CONSOLE BUILDS\n");
    }
    Switch_PreflightStage("preflight_done");
    if (console_on) {
        int timed = !fatal && !checker;
        screen((timed ? pf_text_wait : pf_text_exit)[language]); screen("\n");
        proceed = wait_for_exit(timed);
        end_console();
    }
    if (!proceed) Switch_PreflightEnd();
    return proceed;
}
void Switch_PreflightInitFail(int language) {
    begin_console(); screen(pf_text_init_fail[safe_language(language)]); screen("\n"); screen(pf_text_exit[safe_language(language)]); screen("\n");
    wait_for_exit(0); end_console(); Switch_PreflightEnd();
}
