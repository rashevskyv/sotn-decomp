// SPDX-License-Identifier: AGPL-3.0-or-later
// gcc -g -pthread -fsanitize=thread src/pc/ini_writer_test.c -o t && ./t
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

static void SlowCard(FILE* file);
#define INI_STEP(file) SlowCard(file)
#include "ini_writer.c"

static int s_Opens;
static char s_File[] = "/tmp/ini_writer_test.ini";

static void SlowCard(FILE* file) {
    if (file) {
        s_Opens++; // one writer at a time; read after a flush
    }
    usleep(4000); // open, close and remove of a slow card
}

static void Put(const char* path, int n) {
    char* text = malloc(32);
    IniWriter_Put(path, text, (size_t)snprintf(text, 32, "value = %d\n", n));
}

static void Expect(const char* want) {
    char got[64] = "";
    FILE* file = fopen(s_File, "r");
    assert(file && fread(got, 1, sizeof(got) - 1, file));
    fclose(file);
    assert(!strcmp(got, want));
}

static void CheckExit(void) { // at exit
    Expect("value = 1000\n");
    remove(s_File);
    puts("ok");
}

// The process ends 0-16 ms after a save: a power off (wait 0) or the crash
// handler (IniWriter_CrashWait). The next load must give the old or the new.
static void Crashes(int runs, int wait) {
    int old = 0, new = 0, recovered = 0;
    for (int run = 0; run < runs; run++) {
        FILE* file = fopen(s_File, "w");
        fputs("value = old\n", file);
        fclose(file);
        const int us = rand() % 16001;
        const pid_t child = fork();
        if (!child) {
            Put(s_File, 7);
            usleep(us);
            if (wait) {
                IniWriter_CrashWait(200);
            }
            _exit(0);
        }
        assert(child > 0 && waitpid(child, NULL, 0) == child);
        recovered += access(s_File, F_OK) != 0;
        IniWriter_Recover(s_File);
        char got[64] = "";
        file = fopen(s_File, "r");
        assert(file && fread(got, 1, sizeof(got) - 1, file)); // never missing
        fclose(file);
        if (!strcmp(got, "value = old\n")) {
            old++;
        } else {
            assert(!strcmp(got, "value = 7\n"));
            new ++;
        }
    }
    printf("%s: %d runs, %d old, %d new (%d of them from .new), 0 other\n",
           wait ? "crash handler" : "power off", runs, old, new, recovered);
    fflush(stdout); // a fork (TSan) must not print it again
    // a disk busy for over 200 ms keeps the old file: rare
    assert(!wait || new >= runs * 9 / 10);
}

// A cut .new must not stay: after a failed write, or beside a good file.
static void CutNew(void) {
    char tmp[1024];
    NewPath(tmp, sizeof(tmp), s_File);
    FILE* file = fopen(s_File, "w");
    fputs("value = old\n", file);
    fclose(file);

    struct rlimit all, full; // a full card: 4 bytes fit
    assert(!getrlimit(RLIMIT_FSIZE, &all));
    full = all;
    full.rlim_cur = 4;
    signal(SIGXFSZ, SIG_IGN);
    assert(!setrlimit(RLIMIT_FSIZE, &full));
    Write(s_File, "value = new\n", 12);
    assert(!setrlimit(RLIMIT_FSIZE, &all));
    assert(access(tmp, F_OK));
    Expect("value = old\n");

    file = fopen(tmp, "w");
    fputs("val", file);
    fclose(file);
    IniWriter_Recover(s_File);
    assert(access(tmp, F_OK));
    Expect("value = old\n");
    remove(s_File);
}

int main(void) {
    alarm(120);
    // first: fork before the first thread of this process. TSan forks slowly.
#ifdef __SANITIZE_THREAD__
    const int runs = 50;
#else
    const int runs = 1000;
#endif
    Crashes(runs, 0);
    Crashes(runs / 2, 1);
    CutNew();
    atexit(CheckExit);
    IniWriter_Flush(); // before the first save: returns
    for (int i = 0; i < 1000; i++) {
        Put(s_File, i); // never waits for the card
    }
    IniWriter_Flush();
    Expect("value = 999\n");
    assert(s_Opens <= 3);     // the newest wins
    Put("/no/such/dir/x", 1); // one log line for two failures
    IniWriter_Flush();
    Put("/no/such/dir/x", 2);
    IniWriter_Flush();
    Put(s_File, 999);
    IniWriter_Stop(); // writes what waits, joins the thread
    Expect("value = 999\n");
    Put(s_File, 1000); // after the stop: written by the caller
    Expect("value = 1000\n");
    return 0;
}
