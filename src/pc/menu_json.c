// SPDX-License-Identifier: AGPL-3.0-or-later
// The menu.json parser (docs/MENU_JSON.md). It knows the shape of the file
// and nothing of the game: the check function of the caller tells which
// handler and ini names exist. No malloc: the tokens and the file are static.
//
// Two kinds of fault. A wrong shape anywhere (broken text, a value of the
// wrong JSON type, a limit passed) refuses the whole text. A wrong meaning
// in one item (a duplicate id, an unknown name, a page inside a page) skips
// that item with one line on stderr.
#include "menu_json.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#define JSMN_STATIC
#define JSMN_STRICT
#include "jsmn.h"

static jsmntok_t tok[MJ_MAX_TOKENS];
static char file_buf[MJ_MAX_FILE + 1];
static char why_buf[160];

typedef struct {
    const char* js;
    int n; // tokens
    const char* name;
    char where[MJ_ID + 16]; // the row or page being read, for the messages
} Ctx;

static const char* Fail(const Ctx* c, const char* field, const char* msg) {
    snprintf(why_buf, sizeof(why_buf), "%s%s%s %s", c->where,
             c->where[0] ? ": " : "", field, msg);
    return why_buf;
}

static void Skipped(const Ctx* c, const char* what, const char* id,
                    const char* why) {
    fprintf(stderr, "[menu] %s: %s \"%s\": %s, skipped\n", c->name, what, id,
            why);
}

// the index after the value at i (an iterative walk: no recursion)
static int Skip(const Ctx* c, int i) {
    int pending = 1;
    while (pending > 0 && i < c->n) {
        pending += tok[i].size - 1;
        i++;
    }
    return i;
}

static int TokLen(int i) { return tok[i].end - tok[i].start; }

static int TokIs(const Ctx* c, int i, const char* s) {
    return tok[i].type == JSMN_STRING && TokLen(i) == (int)strlen(s) &&
           !memcmp(c->js + tok[i].start, s, TokLen(i));
}

// plain ASCII only: no escapes, no control bytes, no UTF-8
static const char* Str(const Ctx* c, int i, char* dst, int cap,
                       const char* field) {
    int k, n;
    if (tok[i].type != JSMN_STRING) {
        return Fail(c, field, "is not a string");
    }
    n = TokLen(i);
    if (n >= cap) {
        return Fail(c, field, "is too long");
    }
    for (k = 0; k < n; k++) {
        unsigned char b = (unsigned char)c->js[tok[i].start + k];
        if (b < 32 || b > 126 || b == '\\') {
            return Fail(c, field, "has a character that is not plain ASCII");
        }
    }
    memcpy(dst, c->js + tok[i].start, n);
    dst[n] = 0;
    return NULL;
}

static const char* Int(const Ctx* c, int i, int lo, int hi, int* v,
                       const char* field) {
    const char* s = c->js + tok[i].start;
    int n = TokLen(i), k = 0, neg = 0, x = 0;
    if (tok[i].type != JSMN_PRIMITIVE || n < 1 || n > 7) {
        return Fail(c, field, "is not an integer");
    }
    if (s[0] == '-') {
        neg = 1;
        k = 1;
    }
    if (k >= n) {
        return Fail(c, field, "is not an integer");
    }
    for (; k < n; k++) {
        if (s[k] < '0' || s[k] > '9') {
            return Fail(c, field, "is not an integer");
        }
        x = x * 10 + (s[k] - '0');
    }
    x = neg ? -x : x;
    if (x < lo || x > hi) {
        return Fail(c, field, "is out of range");
    }
    *v = x;
    return NULL;
}

static const char* Bool(const Ctx* c, int i, unsigned char* v,
                        const char* field) {
    if (tok[i].type == JSMN_PRIMITIVE) {
        if (TokLen(i) == 4 && !memcmp(c->js + tok[i].start, "true", 4)) {
            *v = 1;
            return NULL;
        }
        if (TokLen(i) == 5 && !memcmp(c->js + tok[i].start, "false", 5)) {
            *v = 0;
            return NULL;
        }
    }
    return Fail(c, field, "is not true or false");
}

static int IdOk(const char* s) {
    int k;
    if (!s[0]) {
        return 0;
    }
    for (k = 0; s[k]; k++) {
        char ch = s[k];
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
              (ch >= '0' && ch <= '9') || ch == '_')) {
            return 0;
        }
    }
    return 1;
}

// one %d and %% only: the text goes to sprintf with one int
static int FormatOk(const char* f) {
    int d = 0;
    for (; *f; f++) {
        if (*f != '%') {
            continue;
        }
        if (f[1] == '%') {
            f++;
        } else if (f[1] == 'd' && !d) {
            d = 1;
            f++;
        } else {
            return 0;
        }
    }
    return d;
}

static int FindRow(const MjMenu* m, const char* id) {
    int i;
    for (i = 0; i < m->n_rows; i++) {
        if (!strcmp(m->rows[i].id, id)) {
            return i;
        }
    }
    return -1;
}

static int FindCat(const MjMenu* m, const char* id) {
    int i;
    for (i = 0; i < m->n_cats; i++) {
        if (!strcmp(m->cats[i].id, id)) {
            return i;
        }
    }
    return -1;
}

// The fields of one row object. NULL and *skip NULL: a good row. A string:
// the whole text is refused. *skip set: skip this row.
static const char* ParseRow(Ctx* c, int vi, int view, MjRow* r,
                            const char** skip) {
    char type[16] = "", platform[16] = "";
    const char* err;
    int i, k;
    *skip = NULL;
    if (tok[vi].type != JSMN_OBJECT) {
        return Fail(c, "row", "is not an object");
    }
    memset(r, 0, sizeof(*r));
    r->word = r->help_word = -1;
    r->step = 1;
    r->opens_cat = -1;
    i = vi + 1;
    for (k = 0; k < tok[vi].size; k++) {
        int key = i, val = i + 1;
        err = NULL;
        i = Skip(c, val);
        if (TokIs(c, key, "type")) {
            err = Str(c, val, type, sizeof(type), "type");
        } else if (TokIs(c, key, "platform")) {
            err = Str(c, val, platform, sizeof(platform), "platform");
        } else if (TokIs(c, key, "ini")) {
            err = Str(c, val, r->ini, sizeof(r->ini), "ini");
        } else if (TokIs(c, key, "handler")) {
            err = Str(c, val, r->handler, sizeof(r->handler), "handler");
        } else if (TokIs(c, key, "opens")) {
            err = Str(c, val, r->opens, sizeof(r->opens), "opens");
        } else if (TokIs(c, key, "format")) {
            err = Str(c, val, r->format, sizeof(r->format), "format");
        } else if (TokIs(c, key, "label")) {
            err = Str(c, val, r->label, sizeof(r->label), "label");
        } else if (TokIs(c, key, "help")) {
            err = Str(c, val, r->help, sizeof(r->help), "help");
        } else if (TokIs(c, key, "word")) {
            err = Int(c, val, -1, 9999, &r->word, "word");
        } else if (TokIs(c, key, "help_word")) {
            err = Int(c, val, -1, 9999, &r->help_word, "help_word");
        } else if (TokIs(c, key, "step")) {
            err = Int(c, val, 1, 1000, &r->step, "step");
        } else if (TokIs(c, key, "restart")) {
            err = Bool(c, val, &r->restart, "restart");
        } // another key: left for a later version
        if (err) {
            return err;
        }
    }
    if (!strcmp(type, "toggle")) {
        r->type = MJ_TOGGLE;
    } else if (!strcmp(type, "number")) {
        r->type = MJ_NUMBER;
    } else if (!strcmp(type, "choice")) {
        r->type = MJ_CHOICE;
    } else if (!strcmp(type, "custom")) {
        r->type = MJ_CUSTOM;
    } else if (!strcmp(type, "action")) {
        r->type = MJ_ACTION;
    } else if (!strcmp(type, "category")) {
        r->type = MJ_CATEGORY;
    } else {
        *skip = type[0] ? "unknown type" : "no type";
        return NULL;
    }
    if (!platform[0] || !strcmp(platform, "all")) {
        r->platform = MJ_ALL;
    } else if (!strcmp(platform, "pc")) {
        r->platform = MJ_PC;
    } else if (!strcmp(platform, "switch")) {
        r->platform = MJ_SWITCH;
    } else if (!strcmp(platform, "android")) {
#ifdef __ANDROID__
        r->platform = MJ_ALL;
#else
        r->platform = view == MJ_PC ? MJ_SWITCH : MJ_PC; // hidden
#endif
    } else {
        *skip = "unknown platform";
        return NULL;
    }
    r->state = r->platform == MJ_ALL || r->platform == view ? MJ_ROW_OK
                                                            : MJ_ROW_HIDDEN;
    if (r->format[0] && !FormatOk(r->format)) {
        *skip = "format must hold one %d and no other %";
    } else if (r->type == MJ_CATEGORY && !r->opens[0] && !r->handler[0]) {
        *skip = "a category row needs opens or handler";
    } else if (r->type == MJ_CATEGORY && r->opens[0] && !IdOk(r->opens)) {
        *skip = "bad opens id";
    } else if (!r->label[0] && r->type != MJ_CATEGORY) {
        *skip = "no label";
    } else if (!r->label[0] && !r->opens[0]) {
        *skip = "no label";
    } else if (r->restart && r->type != MJ_TOGGLE && r->type != MJ_NUMBER &&
               r->type != MJ_CHOICE) {
        *skip = "restart needs a toggle, number or choice row";
    }
    return NULL;
}

static const char* ParseRows(Ctx* c, int ri, int view, MjRowCheck check,
                             MjMenu* out) {
    int i = ri + 1, k;
    for (k = 0; k < tok[ri].size; k++) {
        int key = i, val = i + 1;
        char id[MJ_ID];
        MjRow row;
        const char* err;
        const char* skip;
        i = Skip(c, val);
        c->where[0] = 0;
        if ((err = Str(c, key, id, sizeof(id), "a row id"))) {
            return err;
        }
        if (out->n_rows >= MJ_MAX_ROWS) {
            return Fail(c, "rows", "has more than 192 rows");
        }
        snprintf(c->where, sizeof(c->where), "row \"%s\"", id);
        err = ParseRow(c, val, view, &row, &skip);
        c->where[0] = 0;
        if (err) {
            return err;
        }
        if (!skip && !IdOk(id)) {
            skip = "bad id (letters, digits and _ only)";
        } else if (!skip && FindRow(out, id) >= 0) {
            skip = "duplicate id";
        }
        if (skip && !strcmp(skip, "duplicate id")) { // the first one stays
            Skipped(c, "row", id, skip);
            continue;
        }
        strcpy(row.id, id);
        if (!skip && row.state == MJ_ROW_OK && check) {
            skip = check(&row);
        }
        if (skip) {
            Skipped(c, "row", id, skip);
            row.state = MJ_ROW_REJECTED;
        }
        out->rows[out->n_rows++] = row;
    }
    return NULL;
}

// the pages' own fields (not the lists yet); rows_at[n] = the token of "rows"
static const char* ParseCats(Ctx* c, int ci, int* rows_at, MjMenu* out) {
    int i = ci + 1, e;
    if (tok[ci].size > MJ_MAX_CATS) {
        return Fail(c, "categories", "has more than 32 pages");
    }
    for (e = 0; e < tok[ci].size; e++) {
        int obj = i, j = i + 1, k, at = -1, nested = 0;
        MjCat* cat = &out->cats[out->n_cats];
        const char* err;
        i = Skip(c, obj);
        c->where[0] = 0;
        if (tok[obj].type != JSMN_OBJECT) {
            return Fail(c, "a category", "is not an object");
        }
        memset(cat, 0, sizeof(*cat));
        cat->word = cat->help_word = -1;
        for (k = 0; k < tok[obj].size; k++) {
            int key = j, val = j + 1;
            err = NULL;
            j = Skip(c, val);
            if (TokIs(c, key, "id")) {
                err = Str(c, val, cat->id, sizeof(cat->id), "category id");
            } else if (TokIs(c, key, "label")) {
                err = Str(c, val, cat->label, sizeof(cat->label), "label");
            } else if (TokIs(c, key, "help")) {
                err = Str(c, val, cat->help, sizeof(cat->help), "help");
            } else if (TokIs(c, key, "word")) {
                err = Int(c, val, -1, 9999, &cat->word, "word");
            } else if (TokIs(c, key, "help_word")) {
                err = Int(c, val, -1, 9999, &cat->help_word, "help_word");
            } else if (TokIs(c, key, "rows")) {
                if (tok[val].type != JSMN_ARRAY) {
                    return Fail(c, "page rows", "is not an array");
                }
                at = val;
            } else if (TokIs(c, key, "categories")) {
                nested = 1;
            }
            if (err) {
                return err;
            }
        }
        if (!IdOk(cat->id)) {
            fprintf(stderr, "[menu] %s: page \"%s\": no good id, skipped\n",
                    c->name, cat->id);
            continue;
        }
        if (FindCat(out, cat->id) >= 0) {
            Skipped(c, "page", cat->id, "duplicate id");
            continue;
        }
        if (nested) {
            Skipped(c, "category inside page", cat->id,
                    "pages nest by category rows only");
        }
        if (at < 0) {
            Skipped(c, "page", cat->id, "no rows");
            continue;
        }
        rows_at[out->n_cats++] = at;
    }
    return NULL;
}

// the lists of the pages
static const char* ParseLists(Ctx* c, const int* rows_at, MjMenu* out) {
    int p;
    for (p = 0; p < out->n_cats; p++) {
        MjCat* cat = &out->cats[p];
        int at = rows_at[p], i = at + 1, k;
        if (tok[at].size > MJ_MAX_CAT_ROWS) {
            snprintf(c->where, sizeof(c->where), "page \"%s\"", cat->id);
            return Fail(c, "rows", "has more than 32 rows");
        }
        for (k = 0; k < tok[at].size; k++) {
            int vi = i, r;
            char id[MJ_ID];
            const char* err;
            i = Skip(c, vi);
            if (tok[vi].type == JSMN_OBJECT) {
                Skipped(c, "category inside page", cat->id,
                        "a page lists row ids only");
                continue;
            }
            snprintf(c->where, sizeof(c->where), "page \"%s\"", cat->id);
            err = Str(c, vi, id, sizeof(id), "a row id");
            c->where[0] = 0;
            if (err) {
                return err;
            }
            r = FindRow(out, id);
            if (r < 0) {
                fprintf(stderr,
                        "[menu] %s: page \"%s\": row \"%s\" is not defined, "
                        "skipped\n",
                        c->name, cat->id, id);
            } else if (out->rows[r].state != MJ_ROW_OK) {
                // hidden here or already refused
            } else if (out->rows[r].type == MJ_CATEGORY && p != 0 &&
                       out->rows[r].opens_cat == p) {
                fprintf(stderr,
                        "[menu] %s: page \"%s\": row \"%s\": opens its own "
                        "page, skipped\n",
                        c->name, cat->id, id);
            } else {
                cat->rows[cat->n_rows++] = (short)r;
            }
        }
    }
    return NULL;
}

typedef struct {
    // the tokens of the top level keys, -1: none
    int cats, rows, defaults, title_fonts;
} Top;

// "title_fonts": {"names", "values", "description"}, each "gothic" or
// "serif". Anything else keeps the default of that part.
static void ParseTitleFonts(const Ctx* c, int at, MjMenu* out) {
    static const char* const part[3] = {"names", "values", "description"};
    int i, k, p;

    out->title_serif[2] = 1;
    if (at < 0 || tok[at].type != JSMN_OBJECT) {
        return;
    }
    for (i = at + 1, k = 0; k < tok[at].size; k++) {
        const int key = i, val = i + 1;
        i = Skip(c, val);
        for (p = 0; p < 3; p++) {
            if (!TokIs(c, key, part[p])) {
                continue;
            }
            if (TokIs(c, val, "serif")) {
                out->title_serif[p] = 1;
            } else if (TokIs(c, val, "gothic")) {
                out->title_serif[p] = 0;
            }
        }
    }
}

// The checks both entry points share: the limits, the JSON, the shape of
// the top level and version 1. NULL: c and top are ready, tok holds the file.
static const char* Prepare(Ctx* c, const char* text, int len, const char* name,
                           Top* top) {
    jsmn_parser parser;
    int i, k, n, depth = 0, in_str = 0;
    int ver_tok = -1;
    const char* err;
    int version = 0;

    memset(c, 0, sizeof(*c));
    c->js = text;
    c->name = name;
    top->cats = top->rows = top->defaults = top->title_fonts = -1;
    if (len <= 0) {
        return "the file is empty";
    }
    if (len > MJ_MAX_FILE) {
        return "the file is too big (limit 65536 bytes)";
    }
    for (i = 0; i < len; i++) { // no zero byte; the depth of [ and {
        char ch = text[i];
        if (!ch) {
            return "not text (a zero byte)";
        }
        if (in_str) {
            if (ch == '\\') {
                i++;
            } else if (ch == '"') {
                in_str = 0;
            }
        } else if (ch == '"') {
            in_str = 1;
        } else if (ch == '{' || ch == '[') {
            if (++depth > MJ_MAX_DEPTH) {
                return "nested too deep (limit 8)";
            }
        } else if ((ch == '}' || ch == ']') && depth > 0) {
            depth--;
        }
    }
    jsmn_init(&parser);
    n = jsmn_parse(&parser, text, (size_t)len, tok, MJ_MAX_TOKENS);
    if (n == JSMN_ERROR_NOMEM) {
        return "too many tokens (limit 4096)";
    } else if (n == JSMN_ERROR_PART) {
        return "cut short (not complete JSON)";
    } else if (n < 0) {
        return "not valid JSON";
    } else if (n == 0) {
        return "the file is empty";
    }
    c->n = n;
    if (tok[0].type != JSMN_OBJECT) {
        return "the top level is not an object";
    }
    if (Skip(c, 0) != n) {
        return "more text after the top level object";
    }
    // jsmn takes {"a"} and {"a":1 "b":2}: every object must hold key, value
    // pairs, so that the walks below never read a token that is not there
    for (i = 0; i < n; i++) {
        if (tok[i].type == JSMN_OBJECT) {
            int j = i + 1;
            for (k = 0; k < tok[i].size; k++) {
                if (j + 1 >= n || tok[j].type != JSMN_STRING ||
                    tok[j].size != 1) {
                    return "not valid JSON (an object key without one value)";
                }
                j = Skip(c, j + 1);
            }
        }
    }
    for (i = 1, k = 0; k < tok[0].size; k++) {
        int key = i, val = i + 1;
        i = Skip(c, val);
        if (TokIs(c, key, "version") && ver_tok < 0) {
            ver_tok = val;
        } else if (TokIs(c, key, "categories") && top->cats < 0) {
            top->cats = val;
        } else if (TokIs(c, key, "rows") && top->rows < 0) {
            top->rows = val;
        } else if (TokIs(c, key, "defaults") && top->defaults < 0) {
            top->defaults = val;
        } else if (TokIs(c, key, "title_fonts") && top->title_fonts < 0) {
            top->title_fonts = val;
        }
    }
    if (ver_tok < 0) {
        return "no version";
    }
    if ((err = Int(c, ver_tok, -99999, 99999, &version, "version"))) {
        return err;
    }
    if (version != 1) {
        return "version is not 1";
    }
    return NULL;
}

const char* MenuJson_Parse(const char* text, int len, const char* name,
                           int view, MjRowCheck check, MjMenu* out) {
    Ctx c;
    Top top;
    int i, k, n;
    int rows_at[MJ_MAX_CATS];
    const char* err;

    if ((err = Prepare(&c, text, len, name, &top))) {
        return err;
    }
    n = c.n;
    if (top.cats < 0 || tok[top.cats].type != JSMN_ARRAY) {
        return "categories is missing or not an array";
    }
    if (top.rows < 0 || tok[top.rows].type != JSMN_OBJECT) {
        return "rows is missing or not an object";
    }
    memset(out, 0, sizeof(*out));
    ParseTitleFonts(&c, top.title_fonts, out);
    if ((err = ParseRows(&c, top.rows, view, check, out))) {
        return err;
    }
    if ((err = ParseCats(&c, top.cats, rows_at, out))) {
        return err;
    }
    // a category row: the page it opens, and the text of that page
    for (i = 0; i < out->n_rows; i++) {
        MjRow* r = &out->rows[i];
        if (r->type != MJ_CATEGORY || r->state != MJ_ROW_OK || !r->opens[0]) {
            continue;
        }
        r->opens_cat = FindCat(out, r->opens);
        if (r->opens_cat < 0) {
            Skipped(&c, "row", r->id, "opens a page that is not there");
        } else if (r->opens_cat == 0) {
            Skipped(&c, "row", r->id, "opens the top page");
            r->opens_cat = -1;
        } else {
            const MjCat* cat = &out->cats[r->opens_cat];
            if (!r->label[0]) {
                strcpy(r->label, cat->label);
                r->word = cat->word;
                if (!r->help[0]) {
                    strcpy(r->help, cat->help);
                    r->help_word = cat->help_word;
                }
            }
            if (!r->label[0]) {
                Skipped(&c, "row", r->id, "no label");
                r->opens_cat = -1;
            }
        }
        if (r->opens_cat < 0) {
            r->state = MJ_ROW_REJECTED;
        }
    }
    if ((err = ParseLists(&c, rows_at, out))) {
        return err;
    }
    // The pages of the title screen (title_*) open each other only: the port
    // menu never opens one, and none opens a page of the port menu. Per page,
    // for a row can be on several.
    // A row that opens a page with no rows is of no use. Again while a page
    // loses its last row this way (a menu that held only an empty menu).
    for (i = 1; i;) {
        int p;
        for (i = 0, p = 0; p < out->n_cats; p++) {
            MjCat* cat = &out->cats[p];
            for (k = 0, n = 0; k < cat->n_rows; k++) {
                const MjRow* r = &out->rows[cat->rows[k]];
                const int sub = r->type == MJ_CATEGORY && r->opens_cat > 0;
                if (sub && MenuJson_IsTitlePage(out->cats[r->opens_cat].id) !=
                               MenuJson_IsTitlePage(cat->id)) {
                    Skipped(&c, "row", r->id,
                            MenuJson_IsTitlePage(cat->id)
                                ? "a title page opens title pages only"
                                : "opens the title screen options");
                    i = 1;
                    continue;
                }
                if (sub && !out->cats[r->opens_cat].n_rows) {
                    Skipped(&c, "row", r->id, "opens a page with no rows");
                    i = 1;
                    continue;
                }
                cat->rows[n++] = cat->rows[k];
            }
            cat->n_rows = n;
        }
    }
    if (!out->n_cats || !out->cats[0].n_rows) {
        return "the top page has no rows";
    }
    if (MenuJson_IsTitlePage(out->cats[0].id)) {
        return "the top page is the title screen options";
    }
    return NULL;
}

// Read the file into file_buf. 0: done. 1: no such file. -1: refused (*why).
static int ReadFile(const char* path, long* size, const char** why) {
    struct stat st;
    FILE* f;
    *why = NULL;
    if (stat(path, &st)) {
        return 1;
    }
    if (!S_ISREG(st.st_mode)) { // a FIFO would block fopen
        *why = "not a plain file";
        return -1;
    }
    f = fopen(path, "rb");
    if (!f) {
        return 1;
    }
    if (fseek(f, 0, SEEK_END) || (*size = ftell(f)) < 0 ||
        fseek(f, 0, SEEK_SET)) {
        fclose(f);
        *why = "cannot read the file";
        return -1;
    }
    if (*size > MJ_MAX_FILE) {
        fclose(f);
        snprintf(why_buf, sizeof(why_buf),
                 "the file is too big (%ld bytes, limit 65536)", *size);
        *why = why_buf;
        return -1;
    }
    if (fread(file_buf, 1, (size_t)*size, f) != (size_t)*size) {
        fclose(f);
        *why = "cannot read the file";
        return -1;
    }
    fclose(f);
    return 0;
}

int MenuJson_LoadFile(const char* path, int view, MjRowCheck check,
                      MjMenu* out, const char** why) {
    long size = 0;
    int rc = ReadFile(path, &size, why);
    if (rc) {
        return rc;
    }
    *why = MenuJson_Parse(file_buf, (int)size, "menu.json", view, check, out);
    return *why ? -1 : 0;
}

// one section of "defaults": key, value pairs. A pair the check or the shape
// refuses is skipped with one line; a section that is no object refuses all.
static const char* ParseDefaultSection(Ctx* c, int sec, const char* section,
                                       MjDefaultCheck check, MjDefaults* out) {
    int i = sec + 1, k;
    if (tok[sec].type != JSMN_OBJECT) {
        snprintf(why_buf, sizeof(why_buf), "defaults: \"%s\" is not an object",
                 section);
        return why_buf;
    }
    for (k = 0; k < tok[sec].size; k++) {
        int key = i, val = i + 1, x = 0, j;
        char id[MJ_ID] = "?", text[MJ_DEFAULT_VALUE] = "";
        const char* why = Str(c, key, id, sizeof(id), "the key");
        i = Skip(c, val);
        if (!why && tok[val].type == JSMN_STRING) {
            why = Str(c, val, text, sizeof(text), "the value");
        } else if (!why && tok[val].type == JSMN_PRIMITIVE) {
            if (!(why = Int(c, val, -9999999, 9999999, &x, "the value"))) {
                snprintf(text, sizeof(text), "%d", x);
            }
        } else if (!why) {
            why = "the value is not an integer or a string";
        }
        if (!why && check) {
            why = check(id, text);
        }
        if (why) {
            fprintf(stderr, "[defaults] %s: %s \"%s\": %s, skipped\n",
                    c->name, section, id, why);
            continue;
        }
        for (j = 0; j < out->n && strcmp(out->list[j].key, id); j++) {
        }
        if (j == out->n && out->n >= MJ_MAX_DEFAULTS) {
            fprintf(stderr, "[defaults] %s: more than %d defaults, \"%s\" "
                    "skipped\n",
                    c->name, MJ_MAX_DEFAULTS, id);
            continue;
        }
        strcpy(out->list[j].key, id); // a later section replaces an earlier one
        strcpy(out->list[j].value, text);
        out->n += j == out->n;
    }
    return NULL;
}

const char* MenuJson_ParseDefaults(const char* text, int len, const char* name,
                                   int view, MjDefaultCheck check,
                                   MjDefaults* out) {
    Ctx c;
    Top top;
    const char* err;
    const char* want[2] = {"all", view == MJ_SWITCH ? "switch" : "pc"};
    int pass, i, k;

    out->n = 0;
    if ((err = Prepare(&c, text, len, name, &top))) {
        return err;
    }
    if (top.defaults < 0) {
        return NULL;
    }
    if (tok[top.defaults].type != JSMN_OBJECT) {
        return "defaults is not an object";
    }
    for (pass = 0; pass < 2; pass++) {
        for (i = top.defaults + 1, k = 0; k < tok[top.defaults].size; k++) {
            int key = i, val = i + 1;
            i = Skip(&c, val);
            if (TokIs(&c, key, want[pass])) { // the first of its name
                err = ParseDefaultSection(&c, val, want[pass], check, out);
                if (err) {
                    out->n = 0;
                    return err;
                }
                break;
            }
        }
    }
    return NULL; // another section name: left for a later version
}

int MenuJson_LoadDefaults(const char* path, int view, MjDefaultCheck check,
                          MjDefaults* out, const char** why) {
    long size = 0;
    int rc;
    out->n = 0;
    rc = ReadFile(path, &size, why);
    if (rc) {
        return rc;
    }
    *why = MenuJson_ParseDefaults(file_buf, (int)size, "menu.json", view, check,
                                  out);
    return *why ? -1 : 0;
}
