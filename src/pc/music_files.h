// Counts for the music/ folder log lines (boot settings and music_source
// original). Header only: ini_keys_test does not link music.c.
#ifndef MUSIC_FILES_H
#define MUSIC_FILES_H
#include <dirent.h>
#include <stdio.h>
#include <string.h>

// audio files in music/ (flac, wav, ogg, mp3)
static inline int MusicFiles_Count(void) {
    static const char* const ext[] = {".flac", ".wav", ".ogg", ".mp3"};
    int n = 0;
    DIR* dir = opendir("music");
    struct dirent* e;
    while (dir && (e = readdir(dir))) {
        const char* dot = strrchr(e->d_name, '.');
        for (int i = 0; dot && i < 4; i++) {
            n += strcmp(dot, ext[i]) == 0;
        }
    }
    if (dir) {
        closedir(dir);
    }
    return n;
}

// non-empty lines of music/loops.txt
static inline int MusicFiles_LoopLines(void) {
    char line[96];
    int n = 0;
    FILE* f = fopen("music/loops.txt", "r");
    while (f && fgets(line, sizeof(line), f)) {
        n += line[strspn(line, " \t\r\n")] != '\0';
    }
    if (f) {
        fclose(f);
    }
    return n;
}
#endif
