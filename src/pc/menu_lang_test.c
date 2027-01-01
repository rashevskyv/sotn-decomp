// SPDX-License-Identifier: AGPL-3.0-or-later
// The menu translation parser alone (tools/test/run.py menu_lang_unit):
//   menu_lang_test
// No game code: the coders, bad UTF-8, bad escapes, the limits, the entries
// that are skipped, and a seeded fuzz run. Run it under ASan and UBSan.
#include "menu_lang.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails;
#define CHECK(cond, what)                                                      \
    do {                                                                       \
        if (!(cond)) {                                                         \
            fprintf(stderr, "FAIL %s (line %d)\n", what, __LINE__);            \
            fails++;                                                           \
        }                                                                      \
    } while (0)

static MlSet set;

// cmap: ASCII as cp - 0x20, U+0416 -> 0x70, U+044F -> 0x71, U+00E1 -> 0x72
static unsigned char cmap[(0x5F + 3) * ML_CMAP_REC];
static MlCoder cells, ascii;

static void Rec(int i, unsigned cp, unsigned cell) {
    unsigned char* r = cmap + i * ML_CMAP_REC;
    memset(r, 0, ML_CMAP_REC);
    r[0] = cp & 255;
    r[1] = cp >> 8 & 255;
    r[2] = cp >> 16 & 255;
    r[3] = cp >> 24;
    r[4] = cell;
}

static const char* Parse(const char* text) {
    return MenuLang_Parse(text, (int)strlen(text), "test", &cells, &set);
}

static void Refused(const char* text, const char* part) {
    const char* why = Parse(text);
    if (!why || !strstr(why, part)) {
        fprintf(stderr, "FAIL: wanted \"%s\", got \"%s\"\n  for %.80s\n", part,
                why ? why : "(accepted)", text);
        fails++;
    }
}

static unsigned rng = 4242;
static unsigned Rand(void) {
    rng = rng * 1103515245u + 12345u;
    return rng >> 8;
}

int main(void) {
    char out[ML_TEXT];
    unsigned drop[8];
    int i, n, dropped;
    const char* t;
    const char* good =
        "{\"scale\":\"\xD0\x96\xD0\xB0 ab\",\"scale.help\":\"Help A\","
        "\"cat_x\":\"\\u0416\\u044F\",\"back\":\"Back\"}";

    for (i = 0; i < 0x5F; i++) {
        Rec(i, 0x20 + i, i);
    }
    Rec(0x5F, 0xE1, 0x72);
    Rec(0x60, 0x416, 0x70);
    Rec(0x61, 0x44F, 0x71);
    cells.cmap = cmap;
    cells.n_cmap = 0x62;
    cells.cells = 1;
    ascii.cells = 0;

    // coders
    n = MenuLang_Encode(&ascii, "Hello, w0rld", 12, out, ML_TEXT, &dropped, drop);
    CHECK(n == 12 && !strcmp(out, "Hello, w0rld") && !dropped, "ASCII as written");
    n = MenuLang_Encode(&ascii, "a\xD0\x96" "b", 4, out, ML_TEXT, &dropped, drop);
    CHECK(n == 2 && !strcmp(out, "ab") && dropped == 1 && drop[0] == 0x416,
          "ASCII drops a letter it has no cell for");
    n = MenuLang_Encode(&cells, "a\xD0\x96\xC3\xA1", 5, out, ML_TEXT, &dropped, drop);
    CHECK(n == 3 && out[0] == 'a' - 0x20 && out[1] == 0x70 && out[2] == 0x72 &&
              (unsigned char)out[3] == 0xFF && !dropped,
          "cells by the map");
    {
        unsigned char m[ML_CMAP_REC] = {0xE9, 0, 0, 0, 0xFE};
        MlCoder mark = {m, 1, 1}; // a map that gives the mark escape: dropped
        n = MenuLang_Encode(&mark, "\xC3\xA9\xC3\xA9", 4, out, ML_TEXT, &dropped, drop);
        CHECK(n == -2 && dropped == 2, "a cell of 0xFE or 0xFF is no cell");
    }
    n = MenuLang_Encode(&cells, "\xE2\x82\xAC", 3, out, ML_TEXT, &dropped, drop);
    CHECK(n == -2 && dropped == 1, "no cell at all is -2");
    {
        MlCoder none = {NULL, 0, 1}; // cells, no cmap: ASCII as Add() does
        n = MenuLang_Encode(&none, "A<>\xD0\x96", 5, out, ML_TEXT, &dropped, drop);
        CHECK(n == 3 && out[0] == 'A' - 0x20 && out[1] == 0x02 && out[2] == 0x1B &&
                  dropped == 1,
              "no map: ASCII with the serif arrows, the rest dropped");
    }
    {
        const char* bad[] = {"\xC0\x80", "\xC1\xBF", "\xE0\x80\x80", "\xED\xA0\x80",
                             "\xF4\x90\x80\x80", "\xF8\x88\x80\x80\x80", "\xC3",
                             "\xE2\x82", "\x80", "a\x01" "b", "a\x7F" "b"};
        for (i = 0; i < (int)(sizeof(bad) / sizeof(*bad)); i++) {
            n = MenuLang_Encode(&cells, bad[i], (int)strlen(bad[i]), out, ML_TEXT,
                                &dropped, drop);
            CHECK(n == -1, "bad UTF-8 or a control character");
        }
    }
    {
        char long_text[200];
        memset(long_text, 'a', sizeof(long_text));
        n = MenuLang_Encode(&cells, long_text, 62, out, ML_TEXT, &dropped, drop);
        CHECK(n == 62 && (unsigned char)out[62] == 0xFF, "62 cells fit");
        n = MenuLang_Encode(&cells, long_text, 63, out, ML_TEXT, &dropped, drop);
        CHECK(n == -1, "63 cells do not fit");
    }

    // the whole file
    CHECK(Parse(good) == NULL && set.n == 4, "good file");
    t = MenuLang_Get(&set, "scale");
    CHECK(t && !memcmp(t, "\x70\x00\x41\x42\xFF", 5), "label text: cell, dropped letter, space");
    t = MenuLang_Get(&set, "cat_x");
    CHECK(t && t[0] == 0x70 && t[1] == 0x71 && (unsigned char)t[2] == 0xFF, "\\u escapes");
    CHECK(MenuLang_Get(&set, "nope") == NULL, "unknown key");
    Refused("", "empty");
    Refused("[1]", "not an object");
    Refused("{\"a\":\"x\"", "cut short");
    Refused("{\"a\":\"x\"} {}", "more text");
    Refused("{\"a\"}", "not valid JSON");
    Refused("{\"a\":\"\xC0\x80\"}", "UTF-8");
    Refused("{\"a\":\"\xED\xA0\x80\"}", "UTF-8");
    Refused("{\"a\":\"\xFF\"}", "UTF-8");
    Refused("{\"a\":\"x\x00y\"}", "cut short"); // strlen cuts the text
    {
        char big[ML_MAX_FILE + 10];
        memset(big, ' ', sizeof(big));
        memcpy(big, "{\"a\":\"b\"}", 9);
        CHECK(MenuLang_Parse(big, ML_MAX_FILE + 1, "t", &cells, &set) != NULL, "oversized");
        CHECK(MenuLang_Parse(big, ML_MAX_FILE, "t", &cells, &set) == NULL, "64 KiB exactly");
        CHECK(MenuLang_Parse("\0", 1, "t", &cells, &set) != NULL, "zero byte");
        CHECK(MenuLang_Parse("{\"a\":\"b\"}\0", 10, "t", &cells, &set) != NULL, "zero byte at the end");
    }
    CHECK(MenuLang_Parse("\xEF\xBB\xBF{\"a\":\"b\"}", 12, "t", &cells, &set) == NULL &&
              set.n == 1,
          "a BOM is skipped");
    {
        char many[8000];
        int d = 0;
        d += sprintf(many, "{");
        for (i = 0; i < 700; i++) {
            d += sprintf(many + d, "%s\"k%d\":\"v\"", i ? "," : "", i);
        }
        d += sprintf(many + d, "}");
        CHECK(MenuLang_Parse(many, d, "t", &cells, &set) != NULL, "too many tokens");
        d = sprintf(many, "{");
        for (i = 0; i < ML_MAX_ENTRIES + 12; i++) {
            d += sprintf(many + d, "%s\"k%d\":\"v\"", i ? "," : "", i);
        }
        d += sprintf(many + d, "}");
        CHECK(MenuLang_Parse(many, d, "t", &cells, &set) == NULL && set.n == ML_MAX_ENTRIES,
              "entries over the limit are skipped");
    }

    // entries
    CHECK(Parse("{\"a\":\"x\",\"a\":\"y\",\"b\":3,\"c d\":\"z\",\"e\":\"\","
                "\"f\":[\"g\"],\"h\":{\"i\":1},\"ok\":\"fine\",\"ok.help\":\"fine too\","
                "\"bad.helper\":\"q\",\"a.help.help\":\"q\",\".help\":\"q\"}") == NULL,
          "bad entries do not refuse the file");
    CHECK(set.n == 3, "three entries stay: a, ok, ok.help");
    t = MenuLang_Get(&set, "a");
    CHECK(t && t[0] == 'x' - 0x20, "the first duplicate stays");
    CHECK(MenuLang_Get(&set, "b") == NULL && MenuLang_Get(&set, "c d") == NULL &&
              MenuLang_Get(&set, "e") == NULL && MenuLang_Get(&set, "f") == NULL,
          "non-string, bad key, empty");
    Refused("{\"a\":\"\\q\"}", "not valid JSON"); // JSON itself refuses these two
    Refused("{\"a\":\"\\u00zz\"}", "not valid JSON");
    CHECK(Parse("{\"b\":\"\\ud800\",\"c\":\"\\udc00x\",\"d\":\"\\ud83d\\ude00\","
                "\"f\":\"\\u0041\\n\",\"g\":\"\\/\\\\\\\"\",\"h\":\"\\ud800\\u0041\"}") == NULL,
          "escapes");
    CHECK(MenuLang_Get(&set, "b") == NULL && MenuLang_Get(&set, "c") == NULL &&
              MenuLang_Get(&set, "f") == NULL && MenuLang_Get(&set, "h") == NULL,
          "a lone surrogate or a control escape skips the entry");
    CHECK(MenuLang_Get(&set, "d") == NULL, "an emoji has no cell: the entry is empty");
    t = MenuLang_Get(&set, "g");
    CHECK(t && t[0] == '/' - 0x20 && t[1] == '\\' - 0x20 && t[2] == '"' - 0x20, "plain escapes");
    {
        char key[100];
        sprintf(key, "{\"%0*d\":\"x\"}", 60, 1);
        CHECK(Parse(key) == NULL && set.n == 0, "a key of 60 characters is skipped");
    }

    // files
    CHECK(MenuLang_LoadFile("/nonexistent/x.json", &cells, &set, &t) == 1 && !t, "no file");
    CHECK(MenuLang_LoadFile("/tmp", &cells, &set, &t) == -1 && t, "a folder");
    {
        const char* fifo = "/tmp/menu_lang_test.fifo";
        unlink(fifo);
        if (mkfifo(fifo, 0600) == 0) {
            CHECK(MenuLang_LoadFile(fifo, &cells, &set, &t) == -1 && t, "a FIFO does not block");
            unlink(fifo);
        }
    }

    // a seeded fuzz of the good text, with raw UTF-8 and escapes
    {
        const char* seed =
            "{\"scale\":\"\xD0\x96\xD0\xB0 ab\",\"scale.help\":\"Help \\u044F\","
            "\"cat_x\":\"\\u0416\xC3\xA1\",\"back\":\"Back\",\"x\":\"\\ud83d\\ude00\"}";
        int len = (int)strlen(seed), ok = 0;
        char copy[512];
        for (i = 0; i < 40000; i++) {
            int l = len, k, hits = 1 + Rand() % 5;
            memcpy(copy, seed, len);
            for (k = 0; k < hits; k++) {
                int at = Rand() % l;
                switch (Rand() % 5) {
                case 0: copy[at] = (char)Rand(); break;
                case 1: l = at + 1; break;
                case 2: copy[at] = "{}[]\",:\\u0-xD"[Rand() % 13]; break;
                case 3: memmove(copy + at, copy + at + 1, l - at - 1); l--; break;
                default:
                    if (l + 1 < (int)sizeof(copy)) {
                        memmove(copy + at + 1, copy + at, l - at);
                        copy[at] = "\xC3\xD0\x96\x80\\\"{"[Rand() % 7];
                        l++;
                    }
                    break;
                }
                if (l < 1) {
                    l = 1;
                }
            }
            if (!MenuLang_Parse(copy, l, "fuzz", i & 1 ? &cells : &ascii, &set)) {
                int e;
                ok++;
                CHECK(set.n <= ML_MAX_ENTRIES, "fuzz count");
                for (e = 0; e < set.n; e++) {
                    int z = (int)strlen(set.text[e]);
                    CHECK(z < ML_TEXT && z >= 0, "fuzz text bound");
                    if (i & 1) { // cells end in FF
                        int q = 0;
                        while (q < ML_TEXT && (unsigned char)set.text[e][q] != 0xFF) {
                            q++;
                        }
                        CHECK(q > 0 && q < ML_TEXT - 1, "fuzz cell text ends");
                    }
                }
            }
        }
        fprintf(stderr, "fuzz: %d of 40000 changed texts still parse\n", ok);
    }
    printf(fails ? "menu_lang_test FAILED %d\n" : "menu_lang_test ok\n", fails);
    return fails != 0;
}
