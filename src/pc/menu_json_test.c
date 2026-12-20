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

// ---- the "defaults" section ------------------------------------------------

static const char* DefCheck(const char* key, const char* value) {
    if (!strcmp(key, "bad")) {
        return "refused by the check";
    }
    return !strcmp(key, "num") && strcmp(value, "7") && strcmp(value, "-1") &&
                   strcmp(value, "2") && strcmp(value, "3")
               ? "not a good number"
               : NULL;
}

static MjDefaults defs;

static const char* DefParse(const char* text, int view) {
    return MenuJson_ParseDefaults(text, (int)strlen(text), "test", view,
                                  DefCheck, &defs);
}

static const char* DefGet(const char* key) {
    for (int i = 0; i < defs.n; i++) {
        if (!strcmp(defs.list[i].key, key)) {
            return defs.list[i].value;
        }
    }
    return NULL;
}

#define DEF_FILE(section)                                                      \
    "{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[\"a\"]}],"       \
    "\"rows\":{\"a\":{\"type\":\"toggle\",\"label\":\"A\"}}," section "}"

static void TestDefaults(void) {
    const char* why;
    const char* sample = DEF_FILE(
        "\"defaults\":{\"all\":{\"num\":3,\"word\":\"max\",\"both\":1,\"bad\":4},"
        "\"pc\":{\"both\":2,\"only_pc\":\"x\"},"
        "\"switch\":{\"both\":3,\"num\":-1},\"future\":{\"k\":1}}");

    // no section, an empty one: no fault, nothing in the list
    CHECK(DefParse(DEF_FILE("\"x\":1"), MJ_PC) == NULL && defs.n == 0,
          "no defaults section");
    CHECK(DefParse(DEF_FILE("\"defaults\":{}"), MJ_PC) == NULL && defs.n == 0,
          "empty defaults section");
    // the menu parser ignores the section
    CHECK(Parse(sample) == NULL && menu.cats[0].n_rows == 1,
          "the menu parser skips defaults");
    // all, then the platform over it; the check skips one entry only
    CHECK(DefParse(sample, MJ_PC) == NULL, "sample parses on the PC");
    CHECK(defs.n == 4 && !strcmp(DefGet("num"), "3") &&
              !strcmp(DefGet("word"), "max") && !strcmp(DefGet("both"), "2") &&
              !strcmp(DefGet("only_pc"), "x") && !DefGet("bad"),
          "PC: all, then pc over it, the check skips bad");
    CHECK(DefParse(sample, MJ_SWITCH) == NULL && defs.n == 3 &&
              !strcmp(DefGet("both"), "3") && !strcmp(DefGet("num"), "-1") &&
              !DefGet("only_pc"),
          "Switch: switch over all, no pc keys");
    // an entry that is wrong is skipped, the others stay
    CHECK(DefParse(DEF_FILE("\"defaults\":{\"all\":{\"a\":true,\"b\":1.5,"
                            "\"c\":null,\"d\":{},\"e\":[1],\"f\":\"ok\","
                            "\"g\":99999999,\"h\":\"line\\nbreak\"}}"),
                   MJ_PC) == NULL &&
              defs.n == 1 && !strcmp(DefGet("f"), "ok"),
          "bool, float, null, object, array, big number and escape are skipped");
    CHECK(DefParse(DEF_FILE("\"defaults\":{\"all\":{\"k\":\"123456789012345678901234\"}}"),
                   MJ_PC) == NULL && defs.n == 0,
          "a value of 24 characters is skipped");
    // a later duplicate in one section replaces the first
    CHECK(DefParse(DEF_FILE("\"defaults\":{\"all\":{\"k\":1,\"k\":2}}"), MJ_PC) ==
                  NULL && defs.n == 1 && !strcmp(DefGet("k"), "2"),
          "a duplicate key keeps the last value");
    // the wrong shape refuses the whole section
    why = DefParse(DEF_FILE("\"defaults\":[1]"), MJ_PC);
    CHECK(why && strstr(why, "defaults is not an object") && defs.n == 0,
          "defaults as an array");
    why = DefParse(DEF_FILE("\"defaults\":{\"all\":{\"k\":1},\"pc\":5}"), MJ_PC);
    CHECK(why && strstr(why, "\"pc\" is not an object") && defs.n == 0,
          "a section that is no object refuses all");
    why = DefParse(DEF_FILE("\"defaults\":{\"all\":{\"k\":1},\"switch\":5}"), MJ_PC);
    CHECK(!why && DefGet("k"), "a bad section of the other platform is not read");
    // the file rules of the whole file hold
    why = MenuJson_ParseDefaults("{\"defaults\":{}}", 15, "test", MJ_PC, NULL,
                                 &defs);
    CHECK(why && strstr(why, "no version"), "defaults need version 1");
    why = DefParse("{\"version\":1,\"defaults\":{\"all\":{\"k\":", MJ_PC);
    CHECK(why && strstr(why, "cut short"), "a cut file");
    // more than MJ_MAX_DEFAULTS keys: the rest is skipped, no overflow
    {
        char* t = malloc(8192);
        char* p = t + sprintf(t, "{\"version\":1,\"defaults\":{\"all\":{");
        for (int i = 0; i < MJ_MAX_DEFAULTS + 20; i++) {
            p += sprintf(p, "%s\"k%d\":1", i ? "," : "", i);
        }
        strcpy(p, "}}}");
        CHECK(DefParse(t, MJ_PC) == NULL && defs.n == MJ_MAX_DEFAULTS,
              "the list is full, not over it");
        free(t);
    }
    // a seeded fuzz of the sample: never a crash, a list that stays in bounds
    {
        char copy[1024];
        int len0 = (int)strlen(sample), n = 0;
        unsigned seed = 77;
        for (int i = 0; i < 20000; i++) {
            int len = len0, hits = 1 + (int)(seed = seed * 1103515245u + 12345u) % 5;
            memcpy(copy, sample, len0);
            for (int k = 0; k < hits; k++) {
                int at;
                seed = seed * 1103515245u + 12345u;
                at = (int)((seed >> 8) % (unsigned)len);
                seed = seed * 1103515245u + 12345u;
                switch ((seed >> 8) % 4) {
                case 0: copy[at] = (char)(seed >> 16); break;
                case 1: len = at + 1; break;
                case 2: copy[at] = "{}[]\",:\\-0a"[(seed >> 16) % 11]; break;
                default:
                    memmove(copy + at, copy + at + 1, len - at - 1);
                    len--;
                    break;
                }
                if (len < 1) {
                    len = 1;
                }
            }
            why = MenuJson_ParseDefaults(copy, len, "fuzz",
                                         i & 1 ? MJ_SWITCH : MJ_PC, DefCheck,
                                         &defs);
            n += why == NULL;
            CHECK(defs.n >= 0 && defs.n <= MJ_MAX_DEFAULTS, "fuzz defaults count");
            for (int k = 0; !why && k < defs.n; k++) {
                CHECK(strlen(defs.list[k].key) < MJ_ID &&
                          strlen(defs.list[k].value) < MJ_DEFAULT_VALUE,
                      "fuzz defaults strings");
            }
            CHECK(why == NULL || defs.n == 0, "a refused text leaves no defaults");
        }
        fprintf(stderr, "defaults fuzz: %d of 20000 changed texts still parse\n", n);
    }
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

    // too many tokens: a file under 64 KiB with more small values than tokens
    big = malloc(32768);
    strcpy(big, "{\"version\":1,\"x\":[");
    for (i = 0; i < MJ_MAX_TOKENS + 1000; i++) {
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
        for (i = 0; i < MJ_MAX_CATS + 1; i++) {
            strcat(t, i ? ",{\"id\":\"c\",\"rows\":[]}" : "{\"id\":\"top\",\"rows\":[]}");
        }
        strcat(t, "],\"rows\":{}}");
        Refused(t, "more than 32 pages");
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
    // a page object inside a page, and a row that opens its own page
    CHECK(Parse("{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[\"a\",\"b\"]},"
                "{\"id\":\"p\",\"label\":\"P\",\"rows\":[\"b\",\"a\",{\"id\":\"q\"}],"
                "\"categories\":[{\"id\":\"r\"}]}],"
                "\"rows\":{\"a\":{\"type\":\"toggle\",\"label\":\"A\"},"
                "\"b\":{\"type\":\"category\",\"opens\":\"p\"}}}") == NULL &&
              menu.cats[1].n_rows == 1 && menu.cats[0].n_rows == 2,
          "a page that opens itself skips the item");
    // a menu inside a menu
    CHECK(Parse("{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[\"b\"]},"
                "{\"id\":\"p\",\"label\":\"P\",\"rows\":[\"c\"]},"
                "{\"id\":\"q\",\"label\":\"Q\",\"rows\":[\"a\"]}],"
                "\"rows\":{\"a\":{\"type\":\"toggle\",\"label\":\"A\"},"
                "\"b\":{\"type\":\"category\",\"opens\":\"p\"},"
                "\"c\":{\"type\":\"category\",\"opens\":\"q\"}}}") == NULL &&
              menu.cats[1].n_rows == 1 && menu.cats[2].n_rows == 1,
          "a menu inside a menu stays");
    // a chain that ends in an empty page goes away as a whole
    CHECK(Parse("{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[\"a\",\"b\"]},"
                "{\"id\":\"p\",\"label\":\"P\",\"rows\":[\"c\"]},"
                "{\"id\":\"q\",\"label\":\"Q\",\"rows\":[]}],"
                "\"rows\":{\"a\":{\"type\":\"toggle\",\"label\":\"A\"},"
                "\"b\":{\"type\":\"category\",\"opens\":\"p\"},"
                "\"c\":{\"type\":\"category\",\"opens\":\"q\"}}}") == NULL &&
              menu.cats[0].n_rows == 1 && menu.cats[1].n_rows == 0,
          "a menu that holds only an empty menu is dropped");
    // a page row that opens a page with no rows is dropped
    CHECK(Parse("{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[\"a\",\"b\"]},"
                "{\"id\":\"p\",\"label\":\"P\",\"rows\":[]}],"
                "\"rows\":{\"a\":{\"type\":\"toggle\",\"label\":\"A\"},"
                "\"b\":{\"type\":\"category\",\"opens\":\"p\"}}}") == NULL &&
              menu.cats[0].n_rows == 1,
          "row that opens an empty page is dropped");
    // "title_fonts": gothic, gothic, serif unless the file says else; a value
    // it does not know keeps the default
#define FONTS(f)                                                               \
    "{\"version\":1," f "\"categories\":[{\"id\":\"top\",\"rows\":[\"a\"]}],"  \
    "\"rows\":{\"a\":{\"type\":\"toggle\",\"label\":\"A\"}}}"
    CHECK(Parse(FONTS("")) == NULL && !menu.title_serif[0] &&
              !menu.title_serif[1] && menu.title_serif[2],
          "no title_fonts: the defaults");
    CHECK(Parse(FONTS("\"title_fonts\":{\"names\":\"serif\",\"values\":"
                      "\"serif\",\"description\":\"gothic\"},")) == NULL &&
              menu.title_serif[0] && menu.title_serif[1] &&
              !menu.title_serif[2],
          "title_fonts is read");
    CHECK(Parse(FONTS("\"title_fonts\":{\"names\":\"pixel\",\"values\":1,"
                      "\"description\":[\"gothic\"]},")) == NULL &&
              !menu.title_serif[0] && !menu.title_serif[1] &&
              menu.title_serif[2],
          "unknown fonts: the defaults");
#undef FONTS
    // the title screen options are never opened from the port menu
    CHECK(Parse("{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[\"a\",\"b\"]},"
                "{\"id\":\"title_options\",\"label\":\"T\",\"rows\":[\"a\"]}],"
                "\"rows\":{\"a\":{\"type\":\"toggle\",\"label\":\"A\"},"
                "\"b\":{\"type\":\"category\",\"opens\":\"title_options\"}}}") == NULL &&
              menu.cats[0].n_rows == 1 && menu.cats[1].n_rows == 1,
          "a row that opens title_options is skipped");
    Refused("{\"version\":1,\"categories\":[{\"id\":\"title_options\",\"rows\":[\"a\"]}],"
            "\"rows\":{\"a\":{\"type\":\"toggle\",\"label\":\"A\"}}}",
            "title screen options");
    Refused("{\"version\":1,\"categories\":[{\"id\":\"top\",\"rows\":[\"b\"]},"
            "{\"id\":\"p\",\"label\":\"P\",\"rows\":[]}],"
            "\"rows\":{\"b\":{\"type\":\"category\",\"opens\":\"p\"}}}",
            "no rows");

    TestDefaults();

    // the built-in text, and a seeded fuzz of it
    text = argc > 1 ? Slurp(argv[1], &size) : NULL;
    CHECK(text != NULL, "the default JSON file is readable");
    if (text) {
        why = MenuJson_Parse(text, (int)size, "built-in", MJ_PC, NULL, &menu);
        CHECK(why == NULL, why ? why : "built-in");
        CHECK(menu.n_cats == 18, "built-in pages");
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
