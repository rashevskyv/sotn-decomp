// SPDX-License-Identifier: AGPL-3.0-or-later
// gcc -g -pthread -fsanitize=thread src/pc/ini_writer_test.c -o t && ./t
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static FILE* SlowOpen(const char* path);
#define INI_WRITE_OPEN(path) SlowOpen(path)
#include "ini_writer.c"

static int s_Opens;
static char s_File[] = "/tmp/ini_writer_test.ini";

static FILE* SlowOpen(const char* path) {
    s_Opens++; // one writer at a time; read after a flush
    usleep(20000);
    return fopen(path, "w");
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

static void CheckExit(void) { // runs after the writer's own atexit
    Expect("value = 1000\n");
    remove(s_File);
    puts("ok");
}

int main(void) {
    alarm(20);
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
    Put(s_File, 1000); // no flush: the atexit of the writer waits
    return 0;
}
