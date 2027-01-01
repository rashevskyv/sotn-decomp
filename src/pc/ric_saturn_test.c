// SPDX-License-Identifier: AGPL-3.0-or-later
// Host check of ric_saturn.c against the generator's digest, from disks/:
//   cc -DSOTN_DATA_DIR='"disks"' src/pc/ric_saturn_test.c -o t && ./t [dump]
// dump: the decoded sprites, arms and CLUTs, for a picture.
#include <assert.h>
#include <stdint.h>
#include "ric_saturn.c"

unsigned char* g_PlOvlSpritesheet[RIC_SAT_SPRITES];
static short s_Frames[213][4];
short* spritebank0[213];
unsigned short D_80154594[] = {0x8120};
static const char* s_Cut; // the file that reads short

// disks/ has lower case folders, the runtime data upper case ones
static FILE* Open(const char* path) {
    char low[512];
    char* at;
    snprintf(low, sizeof(low), "%s", path);
    if ((at = strstr(low, "/SATURN/"))) {
        memcpy(at, "/saturn/", 8);
    }
    return fopen(low, "rb");
}

_Bool Io_FileExists(const char* path) {
    FILE* f = Open(path);
    if (f) {
        fclose(f);
    }
    return f != NULL;
}

int FileReadToBuf(const char* path, void* dst, int offset, size_t maxlen) {
    FILE* f = Open(path);
    if (!f) {
        return -1;
    }
    fseek(f, offset, SEEK_SET);
    int n = (int)fread(dst, 1, maxlen, f);
    fclose(f);
    return s_Cut && strstr(path, s_Cut) ? n / 2 : n;
}

static uint32_t Fnv(uint32_t h, const void* data, int n) {
    for (int i = 0; i < n; i++) {
        h = (h ^ ((const unsigned char*)data)[i]) * 16777619u;
    }
    return h;
}

int main(int argc, char** argv) {
    static unsigned char game2[0x42000];
    uint32_t h = 2166136261u;
    FILE* dump = argc > 1 ? fopen(argv[1], "wb") : NULL;

    if (!RicSaturnHere() || FileReadToBuf(SOTN_DATA_DIR "/us/BIN/F_GAME2.BIN",
                                          game2, 0, sizeof(game2)) < 0x42000) {
        puts("ric_saturn_test: skipped, no disc files");
        return 0;
    }
    for (int i = 0; i < 213; i++) {
        spritebank0[i] = s_Frames[i];
    }
    // off: nothing changes
    RicSaturn_Sheet(0);
    RicSaturn_Frames(0);
    assert(!g_PlOvlSpritesheet[1] && D_80154594[0] == 0x8120);
    // a cut file: the PS1 look, no crash
    const char* files[] = {"RICHTER2.PRG", "RICHTER2.CHR", "RIC_W2.CHR"};
    for (int i = 0; i < 3; i++) {
        s_Cut = files[i];
        s_Loaded = 0;
        RicSaturn_Sheet(1);
        RicSaturn_Frames(1);
        assert(!g_PlOvlSpritesheet[1] && D_80154594[0] == 0x8120);
        assert(!s_Frames[134][1]);
    }
    s_Cut = NULL;
    s_Loaded = 0;

    RicSaturn_Sheet(1);
    RicSaturn_Frames(1);
    assert(D_80154594[0] == 0x8135);
    assert(s_Frames[134][1] == -1 && s_Frames[140][2] == -2);
    RicSaturn_Frames(1);
    assert(s_Frames[134][1] == -1); // not added twice
    RicSaturn_Frames(0);
    assert(!s_Frames[134][1] && !s_Frames[140][2] && D_80154594[0] == 0x8120);
    RicSaturn_Game2(1, game2, sizeof(game2));

    for (int i = 0; i < RIC_SAT_SPRITES; i++) {
        const unsigned char* g = g_PlOvlSpritesheet[i];
        h = Fnv(h, g, 4 + g[0] * g[1] / 2);
        if (dump) {
            fwrite(g, 1, 4 + g[0] * g[1] / 2, dump);
        }
    }
    for (size_t n = 0; n < ARMS; n++) {
        h = Fnv(h, s_Arm[n], ric_sat_arms[n].w * ric_sat_arms[n].h / 2);
        if (dump) {
            fwrite(s_Arm[n], 1, ric_sat_arms[n].w * ric_sat_arms[n].h / 2, dump);
        }
    }
    for (size_t n = 0; n < PALS; n++) {
        const unsigned char* c =
            game2 + GAME2_CLUTS + (ric_sat_pals[n][0] - 0x100) * 32;
        h = Fnv(h, c, 32);
        if (dump) {
            fwrite(c, 1, 32, dump);
        }
    }
    if (dump) {
        fclose(dump);
    }
    printf("ric_saturn_test: digest %08X, expected %08X\n", h,
           (unsigned)RIC_SAT_DIGEST);
    assert(h == RIC_SAT_DIGEST);
    puts("ric_saturn_test: ok");
    return 0;
}
