// SPDX-License-Identifier: AGPL-3.0-or-later
// sotn.log and sotn.out.log off the game thread (Switch). A write to the SD
// card takes 1-20 ms, so stdio writes into a ring in memory and a thread takes
// the ring to the card once a second and syncs it every 5 s (a sync can delay
// the game's own card reads). fsync on the stream writes it at once
// (crash handler, log_sync, preflight). A full ring drops the write and counts
// its lines: the game thread never waits for the card. No libnx and no game.h
// here: switch_log_test.c runs the ring on Linux.
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define RING_SIZE (64 << 10)
// then go on without the lock: a crashed thread may hold it
#define MEM_LOCK_MS 100   // held for one memcpy
#define CARD_LOCK_MS 1000 // held for one card write
#ifndef CARD_WRITE
#define CARD_WRITE write
#endif

typedef struct {
    pthread_mutex_t mem;  // head and tail
    pthread_mutex_t card; // one card write at a time: the lines stay in order
    int fd;
    size_t head, tail; // bytes ever put in and taken out
    unsigned dropped;  // lines lost to a full ring, not yet written down
    bool dirty;        // under card: written, not yet synced
    char buf[RING_SIZE];
} LogRing;

#define RING_INIT                                                              \
    { PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER, -1 }
static LogRing s_Rings[2] = {RING_INIT, RING_INIT}; // stdout, stderr
static atomic_bool s_Async; // false: each write goes to the card at once
static atomic_bool s_Stop;
static pthread_t s_Writer;

static bool Take(pthread_mutex_t* m, int limit_ms) {
    for (int ms = 0; ms < limit_ms; ms++) {
        for (int i = 0; i < 10; i++) {
            if (!pthread_mutex_trylock(m)) {
                return true;
            }
            usleep(100);
        }
    }
    return false;
}

static void Give(pthread_mutex_t* m, bool taken) {
    if (taken) {
        pthread_mutex_unlock(m);
    }
}

// to the card: everything that was in the ring at the call, then the count of
// dropped lines. commit: sync the card file if something is not synced.
static void Ring_Flush(LogRing* r, bool commit) {
    bool card = Take(&r->card, CARD_LOCK_MS);
    bool mem = Take(&r->mem, MEM_LOCK_MS);
    size_t tail = r->tail, head = r->head;
    unsigned dropped = r->dropped;
    r->dropped = 0;
    Give(&r->mem, mem);
    r->dirty |= tail < head || dropped;
    while (r->fd >= 0 && tail < head) {
        size_t at = tail % RING_SIZE, n = head - tail;
        if (n > RING_SIZE - at) {
            n = RING_SIZE - at;
        }
        // no lock on the ring here: writers only fill the free part
        ssize_t done = CARD_WRITE(r->fd, r->buf + at, n);
        tail += done > 0 ? (size_t)done : n; // a card error drops the chunk
        mem = Take(&r->mem, MEM_LOCK_MS);
        r->tail = tail;
        Give(&r->mem, mem);
    }
    if (r->fd >= 0 && dropped) {
        char line[64];
        int n = snprintf(
            line, sizeof(line), "[log] ring full, %u lines dropped\n", dropped);
        CARD_WRITE(r->fd, line, n);
    }
    if (r->fd >= 0 && commit && r->dirty) {
        fsync(r->fd);
        r->dirty = false;
    }
    Give(&r->card, card);
}

static void Ring_Put(LogRing* r, const char* p, size_t len) {
    bool async = atomic_load(&s_Async);
    while (len) {
        bool mem = Take(&r->mem, MEM_LOCK_MS);
        size_t used = r->head - r->tail, at = r->head % RING_SIZE;
        size_t n = used < RING_SIZE ? RING_SIZE - used : 0;
        if (async && n < len) { // full: drop, never wait for the card
            unsigned lines = 0;
            for (size_t i = 0; i < len; i++) {
                lines += p[i] == '\n';
            }
            r->dropped += lines ? lines : 1;
            Give(&r->mem, mem);
            return;
        }
        if (n > RING_SIZE - at) {
            n = RING_SIZE - at;
        }
        if (n > len) {
            n = len;
        }
        memcpy(r->buf + at, p, n);
        r->head += n;
        Give(&r->mem, mem);
        p += n;
        len -= n;
        if (!async) {
            Ring_Flush(r, false); // direct mode: at once, as before
        }
    }
}

// both rings to the card and the card files synced, from the calling thread
void SwitchLog_Sync(void) {
    Ring_Flush(&s_Rings[0], true);
    Ring_Flush(&s_Rings[1], true);
}

static void* Writer(void* arg) {
    (void)arg;
    for (int second = 1; !atomic_load(&s_Stop); second++) {
        for (int i = 0; i < 10 && !atomic_load(&s_Stop); i++) {
            usleep(100 * 1000);
        }
        Ring_Flush(&s_Rings[0], second % 5 == 0);
        Ring_Flush(&s_Rings[1], second % 5 == 0);
    }
    return NULL;
}

// PortShutdown and atexit: the thread must end before the program unloads; later writes (the
// stdio flush of exit) go straight to the card
void SwitchLog_Shutdown(void) {
    fflush(stdout);
    fflush(stderr);
    if (atomic_load(&s_Async)) {
        atomic_store(&s_Stop, true);
        pthread_join(s_Writer, NULL);
        atomic_store(&s_Async, false);
    }
    SwitchLog_Sync();
}

// the crash handler: every write goes to the card at once from here on
void SwitchLog_Direct(void) {
    atomic_store(&s_Stop, true); // no SwitchLog_Async after this
    atomic_store(&s_Async, false);
}

// from the first frame on. Without a thread every write stays direct.
void SwitchLog_Async(void) {
    if (!atomic_load(&s_Async) && !atomic_load(&s_Stop) &&
        !pthread_create(&s_Writer, NULL, Writer, NULL)) {
        atomic_store(&s_Async, true);
    }
}

static bool Ring_Open(int i, const char* path) {
    static bool registered;
    s_Rings[i].fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (s_Rings[i].fd >= 0 && !registered) {
        registered = true;
        atexit(SwitchLog_Shutdown);
    }
    return s_Rings[i].fd >= 0;
}

#ifdef __SWITCH__
#include <sys/iosupport.h>

// the newlib device "log:": log:/0 is the stdout ring, log:/1 the stderr ring
static int Dev_Open(
    struct _reent* re, void* file, const char* path, int flags, int mode) {
    (void)re, (void)flags, (void)mode;
    *(int*)file = path[strlen(path) - 1] - '0';
    return 0;
}

static ssize_t Dev_Write(
    struct _reent* re, void* file, const char* p, size_t len) {
    (void)re;
    Ring_Put(&s_Rings[*(int*)file], p, len);
    return (ssize_t)len;
}

static int Dev_Close(struct _reent* re, void* file) {
    LogRing* r = &s_Rings[*(int*)file];
    (void)re;
    Ring_Flush(r, true);
    close(r->fd);
    r->fd = -1;
    return 0;
}

static int Dev_Fsync(struct _reent* re, void* file) {
    (void)re, (void)file;
    SwitchLog_Sync();
    return 0;
}

static const devoptab_t s_Dev = {
    .name = "log",
    .structSize = sizeof(int),
    .open_r = Dev_Open,
    .close_r = Dev_Close,
    .write_r = Dev_Write,
    .fsync_r = Dev_Fsync,
};

// stream (stdout or stderr) into a fresh file at path, through the ring.
// false: the stream is as before.
bool SwitchLog_Open(FILE* stream, const char* path) {
    int i = stream == stderr;
    if (AddDevice(&s_Dev) < 0 || !Ring_Open(i, path)) {
        return false;
    }
    return freopen(i ? "log:/1" : "log:/0", "w", stream) != NULL;
}
#endif
