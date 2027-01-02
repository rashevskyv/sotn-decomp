// SPDX-License-Identifier: AGPL-3.0-or-later
#define _POSIX_C_SOURCE 200809L
#include "preflight.h"
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int path_for(char* path, size_t cap, const char* base, const char* name) {
    int n = snprintf(path, cap, "%s/%s", base, name);
    return n >= 0 && (size_t)n < cap;
}
static int file_ok(const char* base, const char* name) {
    char path[1024];
    struct stat st;
    size_t n;
    if (!path_for(path, sizeof(path), base, name)) return 0;
    if (!stat(path, &st) && S_ISREG(st.st_mode) && st.st_size > 0) return 1;
    n = strlen(path);
    if (n + 1 >= sizeof(path)) return 0;
    path[n] = '.'; path[n + 1] = 0;
    return !stat(path, &st) && S_ISREG(st.st_mode) && st.st_size > 0;
}
static int dir_ok(const char* base, const char* name) {
    char path[1024];
    struct stat st;
    return path_for(path, sizeof(path), base, name) && !stat(path, &st) && S_ISDIR(st.st_mode);
}
static int writable(const char* base) {
    char path[1024];
    int fd, ok;
    if (!path_for(path, sizeof(path), base, ".preflight-XXXXXX")) return 0;
    fd = mkstemp(path);
    if (fd < 0) return 0;
    ok = write(fd, "x", 1) == 1;
    if (close(fd)) ok = 0;
    if (remove(path)) ok = 0;
    return ok;
}
size_t Preflight_Check(const char* base, int spanish, int applet, int romfs_ok,
                       int logs_ok, PreflightMessage out[PREFLIGHT_MAX_MESSAGES]) {
    static const char* data[] = {"data/DRA.BIN", "data/BIN/F_TITLE0.BIN", "data/F_MAP.BIN", "data/BIN/ARC_F.BIN", "data/ST/NO0/NO0.BIN"};
    static const char* es[] = {"lang/es/text.bin", "lang/es/font8.bin", "lang/es/dfont.bin", "lang/es/mfont.bin", "lang/es/bios.bin", "lang/es/popup.bin", "lang/es/art.bin", "lang/es/prologue.bin", "lang/es/script.bin", "lang/es/script_psp.bin"};
    size_t i, n = 0;
#define ADD(id_, level_, file_) (out[n++] = (PreflightMessage){id_, level_, file_})
    if (!logs_ok || !writable(base)) ADD(PF_SD_WRITE, PF_FATAL, NULL);
    if (!dir_ok(base, "data")) ADD(PF_NO_DATA, PF_FATAL, NULL);
    else for (i = 0; i < sizeof(data)/sizeof(data[0]); i++)
        if (!file_ok(base, data[i])) ADD(PF_DATA_PART, PF_FATAL, data[i]);
    if (!file_ok(base, "data/SD/XA_STR1")) ADD(PF_NO_MUSIC, PF_WARNING, NULL);
    if (spanish) for (i = 0; i < sizeof(es)/sizeof(es[0]); i++)
        if (!file_ok(base, es[i])) { ADD(PF_NO_ES, PF_WARNING, NULL); break; }
    if (!romfs_ok) ADD(PF_NO_HD, PF_WARNING, NULL);
    if (applet) ADD(PF_APPLET, PF_WARNING, NULL);
#undef ADD
    return n;
}

size_t Preflight_Shown(const PreflightMessage* all, size_t n, unsigned warned,
                       PreflightMessage out[PREFLIGHT_MAX_MESSAGES],
                       unsigned* warned_next) {
    size_t i, shown = 0;
    unsigned current = 0;
    int fatal = 0;
    for (i = 0; i < n; i++) {
        if (all[i].level == PF_FATAL) fatal = 1;
        else current |= 1u << all[i].id;
    }
    for (i = 0; i < n; i++)
        if (fatal ? all[i].level == PF_FATAL : !(warned & (1u << all[i].id)))
            out[shown++] = all[i];
    *warned_next = fatal ? warned : current;
    return shown;
}

void Preflight_Wrap(char* text, size_t width) {
    size_t i, start = 0, space = 0;
    for (i = 0; text[i]; i++) {
        if (text[i] == '\n') { start = i + 1; continue; }
        if (text[i] == ' ') space = i;
        if (i - start >= width && space > start) {
            text[space] = '\n';
            start = space + 1;
        }
    }
}

const char* const Preflight_Stages[PREFLIGHT_STAGE_COUNT] = {
    "preflight_done", "sdl_init", "gl_init", "audio_init", "assets_loaded", "first_frame"
};

static int sync_close(FILE* f) {
    int ok = !fflush(f) && !fsync(fileno(f));
    if (fclose(f)) ok = 0;
    return ok;
}

static void previous_report(const char* path, PreflightPrevious* previous) {
    char line[512];
    FILE* f = fopen(path, "rb");
    memset(previous, 0, sizeof(*previous));
    if (!f) return;
    previous->found = previous->unclean = 1;
    strcpy(previous->last_stage, "unknown");
    while (fgets(line, sizeof(line), f)) {
        if (!strncmp(line, "last_stage=", 11)) {
            size_t n = strcspn(line + 11, " \r\n");
            if (n >= sizeof(previous->last_stage)) n = sizeof(previous->last_stage) - 1;
            memcpy(previous->last_stage, line + 11, n);
            previous->last_stage[n] = 0;
        } else if (!strncmp(line, "warned=", 7)) {
            previous->warned = (unsigned)strtoul(line + 7, NULL, 10); // last wins
        } else if (!strcmp(line, "clean_exit=1\n") || !strcmp(line, "clean_exit=1\r\n")) {
            previous->unclean = 0;
        }
    }
    fclose(f);
}

int Preflight_ReportBegin(PreflightReport* report, const char* path,
                          const char* mode, const char* details,
                          PreflightPrevious* previous) {
    FILE* f;
    if (strlen(path) >= sizeof(report->path)) return 0;
    previous_report(path, previous);
    strcpy(report->path, path);
    f = fopen(path, "wb");
    if (!f) return 0;
    if (previous->unclean)
        fprintf(f, "previous_run: DID NOT EXIT CLEANLY, last_stage=%s\n", previous->last_stage);
    else if (previous->found)
        fputs("previous_run: clean\n", f);
    else
        fputs("previous_run: none\n", f);
    fprintf(f, "mode=%s\nwarned=%u\n", mode, previous->warned);
    report->stage_offset = ftell(f);
    fprintf(f, "last_stage=%-*s\n", PREFLIGHT_STAGE_WIDTH, "starting");
    report->clean_offset = ftell(f);
    fprintf(f, "clean_exit=0\nrun_ended=%-*s\n", PREFLIGHT_STAGE_WIDTH, "none");
    if (details) fputs(details, f);
    { int ok = !ferror(f); return sync_close(f) && ok; }
}

int Preflight_ReportStage(PreflightReport* report, const char* stage) {
    size_t i;
    FILE* f;
    for (i = 0; i < PREFLIGHT_STAGE_COUNT; i++)
        if (!strcmp(stage, Preflight_Stages[i])) break;
    if (i == PREFLIGHT_STAGE_COUNT) return 0;
    f = fopen(report->path, "r+b");
    if (!f) return 0;
    if (fseek(f, report->stage_offset, SEEK_SET) ||
        fprintf(f, "last_stage=%-*s\n", PREFLIGHT_STAGE_WIDTH, stage) < 0) {
        fclose(f); return 0;
    }
    return sync_close(f);
}

int Preflight_ReportEnd(PreflightReport* report, const char* stage) {
    FILE* f;
    if (strlen(stage) > PREFLIGHT_STAGE_WIDTH) return 0;
    f = fopen(report->path, "r+b");
    if (!f) return 0;
    /* Write and sync the end stage before setting the clean marker. */
    if (fseek(f, report->clean_offset + (long)strlen("clean_exit=0\n"), SEEK_SET) ||
        fprintf(f, "run_ended=%-*s\n", PREFLIGHT_STAGE_WIDTH, stage) < 0 ||
        fflush(f) || fsync(fileno(f)) || fseek(f, report->clean_offset, SEEK_SET) ||
        fputs("clean_exit=1\n", f) == EOF) {
        fclose(f); return 0;
    }
    return sync_close(f);
}

PreflightNroVerdict Preflight_NroVerdict(unsigned count, unsigned small,
                                         int switch1, int switch2) {
    if (!count) return PF_NRO_NONE;
    return (PreflightNroVerdict)((small ? PF_NRO_TOO_SMALL : 0) |
                                (switch1 && switch2 ? PF_NRO_BOTH : 0));
}

static long long file_size(const char* base, const char* name) {
    char path[1024];
    struct stat st;
    long long original = -1;
    size_t n;
    if (!path_for(path, sizeof(path), base, name)) return -1;
    if (!stat(path, &st) && S_ISREG(st.st_mode)) {
        original = st.st_size;
        if (original > 0) return original;
    }
    n = strlen(path);
    if (n + 1 < sizeof(path)) {
        path[n] = '.'; path[n + 1] = 0;
        if (!stat(path, &st) && S_ISREG(st.st_mode) && st.st_size > 0) return st.st_size;
    }
    return original;
}
static int path_exists(const char* base, const char* name) {
    char path[1024]; struct stat st;
    return path_for(path, sizeof(path), base, name) && !stat(path, &st);
}
static int suffix_nro(const char* name) {
    size_t n = strlen(name);
    return n >= 4 && name[n - 4] == '.' &&
        tolower((unsigned char)name[n - 3]) == 'n' &&
        tolower((unsigned char)name[n - 2]) == 'r' &&
        tolower((unsigned char)name[n - 1]) == 'o';
}
static int contains_lower(const char* name, const char* needle) {
    char lower[256]; size_t i;
    for (i = 0; name[i] && i + 1 < sizeof(lower); i++)
        lower[i] = (char)tolower((unsigned char)name[i]);
    lower[i] = 0;
    return strstr(lower, needle) != NULL;
}
static unsigned file_count(const char* path, unsigned depth) {
    DIR* d = opendir(path);
    struct dirent* entry;
    struct stat st;
    char child[1024]; unsigned count = 0;
    if (!d) return 0;
    while ((entry = readdir(d))) {
        if (entry->d_name[0] == '.') continue;
        if (path_for(child, sizeof(child), path, entry->d_name) && !stat(child, &st)) {
            if (S_ISREG(st.st_mode)) count++;
            else if (S_ISDIR(st.st_mode) && depth < 32) count += file_count(child, depth + 1);
        }
    }
    closedir(d);
    return count;
}
int Preflight_WriteInventory(FILE* out, const char* base, const char* crash_dir,
                             int spanish, int applet, int romfs_ok, int logs_ok,
                             int deep, PreflightNroVerdict* verdict) {
    static const char* files[] = {"data/DRA.BIN", "data/BIN/F_TITLE0.BIN", "data/F_MAP.BIN", "data/BIN/ARC_F.BIN", "data/ST/NO0/NO0.BIN", "data/SD/XA_STR1"};
    static const char* es[] = {"lang/es/text.bin", "lang/es/font8.bin", "lang/es/dfont.bin", "lang/es/mfont.bin", "lang/es/bios.bin", "lang/es/popup.bin", "lang/es/art.bin", "lang/es/prologue.bin", "lang/es/script.bin", "lang/es/script_psp.bin"};
    struct { char name[256]; long long size; time_t time; } newest[3] = {{"", 0, 0}, {"", 0, 0}, {"", 0, 0}};
    char path[1024]; DIR* d; struct dirent* entry; struct stat st;
    unsigned count = 0, small = 0; int sw1 = 0, sw2 = 0; size_t i;
    fprintf(out, "check sd_write: %s\n", logs_ok && writable(base) ? "OK" : "FAIL");
    fprintf(out, "check data/: %s\n", dir_ok(base, "data") ? "OK" : "FAIL");
    for (i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        long long size = file_size(base, files[i]);
        fprintf(out, "check %s: %s size=%lld\n", files[i],
                size > 0 ? "OK" : i == 5 ? "WARN" : "FAIL", size);
    }
    if (spanish) for (i = 0; i < sizeof(es) / sizeof(es[0]); i++) {
        long long size = file_size(base, es[i]);
        fprintf(out, "check %s: %s size=%lld\n", es[i], size > 0 ? "OK" : "WARN", size);
    }
    fprintf(out, "check romfs: %s\ncheck applet: %s\n", romfs_ok < 0 ? "SKIP" : romfs_ok ? "OK" : "WARN", applet ? "WARN" : "OK");
    fprintf(out, "sotn.ini=%s\ndatamaker.ok=%s\n", path_exists(base, "sotn.ini") ? "present" : "absent", path_exists(base, "datamaker.ok") ? "present" : "absent");
    d = opendir(base);
    if (d) {
        while ((entry = readdir(d))) {
            if (!suffix_nro(entry->d_name) || !path_for(path, sizeof(path), base, entry->d_name) || stat(path, &st) || !S_ISREG(st.st_mode)) continue;
            fprintf(out, "nro %s size=%lld\n", entry->d_name, (long long)st.st_size);
            if (!contains_lower(entry->d_name, "sotn") || contains_lower(entry->d_name, "sotn-check")) continue;
            count++; if (st.st_size < 50LL * 1024 * 1024) small++;
            sw1 |= contains_lower(entry->d_name, "switch1") || contains_lower(entry->d_name, "switch 1") || contains_lower(entry->d_name, "switch-1") || contains_lower(entry->d_name, "switch_1");
            sw2 |= contains_lower(entry->d_name, "switch2") || contains_lower(entry->d_name, "switch 2") || contains_lower(entry->d_name, "switch-2") || contains_lower(entry->d_name, "switch_2");
        }
        closedir(d);
    }
    *verdict = Preflight_NroVerdict(count, small, sw1, sw2);
    if (*verdict == PF_NRO_OK) fputs("nro_verdict=OK\n", out);
    if (*verdict & PF_NRO_NONE) fputs("nro_verdict=NO NRO\n", out);
    if (*verdict & PF_NRO_TOO_SMALL) fputs("nro_verdict=FILE TOO SMALL\n", out);
    if (*verdict & PF_NRO_BOTH) fputs("nro_verdict=BOTH CONSOLE BUILDS\n", out);
    if (deep && path_for(path, sizeof(path), base, "data") && (d = opendir(path))) {
        char child[1024];
        while ((entry = readdir(d))) {
            if (entry->d_name[0] == '.' || !path_for(child, sizeof(child), path, entry->d_name) || stat(child, &st) || !S_ISDIR(st.st_mode)) continue;
            fprintf(out, "data folder %s files=%u\n", entry->d_name, file_count(child, 0));
        }
        closedir(d);
    }
    d = deep && crash_dir ? opendir(crash_dir) : NULL;
    if (d) {
        while ((entry = readdir(d))) {
            int j;
            if (entry->d_name[0] == '.' || !path_for(path, sizeof(path), crash_dir, entry->d_name) || stat(path, &st) || !S_ISREG(st.st_mode)) continue;
            for (j = 0; j < 3; j++) if (!newest[j].name[0] || st.st_mtime > newest[j].time) {
                int k; for (k = 2; k > j; k--) newest[k] = newest[k - 1];
                snprintf(newest[j].name, sizeof(newest[j].name), "%s", entry->d_name);
                newest[j].size = st.st_size; newest[j].time = st.st_mtime; break;
            }
        }
        closedir(d);
    }
    for (i = 0; i < 3; i++) if (newest[i].name[0])
        fprintf(out, "crash_report %s size=%lld\n", newest[i].name, newest[i].size);
    return !ferror(out);
}

void Preflight_HeapRegion(PreflightHeap* heap, uint64_t addr, uint64_t size,
                          int usable) {
    uint64_t lo = addr, hi = addr + size;
    if (lo < heap->start) lo = heap->start;
    if (hi > heap->end) hi = heap->end;
    if (lo >= hi) return;
    if (!usable) {
        if (heap->blocks < PREFLIGHT_HEAP_BLOCKS) {
            heap->range[heap->blocks].addr = lo;
            heap->range[heap->blocks].size = hi - lo;
        }
        heap->blocks++;
        heap->blocked += hi - lo;
        return;
    }
    if (lo != heap->run_end) heap->run = lo;
    heap->run_end = hi;
    if (hi - heap->run > heap->best_size) {
        heap->best = heap->run;
        heap->best_size = hi - heap->run;
    }
}
