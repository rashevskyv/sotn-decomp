// SPDX-License-Identifier: AGPL-3.0-or-later
// sotn.ini is written by a thread on the Switch: a write to the SD card takes
// 16-20 ms. PortIni_Save gives the text, PortIni_Flush waits for it. Test:
// ini_writer_test.c.
#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ini_writer.h"

#ifndef INI_WRITE_OPEN
#define INI_WRITE_OPEN(path) fopen(path, "w")
#endif

static pthread_mutex_t s_Lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t s_Cond = PTHREAD_COND_INITIALIZER;
// all below: under s_Lock
static char* s_Text; // the newest text that no write took yet
static size_t s_Len;
static const char* s_Path;
static bool s_Busy, s_Started;

// the thread; the caller when there is no thread
static void Write(const char* path, const char* text, size_t len) {
    static bool logged;
    FILE* file = INI_WRITE_OPEN(path);
    bool ok = file && fwrite(text, 1, len, file) == len;
    if (file && fclose(file)) {
        ok = false;
    }
    if (!ok && !logged) {
        logged = true;
        fprintf(
            stderr, "[ini] could not write %s: %s\n", path, strerror(errno));
    }
}

static void* Writer(void* unused) {
    (void)unused;
    pthread_mutex_lock(&s_Lock);
    for (;;) {
        while (!s_Text) {
            pthread_cond_wait(&s_Cond, &s_Lock);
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
    return NULL;
}

void IniWriter_Flush(void) {
    pthread_mutex_lock(&s_Lock);
    while (s_Text || s_Busy) {
        pthread_cond_wait(&s_Cond, &s_Lock);
    }
    pthread_mutex_unlock(&s_Lock);
}

void IniWriter_Put(const char* path, char* text, size_t len) {
    pthread_mutex_lock(&s_Lock);
    if (!s_Started) {
        pthread_t thread;
        if (!pthread_create(&thread, NULL, Writer, NULL)) {
            s_Started = true;
            atexit(IniWriter_Flush);
        }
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
