// SPDX-License-Identifier: AGPL-3.0-or-later
// The translation file of the port menu (menu_lang.h). Like src/pc/lang.c and
// menu_json.c it trusts nothing: a size limit, bounded strings, valid UTF-8
// only, plain files only, no malloc.
//
// Two kinds of fault. A wrong file (too big, not UTF-8, not JSON, not an
// object, too many tokens) is refused as a whole. A wrong entry (a bad key,
// a value that is not a string, an escape that is not valid, a text that does
// not fit) is skipped with one line on stderr.
#include "menu_lang.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#define JSMN_STATIC
#define JSMN_STRICT
#include "jsmn.h"

#define RAW_MAX 512 // a string token longer than this cannot fit one line

static jsmntok_t tok[ML_MAX_TOKENS];
static char file_buf[ML_MAX_FILE + 1];
static char why_buf[160];

// One UTF-8 character: its length, or 0 when the bytes are not valid UTF-8
// (a stray byte, a cut sequence, an overlong form, a surrogate, past U+10FFFF).
static int Utf8Next(const unsigned char* s, const unsigned char* end,
                    unsigned* cp) {
    unsigned c = s[0], v;
    int n, k;
    if (c < 0x80) {
        *cp = c;
        return 1;
    }
    n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
    if (c < 0xC2 || c > 0xF4 || end - s < n) {
        return 0;
    }
    v = c & (0xFF >> (n + 1));
    for (k = 1; k < n; k++) {
        if ((s[k] & 0xC0) != 0x80) {
            return 0;
        }
        v = v << 6 | (s[k] & 0x3F);
    }
    if ((n == 3 && v < 0x800) || (n == 4 && (v < 0x10000 || v > 0x10FFFF)) ||
        (v >= 0xD800 && v <= 0xDFFF)) {
        return 0;
    }
    *cp = v;
    return n;
}

static int CmapFind(const MlCoder* c, unsigned cp) {
    unsigned lo = 0, hi = c->n_cmap;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        const unsigned char* r = c->cmap + mid * ML_CMAP_REC;
        unsigned v = r[0] | r[1] << 8 | r[2] << 16 | (unsigned)r[3] << 24;
        if (v == cp) {
            return r[4];
        }
        if (v < cp) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return -1;
}

// the output byte of a code point, -1: none
static int CellOf(const MlCoder* c, unsigned cp) {
    int code = -1;
    if (!c->cells) { // the 5x7 font: upper case ASCII
        if (cp < 0x20 || cp >= 0x7F) {
            return -1;
        }
        return cp >= 'a' && cp <= 'z' ? (int)cp - 32 : (int)cp;
    }
    if (c->cmap) {
        code = CmapFind(c, cp);
        code = code >= 0xFE ? -1 : code; // the mark escape and the end mark of a line
    } else if (cp >= 0x20 && cp < 0x7F) { // as Add() in port_menu.c
        code = cp == '<' ? 0x02 : cp == '>' ? 0x1B : (int)cp - 0x20;
    }
    return code;
}

int MenuLang_Encode(const MlCoder* c, const char* s, int len, char* out,
                    int cap, int* dropped, unsigned* drop) {
    const unsigned char* p = (const unsigned char*)s;
    const unsigned char* end = p + len;
    int n = 0, k;
    unsigned cp;
    *dropped = 0;
    while (p < end) {
        k = Utf8Next(p, end, &cp);
        if (!k || cp < 0x20 || cp == 0x7F) {
            return -1;
        }
        p += k;
        k = CellOf(c, cp);
        if (k < 0) {
            if (*dropped < 8 && drop) {
                drop[*dropped] = cp;
            }
            (*dropped)++;
            continue;
        }
        if (n >= cap - 2) { // room for the end mark
            return -1;
        }
        out[n++] = (char)k;
    }
    if (!n) {
        return -2;
    }
    out[n] = c->cells ? (char)0xFF : 0;
    return n;
}

static int Utf8Put(unsigned cp, char* dst) {
    if (cp < 0x80) {
        dst[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800) {
        dst[0] = (char)(0xC0 | cp >> 6);
        dst[1] = (char)(0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp < 0x10000) {
        dst[0] = (char)(0xE0 | cp >> 12);
        dst[1] = (char)(0x80 | (cp >> 6 & 0x3F));
        dst[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    }
    dst[0] = (char)(0xF0 | cp >> 18);
    dst[1] = (char)(0x80 | (cp >> 12 & 0x3F));
    dst[2] = (char)(0x80 | (cp >> 6 & 0x3F));
    dst[3] = (char)(0x80 | (cp & 0x3F));
    return 4;
}

static int Hex4(const char* s, int n, int i, unsigned* u) {
    int k;
    *u = 0;
    if (i + 4 > n) {
        return 0;
    }
    for (k = 0; k < 4; k++) {
        char h = s[i + k];
        int v = h >= '0' && h <= '9'   ? h - '0'
                : h >= 'a' && h <= 'f' ? h - 'a' + 10
                : h >= 'A' && h <= 'F' ? h - 'A' + 10
                                       : -1;
        if (v < 0) {
            return 0;
        }
        *u = *u << 4 | (unsigned)v;
    }
    return 1;
}

// A JSON string without its quotes as plain UTF-8 (\" \\ \/ and \uXXXX are
// the escapes). The length, or -1 for a bad escape or a lone surrogate.
static int Unescape(const char* s, int n, char* dst) {
    int i = 0, d = 0;
    while (i < n) {
        unsigned cp, lo;
        if (s[i] != '\\') {
            dst[d++] = s[i++];
            continue;
        }
        if (++i >= n) {
            return -1;
        }
        if (s[i] == '"' || s[i] == '\\' || s[i] == '/') {
            dst[d++] = s[i++];
            continue;
        }
        if (s[i] != 'u' || !Hex4(s, n, i + 1, &cp)) {
            return -1;
        }
        i += 5;
        if (cp >= 0xDC00 && cp <= 0xDFFF) { // a low surrogate with no high one
            return -1;
        }
        if (cp >= 0xD800 && cp <= 0xDBFF) {
            if (i + 1 >= n || s[i] != '\\' || s[i + 1] != 'u' ||
                !Hex4(s, n, i + 2, &lo) || lo < 0xDC00 || lo > 0xDFFF) {
                return -1;
            }
            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            i += 6;
        }
        d += Utf8Put(cp, dst + d);
    }
    return d;
}

static int Skip(int n, int i) {
    int pending = 1;
    while (pending > 0 && i < n) {
        pending += tok[i].size - 1;
        i++;
    }
    return i;
}

static int KeyOk(const char* k, int n) {
    int i = 0, id_end = n;
    if (n > 5 && !memcmp(k + n - 5, ".help", 5)) {
        id_end = n - 5;
    }
    if (id_end < 1 || id_end > 39) {
        return 0;
    }
    for (; i < id_end; i++) {
        char ch = k[i];
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
              (ch >= '0' && ch <= '9') || ch == '_')) {
            return 0;
        }
    }
    return 1;
}

static void Skipped(const char* name, const char* key, const char* why) {
    fprintf(stderr, "[menu] %s: \"%s\": %s, skipped\n", name, key, why);
}

const char* MenuLang_Parse(const char* text, int len, const char* name,
                           const MlCoder* c, MlSet* out) {
    jsmn_parser parser;
    int i, k, n, dropped_all = 0;
    unsigned drop[8], dropped_cp[8];
    const unsigned char* p = (const unsigned char*)text;
    memset(out, 0, sizeof(*out));
    if (len > 3 && !memcmp(text, "\xEF\xBB\xBF", 3)) { // a BOM
        text += 3;
        len -= 3;
        p += 3;
    }
    if (len <= 0) {
        return "the file is empty";
    }
    if (len > ML_MAX_FILE) {
        return "the file is too big (limit 65536 bytes)";
    }
    for (i = 0; i < len;) { // valid UTF-8, no zero byte
        unsigned cp;
        k = Utf8Next(p + i, p + len, &cp);
        if (!k) {
            return "not UTF-8 text";
        }
        if (!cp) {
            return "not text (a zero byte)";
        }
        i += k;
    }
    jsmn_init(&parser);
    n = jsmn_parse(&parser, text, (size_t)len, tok, ML_MAX_TOKENS);
    if (n == JSMN_ERROR_NOMEM) {
        return "too many tokens (limit 1200)";
    } else if (n == JSMN_ERROR_PART) {
        return "cut short (not complete JSON)";
    } else if (n < 0) {
        return "not valid JSON";
    } else if (n == 0) {
        return "the file is empty";
    }
    if (tok[0].type != JSMN_OBJECT) {
        return "the top level is not an object";
    }
    if (Skip(n, 0) != n) {
        return "more text after the top level object";
    }
    for (i = 1, k = 0; k < tok[0].size; k++) { // key, value pairs (jsmn takes {"a"})
        if (i + 1 >= n || tok[i].type != JSMN_STRING || tok[i].size != 1) {
            return "not valid JSON (an object key without one value)";
        }
        i = Skip(n, i + 1);
    }
    for (i = 1, k = 0; k < tok[0].size; k++) {
        int key = i, val = i + 1, e, dup = 0, m, ndrop;
        char kb[ML_KEY + 1], raw[RAW_MAX + 1];
        int kl = tok[key].end - tok[key].start;
        i = Skip(n, val);
        if (kl > ML_KEY - 1) {
            kl = ML_KEY - 1; // for the message only
            memcpy(kb, text + tok[key].start, kl);
            kb[kl] = 0;
            Skipped(name, kb, "the key is too long");
            continue;
        }
        memcpy(kb, text + tok[key].start, kl);
        kb[kl] = 0;
        if (!KeyOk(kb, kl)) {
            Skipped(name, kb, "bad key (an id of letters, digits and _, and .help)");
            continue;
        }
        for (e = 0; e < out->n; e++) {
            dup |= !strcmp(out->key[e], kb);
        }
        if (dup) { // the first one stays
            Skipped(name, kb, "duplicate key");
            continue;
        }
        if (tok[val].type != JSMN_STRING) {
            Skipped(name, kb, "the value is not a string");
            continue;
        }
        m = tok[val].end - tok[val].start;
        if (m > RAW_MAX) {
            Skipped(name, kb, "the text is too long");
            continue;
        }
        if (out->n >= ML_MAX_ENTRIES) {
            Skipped(name, kb, "too many entries (limit 288)");
            continue;
        }
        m = Unescape(text + tok[val].start, m, raw);
        if (m < 0) {
            Skipped(name, kb, "bad escape in the text");
            continue;
        }
        m = MenuLang_Encode(c, raw, m, out->text[out->n], ML_TEXT, &ndrop, drop);
        if (m == -1) {
            Skipped(name, kb, "the text is too long, or has a control character or bad UTF-8");
            continue;
        }
        if (m == -2) {
            Skipped(name, kb, "the text is empty (or has no character the font has)");
            continue;
        }
        for (e = 0; e < ndrop && e < 8; e++) { // each new code point once per file
            int j;
            for (j = 0; j < dropped_all && j < 8 && dropped_cp[j] != drop[e]; j++) {
            }
            if (j == dropped_all && dropped_all < 8) {
                dropped_cp[dropped_all++] = drop[e];
            }
        }
        strcpy(out->key[out->n], kb);
        out->n++;
    }
    if (dropped_all) {
        char list[8 * 9 + 1];
        int d = 0;
        for (i = 0; i < dropped_all; i++) {
            d += snprintf(list + d, sizeof(list) - d, " U+%04X", dropped_cp[i]);
        }
        fprintf(stderr, "[menu] %s: no font cell for%s, dropped\n", name, list);
    }
    return NULL;
}

int MenuLang_LoadFile(const char* path, const MlCoder* c, MlSet* out,
                      const char** why) {
    struct stat st;
    FILE* f;
    long size;
    *why = NULL;
    memset(out, 0, sizeof(*out));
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
    if (fseek(f, 0, SEEK_END) || (size = ftell(f)) < 0 || fseek(f, 0, SEEK_SET)) {
        fclose(f);
        *why = "cannot read the file";
        return -1;
    }
    if (size > ML_MAX_FILE) {
        fclose(f);
        snprintf(why_buf, sizeof(why_buf),
                 "the file is too big (%ld bytes, limit 65536)", size);
        *why = why_buf;
        return -1;
    }
    if (fread(file_buf, 1, (size_t)size, f) != (size_t)size) {
        fclose(f);
        *why = "cannot read the file";
        return -1;
    }
    fclose(f);
    *why = MenuLang_Parse(file_buf, (int)size, path, c, out);
    return *why ? -1 : 0;
}

const char* MenuLang_Get(MlSet* set, const char* key) {
    int i;
    for (i = 0; i < set->n; i++) {
        if (!strcmp(set->key[i], key)) {
            set->used[i] = 1;
            return set->text[i];
        }
    }
    return NULL;
}

void MenuLang_ReportUnused(const MlSet* set, const char* name) {
    int i;
    for (i = 0; i < set->n; i++) {
        if (!set->used[i]) {
            fprintf(stderr, "[menu] %s: \"%s\" matches no row or page, ignored\n",
                    name, set->key[i]);
        }
    }
}
