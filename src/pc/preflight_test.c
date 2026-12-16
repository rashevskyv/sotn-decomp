// SPDX-License-Identifier: AGPL-3.0-or-later
#define _POSIX_C_SOURCE 200809L
#include "preflight.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void make_file(const char* path) {
    FILE* f = fopen(path, "wb");
    assert(f); assert(fputc('x', f) != EOF); assert(!fclose(f));
}
static int has(const PreflightMessage* m, size_t n, PreflightId id) {
    size_t i; for (i = 0; i < n; i++) if (m[i].id == id) return 1;
    return 0;
}
int main(void) {
    char dir[] = "/tmp/sotn-preflight-XXXXXX";
    PreflightMessage m[PREFLIGHT_MAX_MESSAGES];
    size_t n;
    assert(mkdtemp(dir)); assert(!chdir(dir));
    n = Preflight_Check(".", 0, 0, 1, 1, m); assert(has(m, n, PF_NO_DATA));
    assert(!mkdir("data", 0700)); assert(!mkdir("data/BIN", 0700));
    assert(!mkdir("data/ST", 0700)); assert(!mkdir("data/ST/NO0", 0700));
    assert(!mkdir("data/SD", 0700));
    make_file("data/DRA.BIN"); make_file("data/BIN/F_TITLE0.BIN");
    make_file("data/F_MAP.BIN."); make_file("data/BIN/ARC_F.BIN");
    make_file("data/ST/NO0/NO0.BIN"); make_file("data/SD/XA_STR1");
    n = Preflight_Check(".", 0, 0, 1, 1, m); assert(n == 0);
    { FILE* f = fopen("data/DRA.BIN", "wb"); assert(f); assert(!fclose(f)); }
    n = Preflight_Check(".", 0, 0, 1, 1, m); assert(has(m, n, PF_DATA_PART));
    make_file("data/DRA.BIN"); assert(!remove("data/SD/XA_STR1"));
    n = Preflight_Check(".", 0, 0, 1, 1, m); assert(has(m, n, PF_NO_MUSIC));
    make_file("data/SD/XA_STR1");
    n = Preflight_Check(".", 1, 0, 1, 1, m); assert(has(m, n, PF_NO_ES));
    {
        PreflightMessage shown[PREFLIGHT_MAX_MESSAGES];
        unsigned warned;
        /* all fine: nothing on screen */
        assert(Preflight_Shown(m, 0, 0, shown, &warned) == 0 && warned == 0);
        /* a warning is shown once; the mask clears when the problem is gone */
        assert(Preflight_Shown(m, n, 0, shown, &warned) == 1 && shown[0].id == PF_NO_ES);
        assert(warned == 1u << PF_NO_ES);
        assert(Preflight_Shown(m, n, warned, shown, &warned) == 0);
        assert(Preflight_Shown(m, 0, warned, shown, &warned) == 0 && warned == 0);
        /* fatal: only the fatal messages, the seen mask is kept */
        assert(!remove("data/DRA.BIN"));
        n = Preflight_Check(".", 1, 1, 1, 1, m);
        assert(Preflight_Shown(m, n, 5, shown, &warned) == 1 && shown[0].id == PF_DATA_PART);
        assert(warned == 5);
        make_file("data/DRA.BIN");
    }
    {
        char text[] = "aaa bbb ccc\nddd eee";
        Preflight_Wrap(text, 7);
        assert(!strcmp(text, "aaa bbb\nccc\nddd eee"));
    }
    {
        PreflightNroVerdict verdict;
        char buf[4096]; size_t bytes;
        FILE* f = tmpfile(); assert(f);
        make_file("sotn-switch1.nro");
        assert(Preflight_WriteInventory(f, ".", NULL, 0, 0, 1, 1, 1, &verdict));
        assert(verdict == PF_NRO_TOO_SMALL);
        rewind(f); bytes = fread(buf, 1, sizeof(buf) - 1, f); buf[bytes] = 0;
        assert(strstr(buf, "check data/DRA.BIN: OK size=1"));
        assert(strstr(buf, "nro sotn-switch1.nro size=1"));
        assert(strstr(buf, "data folder BIN files=2"));
        assert(strstr(buf, "nro_verdict=FILE TOO SMALL"));
        assert(strstr(buf, "sotn.ini=absent"));
        assert(!fclose(f)); assert(!remove("sotn-switch1.nro"));
    }
    {
        PreflightNroVerdict verdict;
        FILE* f;
        const char* names[] = {"sotn-switch1.nro", "sotn-switch2.nro"};
        size_t i;
        for (i = 0; i < 2; i++) {
            f = fopen(names[i], "wb"); assert(f);
            assert(!fseek(f, 50L * 1024 * 1024 - 1, SEEK_SET));
            assert(fputc(0, f) != EOF); assert(!fclose(f));
        }
        f = tmpfile(); assert(f);
        assert(Preflight_WriteInventory(f, ".", NULL, 0, 0, 1, 1, 1, &verdict));
        assert(verdict == PF_NRO_BOTH); assert(!fclose(f));
        for (i = 0; i < 2; i++) assert(!remove(names[i]));
    }
    {
        PreflightNroVerdict verdict;
        char buf[4096]; size_t bytes;
        FILE* f;
        assert(!mkdir("crashes", 0700));
        f = fopen("crashes/example.log", "wb"); assert(f);
        assert(fputs("PRIVATE CRASH CONTENT", f) >= 0); assert(!fclose(f));
        f = tmpfile(); assert(f);
        assert(Preflight_WriteInventory(f, ".", "crashes", 0, 0, 1, 1, 1, &verdict));
        rewind(f); bytes = fread(buf, 1, sizeof(buf) - 1, f); buf[bytes] = 0;
        assert(strstr(buf, "crash_report example.log size=21"));
        assert(!strstr(buf, "PRIVATE CRASH CONTENT"));
        assert(!fclose(f));
        f = tmpfile(); assert(f);
        assert(Preflight_WriteInventory(f, ".", "crashes", 0, 0, 1, 1, 0, &verdict));
        rewind(f); bytes = fread(buf, 1, sizeof(buf) - 1, f); buf[bytes] = 0;
        assert(strstr(buf, "check data/DRA.BIN: OK"));
        assert(!strstr(buf, "crash_report") && !strstr(buf, "data folder"));
        assert(!fclose(f)); assert(!remove("crashes/example.log")); assert(!rmdir("crashes"));
    }
    {
        PreflightReport report;
        PreflightPrevious previous;
        char contents[2048];
        FILE* f;
        size_t bytes;
        assert(Preflight_ReportBegin(&report, "sotn-diag.txt", "game", "version=test\n", &previous));
        assert(!previous.found && !previous.unclean);
        assert(Preflight_ReportStage(&report, "gl_init"));
        assert(Preflight_ReportBegin(&report, "sotn-diag.txt", "game", "version=test\n", &previous));
        assert(previous.found && previous.unclean && !strcmp(previous.last_stage, "gl_init"));
        f = fopen("sotn-diag.txt", "rb"); assert(f);
        bytes = fread(contents, 1, sizeof(contents) - 1, f); contents[bytes] = 0;
        assert(!fclose(f));
        assert(strstr(contents, "previous_run: DID NOT EXIT CLEANLY, last_stage=gl_init"));
        assert(strstr(contents, "mode=game\n") && strstr(contents, "version=test\n"));
        assert(Preflight_ReportStage(&report, "first_frame"));
        assert(Preflight_ReportEnd(&report, "first_frame"));
        assert(Preflight_ReportBegin(&report, "sotn-diag.txt", "checker", "", &previous));
        assert(previous.found && !previous.unclean && !strcmp(previous.last_stage, "first_frame"));
        f = fopen("sotn-diag.txt", "ab"); assert(f);
        assert(fputs("warned=8\n", f) >= 0); assert(!fclose(f));
        /* carried through a run that writes no mask of its own (checker) */
        assert(Preflight_ReportBegin(&report, "sotn-diag.txt", "checker", "", &previous));
        assert(previous.warned == 8);
        assert(Preflight_ReportBegin(&report, "sotn-diag.txt", "game", "", &previous));
        assert(previous.warned == 8);
        assert(!remove("sotn-diag.txt"));
        assert(Preflight_NroVerdict(0, 0, 0, 0) == PF_NRO_NONE);
        assert(Preflight_NroVerdict(1, 1, 1, 0) == PF_NRO_TOO_SMALL);
        assert(Preflight_NroVerdict(2, 0, 1, 1) == PF_NRO_BOTH);
        assert(Preflight_NroVerdict(2, 1, 1, 1) == (PF_NRO_TOO_SMALL | PF_NRO_BOTH));
        assert(Preflight_NroVerdict(1, 0, 1, 0) == PF_NRO_OK);
    }
    assert(!remove("data/SD/XA_STR1")); assert(!rmdir("data/SD"));
    assert(!remove("data/ST/NO0/NO0.BIN")); assert(!rmdir("data/ST/NO0")); assert(!rmdir("data/ST"));
    assert(!remove("data/BIN/F_TITLE0.BIN")); assert(!remove("data/BIN/ARC_F.BIN")); assert(!rmdir("data/BIN"));
    assert(!remove("data/DRA.BIN")); assert(!remove("data/F_MAP.BIN.")); assert(!rmdir("data"));
    assert(!chdir("/")); assert(!rmdir(dir)); puts("preflight tests passed");
    return 0;
}
