// SPDX-License-Identifier: AGPL-3.0-or-later
// The translation file of the port menu (docs/MENU_JSON.md, "Translation file"):
// lang/<xx>/menu.json, a flat JSON object of strings: "<row or page id>" is a
// label, "<id>.help" a help line. The text is UTF-8. The parser turns each
// text into what the menu draws: font cell codes ending in 0xFF (a language
// pack is on) or plain upper case ASCII (English). Hard limits, no malloc.
#ifndef MENU_LANG_H
#define MENU_LANG_H

enum {
    ML_MAX_FILE = 64 * 1024,
    ML_MAX_TOKENS = 1200,
    ML_MAX_ENTRIES = 448, // 192 rows and 32 pages (menu_json.h), a label and a help line each
    ML_KEY = 48,          // an id of 39 characters and ".help"
    ML_TEXT = 64,         // one coded text with its end mark (LINE_MAX)
    ML_CMAP_REC = 8,      // u32 code point, u8 cell, 3 bytes of padding
};

typedef struct {
    const unsigned char* cmap; // the records of cmap.bin, by code point; NULL: none
    unsigned n_cmap;
    int cells; // 1: cell codes and 0xFF at the end. 0: upper case ASCII
} MlCoder;

typedef struct {
    int n;
    char key[ML_MAX_ENTRIES][ML_KEY];
    char text[ML_MAX_ENTRIES][ML_TEXT];
    unsigned char used[ML_MAX_ENTRIES]; // MenuLang_Get found it
} MlSet;

// One UTF-8 text (no escapes) as cells or ASCII. Returns the length (the end
// mark not counted), -1: it does not fit or is not valid UTF-8, -2: nothing
// is left. *dropped counts the characters with no cell; the first of them
// go to drop[0..7] as code points.
int MenuLang_Encode(const MlCoder* c, const char* s, int len, char* out,
                    int cap, int* dropped, unsigned* drop);

// Parse text[0..len). name is the file name in the messages. NULL: done (an
// entry that is wrong is skipped with one line on stderr). Else the reason
// the whole text is refused; out is then empty.
const char* MenuLang_Parse(const char* text, int len, const char* name,
                           const MlCoder* c, MlSet* out);

// Read a file of at most ML_MAX_FILE bytes (a plain file only) and parse it.
// 0: done. 1: no such file (normal). -1: refused, *why says why.
int MenuLang_LoadFile(const char* path, const MlCoder* c, MlSet* out,
                      const char** why);

// The coded text of a key, or NULL. It marks the entry as used.
const char* MenuLang_Get(MlSet* set, const char* key);

// One line on stderr for each entry that no row or page took.
void MenuLang_ReportUnused(const MlSet* set, const char* name);

#endif
