// SPDX-License-Identifier: AGPL-3.0-or-later
// The menu.json parser alone (tools/test/run.py menu_json_unit):
//   menu_json_test <data/menu/menu_default.json>
// No game code: the broken-text cases, the limits and a seeded fuzz run of the
// built-in JSON. Run it under ASan and UBSan.
#include "menu_json.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(cond, what)                                                      \
    do {                                                                       \
        if (!(cond)) {                                                         \
            fprintf(stderr, "FAIL %s (line %d)\n", what, __LINE__);            \
            fails++;                                                           \
        }                                                                      \
    } while (0)

static MjMenu menu;

static const char* Parse(const char* text) {
    return MenuJson_Parse(text, (int)strlen(text), "test", MJ_PC, NULL, &menu);
}

// a text that must be refused as a whole, with a reason that holds `part`
static void Refused(const char* text, const char* part) {
    const char* why = Parse(text);
    if (!why || !strstr(why, part)) {
        fprintf(stderr, "FAIL: wanted \"%s\", got \"%s\"\n  for %.80s\n", part,
                why ? why : "(accepted)", text);
        fails++;
    }
}

static const char* const GOOD =
    "{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[\"a\",\"b\"]},"
    "{\"id\":\"p\",\"label\":\"P\",\"word\":3,\"help\":\"H\",\"rows\":[\"a\"]}],"
    "\"rows\":{\"a\":{\"type\":\"toggle\",\"ini\":\"x\",\"label\":\"A\"},"
    "\"b\":{\"type\":\"category\",\"opens\":\"p\"}}}";

static const char* RejectRow(const MjRow* row) {
    return !strcmp(row->handler, "nope") ? "unknown handler" : NULL;
}

static char* Slurp(const char* path, long* size) {
    FILE* f = fopen(path, "rb");
    char* data;
    if (!f) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    *size = ftell(f);
    fseek(f, 0, SEEK_SET);
    data = malloc(*size + 1);
    if (fread(data, 1, *size, f) != (size_t)*size) {
        data[0] = 0;
    }
    data[*size] = 0;
    fclose(f);
    return data;
}

static unsigned rng = 12345;
static unsigned Rand(void) {
    rng = rng * 1103515245u + 12345u;
    return rng >> 8;
}

int main(int argc, char** argv) {
    char* text;
    char* copy;
    long size;
    int i, n, depth;
    const char* why;
    char* big;

    CHECK(Parse(GOOD) == NULL, "good text");
    CHECK(menu.n_cats == 2 && menu.n_rows == 2, "good text counts");
    CHECK(menu.rows[1].opens_cat == 1 && !strcmp(menu.rows[1].label, "P") &&
              menu.rows[1].word == 3,
          "category row takes the text of its page");

    Refused("", "empty");
    Refused("   ", "");
    Refused("{", "cut short");
    Refused("{\"version\":1,\"categories\":[", "cut short");
    Refused("[]", "not an object");
    Refused("{\"version\"}", "key without");
    Refused("{\"version\":}", "key without");
    Refused("{\"version\":1 \"x\":2}", "key without");
    Refused("{\"version\":1,\"rows\":{\"a\":{\"type\"}}}", "key without");
    Refused("{\"version\":1,\"x\":{\"a\":[{\"b\"}]}}", "key without");
    Refused("{} {}", "");
    Refused("{} x", "");
    Refused("{\"version\":1}", "categories");
    Refused("{\"version\":2,\"categories\":[],\"rows\":{}}", "version");
    Refused("{\"version\":\"1\",\"categories\":[],\"rows\":{}}", "not an integer");
    Refused("{\"categories\":[],\"rows\":{}}", "no version");
    Refused("{\"version\":1,\"categories\":{},\"rows\":{}}", "categories");
    Refused("{\"version\":1,\"categories\":[],\"rows\":[]}", "rows");
    Refused("{\"version\":1,\"categories\":[],\"rows\":{}}", "no rows");
    Refused("{\"version\":1,\"categories\":[5],\"rows\":{}}", "not an object");
    Refused("{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":3}],"
            "\"rows\":{}}", "not an array");
    Refused("{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[]}],"
            "\"rows\":{\"a\":5}}", "not an object");
    Refused("{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[]}],"
            "\"rows\":{\"a\":{\"type\":\"toggle\",\"label\":5}}}", "not a string");
    Refused("{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[]}],"
            "\"rows\":{\"a\":{\"type\":\"toggle\",\"label\":\"A\",\"step\":\"x\"}}}",
            "not an integer");
    Refused("{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[]}],"
            "\"rows\":{\"a\":{\"type\":\"toggle\",\"label\":\"A\",\"restart\":1}}}",
            "true or false");
    Refused("{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[]}],"
            "\"rows\":{\"a\":{\"type\":\"toggle\",\"label\":\"a\\nb\"}}}", "ASCII");
    Refused("{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[7]}],"
            "\"rows\":{\"a\":{\"type\":\"toggle\",\"label\":\"A\"}}}", "not a string");
    // the top page with no row left
    Refused("{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[]}],"
            "\"rows\":{}}", "no rows");

    // zero byte
    {
        char z[512];
        strcpy(z, GOOD);
        z[10] = 0;
        why = MenuJson_Parse(z, (int)strlen(GOOD), "test", MJ_PC, NULL, &menu);
        CHECK(why && strstr(why, "zero"), "zero byte");
    }

    // depth: 9 levels of [ is too deep, 100 certainly
    for (depth = 9; depth <= 100; depth += 91) {
        big = malloc(depth * 2 + 64);
        strcpy(big, "{\"version\":1,\"x\":");
        for (i = 0; i < depth; i++) {
            strcat(big, "[");
        }
        for (i = 0; i < depth; i++) {
            strcat(big, "]");
        }
        strcat(big, "}");
        Refused(big, "nested");
        free(big);
    }

    // too many tokens: a file under 64 KiB with 3000 small values
    big = malloc(32768);
    strcpy(big, "{\"version\":1,\"x\":[");
    for (i = 0; i < 3000; i++) {
        strcat(big, i ? ",1" : "1");
    }
    strcat(big, "]}");
    Refused(big, "tokens");
    free(big);

    // too big
    big = malloc(MJ_MAX_FILE + 100);
    memset(big, ' ', MJ_MAX_FILE + 50);
    big[MJ_MAX_FILE + 50] = 0;
    Refused(big, "too big");
    free(big);

    // too many pages, too many rows in a page
    {
        char t[1024] = "{\"version\":1,\"categories\":[";
        for (i = 0; i < 9; i++) {
            strcat(t, i ? ",{\"id\":\"c\",\"rows\":[]}" : "{\"id\":\"top\",\"rows\":[]}");
        }
        strcat(t, "],\"rows\":{}}");
        Refused(t, "more than 8 pages");
    }
    {
        char t[2048] = "{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[";
        for (i = 0; i < 33; i++) {
            strcat(t, i ? ",\"a\"" : "\"a\"");
        }
        strcat(t, "]}],\"rows\":{\"a\":{\"type\":\"toggle\",\"label\":\"A\"}}}");
        Refused(t, "more than 32 rows");
    }

    // an item that is wrong is skipped, the rest stays
    CHECK(Parse("{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[\"a\",\"a2\"]}],"
                "\"rows\":{\"a\":{\"type\":\"toggle\",\"label\":\"A\"},"
                "\"a\":{\"type\":\"toggle\",\"label\":\"B\"},"
                "\"a2\":{\"type\":\"nope\",\"label\":\"B\"}}}") == NULL &&
              menu.cats[0].n_rows == 1 && !strcmp(menu.rows[0].label, "A"),
          "duplicate id and unknown type skip the item");
    CHECK(MenuJson_Parse(
              "{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[\"a\",\"b\"]}],"
              "\"rows\":{\"a\":{\"type\":\"toggle\",\"label\":\"A\"},"
              "\"b\":{\"type\":\"action\",\"label\":\"B\",\"handler\":\"nope\"}}}",
              -1, "test", MJ_PC, RejectRow, &menu) != NULL,
          "negative length is refused");
    {
        const char* t =
            "{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[\"a\",\"b\",\"c\"]}],"
            "\"rows\":{\"a\":{\"type\":\"toggle\",\"label\":\"A\"},"
            "\"b\":{\"type\":\"action\",\"label\":\"B\",\"handler\":\"nope\"},"
            "\"c\":{\"type\":\"toggle\",\"label\":\"C\",\"platform\":\"switch\"}}}";
        CHECK(MenuJson_Parse(t, (int)strlen(t), "test", MJ_PC, RejectRow,
                             &menu) == NULL,
              "check callback");
        CHECK(menu.cats[0].n_rows == 1, "unknown handler and other platform skip the row");
        CHECK(menu.rows[2].state == MJ_ROW_HIDDEN, "row of the other platform is hidden");
    }
    // a category inside a category
    CHECK(Parse("{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[\"a\",\"b\"]},"
                "{\"id\":\"p\",\"label\":\"P\",\"rows\":[\"b\",\"a\",{\"id\":\"q\"}],"
                "\"categories\":[{\"id\":\"r\"}]}],"
                "\"rows\":{\"a\":{\"type\":\"toggle\",\"label\":\"A\"},"
                "\"b\":{\"type\":\"category\",\"opens\":\"p\"}}}") == NULL &&
              menu.cats[1].n_rows == 1 && menu.cats[0].n_rows == 2,
          "category inside category skips the item");
    // a page row that opens a page with no rows is dropped
    CHECK(Parse("{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[\"a\",\"b\"]},"
                "{\"id\":\"p\",\"label\":\"P\",\"rows\":[]}],"
                "\"rows\":{\"a\":{\"type\":\"toggle\",\"label\":\"A\"},"
                "\"b\":{\"type\":\"category\",\"opens\":\"p\"}}}") == NULL &&
              menu.cats[0].n_rows == 1,
          "row that opens an empty page is dropped");
    Refused("{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[\"b\"]},"
            "{\"id\":\"p\",\"label\":\"P\",\"rows\":[]}],"
            "\"rows\":{\"b\":{\"type\":\"category\",\"opens\":\"p\"}}}",
            "no rows");

    // the built-in text, and a seeded fuzz of it
    text = argc > 1 ? Slurp(argv[1], &size) : NULL;
    CHECK(text != NULL, "the default JSON file is readable");
    if (text) {
        why = MenuJson_Parse(text, (int)size, "built-in", MJ_PC, NULL, &menu);
        CHECK(why == NULL, why ? why : "built-in");
        CHECK(menu.n_cats == 6, "built-in pages");
        why = MenuJson_Parse(text, (int)size, "built-in", MJ_SWITCH, NULL, &menu);
        CHECK(why == NULL, "built-in on the Switch");
        copy = malloc(size + 512);
        n = 0;
        for (i = 0; i < 20000; i++) {
            long len = size;
            int k, hits = 1 + Rand() % 6;
            memcpy(copy, text, size);
            for (k = 0; k < hits; k++) {
                long at = Rand() % len;
                switch (Rand() % 6) {
                case 0: copy[at] = (char)Rand(); break;
                case 1: len = at + 1; break; // cut
                case 2: copy[at] = "{}[]\",:\\-0a"[Rand() % 11]; break;
                case 3: // delete a byte
                    memmove(copy + at, copy + at + 1, len - at - 1);
                    len--;
                    break;
                case 4: // insert a byte
                    memmove(copy + at + 1, copy + at, len - at);
                    copy[at] = "{}[]\",: x9"[Rand() % 10];
                    len++;
                    break;
                default: // repeat a piece
                    if (len + 40 < size + 400) {
                        memmove(copy + at + 40, copy + at, len - at);
                        len += 40;
                    }
                    break;
                }
                if (len < 1) {
                    len = 1;
                }
            }
            why = MenuJson_Parse(copy, (int)len, "fuzz", i & 1 ? MJ_SWITCH : MJ_PC,
                                 NULL, &menu);
            n += why == NULL;
            if (!why) { // an accepted text always leaves a usable menu
                CHECK(menu.n_cats >= 1 && menu.cats[0].n_rows >= 1, "fuzz top page");
                for (k = 0; k < menu.n_cats; k++) {
                    int j;
                    for (j = 0; j < menu.cats[k].n_rows; j++) {
                        CHECK(menu.cats[k].rows[j] >= 0 &&
                                  menu.cats[k].rows[j] < menu.n_rows,
                              "fuzz row index");
                    }
                }
            }
        }
        fprintf(stderr, "fuzz: %d of 20000 changed texts still parse\n", n);
        free(copy);
        free(text);
    }
    printf(fails ? "menu_json_test FAILED %d\n" : "menu_json_test ok\n", fails);
    return fails != 0;
}
