// SPDX-License-Identifier: AGPL-3.0-or-later
// The layout of the port menu as JSON (docs/MENU_JSON.md): one parser for the
// menu.json file and for the built-in default (data/menu/menu_default.json).
// Hard limits, no malloc: the file is at most MJ_MAX_FILE bytes, the parser
// has MJ_MAX_TOKENS tokens, MJ_MAX_CATS pages of MJ_MAX_CAT_ROWS rows.
#ifndef MENU_JSON_H
#define MENU_JSON_H

enum {
    MJ_MAX_FILE = 64 * 1024,
    MJ_MAX_TOKENS = 2048,
    MJ_MAX_DEPTH = 8,
    MJ_MAX_CATS = 32,
    MJ_MAX_CAT_ROWS = 32,
    MJ_MAX_ROWS = 128,
    MJ_ID = 40,
    MJ_LABEL = 48,
    MJ_HELP = 96,
    MJ_FORMAT = 24,
};

typedef enum { MJ_TOGGLE, MJ_NUMBER, MJ_CHOICE, MJ_CUSTOM, MJ_ACTION, MJ_CATEGORY } MjType;
enum { MJ_ALL, MJ_PC, MJ_SWITCH }; // the platform of a row, and the view

// the state of a row after the parse
enum {
    MJ_ROW_OK,
    MJ_ROW_HIDDEN,   // another platform: no line, no message
    MJ_ROW_REJECTED, // a message told why; no page lists it
};

typedef struct {
    char id[MJ_ID];
    char ini[MJ_ID];
    char handler[MJ_ID];
    char opens[MJ_ID]; // CATEGORY: the id of the page it opens
    char format[MJ_FORMAT];
    char label[MJ_LABEL];
    char help[MJ_HELP];
    int word, help_word; // uk and es words of the port table, -1: none
    int step;
    int opens_cat; // the index of `opens` in MjMenu.cats, -1: none
    unsigned char type, platform, restart, state;
} MjRow;

typedef struct {
    char id[MJ_ID];
    char label[MJ_LABEL];
    char help[MJ_HELP];
    int word, help_word;
    int n_rows;
    short rows[MJ_MAX_CAT_ROWS]; // indexes in MjMenu.rows
} MjCat;

typedef struct {
    int n_cats, n_rows;
    MjCat cats[MJ_MAX_CATS]; // cats[0] is the top page
    MjRow rows[MJ_MAX_ROWS];
    // "title_fonts": names, values, description of the title screen; 1: serif
    unsigned char title_serif[3];
} MjMenu;

// 1: a page of the title screen ("title_options" and every "title_*")
static inline int MenuJson_IsTitlePage(const char* id) {
    const char* p = "title_";
    while (*p && *id == *p) {
        id++, p++;
    }
    return !*p;
}

// A row that passed the shape test: NULL to take it, else the reason to skip it.
typedef const char* (*MjRowCheck)(const MjRow* row);

// Parse text[0..len). name is the file name in the messages. view is the
// platform of the program (MJ_PC or MJ_SWITCH). NULL: done (an item the check
// or the shape refused is skipped with one line on stderr). Else the reason
// the whole text is refused; out is then not to be used.
const char* MenuJson_Parse(const char* text, int len, const char* name,
                           int view, MjRowCheck check, MjMenu* out);

// Read a file of at most MJ_MAX_FILE bytes and parse it. 0: done. 1: no such
// file (normal). -1: refused, *why says why.
int MenuJson_LoadFile(const char* path, int view, MjRowCheck check,
                      MjMenu* out, const char** why);

// The optional "defaults" section: ini keys and their default values, for the
// keys sotn.ini does not hold (docs/MENU_JSON.md, "Defaults"). Read alone and
// early, before sotn.ini. The values are text as the ini holds them.
enum { MJ_MAX_DEFAULTS = 128, MJ_DEFAULT_VALUE = 24 };

typedef struct {
    char key[MJ_ID];
    char value[MJ_DEFAULT_VALUE];
} MjDefault;

typedef struct {
    int n;
    MjDefault list[MJ_MAX_DEFAULTS]; // "all" first, then the view, merged
} MjDefaults;

// An entry (key, value text): NULL to take it, else the reason to skip it.
typedef const char* (*MjDefaultCheck)(const char* key, const char* value);

// Like MenuJson_Parse, for the defaults of the view only. The same file
// rules apply (size, depth, tokens, version 1): a broken text gives the
// reason. A missing section is no fault: out->n is 0.
const char* MenuJson_ParseDefaults(const char* text, int len, const char* name,
                                   int view, MjDefaultCheck check,
                                   MjDefaults* out);

// Like MenuJson_LoadFile: 0 done, 1 no such file, -1 refused (*why).
int MenuJson_LoadDefaults(const char* path, int view, MjDefaultCheck check,
                          MjDefaults* out, const char** why);

#endif
