// SPDX-License-Identifier: AGPL-3.0-or-later
// Saturn Richter (ric_saturn.h). The Saturn's RICHTER2 art, narrowed back to
// PS1 proportions (one column in five is a repeat) and cut into PS1 sprites:
// {w, h, pivot x, pivot y, 4bpp}. No game.h: ric_saturn_test.c builds this.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ric_saturn.h"
#include "ric_saturn_table.h"

#define DIR SOTN_DATA_DIR "/SATURN/"
#define PRG_SIZE 192588
#define CHR_SIZE 209792
#define ARMS_SIZE 73472
#define PRG_PALETTES 0x1B242 // 16 be16 colours a bank
#define BANKS 7
#define MAX_PIXELS (128 * 128)
#define ROWS (sizeof(ric_sat_rows) / sizeof(*ric_sat_rows))
#define ARMS (sizeof(ric_sat_arms) / sizeof(*ric_sat_arms))
#define PALS (sizeof(ric_sat_pals) / sizeof(*ric_sat_pals))
#define FIXES (sizeof(ric_sat_frame_fix) / sizeof(*ric_sat_frame_fix))
#define GAME2_CLUTS 0x40000 // CLUT 0x100
#define GAME2_ARMS 0xC000   // VRAM (0x240, 0x180), 64 bytes a row

int g_RicSaturn;
int g_RicSaturnSave;

int FileReadToBuf(const char* filename, void* dst, int offset, size_t maxlen);
_Bool Io_FileExists(const char* filename);
extern unsigned char* g_PlOvlSpritesheet[];
extern short* spritebank0[];
extern unsigned short D_80154594[]; // item crash aura CLUTs

static unsigned char s_Sheet[RIC_SAT_SHEET_SIZE];
static unsigned char* s_Art[ROWS];
static unsigned char s_Arm[ARMS][24 * 24 / 2];
static unsigned short s_Bank[BANKS][16];
static int s_Loaded; // 1 ready, -1 failed

int RicSaturnHere(void) {
    static int here = -1; // asked every frame by the select screen
    if (here < 0) {
        here = Io_FileExists(DIR "RICHTER2.PRG") &&
               Io_FileExists(DIR "RICHTER2.CHR") &&
               Io_FileExists(DIR "RIC_W2.CHR");
    }
    return here;
}

// the Saturn's LZSS (1 KB window); returns the bytes written, at most cap
static int Unpack(const unsigned char* in, int len, unsigned char* out,
                  int cap) {
    unsigned char dict[0x400] = {0};
    int cursor = 0x3DE, src = 0, n = 0, flags = 0;

    while (src < len && n < cap) {
        flags >>= 1;
        if (!(flags & 0x100)) {
            flags = in[src++] | 0xFF00;
        }
        if (flags & 1) {
            if (src >= len) {
                break;
            }
            out[n] = dict[cursor] = in[src++];
            n++;
            cursor = (cursor + 1) & 0x3FF;
        } else {
            if (src + 1 >= len) {
                break;
            }
            int at = in[src] | (in[src + 1] & 0xE0) << 3;
            int count = (in[src + 1] & 0x1F) + 3;
            src += 2;
            for (int i = 0; i < count && n < cap; i++) {
                out[n] = dict[cursor] = dict[(at + i) & 0x3FF];
                n++;
                cursor = (cursor + 1) & 0x3FF;
            }
        }
    }
    return n;
}

// Saturn 4bpp (high nibble first) to one byte a pixel, without the columns
// c % 5 == drop; a lone pixel in one keeps its place. Returns the new width.
static int Narrow(
    const unsigned char* in, int w, int h, int drop, unsigned char* out) {
    int kept = 0;
    for (int c = 0; c < w; c++) {
        kept += c % 5 != drop;
    }
#define AT(x, y)                                                              \
    ((in[((y) * w + (x)) / 2] >> (((y) * w + (x)) & 1 ? 0 : 4)) & 15)
    for (int y = 0; y < h; y++) {
        for (int c = 0, i = 0; c < w; c++) {
            if (c % 5 != drop) {
                out[y * kept + i++] = AT(c, y);
            }
        }
        for (int c = 0, i = 0; c < w; c++) {
            if (c % 5 != drop) {
                i++;
            } else if (AT(c, y) && (c == 0 || !AT(c - 1, y)) &&
                       (c + 1 >= w || !AT(c + 1, y))) {
                out[y * kept + (i > 0 ? i - 1 : 0)] = AT(c, y);
            }
        }
    }
#undef AT
    return kept;
}

// PS1 4bpp: low nibble first
static void Pack(unsigned char* out, int i, int v) {
    out[i / 2] |= v << (i & 1 ? 4 : 0);
}

// keeps only the largest 8-connected blob (an arm cut has specks of others)
static void Largest(unsigned char* px, int w, int h) {
    static unsigned char label[MAX_PIXELS];
    static short stack[MAX_PIXELS];
    int best = 0, bestSize = 0, id = 0;

    memset(label, 0, w * h);
    for (int start = 0; start < w * h; start++) {
        if (!px[start] || label[start] || id == 255) {
            continue;
        }
        int top = 0, size = 0;
        label[start] = ++id;
        stack[top++] = start;
        while (top) {
            int at = stack[--top], x = at % w, y = at / w;
            size++;
            for (int ny = y - 1; ny <= y + 1; ny++) {
                for (int nx = x - 1; nx <= x + 1; nx++) {
                    int to = ny * w + nx;
                    if (nx >= 0 && nx < w && ny >= 0 && ny < h && px[to] &&
                        !label[to]) {
                        label[to] = id;
                        stack[top++] = to;
                    }
                }
            }
        }
        if (size > bestSize) {
            bestSize = size;
            best = id;
        }
    }
    for (int i = 0; i < w * h; i++) {
        if (label[i] != best) {
            px[i] = 0;
        }
    }
}

static int ReadAll(const char* path, unsigned char* out, int size) {
    return FileReadToBuf(path, out, 0, size + 1) == size;
}

static int Build(
    const unsigned char* prg, const unsigned char* chr,
    const unsigned char* arms) {
    static unsigned char raw[MAX_PIXELS / 2], px[MAX_PIXELS];
    int pos = 0;

    memset(s_Sheet, 0, sizeof(s_Sheet));
    memset(s_Arm, 0, sizeof(s_Arm));
    for (int b = 0; b < BANKS; b++) {
        for (int i = 0; i < 16; i++) {
            const unsigned char* c = prg + PRG_PALETTES + b * 32 + i * 2;
            s_Bank[b][i] = c[0] << 8 | c[1];
        }
    }
    for (size_t r = 0; r < ROWS; r++) {
        int sw = ric_sat_rows[r].sw, sh = ric_sat_rows[r].sh;
        int w = ric_sat_rows[r].w, h = ric_sat_rows[r].h;
        int bytes = sw * sh / 2, size = 4 + w * h / 2;
        if (ric_sat_rows[r].off + ric_sat_rows[r].size > CHR_SIZE ||
            bytes > (int)sizeof(raw) || pos + size > RIC_SAT_SHEET_SIZE ||
            Unpack(chr + ric_sat_rows[r].off, ric_sat_rows[r].size, raw,
                   bytes) != bytes) {
            return 0;
        }
        int kept = Narrow(raw, sw, sh, ric_sat_rows[r].drop, px);
        unsigned char* g = s_Art[r] = s_Sheet + pos;
        g[0] = w;
        g[1] = h;
        g[2] = ric_sat_rows[r].px;
        g[3] = ric_sat_rows[r].py;
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int sx = ric_sat_rows[r].cx + x, sy = ric_sat_rows[r].cy + y;
                if (sx < kept && sy < sh) {
                    Pack(g + 4, y * w + x, px[sy * kept + sx]);
                }
            }
        }
        pos += (size + 3) & ~3;
    }
    for (size_t n = 0; n < ARMS; n++) {
        int w = ric_sat_arms[n].w, h = ric_sat_arms[n].h;
        int stride = ric_sat_arms[n].stride, ih = ric_sat_arms[n].ih;
        if (ric_sat_arms[n].off + stride * ih / 2 > ARMS_SIZE) {
            return 0;
        }
        int kept = Narrow(arms + ric_sat_arms[n].off, stride, ih,
                          ric_sat_arms[n].drop, px);
        Largest(px, kept, ih);
        for (int y = 0; y < ih; y++) {
            for (int x = 0; x < kept; x++) {
                int dx = x + ric_sat_arms[n].ox, dy = y + ric_sat_arms[n].oy;
                if (dx >= 0 && dx < w && dy < h) {
                    Pack(s_Arm[n], dy * w + dx, px[y * kept + x]);
                }
            }
        }
    }
    return 1;
}

// once, at the first use; a bad or cut file leaves Richter in his PS1 clothes
static int Load(void) {
    if (!s_Loaded) {
        unsigned char* prg = malloc(PRG_SIZE + 1);
        unsigned char* chr = malloc(CHR_SIZE + 1);
        unsigned char* arms = malloc(ARMS_SIZE + 1);
        s_Loaded = prg && chr && arms &&
                           ReadAll(DIR "RICHTER2.PRG", prg, PRG_SIZE) &&
                           ReadAll(DIR "RICHTER2.CHR", chr, CHR_SIZE) &&
                           ReadAll(DIR "RIC_W2.CHR", arms, ARMS_SIZE) &&
                           Build(prg, chr, arms)
                       ? 1
                       : -1;
        if (s_Loaded < 0) {
            fprintf(stderr, "[ric-saturn] bad or missing Saturn files\n");
        }
        free(prg);
        free(chr);
        free(arms);
    }
    return s_Loaded > 0;
}

void RicSaturn_Sheet(int on) {
    if (on && Load()) {
        for (int i = 0; i < RIC_SAT_SPRITES; i++) {
            g_PlOvlSpritesheet[i] = s_Art[ric_sat_sprite_row[i]];
        }
    }
}

// compiled data: written in both directions at each player load
void RicSaturn_Frames(int on) {
    static short was[FIXES][2];
    static int kept;

    on = on && Load();
    for (size_t i = 0; i < FIXES; i++) {
        short* frame = spritebank0[ric_sat_frame_fix[i][0]];
        if (!kept) {
            was[i][0] = frame[1];
            was[i][1] = frame[2];
        }
        frame[1] = was[i][0] + (on ? ric_sat_frame_fix[i][1] : 0);
        frame[2] = was[i][1] + (on ? ric_sat_frame_fix[i][2] : 0);
    }
    kept = 1;
    // CLUT 0x135 is the Saturn's bank 1: the aura stays red (colour 15 of the
    // coat's 0x120 is the gold of the cuffs)
    D_80154594[0] = on ? 0x8135 : 0x8120;
}

void RicSaturn_Game2(int on, void* file, int len) {
    unsigned char* f = file;
    unsigned short base[16], p[16];

    if (!on || len < GAME2_CLUTS + 0x100 * 32 || !Load()) {
        return;
    }
    for (size_t n = 0; n < ARMS; n++) {
        int w = ric_sat_arms[n].w;
        for (int y = 0; y < ric_sat_arms[n].h; y++) {
            memcpy(f + GAME2_ARMS + (ric_sat_arms[n].v + y) * 64 +
                       ric_sat_arms[n].u / 2,
                   s_Arm[n] + y * w / 2, w / 2);
        }
    }
    memcpy(base, f + GAME2_CLUTS + 0x20 * 32, sizeof(base)); // CLUT 0x120
    for (size_t n = 0; n < PALS; n++) {
        int clut = ric_sat_pals[n][0], bank = ric_sat_pals[n][1];
        unsigned char* at = f + GAME2_CLUTS + (clut - 0x100) * 32;
        memcpy(p, at, sizeof(p));
        for (int i = 1; i < 16; i++) {
            if (bank) {
                p[i] = s_Bank[bank][i];
            } else if (!((p[i] ^ base[i]) & 0x7FFF)) {
                p[i] = (s_Bank[0][i] & 0x7FFF) | (p[i] & 0x8000);
            }
        }
        if (clut == 0x14E) { // its own colour 15: black cuffs without this
            p[15] = s_Bank[0][15];
        }
        memcpy(at, p, sizeof(p));
    }
}
