// SPDX-License-Identifier: AGPL-3.0-or-later
// The ring of switch_log.c on Linux, with a slow card:
// gcc -pthread -fsanitize=thread -o /tmp/switch_log_test
// src/pc/switch_log_test.c
// && /tmp/switch_log_test
#include <assert.h>
#include <time.h>
#include <unistd.h>

static ssize_t SlowWrite(int fd, const void* p, size_t n) {
    usleep(3000);
    return write(fd, p, n > 7000 ? 7000 : n); // short writes too
}
#define CARD_WRITE SlowWrite
#include "switch_log.c"

#define LINES 40000 // about 230 KB a ring: many wraps

static void* Put(void* arg) {
    LogRing* r = arg;
    char line[32];
    for (int i = 0; i < LINES; i++) {
        int n = snprintf(line, sizeof(line), "%d\n", i);
        Ring_Put(r, line, n);
        if (i % 15000 == 14999) {
            SwitchLog_Sync(); // fsync beside the writer thread
        }
    }
    return NULL;
}

// the numbered lines of 0..LINES-1 that are there are in order, and together
// with the dropped counts they are all of them; returns the dropped count
static int Check(const char* path) {
    FILE* f = fopen(path, "r");
    char line[64];
    int next = 0, seen = 0, dropped = 0;
    unsigned n;
    assert(f);
    while (fgets(line, sizeof(line), f)) {
        if (sscanf(line, "[log] ring full, %u", &n) == 1) {
            dropped += n;
        } else {
            assert(atoi(line) >= next);
            next = atoi(line) + 1;
            seen++;
        }
    }
    assert(seen + dropped == LINES);
    fclose(f);
    return dropped;
}

static void* HoldLocks(void* arg) {
    LogRing* r = arg; // a thread that crashed with both locks
    pthread_mutex_lock(&r->card);
    pthread_mutex_lock(&r->mem);
    pause();
    return NULL;
}

int main(void) {
    const char* a = "/tmp/switch_log_test.0";
    const char* b = "/tmp/switch_log_test.1";
    pthread_t t[2], dead;
    char line[32];
    assert(Ring_Open(0, a) && Ring_Open(1, b));

    // direct mode: nothing dropped, however slow the card
    for (int i = 0; i < LINES; i += 20000) {
        static char big[200000];
        int len = 0;
        for (int k = i; k < i + 20000; k++) {
            len += sprintf(big + len, "%d\n", k);
        }
        Ring_Put(&s_Rings[0], big, len); // larger than the ring
    }
    assert(Check(a) == 0);

    // two threads and the writer thread; the stdout ring starts again
    assert(Ring_Open(0, a));
    SwitchLog_Async();
    for (int i = 0; i < 2; i++) {
        pthread_create(&t[i], NULL, Put, &s_Rings[i]);
    }
    for (int i = 0; i < 2; i++) {
        pthread_join(t[i], NULL);
    }
    SwitchLog_Shutdown(); // the exit path
    int lost = Check(a) + Check(b);
    assert(lost > 0); // the ring did fill

    // full ring while the card is stuck: a put returns at once
    atomic_store(&s_Async, true);
    pthread_mutex_lock(&s_Rings[1].card);
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (int i = 0; i < 20000; i++) {
        Ring_Put(&s_Rings[1], line, sprintf(line, "stuck\n"));
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    assert(t1.tv_sec - t0.tv_sec < 1 && s_Rings[1].dropped > 0);
    pthread_mutex_unlock(&s_Rings[1].card);
    SwitchLog_Sync();

    // the crash path: the locks stay taken, the lines still reach the card
    assert(Ring_Open(1, b));
    Ring_Put(&s_Rings[1], "crash\n", 6);
    pthread_create(&dead, NULL, HoldLocks, &s_Rings[1]);
    usleep(100000);
    alarm(20); // a dead lock fails the test
    SwitchLog_Sync();
    FILE* f = fopen(b, "r");
    assert(f && fgets(line, sizeof(line), f) && !strcmp(line, "crash\n"));
    fclose(f);
    remove(a);
    remove(b);
    printf(
        "switch_log_test: ok, %d lines dropped in the full-ring run\n", lost);
    _exit(0); // no atexit: a thread still holds the locks
}
