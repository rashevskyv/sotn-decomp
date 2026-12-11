// SPDX-License-Identifier: AGPL-3.0-or-later
#include "st0.h"
#include <cutscene.h>
#ifdef PLATFORM_PSYZ
#include <string.h>
#endif

// This file uses g_Dialogue with a different struct than cutscene.c
typedef struct {
    /* 0x00 */ u8* scriptCur;
    /* 0x04 */ s16 startX;
    /* 0x06 */ s16 nextLineY;
    /* 0x08 */ s16 startY;
    /* 0x0A */ s16 nextCharX;
    /* 0x0C */ s16 nextLineX;
    /* 0x0E */ u16 nextCharY;
    /* 0x10 */ u16 portraitAnimTimer;
    /* 0x12 */ u8 unk12;
    /* 0x13 */ u8 clutIndex;
#if TARGET == TARGET_PSP
    /* 0x14 */ u8 nextCharTimer;
    /* 0x15 */ u8 unk17;
#endif
    /* 0x14 */ Primitive* prim;
    /* 0x18 */ u32 primIndex;
    /* 0x1C */ u16* unk20;
    /* 0x20 */ s32 : 32;
    /* 0x24 */ u16* clutIndexes;
    /* 0x28 */ s32 : 32;
    /* 0x2C */ s32 clutArrLength;
    /* 0x30 */ s32 : 32;
    /* 0x34 */ u8* script;
#if TARGET != TARGET_PSP
    /* 0x38 */ u16 hasEvents;
    /* 0x3A */ u16 timer;
#endif
    /* 0x3C */ u8* eventCur;
} DialoguePrologue;

// n.b. g_Dialogue is defined as the Dialogue struct, but is used in
// this file as the different type. It appears that either:
// - The devs recognized this as a bad practice and fixed it for pspeu or
// - The pspeu toolchain (probably optimization level) handled them differently
// Either way, us shares a single memory address for 3101C.c and cutscene.c
// while pspeu uses two independent memory addresses.
extern DialoguePrologue g_Dialogue;

static u16 D_801BEE90[48][48]; // bss

u8 func_801B101C(u8* script) {
    Primitive* prim;
    s16 i;
    s16 shift;

    g_Dialogue.primIndex = g_api.AllocPrimitives(PRIM_SPRT, 0x20);
    if (g_Dialogue.primIndex != -1) {
        g_Dialogue.scriptCur = script;
        g_Dialogue.nextCharX = 0x200;
        g_Dialogue.startY = 0x216;
        g_Dialogue.nextLineX = 0;
        g_Dialogue.nextCharY = 0;
        g_Dialogue.portraitAnimTimer = 0;
        g_Dialogue.unk12 = 0;
        g_Dialogue.clutIndex = 0;
        prim = g_Dialogue.prim = &g_PrimBuf[g_Dialogue.primIndex];
        for (i = 0; i < 0x20; i++) {
            shift = i & 1;
            if (shift) {
                prim->tpage = 9;
                prim->x0 = 0x100;
            } else {
                prim->tpage = 8;
                prim->x0 = 0x20;
            }
            shift = i >> 1;
            prim->u0 = 0;
            prim->v0 = shift * 0x10;
            prim->u1 = 0xF0;
            prim->v1 = 0x10;
            prim->y0 = shift * 0x16 + 0xF0;
            prim->clut = 0x221;
            prim->priority = 3;
            prim->drawMode = DRAW_DEFAULT;
            prim = prim->next;
        }

        return true;
    }
    g_Dialogue.primIndex = 0;
    return false;
}

void func_801B1198(s16 yVal) {
    RECT rect;
    rect.x = 0x200;
    rect.y = yVal * 16;
    rect.w = 0x80;
    rect.h = 0x10;

    ClearImage(&rect, 0, 0, 0);
}

#ifdef PLATFORM_PSYZ
// uk: the script of tools/lang/uk/prologue.txt (tools/lang/uk/prologue_text.py)
#include "prologue_uk.h"

// The translated scroll of this run: the script, the Shift-JIS codes of its
// bytes 0x80 and up, and the start column of its first line.
static const u8* s_Script; // NULL: the English scroll
static u16 s_Map[0x80];
static u32 s_MapLen;
static u8 s_Col0;

// uk has it compiled in; another language brings prologue.bin in its pack
// ("SOTNPRL1", u32 first column, u32 n, n x u16 map, u32 size, the script
// bytes with a last 0). Without a good file the English scroll stays.
static void LoadPrologue(void) {
    const u8 *f, *script;
    unsigned int len, n, size, i, glyphs;
    s_Script = NULL;
    s_MapLen = 0;
    if (g_Lang == PCLANG_UK) {
        s_Script = (const u8*)prologue_uk_script;
        s_MapLen = LEN(prologue_uk_map);
        for (i = 0; i < s_MapLen; i++) {
            s_Map[i] = prologue_uk_map[i];
        }
        s_Col0 = PROLOGUE_UK_COL0;
        return;
    }
    if (g_Lang == PCLANG_EN) {
        return;
    }
    f = Lang_File("prologue.bin", &len);
    if (!f || len < 20 || memcmp(f, "SOTNPRL1", 8)) {
        return;
    }
    n = f[12] | f[13] << 8; // little endian, as every file of the pack
    if (n > LEN(s_Map) || len < 20 + n * 2) {
        return;
    }
    size = f[16 + n * 2] | f[17 + n * 2] << 8;
    if (!size || size > len - 20 - n * 2 || f[20 + n * 2 + size - 1]) {
        return;
    }
    // func_801B1298: the first line ends with a 1 and has at most the 48
    // glyphs of D_801BEE90; every line break (1, 2) has its column byte
    // before the last 0
    script = f + 20 + n * 2;
    for (i = 0, glyphs = 0; script[i] != 1; i++) {
        if (i >= size - 1 || (script[i] != ' ' && ++glyphs > LEN(D_801BEE90))) {
            return;
        }
    }
    for (; script[i]; i++) {
        if ((script[i] == 1 || script[i] == 2) && ++i >= size - 1) {
            return;
        }
    }
    for (i = 0; i < n; i++) {
        s_Map[i] = f[16 + i * 2] | f[17 + i * 2] << 8;
    }
    s_MapLen = n;
    s_Col0 = f[8];
    s_Script = script;
}
#endif

u16* func_801B11E8(u8 ch) {
    u16 jCh;
#ifdef PLATFORM_PSYZ
    if (ch >= 0x80 && ch - 0x80 < s_MapLen) { // translated: its Shift-JIS code
        return g_api.func_80106A28(s_Map[ch - 0x80], 0);
    }
// use raw Shift-JIS values
#define SJIS_A 0x8260
#define SJIS_a 0x8281
#define SJIS_COMMA 0x8143
#define SJIS_PERIOD 0x8144
#define SJIS_APOSTROPHE 0x8166
#else
#define SJIS_A 'Ａ'
#define SJIS_a 'ａ'
#define SJIS_COMMA '，'
#define SJIS_PERIOD '．'
#define SJIS_APOSTROPHE '’'
#endif

    if (ch >= 'a') {
        jCh = (SJIS_a - 'a') + ch;
    } else if (ch >= 'A') {
        jCh = (SJIS_A - 'A') + ch;
    } else if (ch == ',') {
        jCh = SJIS_COMMA;
    } else if (ch == '.') {
        jCh = SJIS_PERIOD;
    } else if (ch == '\'') {
        jCh = SJIS_APOSTROPHE;
    } else if (ch == ' ') {
        return NULL;
    } else {
        jCh = (SJIS_A - 'A') + ch;
        if (ch >= 'a') {
            ++jCh;
        }
    }

    return g_api.func_80106A28(jCh, 0);
}

#include "prologue_cutscene_script.h"

void func_801B1298(Entity* self) {
    s16 y0;
    Primitive* prim;
    s32 i;
    u16* glyph;
    u16 nextChar;
    u16* glyphPtr;
    u16 glyphIndex;
    u16 y;

    switch (self->step) {
    case 0:
#ifdef PLATFORM_PSYZ
        LoadPrologue();
        if (func_801B101C(s_Script ? (u8*)s_Script : (u8*)prologue_script_en)) {
            if (s_Script) { // the first line centred, as the next ones
                g_Dialogue.startY = g_Dialogue.nextCharX + s_Col0;
            }
#else
        if (func_801B101C((u8*)prologue_script_en)) {
#endif
            self->flags |= FLAG_HAS_PRIMS;
            self->primIndex = g_Dialogue.primIndex;
            ++self->step;
            func_801B1198(0);
            glyphIndex = 0;
            while (1) {
                nextChar = *g_Dialogue.scriptCur++;
                if (nextChar == 1) {
                    // Gets weirdly relocated in the asm.
                    g_Dialogue.startY =
                        g_Dialogue.nextCharX + *g_Dialogue.scriptCur++;
                    ++g_Dialogue.nextLineX;
                    break;
                }
                glyph = func_801B11E8(nextChar);
                if (glyph) {
                    glyphPtr = D_801BEE90[glyphIndex];
                    for (i = 0; i < 0x30; ++i) {
                        glyphPtr++[0] = glyph++[0];
                    }
                    glyph = D_801BEE90[glyphIndex];
                    y = g_Dialogue.nextLineX * 16;
                    LoadTPage(
                        (u_long*)glyph, 0, 0, g_Dialogue.startY, y, 12, 16);
                    g_Dialogue.startY += 3;
                    nextChar = g_Dialogue.startY - g_Dialogue.nextCharX;
                    if (0x38 <= nextChar && nextChar < 0x40) {
                        g_Dialogue.startY += 8;
                    }
                    glyphIndex++;
                } else {
                    g_Dialogue.startY += 2;
                    nextChar = g_Dialogue.startY - g_Dialogue.nextCharX;
                    if (0x38 <= nextChar && nextChar < 0x40) {
                        g_Dialogue.startY += 8;
                    }
                }
            }
        }
        break;
    case 1:
        if (!g_Dialogue.nextCharY) {
            break;
        }
        nextChar = 0;
        glyphIndex = 0;
        do {
            nextChar = *g_Dialogue.scriptCur++;
            switch (nextChar) {
            case 0:
                self->step = 7;
                return;
            case 1:
                g_Dialogue.startY =
                    g_Dialogue.nextCharX + *g_Dialogue.scriptCur++;
                g_Dialogue.nextLineX++;
                if (g_Dialogue.nextLineX > 15) {
                    g_Dialogue.nextLineX = 0;
                }
                g_Dialogue.nextCharY = 0;
                return;
            case 2:
                g_Dialogue.startY =
                    g_Dialogue.nextCharX + *g_Dialogue.scriptCur++;
                g_Dialogue.nextLineX++;
                if (g_Dialogue.nextLineX > 15) {
                    g_Dialogue.nextLineX = 0;
                }

                prim = g_Dialogue.prim;
                for (i = 0; i < g_Dialogue.nextLineX; ++i) {
                    prim = prim->next;
                    prim = prim->next;
                }

                y0 = prim->y0;
                for (prim = g_Dialogue.prim; prim != NULL; prim = prim->next) {
                    if (y0 <= prim->y0) {
                        prim->y0 += 0x16;
                        prim->p1 += 0x16;
                    }
                }
                g_Dialogue.unk12 += 0x58;
                g_Dialogue.portraitAnimTimer += 0x16;
                g_Dialogue.nextCharY = 0;
                return;
            }
        } while (0);
        glyph = func_801B11E8(nextChar);

        if (glyph) {
            y = g_Dialogue.nextLineX * 16;
            LoadTPage((u_long*)glyph, 0, 0, g_Dialogue.startY, y, 0xC, 0x10);
            g_Dialogue.startY += 3;
        } else {
            g_Dialogue.startY += 2;
        }
        nextChar = g_Dialogue.startY - g_Dialogue.nextCharX;
        if (0x38 <= nextChar && nextChar < 0x40) {
            g_Dialogue.startY += 8;
        }
        break;
    case 2:
        break;
    case 7:
        if (g_Dialogue.nextCharY) {
            g_Dialogue.nextLineX++;
            if (g_Dialogue.nextLineX > 15) {
                g_Dialogue.nextLineX = 0;
            }
            g_Dialogue.nextCharY = 0;
        }
    }

    if (!g_Dialogue.unk12) {
        func_801B1198(g_Dialogue.nextLineX);
        g_Dialogue.nextCharY = 1;
        g_Dialogue.unk12 = 88;
    }
    --g_Dialogue.unk12;
    if (!g_Dialogue.clutIndex) {
        for (prim = g_Dialogue.prim, i = 0; i < 32; ++i) {
            prim->y0--;
            if (prim->y0 == -22) {
                prim->y0 = g_Dialogue.portraitAnimTimer - prim->p1 + 330;
                prim->p1 = g_Dialogue.portraitAnimTimer;
            }
            prim = prim->next;
        }
        g_Dialogue.clutIndex = 4;
    }
    --g_Dialogue.clutIndex;
}
