// SPDX-License-Identifier: AGPL-3.0-or-later
// sotn.ini is written by a thread on the Switch: a write to the SD card takes
// 16-20 ms. PortIni_Save gives the text, PortIni_Flush waits for it. The text
// goes to <path>.new, which then takes the place of <path>: a process that ends
// in the middle leaves the old file or the new one. Test: ini_writer_test.c.
#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "ini_writer.h"

#ifndef INI_STEP
#define INI_STEP(file) // the test waits here, as a slow card does
#endif

static pthread_mutex_t s_Lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t s_Cond = PTHREAD_COND_INITIALIZER;
// all below: under s_Lock
static char* s_Text; // the newest text that no write took yet
static size_t s_Len;
static const char* s_Path;
static bool s_Busy, s_Started, s_Stopped;
static pthread_t s_Thread;

static void NewPath(char* out, size_t size, const char* path) {
    snprintf(out, size, "%s.new", path);
}

// the thread; the caller when there is no thread
static void Write(const char* path, const char* text, size_t len) {
    static bool logged;
    char tmp[1024];
    NewPath(tmp, sizeof(tmp), path);
    FILE* file = fopen(tmp, "w");
    bool ok = file != NULL;
    if (file) {
        INI_STEP(file);
        ok = fwrite(text, 1, len, file) == len && !fflush(file) &&
             !fsync(fileno(file));
        ok = !fclose(file) && ok;
        INI_STEP(NULL);
        if (!ok) {
            remove(tmp); // cut: Recover must never take it
        }
    }
    if (ok) {
        remove(path); // the Switch does not rename over a file
        INI_STEP(NULL);
        ok = !rename(tmp, path);
    }
    if (!ok && !logged) {
        logged = true;
        fprintf(
            stderr, "[ini] could not write %s: %s\n", path, strerror(errno));
    }
}

// A write that ended between remove and rename left a complete <path>.new. One
// beside <path> may be cut: it goes, so a user who deletes <path> gets
// defaults.
void IniWriter_Recover(const char* path) {
    char tmp[1024];
    NewPath(tmp, sizeof(tmp), path);
    if (access(path, F_OK)) {
        rename(tmp, path);
    } else {
        remove(tmp);
    }
}

static void* Writer(void* unused) {
    (void)unused;
    pthread_mutex_lock(&s_Lock);
    for (;;) {
        while (!s_Text && !s_Stopped) {
            pthread_cond_wait(&s_Cond, &s_Lock);
        }
        if (!s_Text) {
            break;
        }
        char* text = s_Text;
        const char* path = s_Path;
        size_t len = s_Len;
        s_Text = NULL;
        s_Busy = true;
        pthread_mutex_unlock(&s_Lock);
        Write(path, text, len);
        free(text);
        pthread_mutex_lock(&s_Lock);
        s_Busy = false;
        pthread_cond_broadcast(&s_Cond);
    }
    pthread_mutex_unlock(&s_Lock);
    return NULL;
}

void IniWriter_Flush(void) {
    pthread_mutex_lock(&s_Lock);
    while (s_Text || s_Busy) {
        pthread_cond_wait(&s_Cond, &s_Lock);
    }
    pthread_mutex_unlock(&s_Lock);
}

void IniWriter_Stop(void) {
    pthread_mutex_lock(&s_Lock);
    bool join = s_Started;
    s_Started = false;
    s_Stopped = true; // a later text goes to the card from the caller
    pthread_cond_broadcast(&s_Cond);
    pthread_mutex_unlock(&s_Lock);
    if (join) {
        pthread_join(s_Thread, NULL); // it writes a waiting text first
    }
}

void IniWriter_CrashWait(int ms) {
    for (; ms > 0; ms--) {
        if (!pthread_mutex_trylock(&s_Lock)) { // the crashed thread may hold it
            bool busy = s_Text || s_Busy;
            pthread_mutex_unlock(&s_Lock);
            if (!busy) {
                return;
            }
        }
        usleep(1000);
    }
}

void IniWriter_Put(const char* path, char* text, size_t len) {
    pthread_mutex_lock(&s_Lock);
    if (!s_Started && !s_Stopped &&
        !pthread_create(&s_Thread, NULL, Writer, NULL)) {
        s_Started = true;
        atexit(IniWriter_Stop);
    }
    if (!s_Started) {
        pthread_mutex_unlock(&s_Lock);
        Write(path, text, len);
        free(text);
        return;
    }
    free(s_Text);
    s_Text = text;
    s_Len = len;
    s_Path = path;
    pthread_cond_broadcast(&s_Cond);
    pthread_mutex_unlock(&s_Lock);
}
