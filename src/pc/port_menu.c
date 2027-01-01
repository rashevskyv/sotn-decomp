// SPDX-License-Identifier: AGPL-3.0-or-later
// Port menu, drawn by the game itself with TILE prims, so it works with
// every psyz renderer. L3+R3 opens and closes it. Up and down pick an item,
// left and right change it, Cross activates it, Circle or Triangle goes
// back; on MAIN back closes the menu. SDL-switch maps the face buttons by
// position (SWITCH_JoystickGetGamepadMapping: south = B), as psyz reads them.
// menu_confirm (MenuButtons) makes the button labelled A Cross and the one
// labelled B Triangle in every menu of the game and here (Switch: A right,
// Xbox: A bottom), so A confirms and B goes back; the hints show those
// marks. A PlayStation pad keeps Cross and Circle. The
// game gets no pad input while the menu is open. Long pages scroll, with a
// scroll bar; the mouse wheel over a box scrolls it. Changes
// apply at once (a voice set at the next spoken line) and are saved in
// sotn.ini by PortIni_Save.
//
// Pages: MAIN -> CONTROLS (the key and gamepad button of each PS button:
// Cross on a line, then a key or gamepad button sets it; RESET restores the
// defaults), MAIN -> CHEATS -> LIST (teleport: the castle map, the boss
// list, then every stage by name; Cross on a stage opens its room list
// ("ROOM 3  2x1" or the boss there; Cross warps into the room, Circle goes
// back to the stages), Cross on a boss warps into the boss
// fight, left and right turn a page; a mini map beside it shows the rooms of
// the line in red; the PC mouse over a line selects it, a click warps; the
// pointer over a room selects its line, and the header line names the boss
// there (place list) or the place (boss list); on the mini map the wheel
// zooms about the pointer, a drag pans, a click on a room warps into that
// room; a boss line shows the
// bestiary picture) -> MAP -> CHOOSE (a cell with more than one
// room). The map draws the game's own castle map (F_MAP.BIN, every cell
// explored, BuildMaps); g_CastleRooms only names the rooms. Input on
// the map: D-pad moves the cursor to the next room that way (Jump), the
// left stick moves a free cursor over the map (FreeCursor), L1/L2
// zoom out, R1/R2 zoom in,
// Square switches normal / inverted castle, Cross teleports, Circle or
// Triangle goes back. Pointer (PC mouse, Switch touch): tap teleports, drag
// pans, two fingers pinch zoom, the mouse wheel zooms, a tap on the title
// line switches the castle.
#include <game.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <time.h>
#include <psyz/audio.h>
#include <psyz/input.h>
#include "bestiary.h"
#include "corridor.h"
#include "wide.h"
#include "ftp_server.h"
#include "full_map.h"
#include "pc.h"
#include "rewind.h"
#include "ric_saturn.h"
#ifndef __SWITCH__
#include "castle_map.h"
#endif
#include "audio_haptic_debug.h"
#include "haptic.h"
#include "glitch_ring.h"
#include "map_hints.h"
#include "ini_keys.h"
#include "minimap.h"
#include "castle_view.h"
#include "menu_json.h"
#include "menu_lang.h"
#include "title_options.h"
#include <sys/stat.h>
#include <psyz/video.h>
#include "touch.h"
#include "touch_ui.h"
#ifdef __ANDROID__
#include "android.h"
#endif
#include "second_screen.h"
#include "room_stitch.h"
#include "simple_spells.h"
#include "room_music.h"
#include "music_hall.h"
#include "saturn_music.h"
extern const char* const music_names[]; // ini_keys.c, music_source
#include <psyz/cdroom.h>
#ifndef __SWITCH__
#ifdef _WIN32
#include <process.h>
#else
#include <spawn.h>
#include <unistd.h>
extern char** environ;
#endif
#endif
#ifdef __SWITCH__
#include <unistd.h>
#include <SDL3/SDL.h>
#else
#include <psyz/overlay_sdl3.h>
#endif

extern EnemyDef g_EnemyDefs[]; // src/dra/dra.h
extern bool g_canRevealMap; // src/dra/dra_bss.h
int FileReadToBuf(const char* filename, void* dst, int offset, size_t maxlen);

enum {
    PAGE_MAIN,
    PAGE_MAP,
    PAGE_CHOOSE,
    PAGE_CONTROLS,
    PAGE_LIST,
    PAGE_HWTEST, // the sound and vibration test (docs/HWTEST.md)
    PAGE_SHADER, // the RetroArch presets (shader_page.h)
    PAGE_SPELLS  // easy spells: "spell: short combo"
};
#define P_HWTEST 760 // its title, the row label (ua_port.json, es_port.json)
extern int g_WarpMapPick; // warp_map
extern SpellDef g_SpellDefs[]; // src/dra
extern s32 g_WarpMapCursor[3];
#define CHEAT_PS1_ITEMS_HELP_WORD 351 // ALL ITEMS without the Saturn files
#define P_SKELETON_LEADER 267 // tools/lang/uk/ua_port.json
#define P_MARIA_PSP 280 // the CHARACTER values of the two Marias
#define P_MARIA_SATURN 281
#define P_RICHTER_SATURN 920
#define P_MOVIE_AS_GAME 948 // the movie_filter value that follows shader
enum {
    P_MINIMAP_LOOK = 849, // the row, its help and two values
    P_MINIMAP_LOOK_HELP,
    P_MINIMAP_CLASSIC,
    P_MINIMAP_PAINTED,
    P_ALTERNATIVE = 855, // the third MUSIC value, the overlay's state
    P_STATE_ALTERNATIVE,
    P_HUD, // 857: the HUD style row, its help and two values
    P_HUD_HELP,
    P_HUD_CLASSIC,
    P_HUD_IMPROVED,
};
enum {
    P_RUMBLE = 483,
    P_RUMBLE_HELP,
    P_RUMBLE_DAMAGE,
    P_RUMBLE_SOUND,
    P_RUMBLE_TEST,
    P_RUMBLE_TEST_HELP,
    P_AVPANEL,
    P_AVPANEL_HELP,
    P_RUMBLE_MIN,
    P_RUMBLE_MIN_HELP,
    P_RUMBLE_MAX,
    P_RUMBLE_MAX_HELP,
    P_RUMBLE_NO_BACKEND,
    P_MINIMAP = 511,
    P_MINIMAP_HELP,
    P_MINIMAP_SIZE = 620,
    P_MINIMAP_SIZE_HELP,
    P_MINIMAP_X,
    P_MINIMAP_Y,
    P_MINIMAP_POS_HELP,
    P_SHADER = 815, // the screen shader row, its help and two values
    P_SHADER_HELP,
    P_SHADER_SCANLINES,
    P_SHADER_LCD,
    P_SHADER_CURVE, // the CRT Geom curve and portraits rows, their helps
    P_SHADER_CURVE_HELP,
    P_PORTRAITS,
    P_PORTRAITS_HELP,
    P_PORTRAITS_ORIGINAL,
    P_SHADER_PAGE, // 824: the RetroArch preset row and page
    P_SHADER_PAGE_HELP,
    P_SHADER_FIRST,
    P_SHADER_SECOND,
    P_SHADER_RESET,
    P_SHADER_NONE, // four lines: no shaders folder
    P_SHADER_NONE_LAST = P_SHADER_NONE + 3,
    P_SHADER_ERROR,
    P_MAP_LOOK = 834, // the castle map row, its help and the six looks
    P_MAP_LOOK_HELP,
    P_LOOK_CLASSIC,
    P_LOOK_LIVING,
    P_LOOK_ENGRAVING,
    P_LOOK_INK,
    P_LOOK_SILHOUETTE,
    P_LOOK_PARCHMENT,
    P_RUMBLE_BALANCE = 514,
    P_RUMBLE_BALANCE_HELP,
    P_RUMBLE_L, // the L and R of the balance value
    P_RUMBLE_R,
    P_BALANCE_SET = 568,
    P_BALANCE_SET_HELP,
    P_BALANCE_PORT,
    P_BALANCE_PS1,
    P_BALANCE_SATURN,
    P_BALANCE_CUSTOM,
    P_BALANCE_SWORD_IFRAMES,
    P_BALANCE_SWORD_IFRAMES_HELP,
    P_BALANCE_TERMINUS_EST,
    P_BALANCE_TERMINUS_EST_HELP,
    P_BALANCE_MOURNEBLADE,
    P_BALANCE_MOURNEBLADE_HELP,
    P_BALANCE_GREAT_SWORD,
    P_BALANCE_GREAT_SWORD_HELP,
    P_BALANCE_BARE_HAND,
    P_BALANCE_BARE_HAND_HELP,
    P_BALANCE_HOLY_ROD,
    P_BALANCE_HOLY_ROD_HELP,
    P_BALANCE_STAR_FLAIL,
    P_BALANCE_STAR_FLAIL_HELP,
    P_BALANCE_RUNESWORD,
    P_BALANCE_RUNESWORD_HELP,
    P_BALANCE_BAT_PENTAGRAM,
    P_BALANCE_BAT_PENTAGRAM_HELP,
    P_BALANCE_BASILARD,
    P_BALANCE_BASILARD_HELP,
    P_BALANCE_NUNCHAKU,
    P_BALANCE_NUNCHAKU_HELP,
    P_BALANCE_CROUCH_BACKDASH,
    P_BALANCE_CROUCH_BACKDASH_HELP,
    P_BALANCE_WING_SMASH,
    P_BALANCE_WING_SMASH_HELP,
};
// What Cross and left/right do with a row, and whether it shows a value.
typedef enum {
    KIND_ACTION,   // no value: Cross runs its activate handler
    KIND_CATEGORY, // no value: Cross opens the category in `opens`
    KIND_TOGGLE,   // value ON/OFF: *var flips
    KIND_NUMBER,   // value from `fmt`: *var steps in lo..hi
    KIND_CHOICE,   // value by handler: *var cycles 0..hi-1
    KIND_CUSTOM,   // value and change by handlers
} RowKind;
#define HAS_VALUE(it) (menu_rows[it].kind >= KIND_TOGGLE) // a value after the label

// What a handler row means to the rest of the menu.
typedef enum {
    ROLE_NONE,
    ROLE_KEYS,    // Cross opens the controls page, which returns to this row
    ROLE_RESTART, // two presses
    ROLE_EXIT,    // two presses
    ROLE_TELEPORT,  // grey with no game; the teleport pages return to it
    ROLE_CHARACTER, // shows why the character did not change
} RowRole;

// A named piece of C that a menu.json row can use (docs/MENU_JSON.md):
// value (the text after the label), change (left, right, or Cross on a value
// row), activate (Cross on an action row). A handler gets its row number, so
// one function serves several rows.
typedef struct MenuHandler {
    const char* name;
    void (*value)(char* line, int it);
    void (*change)(int it, int dir);
    void (*activate)(int it);
    BalanceRule balance; // the Saturn balance rule the row toggles, 0: none
    RowRole role;
} MenuHandler;

// One row of the menu, made from a menu.json row by ResolveRow. Its number is
// its place in menu_rows; pages list rows by that number. Its text points
// into mj (the parsed file).
typedef struct MenuRow {
    const char* id;      // the key of the row in menu.json
    RowKind kind;
    s16 word;            // label word of the port table (uk, es), -1: none
    const char* en;      // English label
    s16 help;            // help word
    const char* help_en; // English help, one line
    const char* tr;      // the translation file's label as cells (or ASCII), NULL: none
    const char* tr_help; // its help line
    int* var;            // TOGGLE, NUMBER, CHOICE: the setting (of its ini key)
    const char* ini;     // its key in sotn.ini
    const char* const* names; // CHOICE: the value names of the ini key
    int lo, hi, step;    // NUMBER: limits and step. CHOICE: hi = value count
    const char* fmt;     // NUMBER: printf format of the value, one %d
    int opens;           // CATEGORY: the page it opens, -1: a handler does it
    u8 restart;          // a change waits for a restart (boot_tab)
    const MenuHandler* h;
} MenuRow;
#define CAT_TOP 0 // the first page of menu.json
#define MAX_CAT_ROWS MJ_MAX_CAT_ROWS // rows of a page
static void ValScale(char* line, int it);
static void ValVoice(char* line, int it);
static void ValMusic(char* line, int it);
static void ValLanguage(char* line, int it);
static int RestartPending(const MenuRow* r);
static int AnyRestartPending(void);
static void ValButtons(char* line, int it);
static void ValAspect(char* line, int it);
static void ValConfirm(char* line, int it);
static void ValPadLetters(char* line, int it);
static void ValSecondItems(char* line, int it);
static void ValLookRange(char* line, int it);
static void ValMinimapSize(char* line, int it);
static void ValMinimapLook(char* line, int it);
static void ValRelicSwitch(char* line, int it);
static void ValRumble(char* line, int it);
static void ValRumbleBalance(char* line, int it);
static void ValBalanceSet(char* line, int it);
static void ValBalance(char* line, int it);
static void ValJpCards(char* line, int it);
static void ValStitch(char* line, int it);
static void ValRoomEdge(char* line, int it);
static void ValShader(char* line, int it);
static void ValMovieFilter(char* line, int it);
static void ValCastleMap(char* line, int it);
static void ValPortraits(char* line, int it);
static void ValHudStyle(char* line, int it);
static void ValEasySpells(char* line, int it);
static void ValBestiary(char* line, int it);
static void ActEasySpells(int it);
static void SpellsClose(void);
static void ChScale(int it, int dir);
static void ChVoice(int it, int dir);
static void ChMusic(int it, int dir);
static void ChLanguage(int it, int dir);
static void ChButtons(int it, int dir);
static void ChAspect(int it, int dir);
static void ChBalanceSet(int it, int dir);
static void ChBalance(int it, int dir);
static void ValCharacter(char* line, int it);
static void ChCharacter(int it, int dir);
static void ActCharacter(int it);
static void ActTeleport(int it);
static void ActNone(int it);
static void ActCheats(int it);
static void ActKeys(int it);
static void ActBack(int it);
static void ActGlitchSave(int it);
static void ActRumbleTest(int it);
static void ActHwTest(int it);
static void ActBench(int it);
static void ActShaderPage(int it);
static void ChShader(int it, int dir);
static int ShaderCount(void);
static void ShaderPageOpen(int row);
static void ShaderPageClose(void);
static void ShaderPageActivate(void);
static void ShaderPageChange(int dir);
static void ShaderPageBack(void);
static void ShaderPageTurn(int dir);
static void ActClose(int it);
static void ActTwoPress(int it);
#ifndef __SWITCH__
static void ValFullscreen(char* line, int it);
static void ChFullscreen(int it, int dir);
static void ActCastleMap(int it);
#endif
extern int g_SkipCdRooms, g_ShowLoadingText, g_RoomEdgeFade, g_DialogSkip;
extern int g_HdTextures, g_HdDump, g_HdStats, g_BackgroundInput, g_Portraits;
extern int g_MovieFilter;
// ini_keys.c, TEXT: shader_preset, shader_preset2, shader_params
extern char g_ShaderPreset[201], g_ShaderPreset2[201], g_ShaderParams[901];
extern int g_AutoRecord; // replay.c, read once at the start
#define BAL(id, rule) {"balance_" #id, ValBalance, ChBalance, NULL, BALANCE_##rule}
// The names a menu.json row can give as "handler".
static const MenuHandler handlers[] = {
    {"scale", ValScale, ChScale},
    {"aspect", ValAspect, ChAspect},
#ifndef __SWITCH__
    {"fullscreen", ValFullscreen, ChFullscreen},
#endif
    {"language", ValLanguage, ChLanguage},
    {"voice", ValVoice, ChVoice},
    {"music", ValMusic, ChMusic},
    {"buttons", ValButtons, ChButtons},
    {"balance_set", ValBalanceSet, ChBalanceSet},
    BAL(sword_iframes, SWORD_IFRAMES),
    BAL(terminus_est, TERMINUS_EST),
    BAL(mourneblade, MOURNEBLADE),
    BAL(great_sword, GREAT_SWORD),
    BAL(bare_hand, BARE_HAND),
    BAL(holy_rod, HOLY_ROD),
    BAL(star_flail, STAR_FLAIL),
    BAL(runesword, RUNESWORD),
    BAL(bat_pentagram, BAT_PENTAGRAM),
    BAL(basilard, BASILARD),
    BAL(nunchaku, NUNCHAKU),
    BAL(crouch_backdash, CROUCH_BACKDASH),
    BAL(wing_smash, WING_SMASH),
    // only the text of the value: the row keeps the generic change
    {"confirm", ValConfirm},
    {"pad_letters", ValPadLetters},
    {"second_items", ValSecondItems},
    {"look_range", ValLookRange},
    {"minimap_size", ValMinimapSize},
    {"minimap_look", ValMinimapLook},
    {"relic_switch", ValRelicSwitch},
    {"rumble", ValRumble},
    {"rumble_balance", ValRumbleBalance},
    {"jp_cards", ValJpCards},
    {"stitch", ValStitch},
    {"room_edge", ValRoomEdge},
    {"shader", ValShader, ChShader},
    {"movie_filter", ValMovieFilter},
    {"castle_map_look", ValCastleMap},
    {"portraits", ValPortraits},
    {"hud_style", ValHudStyle},
    {"easy_spells", ValEasySpells, 0, ActEasySpells},
    {"bestiary", ValBestiary},
    // a value and an action: left and right pick, Cross applies
    {"cheat_character", ValCharacter, ChCharacter, ActCharacter, 0,
     ROLE_CHARACTER},
    // Cross on an action row or on a category row
    {"teleport", NULL, NULL, ActTeleport, 0, ROLE_TELEPORT},
#ifndef __SWITCH__
    // the developer castle map (docs/CASTLEMAP.md), also the key F2
    {"castle_map", NULL, NULL, ActCastleMap, 0, ROLE_TELEPORT},
#endif
    {"max_level", NULL, NULL, ActNone}, // older files: see ResolveRow
    {"keys", NULL, NULL, ActKeys, 0, ROLE_KEYS},
    {"cheats", NULL, NULL, ActCheats},
    {"back", NULL, NULL, ActBack},
    {"close", NULL, NULL, ActClose},
    {"glitch_save", NULL, NULL, ActGlitchSave},
    {"rumble_test", NULL, NULL, ActRumbleTest},
    {"hw_test", NULL, NULL, ActHwTest},
    {"bench", NULL, NULL, ActBench, 0, ROLE_TELEPORT},
    {"shader_page", NULL, NULL, ActShaderPage},
    {"restart", NULL, NULL, ActTwoPress, 0, ROLE_RESTART},
    {"exit", NULL, NULL, ActTwoPress, 0, ROLE_EXIT},
};
#undef BAL

static const MenuHandler* FindHandler(const char* name) {
    size_t i;
    for (i = 0; i < sizeof(handlers) / sizeof(*handlers); i++) {
        if (!strcmp(handlers[i].name, name)) {
            return &handlers[i];
        }
    }
    return NULL;
}

// A menu.json row as a MenuRow. NULL: it works. Else why not (the row is
// skipped). The variable, the limits and the value names of a toggle, number
// or choice row come from its ini key (PORT_INI_KEYS), never from the file.
static const char* ResolveRow(const MjRow* j, MenuRow* r) {
    static const RowKind kinds[] = {KIND_TOGGLE, KIND_NUMBER, KIND_CHOICE,
                                    KIND_CUSTOM, KIND_ACTION, KIND_CATEGORY};
    // keys whose change needs C (a check or an apply): a custom row only
    static const char* const own_keys[] = {
        "scale", "fullscreen", "aspect", "voice",
        "language", "buttons", "music_source", "balance_set"};
    PortIniMenuKey key;
    int has_key = 0;
    size_t k;
    memset(r, 0, sizeof(*r));
    r->id = j->id;
    r->kind = kinds[j->type];
    r->word = j->word;
    r->en = j->label;
    r->help = j->help_word;
    r->help_en = j->help;
    r->step = j->step;
    r->fmt = j->format[0] ? j->format : "< %d >";
    r->opens = j->opens_cat;
    r->restart = j->restart;
    if (j->handler[0] && !(r->h = FindHandler(j->handler))) {
        return "unknown handler";
    }
    // always on, in no menu (owner): a saved menu.json that lists it too
    if (!strcmp(j->ini, "room_edge_fade")) {
        return "this setting is not in the menu";
    }
    if (j->ini[0]) {
        if (!PortIni_Find(j->ini, &key)) {
            return "unknown ini key";
        }
        has_key = 1;
        r->ini = j->ini;
    }
    // MAX LEVEL was a button; now it is the switch of its cheat, also in a
    // menu.json that still names the action
    if (r->h && !strcmp(r->h->name, "max_level")) {
        PortIni_Find("cheat_max_level", &key);
        r->kind = KIND_TOGGLE;
        r->h = NULL;
        r->var = key.number;
        r->ini = "cheat_max_level";
        r->hi = key.max;
        return NULL;
    }
    switch (r->kind) {
    case KIND_TOGGLE:
    case KIND_NUMBER:
    case KIND_CHOICE:
        if (!has_key) {
            return "this type needs an ini key";
        }
        for (k = 0; k < sizeof(own_keys) / sizeof(*own_keys); k++) {
            if (!strcmp(j->ini, own_keys[k])) {
                return "this key needs its custom row";
            }
        }
        if (r->kind == KIND_CHOICE && !key.names) {
            return "not a choice key";
        }
        if (r->kind == KIND_NUMBER && key.names) {
            return "a choice key needs type choice or toggle";
        }
        if (r->kind == KIND_TOGGLE && !key.session &&
            (key.min != 0 || key.max != 1)) {
            return "not a toggle key (0 or 1)";
        }
        r->var = key.number;
        r->names = key.names;
        r->lo = key.min;
        r->hi = r->kind == KIND_CHOICE ? key.max + 1 : key.max;
        // easy_spells is a number that also opens its list on OK
        if (r->h && ((r->h->activate && r->h->activate != ActEasySpells) ||
                     r->h->balance)) {
            return "not a handler of a value row";
        }
        break;
    case KIND_CUSTOM:
        if (!r->h || !r->h->value) {
            return "a custom row needs a value handler";
        }
        break;
    case KIND_ACTION:
    case KIND_CATEGORY:
        if (r->h ? !r->h->activate : r->kind == KIND_ACTION) {
            return "this type needs an action handler";
        }
        break;
    }
    return NULL;
}

static const char* CheckRow(const MjRow* j) {
    MenuRow scratch;
    return ResolveRow(j, &scratch);
}

// the rows and the pages, as the last BuildMenu made them
static MjMenu mj; // the parsed menu.json: the strings of the rows
static MenuRow menu_rows[MJ_MAX_ROWS];
static s16 cat_rows[MJ_MAX_CATS][MAX_CAT_ROWS + 1]; // row numbers, -1 ends
static int n_rows, n_cats;
static int menu_view =
#ifdef __SWITCH__
    MJ_SWITCH;
#else
    MJ_PC;
#endif
static const char* menu_json_path = "menu.json"; // next to sotn.ini
static int menu_loaded;
static int menu_new; // read again since the last open: page numbers changed
static int menu_gen; // counts the reads (the title screen's page stack)
static long menu_sig_time = -1, menu_sig_size = -1; // of the file at the load

// The translation file (src/pc/menu_lang.c, docs/MENU_JSON.md): its texts by
// row id and "<id>.help", coded for the language of this run.
static MlSet tl;
static const char* tl_path_arg; // --menu-lang <file>
static char tl_path[48] = "lang/en/menu.json";
static long tl_sig_time = -1, tl_sig_size = -1; // of that file at the load
static void LoadTranslation(void);

// A text of the translation file: the row's id, or the id + ".help" for the
// help line. A row that opens a page has its own id (cat_display), so a page
// id that is also a row id (language) cannot mix them up. NULL: none.
static const char* TlText(const MjRow* j, int help) {
    char key[MJ_ID + 8];
    snprintf(key, sizeof(key), help ? "%s.help" : "%s", j->id);
    return MenuLang_Get(&tl, key);
}

static void BuildMenu(void) {
    int c, i;
    memset(menu_rows, 0, sizeof(menu_rows));
    memset(cat_rows, -1, sizeof(cat_rows));
    n_rows = mj.n_rows;
    n_cats = mj.n_cats;
    for (i = 0; i < n_rows; i++) {
        TlText(&mj.rows[i], 0); // a row of the other platform or a skipped
        TlText(&mj.rows[i], 1); // one still counts as known
        if (mj.rows[i].state == MJ_ROW_OK) {
            ResolveRow(&mj.rows[i], &menu_rows[i]); // it passed CheckRow
            menu_rows[i].tr = TlText(&mj.rows[i], 0);
            menu_rows[i].tr_help = TlText(&mj.rows[i], 1);
        }
    }
    MenuLang_ReportUnused(&tl, tl_path_arg ? tl_path_arg : tl_path);
    for (c = 0; c < n_cats; c++) {
        for (i = 0; i < mj.cats[c].n_rows; i++) {
            cat_rows[c][i] = mj.cats[c].rows[i];
        }
    }
}

static int PageOf(const MjMenu* m, const char* id) {
    int c;
    for (c = 0; c < m->n_cats; c++) {
        if (!strcmp(m->cats[c].id, id)) {
            return c;
        }
    }
    return -1;
}

// A menu.json with no page `id`: take that page and its rows from the
// built-in menu.
static void AddBuiltinPage(const char* id) {
    static MjMenu def;
    int i, k, r, p;
    if (PageOf(&mj, id) >= 0 || mj.n_cats >= MJ_MAX_CATS ||
        MenuJson_Parse(g_MenuDefault[0].text, g_MenuDefault[0].len, "built-in",
                       menu_view, CheckRow, &def) ||
        (p = PageOf(&def, id)) < 0) {
        return;
    }
    MjCat* to = &mj.cats[mj.n_cats++];
    *to = def.cats[p];
    to->n_rows = 0;
    for (i = 0; i < def.cats[p].n_rows; i++) {
        const MjRow* from = &def.rows[def.cats[p].rows[i]];
        for (k = 0; k < mj.n_rows && strcmp(mj.rows[k].id, from->id); k++) {
        }
        r = k;
        if (k == mj.n_rows) {
            if (mj.n_rows >= MJ_MAX_ROWS) {
                continue;
            }
            mj.rows[mj.n_rows++] = *from;
            // a submenu: its page too, and its number in this menu
            if (from->type == MJ_CATEGORY && from->opens_cat > 0) {
                AddBuiltinPage(from->opens);
                mj.rows[r].opens_cat = PageOf(&mj, mj.rows[r].opens);
                if (mj.rows[r].opens_cat < 0) {
                    mj.rows[r].state = MJ_ROW_REJECTED;
                }
            }
        }
        if (mj.rows[r].state == MJ_ROW_OK) {
            to->rows[to->n_rows++] = (short)r;
        }
    }
}

// The pages an older menu.json lacks. "cheats": only a file with the handler
// that opens it. "title_options" (the Options of the title screen; no row of
// the port menu opens it): every file.
static void AddBuiltinPages(void) {
    int i;
    for (i = 0; i < mj.n_rows && strcmp(mj.rows[i].handler, "cheats"); i++) {
    }
    if (i < mj.n_rows) {
        AddBuiltinPage("cheats");
    }
    AddBuiltinPage("title_options");
}

// Read menu.json (when it is new) and make the rows. A file that is not
// there is normal. A file that is refused as a whole gives the built-in menu,
// the same JSON text that is built into the program.
static void LoadMenu(int force) {
    struct stat st;
    long mt = -1, sz = -1, tmt = -1, tsz = -1;
    const char* why = NULL;
    int rc;
    if (stat(menu_json_path, &st) == 0) {
        mt = (long)st.st_mtime;
        sz = (long)st.st_size;
    }
    snprintf(tl_path, sizeof(tl_path), "lang/%s/menu.json",
             g_Lang == PCLANG_UK ? "uk" : g_Lang == PCLANG_ES ? "es" : "en");
    if (stat(tl_path_arg ? tl_path_arg : tl_path, &st) == 0) {
        tmt = (long)st.st_mtime;
        tsz = (long)st.st_size;
    }
    if (menu_loaded && !force && mt == menu_sig_time && sz == menu_sig_size &&
        tmt == tl_sig_time && tsz == tl_sig_size) {
        return;
    }
    menu_loaded = 1;
    menu_new = 1;
    menu_gen++;
    menu_sig_time = mt;
    menu_sig_size = sz;
    tl_sig_time = tmt;
    tl_sig_size = tsz;
    LoadTranslation();
    rc = MenuJson_LoadFile(menu_json_path, menu_view, CheckRow, &mj, &why);
    if (rc < 0) {
        fprintf(stderr, "[menu] menu.json: %s, built-in menu\n", why);
    }
    if (rc == 0) {
        fprintf(stderr, "[menu] menu.json: %d rows, %d pages\n", mj.n_rows,
                mj.n_cats);
        AddBuiltinPages();
    } else if ((why = MenuJson_Parse(g_MenuDefault[0].text, g_MenuDefault[0].len,
                                     "built-in", menu_view, CheckRow, &mj))) {
        fprintf(stderr, "[menu] built-in menu: %s\n", why); // a bug
        memset(&mj, 0, sizeof(mj));
    }
    BuildMenu();
}

void PortMenu_SetJsonPath(const char* path) { menu_json_path = path; }
// the "defaults" of menu.json, before sotn.ini is read (PortIni_Load)
void PortMenu_LoadIniDefaults(void) {
    PortIni_LoadDefaults(menu_json_path, menu_view, g_MenuDefault[0].text,
                         g_MenuDefault[0].len);
}
void PortMenu_SetLangPath(const char* path) { tl_path_arg = path; }
static void EnsureMenu(void) {
    if (!menu_loaded) {
        LoadMenu(0);
    }
}
static int cat;      // the category on the main page
// the pages above it and the line that opened the next one; a page is in
// the list once, so MJ_MAX_CATS is enough
static struct {
    int cat, sel;
} cat_up[MJ_MAX_CATS];
static int cat_depth;

#define COMBO (PAD_L3 | PAD_R3)
#define CELL_W 6     // 5 px glyph and 1 px space
#define LINE_H 12    // 7 px glyph and 5 px space
#define TEXT_COLS 28 // the longest line: "HTTP://255.255.255.255:8080/"
#define BORDER 8
#define MAX_TILES 16384 // a castle map is about 3600 runs
#define MAX_OWNERS 6
#define ZOOM_MAX 256 // 16 px

static int is_open;
static int page;
static int sel;
static int wait_release; // after close: the game waits until all are up
static int drawn;        // > 0: RenderPrimitives ran in the last frames
static u16 prev;
static int hold, hold_dir;
static int frame;

// map state
static int castle;       // 0 normal, 0x20 inverted
static int cur_x, cur_y; // cursor cell
static int free_on, free_x16, free_y16; // the stick's free cursor (FreeCursor)
static int zoom16 = 64;  // cell size in 1/16 map pixels (MapSpace)
static int ox16, oy16;   // origin in 1/16 map pixels from overlay unit (0, 0)
static int map_ready;
static const struct CastleRoom* owners[MAX_OWNERS];
static int n_owners;
// the game's map of each castle, every cell explored (BuildMaps):
// map_px[castle != 0][texel row][texel column] in the castle's own cells
// (the inverted castle turned 180 degrees), colours 0 (none), 1 (room), 4
// (save), 5 (teleporter), 14 (wall line); cell_own: the g_CastleRooms index
// that owns an inked cell, -1 for a blank cell; map_rgb: the map palette
static u8 map_px[2][256][256];
static s16 cell_own[2][64][64];
static u8 map_rgb[16][3];
static int map_built;
#ifndef __SWITCH__
// The developer castle map (docs/CASTLEMAP.md, castle_map.h): the teleport
// map with a colour for each stage, the stitch pairs and the room_edge 3
// classes over it, a typed room ("no1 10") and a landing on a floor. F2 or
// the Developer row opens it; TELEPORT of the cheats opens the plain map.
static int dev_map;
static int dev_colors = 1;
static int dev_over = 3;      // bit 0: the stitch pairs, bit 1: room_edge 3
static int dev_typing;        // 1: the keyboard types dev_text
static int dev_wait;          // after it: no key is a button until all are up
extern int g_DevKeys;         // sotn.ini dev_keys: the keys below are live
static char dev_text[12];
static u8 dev_tint[2][64][64]; // DrawCastle tints: 3 + a g_CmPalette index
static char dev_note[48];     // a line on the game screen (F5 refused)
static int dev_note_timer;
static const char* DevRefuse(void);
#define DEV_MAP dev_map
#else
#define DEV_MAP 0
#endif
void repaintMapTilesOnCastleBlueprint(s32); // 5087C.c
// the restart help note (ua_port.json, es_port.json)
enum {
    P_W_RESTART_NOTE = 282, // help: a changed setting waits for a restart
};
// uk words of the teleport reasons (tools/lang/uk/ua_port.json 270..279)
enum {
    P_W_NOGAME = 270, // the help line of the greyed TELEPORT
    P_W_NOGAME_MSG,
    P_W_BUSY,
    P_W_CLOSE_MAP,
    P_W_CLOSE_PAUSE,
    P_W_DEAD,
    P_W_PROLOGUE,
    P_W_OTHER_ROOM,
    P_W_STAGE_MISSING,
    P_W_SAME_HERO = 279,
    P_W_NO_ROOM = 812, // the developer castle map (ua_port.json, es_port.json)
    P_W_NO_BOSS_WARP,
    P_W_NO_REPLAY_WARP,
    P_HOVER_LAND = 605,
    P_HOVER_WALL,
};
static char msg[48];
static int msg_word = -1; // its uk word (P_*), -1: none
static int msg_timer;
static int click_act; // Activate runs for a mouse click
#define NO_ROW (-1)
static int exit_armed = NO_ROW; // the row (EXIT, RESTART, TEST) pressed once: the next press runs it

// the Controls page: one line per PS button (bit of the pad word), then
// RESET and BACK; the list scrolls under a header line
static const struct {
    u8 bit;
    s16 word;
    const char* en;
} ctl_rows[] = {
    {6, 201, "Cross"}, {5, 202, "Circle"}, {7, 203, "Square"},
    {4, 204, "Triangle"}, {2, -1, "L1"}, {3, -1, "R1"}, {0, -1, "L2"},
    {1, -1, "R2"}, {11, -1, "Start"}, {8, -1, "Select"}, {12, 205, "Up"},
    {14, 206, "Down"}, {15, 207, "Left"}, {13, 208, "Right"}, {9, -1, "L3"},
    {10, -1, "R3"},
};
#define N_CTL_BUTTONS 16
enum { CTL_RESET = N_CTL_BUTTONS, CTL_BACK, N_CTL };
#define CTL_LINES 12     // list lines on screen
#define CAPTURE_TIME 600 // frames a capture waits
static int ctl_top;      // the first list line on screen
static int sh_top;       // the same on the shader page
static int capture;      // > 0: frames left to wait for a key or button
static int capture_armed; // every input was up since the capture began
#ifdef __SWITCH__
#define CTL_KEYS 0 // no keyboard column
#else
#define CTL_KEYS 1
#endif

// the teleport list, under a header line: the castle map, the boss list,
// then the stages with rooms in g_CastleRooms and an area name, the normal
// castle first; or the room list of one stage (list_stage). The boss list: g_CheatBosses. It scrolls; a mini map of the
// castle beside it shows the rooms of the selected line in red.
#define ITEM_MAP (-1)
#define ITEM_BOSSES (-2)
#define ITEM_ANY (-3)   // not a line: a room of any place (RoomAt)
#define ITEM_BOSS 0x100 // + the g_CheatBosses index; else a stage id
#define ITEM_ROOM 0x1000 // + the g_CastleRooms index (the room list)
#define IS_BOSS(it) ((it) >= ITEM_BOSS && (it) < ITEM_ROOM)
#define BOSS_LINES 8    // the boss picture goes under the box
static int items[96];
static int n_items;
static int list_boss;           // 1: the boss list
static int list_stage = -1;     // >= 0: the room list of this stage
static int list_top;            // the first item on screen
static int place_sel, boss_sel; // kept for the next open
// the cell last picked on the mini map (mark_cx -1: none): the header line
// of the list names what the other list has there, the boss on the place
// list, the place on the boss list, so both show at once
static int mark_cx = -1, mark_cy, mark_c;
// mini_user: the wheel or a drag moved the mini map, DrawMini keeps its
// origin and cell size (a new list or castle fits it again); mini_fit: the
// fit cell size
static int mini_user, mini_fit;
static int ListLines(void) {
    return MIN(list_boss ? BOSS_LINES : CTL_LINES, n_items);
}

// the confirm and back buttons, and their marks in the hints: a byte 1 + b
// of a Text string is the mark of PS button b in the set of BUTTONS
// (src/pc/buttons.c), the marks go by position: Circle is the right button.
// The hints show the gamepad buttons that give PAD_OK and PAD_BACK
// (MenuButtons): right and bottom, or bottom and right.
#define PAD_OK PAD_CROSS
#define PAD_BACK (PAD_CIRCLE | PAD_TRIANGLE)
static char hint_ok[2] = "\x03", hint_back[2] = "\x02"; // Cross, Circle
#define HINT_OK hint_ok
#define HINT_BACK hint_back
#define HINT_CASTLE "\x01" "/" "\x09" // Square, Select

// ---- menu_confirm -------------------------------------------------------------
// The US menus confirm with Cross and go back with Triangle, the gamepad
// gives Cross on the bottom button and Circle on the right one. The button
// labelled A confirms and B goes back: on a Nintendo pad (A right) in a menu
// the right button gives Cross and the bottom one Triangle; on an Xbox or an
// unknown pad (A bottom) the bottom one gives Cross and the right one
// Triangle. The confirm button also gives Start on the title (PRESS START
// takes Start only, its stage select Start or Circle). A PlayStation pad
// keeps the stock buttons. A press keeps the meaning it had when it began
// until it is up, so the press that closes a menu is no jump.
// Gameplay, the keyboard and the other buttons stay as they are.
int g_MenuConfirm = INI_DEFAULT_menu_confirm;
static int menu_pad; // frames a game menu still counts (PortMenu_MenuPad)

u32 PortMenu_MenuPad(u32 bits) {
    menu_pad = 8;
    return bits;
}

int PortMenu_ConfirmMode(void) {
    if (g_MenuConfirm != MENU_CONFIRM_AUTO) {
        return g_MenuConfirm;
    }
#ifdef __SWITCH__
    return MENU_CONFIRM_EAST;
#else
    switch (Psyz_PadsFamily()) {
    case PSYZ_PAD_FAMILY_NINTENDO:
        return MENU_CONFIRM_EAST;
    case PSYZ_PAD_FAMILY_PLAYSTATION:
        return MENU_CONFIRM_AUTO; // stock
    default: // Xbox, unknown, none yet
        return MENU_CONFIRM_SOUTH;
    }
#endif
}

int PortMenu_ConfirmEast(void) {
    return PortMenu_ConfirmMode() == MENU_CONFIRM_EAST;
}

int Psyz_ControllerBlocked(void); // psyz: no controller while unfocused

#ifdef __SWITCH__
unsigned SwitchNx_Pad(int sticks[2][2], unsigned* raw_buttons);
static int switch_sticks[2][2];
#endif

// The physical buttons precede focus, Switch handover and PS1 mapping.
static unsigned raw_gamepad_buttons;
static unsigned gamepad_buttons;

#ifndef __SWITCH__
static unsigned GamepadButtons(void) {
    _Static_assert(SDL_GAMEPAD_BUTTON_COUNT + 2 <= 32, "gamepad button mask");
    unsigned pressed = 0;
    int n = 0;

    SDL_JoystickID* ids = SDL_GetGamepads(&n);
    for (int i = 0; ids && i < n; i++) {
        SDL_Gamepad* pad = SDL_GetGamepadFromID(ids[i]);
        if (!pad) {
            continue;
        }
        for (int code = 0; code < SDL_GAMEPAD_BUTTON_COUNT; code++) {
            if (SDL_GetGamepadButton(pad, (SDL_GamepadButton)code)) {
                pressed |= 1u << code;
            }
        }
        // Psyz exposes the triggers as the following two gamepad input codes.
        if (SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 8000) {
            pressed |= 1u << SDL_GAMEPAD_BUTTON_COUNT;
        }
        if (SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 8000) {
            pressed |= 1u << (SDL_GAMEPAD_BUTTON_COUNT + 1);
        }
    }
    SDL_free(ids);
    return pressed;
}
#endif

#include "pad_motion.h" // Pad_Motion: the tilt and the shake of the pad

// The HUD hearts liquid (5F60C.c) follows the tilt of the first pad with an
// accelerometer and foams when it shakes; both 0 without one.
static s32 g_PadShake; // from the last Port_PadTilt call

s32 Port_PadTilt(void) { return Pad_Motion(&g_PadShake); }

s32 Port_PadShake(void) { return g_PadShake; }

// The sticks: psyz maps them to no PS button. The left stick works as the
// D-pad everywhere (stick_dpad), the right stick moves the view (WideCamera
// in src/dra/5087C.c). Of several pads, the one whose stick is out the most
// counts.
static void ReadStick(int right, int* x, int* y) {
    if (Bench_Running()) {
        *x = *y = 0;
        return;
    }
#ifdef __SWITCH__
    *x = switch_sticks[right][0];
    *y = switch_sticks[right][1];
#else
    static int logged[2], seen = -1;
    int n = 0, i, ax, ay, best = 0;
    SDL_Gamepad* from = NULL;
    *x = *y = 0;
    if (Psyz_ControllerBlocked()) {
        return;
    }
    SDL_JoystickID* ids = SDL_GetGamepads(&n);
    if (n != seen) { // what the owner's sotn.log shows about the pads
        seen = n;
        fprintf(stderr, "[stick] %d gamepad(s) for the stick\n", n);
    }
    for (i = 0; ids && i < n; i++) {
        SDL_Gamepad* g = SDL_GetGamepadFromID(ids[i]);
        if (!g) {
            continue;
        }
        ax = SDL_GetGamepadAxis(
            g, right ? SDL_GAMEPAD_AXIS_RIGHTX : SDL_GAMEPAD_AXIS_LEFTX);
        ay = SDL_GetGamepadAxis(
            g, right ? SDL_GAMEPAD_AXIS_RIGHTY : SDL_GAMEPAD_AXIS_LEFTY);
        if (abs(ax) + abs(ay) > best) {
            best = abs(ax) + abs(ay);
            *x = ax;
            *y = ay;
            from = g;
        }
    }
    SDL_free(ids);
    if (!logged[right] && best > 12000) {
        logged[right] = 1;
        fprintf(stderr, "[stick] %s stick x %d y %d on '%s'\n",
                right ? "right" : "left", *x, *y, SDL_GetGamepadName(from));
    }
#endif
}

// The left stick as D-pad bits (Wide_StickDirs: dead zone stick_dead,
// 8 directions, hysteresis).
static u16 StickDirs(void) {
    static int held;
    int x, y, d;
    if (!g_StickDpad) {
        return 0;
    }
    ReadStick(0, &x, &y);
    held = d = Wide_StickDirs(x, y, g_StickDead * 32767 / 100, held);
    return (d & WIDE_STICK_L ? PAD_LEFT : 0) |
           (d & WIDE_STICK_R ? PAD_RIGHT : 0) |
           (d & WIDE_STICK_U ? PAD_UP : 0) | (d & WIDE_STICK_D ? PAD_DOWN : 0);
}

void PortMenu_RightStick(int* x, int* y) { ReadStick(1, x, y); }

FullMapView g_FullMapView = {.scale = FULL_MAP_ONE};

// x, y: the pointer in display pixels, x < 0: none
static void ZoomFullMap(int direction, int x, int y) {
    int previousScale = g_FullMapView.scale;
    if (CastleView_On()) {
        CastleView_Zoom(direction, x, y);
        return;
    }
    FullMap_Zoom(&g_FullMapView, direction);
    if (g_FullMapView.scale == previousScale) {
        return;
    }
    if (g_WarpMapCursor[0]) {
        FullMap_FollowRoom(
            &g_FullMapView, g_WarpMapCursor[1], g_WarpMapCursor[2]);
    } else {
        MapHints_Follow();
    }
}

void FullMap_Input(void) {
    static int held, wait; // the right stick zoom
    static bool click;     // R3 went down alone
    int x, y;
    if (is_open || MapHints_Busy()) {
        click = false;
        return;
    }
    u16 shoulders = g_pads[0].pressed & (PAD_L2 | PAD_R2);
    if (g_pads[0].tapped & shoulders) {
        if (shoulders == PAD_L2) {
            ZoomFullMap(-1, -1, 0);
        } else if (shoulders == PAD_R2) {
            ZoomFullMap(1, -1, 0);
        }
    }
    // the right stick zooms in the same steps: one as it passes half its way,
    // then one each 12 frames; it lets go a bit lower, so it does not stutter
    ReadStick(1, &x, &y);
    const int dir = abs(y) > (held ? 12000 : 16000) ? (y < 0 ? 1 : -1) : 0;
    if (dir && (dir != held || ++wait >= 12)) {
        ZoomFullMap(dir, -1, 0);
        wait = 0;
    }
    held = dir;
    // R3 alone, on release: with L3 it opens this menu, with L1 it rewinds
    if (g_pads[0].pressed & (PAD_L3 | PAD_L1)) {
        click = false;
    } else if (g_pads[0].tapped & PAD_R3) {
        click = true;
    } else if (click && !(g_pads[0].pressed & PAD_R3)) {
        click = false;
        if (g_pads[0].previous & PAD_R3) { // not let go after the map closed
            CastleView_ToggleOld();
        }
    }
    ReadStick(0, &x, &y);
    if (abs(x) < 8000) {
        x = 0;
    }
    if (abs(y) < 8000) {
        y = 0;
    }
    if (CastleView_On()) { // the stick moves the view over the painted map
        CastleView_PanFrame(-(x / 7000), -(y / 7000));
    } else {
        FullMap_Pan(&g_FullMapView, x / 7000, y / 7000);
    }
}

// the pad bits of the bottom button, as bound; cross with none (keyboard)
u16 PortMenu_SouthPad(void) {
    u16 bits = 0;
    for (int b = 0; b < PSYZ_PAD_BUTTONS; b++) {
        if (Psyz_PadsMap(PSYZ_INPUT_GAMEPAD, b, PSYZ_INPUT_QUERY) ==
            SDL_GAMEPAD_BUTTON_SOUTH) {
            bits |= 1 << b;
        }
    }
    return bits ? bits : PAD_CROSS;
}

static u16 MenuButtons(u16 pressed, int open) {
    enum { EAST, SOUTH, NORTH };
    static const SDL_GamepadButton btn[] = {SDL_GAMEPAD_BUTTON_EAST,
                                            SDL_GAMEPAD_BUTTON_SOUTH,
                                            SDL_GAMEPAD_BUTTON_NORTH};
    static int down[LEN(btn)];
    static u16 as[LEN(btn)]; // the PS button a held one gives, 0: as mapped
    extern int g_EquipPadGate; // MenuHandle describes the current pause page
    int menu = open || MoveList_Active() || g_GameState == Game_Title ||
               g_GameState == Game_MainMenu ||
               (g_GameState == Game_Play && g_GameEngineStep == Engine_Menu) ||
               menu_pad > 0;
    extern int g_ButtonScreen; // there a button is itself, as in the game
    if (!open && g_GameState == Game_Play &&
        g_GameEngineStep == Engine_Menu && g_ButtonScreen) {
        menu = 0;
    }
    int mode = PortMenu_ConfirmMode(), i, b;
    u16 clear = 0, add = 0, give[LEN(btn)] = {0};
    if (mode == MENU_CONFIRM_EAST) {
        give[EAST] = PAD_CROSS;
        give[SOUTH] = PAD_TRIANGLE;
    } else if (mode == MENU_CONFIRM_SOUTH) {
        give[EAST] = PAD_TRIANGLE;
        give[SOUTH] = PAD_CROSS;
    }
    if (g_EquipPadGate > 0) {
        if (mode != MENU_CONFIRM_AUTO && !open && g_GameState == Game_Play &&
            g_GameEngineStep == Engine_Menu) {
            give[NORTH] = PAD_CIRCLE;
        }
        g_EquipPadGate--;
    }
    if (menu_pad > 0) {
        menu_pad--;
    }
    for (i = 0; i < LEN(btn); i++) {
        if (!(gamepad_buttons & (1u << btn[i]))) {
            down[i] = 0;
            continue;
        }
        if (!down[i]) {
            down[i] = 1;
            as[i] = menu ? give[i] : 0;
            if (i != NORTH && g_LogSync) {
                fprintf(stderr, "[pad] %s button: %s\n",
                        i == SOUTH ? "bottom" : "right",
                        as[i] == PAD_CROSS      ? "ok (cross)"
                        : as[i] == PAD_TRIANGLE ? "back (triangle)"
                                                : "as mapped");
            }
        }
        if (i == NORTH) {
            add |= as[i]; // Equip has a physical sort button even if unbound.
        }
        for (b = 0; as[i] && b < PSYZ_PAD_BUTTONS; b++) {
            if (Psyz_PadsMap(PSYZ_INPUT_GAMEPAD, b, PSYZ_INPUT_QUERY) ==
                (int)btn[i]) {
                clear |= 1 << b;
                add |= as[i];
                if (as[i] == PAD_CROSS && g_GameState == Game_Title && !open) {
                    add |= PAD_START;
                }
            }
        }
    }
    Replay_RecordMenuButtons(clear, add);
    return (pressed & ~clear) | add;
}

// pointer gestures
static int pt_n, pt_x[2], pt_y[2], pt_sx, pt_sy, pt_moved, pt_mini;

static int keys_only; // the key screen alone, opened by the title screen

// The sound and vibration test page (docs/HWTEST.md): 8 slots, 4 positions
// a side. The left D-pad is the left side, the right face buttons by
// position the right side: up = north (X), left = west (Y), down = south
// (B), right = east (A). Read from the physical gamepad buttons, so no
// binding, menu_confirm swap or stick moves a slot.
enum { HW_SOUND, HW_VIBRATION };
static int hw_mode, hw_level = 1, hw_row;
static unsigned hw_prev; // the gamepad buttons of the last frame
static int hw_slot = -1, hw_side; // the last sound slot and its side
static const struct {
    int dpad, face, signal, ms;
    const char *dpad_name, *face_name, *sound, *vibration;
} hw_slots[4] = {
    {SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_NORTH, PSYZ_TEST_TONE_1K,
     500, "Up", "North [X]", "1 kHz  0.5 s", "Low 160 Hz 1 s"},
    {SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_WEST, PSYZ_TEST_TONE_100,
     500, "Left", "West [Y]", "100 Hz 0.5 s", "High 320 Hz 1 s"},
    {SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_BUTTON_SOUTH, PSYZ_TEST_NOISE,
     500, "Down", "South [B]", "Noise  0.5 s", "3 taps 60 ms"},
    {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_EAST, PSYZ_TEST_SWEEP,
     1000, "Right", "East [A]", "Sweep  1 s", "Ramp 1.5 s"},
};
static const int hw_db[HWTEST_LEVELS] = {-24, -12, -3};

static void HwTestOpen(int row) {
    hw_row = row;
    hw_prev = ~0u; // a button held from the menu is no press
    hw_slot = -1;
    page = PAGE_HWTEST;
    g_HwTestOpen = 1; // no game rumble (haptic.c)
    // "last sent" shows only this page's values
    memset(g_HapticDebug.sent, 0, sizeof(g_HapticDebug.sent));
    memset(g_HapticDebug.sent_side, 0, sizeof(g_HapticDebug.sent_side));
}

static void HwTestClose(void) {
    Psyz_AudioTest(0, 0, 0, 0);
    Haptic_HwTestStart(HAPTIC_BOTH, -1, 0);
    g_HwTestOpen = 0;
    Haptic_Stop();
    page = PAGE_MAIN;
    sel = hw_row;
}

static void Close(void) {
    if (page == PAGE_HWTEST) {
        HwTestClose();
    } else if (page == PAGE_SHADER) {
        ShaderPageClose();
    }
    is_open = 0;
    keys_only = 0;
    wait_release = 1;
    exit_armed = NO_ROW;
#ifndef __SWITCH__
    dev_map = 0; // the next map opens plain unless F2 or its row opens it
#endif
}

// sotn.ini first, then the same quit as the window close: psyz ends the
// process at the next event poll (Switch: back to hbmenu)
static void Quit(void) {
    SDL_Event e;
    fprintf(stderr, "[menu] exit\n");
    PortIni_Save();
    fflush(stderr);
    SDL_zero(e);
    e.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&e);
}

// Restart: the same program with the same arguments, then the quit above.
// Switch: no new process; the loader (hbloader) starts the NRO again after
// this one ends (libnx envSetNextLoad, switch_nx.c).
extern int g_ArgC;
extern char** g_ArgV;
static void Message(const char* s);
// g_ArgV: the arguments as the user gave them (main.c saves them before
// Win_Init adds --disk and --ini). The new process waits for this one to end
// (SOTN_RESTART_PID: win.c waits for the log file, main.c for the pid); Quit
// then saves sotn.ini. If it cannot start, the menu stays open and says so.
// ponytail: an argument with a quote inside is not escaped on Windows
static int Restart(void) {
#ifdef __SWITCH__
    if (SwitchNx_Relaunch(g_ArgC, g_ArgV)) {
        Message("could not restart");
        return 0;
    }
    fprintf(stderr, "[menu] restart\n");
#elif defined(__ANDROID__)
    // ponytail: no new process on Android; save, close, the player reopens
    fprintf(stderr, "[menu] restart: close\n");
#else
    char** av = calloc(g_ArgC + 1, sizeof(char*));
    char pid[16];
    int i, rc;
    if (!av || g_ArgC < 1) {
        Message("could not restart");
        return 0;
    }
    for (i = 0; i < g_ArgC; i++) {
        av[i] = g_ArgV[i];
#ifdef _WIN32
        if (strchr(av[i], ' ')) { // the C runtime does not quote
            av[i] = malloc(strlen(g_ArgV[i]) + 3);
            sprintf(av[i], "\"%s\"", g_ArgV[i]);
        }
#endif
    }
    fprintf(stderr, "[menu] restart\n");
#ifdef _WIN32
    snprintf(pid, sizeof(pid), "%d", _getpid());
    _putenv_s("SOTN_RESTART_PID", pid);
    rc = _spawnv(_P_NOWAIT, _pgmptr, (const char* const*)av) == -1;
#else
    {
        pid_t p;
        snprintf(pid, sizeof(pid), "%d", (int)getpid());
        setenv("SOTN_RESTART_PID", pid, 1);
        rc = posix_spawn(&p, "/proc/self/exe", NULL, NULL, av, environ);
    }
#endif
    free(av); // the spawn copied the arguments
    if (rc) {
        Message("could not restart");
        return 0;
    }
#endif
    Quit();
    return 1;
}

int PortMenu_IsOpen(void) { return is_open; }

// The gamepad buttons held at the last ReadPads, one bit per
// SDL_GamepadButton (src/pc/rewind.c: L + R3)
unsigned PortMenu_GamepadButtons(void) { return gamepad_buttons; }

void PortMenu_PollGamepad(void) {
    if (Replay_IsPlaying()) {
        gamepad_buttons = 0;
        raw_gamepad_buttons = 0;
        return;
    }
#ifdef __SWITCH__
    gamepad_buttons = SwitchNx_Pad(
        switch_sticks, g_InputOverlay ? &raw_gamepad_buttons : NULL);
#else
    const bool blocked = Psyz_ControllerBlocked();
    raw_gamepad_buttons = !blocked || g_InputOverlay ? GamepadButtons() : 0;
    gamepad_buttons = blocked ? 0 : raw_gamepad_buttons;
#endif
}

// Once a frame from the main loop (42398.c), before UpdateGame. While the
// menu is open in normal play the game stands still: the loop skips
// UpdateGame, the sound commands, the palette steps and the play clock. SFX
// fade out and stand still; the music goes on, with its loop timers (C224,
// room_music.c). A voice line or a jingle stops too: the audio device pauses,
// and the XA length timer D_8013AEF4 (vsyncs) moves by the frozen vsyncs, so
// it does not end early. The title, the pause menu, the map and the loads
// draw from UpdateGame and wait for input already: no freeze there. Every way
// the menu closes ends the freeze on the next frame.
// psyz pauses the device in the background and resumes it on return only if
// it played before (sdl3_common.h): open, it stays paused until the close.
// ponytail: a close while in the background would resume the audio there; the
// menu closes only by input, which the background does not get
extern s32 D_8013AEF4;
int Psyz_AudioIsPaused(void);
int PortMenu_Freeze(void) {
    static int frozen, vsync0, was_paused, voice;
    PerfLog_Mark(PERF_TAIL); // the top of the main loop (src/dra/42398.c)
    int on = is_open && g_GameState == Game_Play &&
             g_GameEngineStep == Engine_Normal;
    if (on != frozen) {
        if (on) {
            vsync0 = VSync(-1);
            // a queued line too: FrozenTick would start it under the menu
            voice = RoomMusic_VoiceHeld();
            if (voice) {
                was_paused = Psyz_AudioIsPaused();
                Psyz_AudioPause();
            } else {
                Psyz_SpuSetHold(1);
            }
        } else if (voice) {
            D_8013AEF4 += VSync(-1) - vsync0;
            if (!was_paused) {
                Psyz_AudioUnpause();
            }
        } else {
            Psyz_SpuSetHold(0);
        }
        fprintf(stderr,
                "[menu] freeze %s at vsync %d (%d frozen), clock "
                "%d:%02d:%02d.%02d, player %d,%d\n",
                on ? "on" : "off", VSync(-1), on ? 0 : VSync(-1) - vsync0,
                g_Status.timerHours, g_Status.timerMinutes,
                g_Status.timerSeconds, g_Status.timerFrames,
                PLAYER.posX.i.hi, PLAYER.posY.i.hi);
        frozen = on;
    }
    if (on && !voice) {
        RoomMusic_FrozenTick();
    }
    return on;
}

static void Message(const char* s) {
    snprintf(msg, sizeof(msg), "%s", s);
    msg[0] -= msg[0] >= 'a' && msg[0] <= 'z' ? 32 : 0;
    msg_word = -1;
    msg_timer = 150;
}

// uk words of the reasons Cheat_WarpRefusal and the warp code give (cheats.c)
static const struct {
    const char* en;
    int word;
} why_words[] = {{"start or load a game first", P_W_NOGAME_MSG},
                 {"the game is busy", P_W_BUSY},
                 {"close the map first", P_W_CLOSE_MAP},
                 {"close the pause menu first", P_W_CLOSE_PAUSE},
                 {"you are dead", P_W_DEAD},
                 {"not in the prologue", P_W_PROLOGUE},
                 {"pick another room", P_W_OTHER_ROOM},
                 {"that stage is not installed", P_W_STAGE_MISSING},
                 {"already playing this hero", P_W_SAME_HERO},
                 {"no such room", P_W_NO_ROOM},
                 {"not in a boss fight", P_W_NO_BOSS_WARP},
                 {"not while a replay runs", P_W_NO_REPLAY_WARP}};

static void MessageWhy(const char* why) {
    int i;
    Message(why);
    for (i = 0; i < LEN(why_words); i++) {
        if (!strcmp(why, why_words[i].en)) {
            msg_word = why_words[i].word;
        }
    }
}

// ---- the overlay space ------------------------------------------------------
// The port overlay (this menu, its map, the debug and SOUND/RUMBLE panels)
// is drawn over the final display in a space of its own
// (Psyz_VideoSetLateScreen), never in the game frame: the frame size (256,
// 384 or 512 columns), its canvas, the 4:3 or wide view, the game scale and
// the internal resolution do not move it. A unit is ov_s display pixels, an
// integer from the display size alone (720 rows: 3, 1080: 5, as the stage
// at its default scale). The layout frame is OV_W x OV_H units, the stage
// frame the menu was made for, centred on the display; the units around it
// (ViewRect) are the rest of the display.
#define OV_W 256
#define OV_H 240
static int ov_s = 1, ov_x, ov_y, ov_dw = OV_W, ov_dh = OV_H;
// The teleport map pages draw in map pixels: map_k display pixels each, map_m
// of them a unit, so a map texel is a whole number of them. A tile's x and y
// are signed 11 bits: its origin moves to the display centre (map_cx, map_cy)
// and map_k grows on a display over 2046 pixels.
static int map_k = 1, map_m = 1, map_cx, map_cy;

static void MapSpace(void) {
    map_k = 1;
    while (map_k < ov_s &&
           (ov_s % map_k || MAX(ov_dw, ov_dh) / map_k > 2046)) {
        map_k++;
    }
    map_m = ov_s / map_k;
    map_cx = (ov_dw / 2 - ov_x) / map_k;
    map_cy = (ov_dh / 2 - ov_y) / map_k;
}

static void OverlaySpace(void) {
    PsyzSize d = Psyz_VideoGetDisplaySize();
    ov_dw = MAX(d.w, OV_W);
    ov_dh = MAX(d.h, OV_H);
    ov_s = MAX(1, MIN((ov_dh + OV_H / 2) / OV_H, ov_dw / OV_W));
    ov_x = (ov_dw - OV_W * ov_s) / 2; // unit (0, 0) in display pixels
    ov_y = (ov_dh - OV_H * ov_s) / 2;
    MapSpace();
}

// a display pixel (window or touch) to overlay units
static void OvPoint(int sx, int sy, int* x, int* y) {
    *x = (int)floorf((float)(sx - ov_x) / ov_s);
    *y = (int)floorf((float)(sy - ov_y) / ov_s);
}

static int FbW(void) { return OV_W; }
static int FbH(void) { return OV_H; }

// ---- map maths --------------------------------------------------------------

// the painted castle map (castle_view.c) covers the display
static bool PaintedMap(void) {
    return CastleView_On() && g_GameState == Game_Play &&
           g_GameEngineStep == Engine_Map;
}

// The display in overlay units (whole units only), rows within the stage
// clip rows 20..226 (func_800E34DC) of the layout frame.
static void ViewRect(int* x0, int* y0, int* x1, int* y1) {
    *x0 = -(ov_x / ov_s);
    *x1 = (ov_dw - ov_x) / ov_s;
    *y0 = -(ov_y / ov_s);
    *y1 = (ov_dh - ov_y) / ov_s;
    if (!PaintedMap() || is_open) {
        *y0 = MAX(20, *y0);
        *y1 = MIN(226, *y1);
    }
}

// the first map pixel of a cell (drawing), and the first unit inside it (input)
static int PxX(int cx) { return FullMap_Floor(ox16 + cx * zoom16, 16); }
static int PxY(int cy) { return FullMap_Floor(oy16 + cy * zoom16, 16); }
static int CellX(int cx) { return -FullMap_Floor(-PxX(cx), map_m); }
static int CellY(int cy) { return -FullMap_Floor(-PxY(cy), map_m); }

// The cell under frame pixel p, of cells s/16 px from origin o16 (1/16 px):
// the exact inverse of the drawing, cell c covers pixels (o16 + c s) >> 4 up
// to the next cell's first one, also left of or above the origin.
static int CellAt(int p, int o16, int s) {
    int a = ((p + 1) << 4) - 1 - o16;
    return a >= 0 ? a / s : -((s - 1 - a) / s);
}

// the top of the hint lines under the map (DrawMap sets it each frame)
static int map_bottom = 226 - LINE_H;

// move the map by (dx16, dy16); the stick's cross moves with it, so the
// room under it stays selected
static void Pan(int dx16, int dy16) {
    ox16 += dx16 * map_m;
    oy16 += dy16 * map_m;
    if (free_on) {
        free_x16 += dx16;
        free_y16 += dy16;
    }
}

static void KeepCursorVisible(void) {
    int x0, y0, x1, y1;
    ViewRect(&x0, &y0, &x1, &y1);
    y0 += 2 * LINE_H; // the text lines on top
    y1 = map_bottom;  // the hint lines at the bottom
    if (CellX(cur_x) < x0) {
        Pan((x0 - CellX(cur_x)) << 4, 0);
    }
    if (CellX(cur_x + 1) > x1) {
        Pan(-((CellX(cur_x + 1) - x1) << 4), 0);
    }
    if (CellY(cur_y) < y0) {
        Pan(0, (y0 - CellY(cur_y)) << 4);
    }
    if (CellY(cur_y + 1) > y1) {
        Pan(0, -((CellY(cur_y + 1) - y1) << 4));
    }
}

// zoom about the frame point (fx, fy); the stick's cross keeps its map point
enum { CASTLE_ZOOM_STEP = 4 * 16 }; // four source texels per cell

static void Zoom(int direction, int fx, int fy) {
    int nz = FullMap_ClampInt(zoom16 + direction * CASTLE_ZOOM_STEP,
                              CASTLE_ZOOM_STEP, ZOOM_MAX * map_m);
    int x = fx * 16 * map_m, y = fy * 16 * map_m;
    ox16 = x - (int)((long long)(x - ox16) * nz / zoom16);
    oy16 = y - (int)((long long)(y - oy16) * nz / zoom16);
    if (free_on) {
        free_x16 = (fx << 4) +
                   (int)((long long)(free_x16 - (fx << 4)) * nz / zoom16);
        free_y16 = (fy << 4) +
                   (int)((long long)(free_y16 - (fy << 4)) * nz / zoom16);
    }
    zoom16 = nz;
}

static int Area(const struct CastleRoom* r) {
    return (r->right - r->left + 1) * (r->bottom - r->top + 1);
}

// The game's map of both castles as the game paints an explored cell
// (func_800F1B08, 5087C.c): each cell whose centre texel is not blank (as
// the 100% MAP cheat, RevealMap) writes its 5x5 texels of the blueprint
// where nothing is yet, room colour 2 as 1, a blank texel as the wall
// line 14. The inverted castle is the same with its cavern cells
// (repaintMapTilesOnCastleBlueprint), turned 180 degrees. The Saturn
// gardens are in the blueprint at their real cells (sotn.c), as the game
// map draws them. A rect of g_CastleRooms is the bounding box of a room,
// so rects overlap: an inked cell belongs to the smallest rect over it.
static void BuildMaps(void) {
    const u8* bp = (const u8*)CASTLE_MAP_PTR;
    RECT clut = {0, 0xFC, 16, 1}; // g_ClutIds[0x1C0], the map's (624DC.c)
    u16 pal[16];
    int h, bx, by, i, j, x, y, c, best;
    u8* p;
    map_built = 1;
    memset(map_px, 0, sizeof(map_px));
    for (h = 0; h < 2; h++) {
        repaintMapTilesOnCastleBlueprint(h ? STAGE_INVERTEDCASTLE_FLAG : 0);
        for (by = 0; by < 64; by++) {
            for (bx = 0; bx < 64; bx++) {
                if (!(bp[(by * 4 + 2) * WIDTH_OF_MAP_ROW_IN_BYTES + bx * 2 + 1] &
                      15)) {
                    continue;
                }
                for (j = 0; j < 5; j++) {
                    for (i = 0; i < 5; i++) {
                        x = bx * 4 + i;
                        y = by * 4 + j;
                        if (x > 255 || y > 255) {
                            continue;
                        }
                        p = h ? &map_px[1][255 - y][255 - x] : &map_px[0][y][x];
                        c = bp[y * WIDTH_OF_MAP_ROW_IN_BYTES + x / 2] >>
                                (x & 1 ? 4 : 0) & 15;
                        if (!*p) {
                            *p = c == 2 ? 1 : c ? c : 14;
                        }
                    }
                }
            }
        }
    }
    repaintMapTilesOnCastleBlueprint(g_StageId & STAGE_INVERTEDCASTLE_FLAG);
    // ponytail: smallest rect wins; a per-room cell mask from the tilemaps if
    // a room is ever picked wrong
    for (h = 0; h < 2; h++) {
        for (y = 0; y < 64; y++) {
            for (x = 0; x < 64; x++) {
                cell_own[h][y][x] = best = -1;
                if (!map_px[h][y * 4 + 2][x * 4 + 2]) {
                    continue;
                }
                for (i = 0; i < g_CastleRoomCount; i++) {
                    const struct CastleRoom* r = &g_CastleRooms[i];
                    if (((r->stage >> 5) & 1) == h && x >= r->left &&
                        x <= r->right && y >= r->top && y <= r->bottom &&
                        (best < 0 || Area(r) < best)) {
                        best = Area(r);
                        cell_own[h][y][x] = i;
                    }
                }
            }
        }
    }
    StoreImage(&clut, (u_long*)pal);
    DrawSync(0);
    for (i = 0; i < 16; i++) {
        map_rgb[i][0] = (pal[i] & 31) << 3;
        map_rgb[i][1] = (pal[i] >> 5 & 31) << 3;
        map_rgb[i][2] = (pal[i] >> 10 & 31) << 3;
    }
    fprintf(stderr,
            "[menu] map colours 1:%02X%02X%02X 14:%02X%02X%02X "
            "4:%02X%02X%02X 5:%02X%02X%02X\n",
            map_rgb[1][0], map_rgb[1][1], map_rgb[1][2], map_rgb[14][0],
            map_rgb[14][1], map_rgb[14][2], map_rgb[4][0], map_rgb[4][1],
            map_rgb[4][2], map_rgb[5][0], map_rgb[5][1], map_rgb[5][2]);
}

// room r has cell (cx, cy): inked, inside its rect, and no smaller rect is
// over it (rects of one size there share it: CHOOSE picks)
static int Owns(const struct CastleRoom* r, int cx, int cy) {
    int o;
    if (cx < r->left || cx > r->right || cy < r->top || cy > r->bottom) {
        return 0;
    }
    o = cell_own[(r->stage >> 5) & 1][cy][cx];
    return o >= 0 && Area(&g_CastleRooms[o]) == Area(r);
}

// map_fit: the next DrawMap fits the castle's rooms into the map area (it
// knows the hint lines) and keeps the cursor in it
static int map_fit;
static void FitCastle(int x0, int y0, int x1, int y1) {
    int i, l = 63, t = 63, r = 0, b = 0;
    for (i = 0; i < g_CastleRoomCount; i++) {
        const struct CastleRoom* rm = &g_CastleRooms[i];
        if ((rm->stage & 0x20) == castle) {
            l = MIN(l, rm->left);
            t = MIN(t, rm->top);
            r = MAX(r, rm->right);
            b = MAX(b, rm->bottom);
        }
    }
    if (r < l) {
        l = t = 0;
        r = b = 63;
    }
    int texels = MIN((x1 - x0 - 8) * map_m / (4 * (r - l + 1)),
                     (y1 - y0 - 4) * map_m / (4 * (b - t + 1)));
    zoom16 = MAX(1, texels) * CASTLE_ZOOM_STEP;
    ox16 = (x0 + x1) * 8 * map_m - (l + r + 1) * zoom16 / 2;
    oy16 = (y0 + y1) * 8 * map_m - (t + b + 1) * zoom16 / 2;
    KeepCursorVisible();
}

static void FindOwners(int cx, int cy) {
    const struct CastleRoom* r;
    int i;
    n_owners = 0;
    for (i = 0; i < g_CastleRoomCount && n_owners < MAX_OWNERS; i++) {
        r = &g_CastleRooms[i];
        if ((r->stage & 0x20) == castle && Owns(r, cx, cy)) {
            owners[n_owners++] = r;
        }
    }
}

static void Go(const struct CastleRoom* r) {
    const char* why = NULL;
#ifndef __SWITCH__
    if (dev_map) {
        why = DevRefuse();
    }
#endif
    if (!why) {
        why = Cheat_Warp(r->stage, r->room, cur_x, cur_y);
    }
    if (why) {
        MessageWhy(why);
        page = PAGE_MAP;
    } else {
        if (DEV_MAP) {
            Cheat_WarpStand(); // on a floor of the room, not in a hover
        }
        Close();
    }
}

static int IsHero(const struct CastleRoom* rm);

static void Teleport(void) {
    FindOwners(cur_x, cur_y);
    if (n_owners == 0) {
        MessageWhy("pick another room");
    } else if (n_owners == 1) {
        Go(owners[0]);
    } else { // the hero's room preselected when it is one of them
        page = PAGE_CHOOSE;
        for (sel = n_owners - 1; sel > 0 && !IsHero(owners[sel]); sel--) {
        }
    }
}

static void SwitchCastle(void) {
    castle ^= 0x20;
    free_on = 0;
    cur_x = 63 - cur_x;
    cur_y = 63 - cur_y;
    map_fit = 1;
    fprintf(stderr, "[cheat] map: castle %s\n", castle ? "inverted" : "normal");
}

static void OpenMap(void) {
    page = PAGE_MAP;
    free_on = 0;
    if (!map_built) {
        BuildMaps();
    }
    if (!map_ready || castle != (g_StageId & 0x20)) {
        castle = g_StageId & 0x20;
        cur_x = D_8009791C.x & 63;
        cur_y = D_8009791C.y & 63;
        map_fit = 1;
        map_ready = 1;
    }
    if (g_CastleRoomCount == 0) {
        Message("no castle map in this build");
    }
}

static void OpenList(int boss) {
    int castle_bit, i, j, id;
    if (!map_built) {
        BuildMaps();
    }
    n_items = 0;
    list_boss = boss;
    list_stage = -1;
    page = PAGE_LIST;
    mark_cx = -1;
    mini_user = 0; // the mini map fits the view again
    if (boss) {
        for (i = 0; i < g_CheatBossCount && n_items < LEN(items); i++) {
            items[n_items++] = ITEM_BOSS + i;
        }
        sel = boss_sel < n_items ? boss_sel : 0;
        return;
    }
    items[n_items++] = ITEM_MAP;
    items[n_items++] = ITEM_BOSSES;
    if (!map_ready) { // the castle of the stage we are in
        castle = g_StageId & 0x20;
    }
    // only the stages of the castle in use (normal or inverted, never both)
    castle_bit = castle;
    for (i = 0; i < g_CastleStageCount && n_items < LEN(items); i++) {
        id = g_CastleStages[i].id;
        for (j = 0; j < g_CastleRoomCount && g_CastleRooms[j].stage != id;
             j++) {
        }
        // BO4 has rooms but no area: it is in the boss list
        if ((id & 0x20) == castle_bit && j < g_CastleRoomCount &&
            *Castle_ZoneName(id)) {
            items[n_items++] = id;
        }
    }
    sel = place_sel < n_items ? place_sel : 0;
}

// the room list of an area: "ROOM 3  2x1" lines, the hero's room selected
static void OpenRooms(int stage) {
    const struct CastleRoom* r;
    int i;
    n_items = 0;
    list_boss = 0;
    list_stage = stage;
    page = PAGE_LIST;
    mark_cx = -1;
    mini_user = 0;
    sel = 0;
    for (i = 0; i < g_CastleRoomCount && n_items < LEN(items); i++) {
        r = &g_CastleRooms[i];
        if (r->stage == stage) {
            if (g_LastRoom.active && r->stage == g_LastRoom.stage &&
                r->room == g_LastRoom.room) {
                sel = n_items;
            }
            items[n_items++] = ITEM_ROOM + i;
        }
    }
}

// the cell a room warp lands on: the lowest row, then the leftmost cell the
// room owns; else its first inked cell; else (left, bottom), as
// Cheat_WarpStart
static void RoomCell(const struct CastleRoom* r, int* cx, int* cy) {
    int x, y, c = (r->stage & 0x20) != 0;
    for (y = r->bottom; y >= r->top; y--) {
        for (x = r->left; x <= r->right; x++) {
            if (Owns(r, x, y)) {
                *cx = x;
                *cy = y;
                return;
            }
        }
    }
    for (y = r->bottom; y >= r->top; y--) {
        for (x = r->left; x <= r->right; x++) {
            if (cell_own[c][y][x] >= 0) {
                *cx = x;
                *cy = y;
                return;
            }
        }
    }
    *cx = r->left;
    *cy = r->bottom;
}

#ifndef __SWITCH__
// ---- the developer castle map (docs/CASTLEMAP.md) ---------------------------
static void LoadMenu(int force);
static void ReturnToPlace(void);

static int DevSat(void) {
#ifdef ENABLE_SATURN_STAGES
    return Saturn_Installed(); // the "_sat" modules load (stages/overlay.c)
#else
    return 0;
#endif
}

// The stage id that the rows of table module `label` describe now, or -1:
// not the module in use, or a stage with no room on the map (ST0, DRE, MAD
// have a name in g_CastleStages only). The answers are kept by the name of the
// module (DevBuildTint empties them: the Saturn files can change a run).
static struct {
    const char* label;
    int id;
} dev_stage[64];
static int dev_stage_n;

static int DevStage(const char* label) {
    int i, j, sat = DevSat(), id = -1;
    for (i = 0; i < dev_stage_n; i++) {
        if (!strcmp(dev_stage[i].label, label)) {
            return dev_stage[i].id;
        }
    }
    for (i = 0; i < g_CastleStageCount && id < 0; i++) {
        if (CastleMap_LabelIs(label, g_CastleStages[i].name, sat)) {
            for (j = 0; j < g_CastleRoomCount; j++) {
                if (g_CastleRooms[j].stage == g_CastleStages[i].id) {
                    id = g_CastleStages[i].id;
                    break;
                }
            }
            break;
        }
    }
    if (dev_stage_n < LEN(dev_stage)) {
        dev_stage[dev_stage_n].label = label; // a table literal
        dev_stage[dev_stage_n++].id = id;
    }
    return id;
}

// The developer map does not warp out of a boss stage (a boss overlay or
// Dracula's): the fight and its reward are in progress (Cheat_InBossStage, as
// the room reload). It does not warp while a replay records or plays: the
// warp changes the game with no logged pad. TELEPORT of the cheats still does.
static const char* DevRefuse(void) {
    return Replay_IsActive()      ? "not while a replay runs"
           : Cheat_InBossStage() ? "not in a boss fight"
                                 : NULL;
}

static int DevKind(const struct CastleRoom* r) {
    return CastleMap_Kind(
        Castle_StageName(r->stage), DevSat(), r->left, r->top);
}

// dev_tint: each cell in the colour of the stage of its room, a loading room
// grey. Once for each open: the tables do not change in a run.
static void DevBuildTint(void) {
    const struct CastleRoom* r;
    int i, x, y, v;
    memset(dev_tint, 0, sizeof(dev_tint));
    dev_stage_n = 0;
    for (i = 0; i < g_CastleRoomCount; i++) {
        r = &g_CastleRooms[i];
        v = 3 + (DevKind(r) == CM_LOADING ? CM_COLORS
                                          : CastleMap_ColorIndex(r->stage));
        for (y = r->top; y <= r->bottom && y < 64; y++) {
            for (x = r->left; x <= r->right && x < 64; x++) {
                if (Owns(r, x, y)) {
                    dev_tint[(r->stage >> 5) & 1][y][x] = v;
                }
            }
        }
    }
}

static void DevNote(const char* s) {
    snprintf(dev_note, sizeof(dev_note), "%s", s);
    dev_note_timer = 150;
    fprintf(stderr, "[devmap] %s\n", s);
}

static void ActCastleMap(int it) {
    (void)it;
    if (g_GameState == Game_Play) { // else grey, as TELEPORT
        dev_map = 1;
        dev_typing = 0;
        map_ready = 0; // on the player's room
        OpenMap();
        DevBuildTint();
    }
}

// F2: the map from the game, or from any page of the menu; again closes it
static void DevToggle(void) {
    if (is_open && page == PAGE_MAP && dev_map) {
        Close();
    } else if (g_GameState != Game_Play || drawn <= 0) {
        DevNote("Castle map: start or load a game first");
    } else if (!capture && exit_armed == NO_ROW && page != PAGE_HWTEST &&
               page != PAGE_SHADER) {
        if (!is_open) {
            LoadMenu(0);
            is_open = 1;
            ReturnToPlace();
        }
        ActCastleMap(0);
    }
}

// Enter on a typed room: "no1 10" is room 10 of NO1, the numbers of the
// hover line (the game's castle table)
static void DevGoto(void) {
    const struct CastleRoom* r = NULL;
    const char* why = "no such room";
    char name[8];
    int room, i, cx, cy;
    if (CastleMap_ParseGoto(dev_text, name, &room)) {
        for (i = 0; i < g_CastleRoomCount && !r; i++) {
            if (g_CastleRooms[i].room == room &&
                CastleMap_NameEq(
                    name, Castle_StageName(g_CastleRooms[i].stage))) {
                r = &g_CastleRooms[i];
            }
        }
    }
    if (r && !(why = DevRefuse())) {
        RoomCell(r, &cx, &cy);
        why = Cheat_Warp(r->stage, r->room, cx, cy);
    }
    fprintf(stderr, "[devmap] go \"%s\": %s\n", dev_text, why ? why : "ok");
    if (why) {
        MessageWhy(why);
    } else {
        Cheat_WarpStand();
        Close();
    }
}

// a key that no PS button uses (the Controls page can bind any key)
static int KeyFree(int sc) {
    int i;
    for (i = 0; i < PSYZ_PAD_BUTTONS; i++) {
        if (Psyz_PadsMap(PSYZ_INPUT_KEY, i, PSYZ_INPUT_QUERY) == sc) {
            return 0;
        }
    }
    return 1;
}

// The keys of the developer map, once a frame (PortMenu_Pad). F2: the map.
// F5: the room again, Shift+F5: with its stage. On the map: F1 the stage
// colours, F3 the overlays, Tab a typed room (letters, digits, space,
// Backspace, Enter goes, Tab leaves; Esc is the window's quit key). 1: the
// keyboard types, so its keys are no buttons this frame.
static int DevKeys(void) {
    static bool was[128];
    bool tap[128];
    int n, sc, any = 0;
    size_t len;
    const bool* k = SDL_GetKeyboardState(&n);
    const int on_map = is_open && page == PAGE_MAP && dev_map;
    if (!g_DevKeys || !k || n <= SDL_SCANCODE_RSHIFT || !SDL_GetKeyboardFocus()) {
        dev_typing = dev_wait = 0;
        return 0;
    }
    for (sc = 0; sc < 128; sc++) {
        tap[sc] = k[sc] && !was[sc];
        was[sc] = k[sc];
        any |= k[sc];
    }
    if (!on_map) {
        dev_typing = 0;
    }
    if (dev_typing) {
        len = strlen(dev_text);
        for (sc = SDL_SCANCODE_A; sc <= SDL_SCANCODE_SPACE; sc++) {
            const char c = CastleMap_ScanChar(sc);
            if (tap[sc] && c && len < sizeof(dev_text) - 1) {
                dev_text[len++] = c;
                dev_text[len] = 0;
            }
        }
        if (tap[SDL_SCANCODE_BACKSPACE]) {
            if (len) {
                dev_text[len - 1] = 0;
            } else {
                dev_typing = 0;
            }
        }
        if (tap[SDL_SCANCODE_RETURN]) {
            DevGoto();
            dev_typing = 0;
        } else if (tap[SDL_SCANCODE_TAB]) {
            dev_typing = 0;
        }
        dev_wait = 1;
        return 1;
    }
    if (dev_wait) { // Enter held after the room: no button press
        dev_wait = any;
        return 1;
    }
    if (tap[SDL_SCANCODE_F2] && KeyFree(SDL_SCANCODE_F2)) {
        DevToggle();
    }
    if (tap[SDL_SCANCODE_F5] && KeyFree(SDL_SCANCODE_F5) && !is_open &&
        g_GameState == Game_Play) {
        const int stage = k[SDL_SCANCODE_LSHIFT] || k[SDL_SCANCODE_RSHIFT];
        if (Replay_IsActive()) { // the reload changes the game with no logged pad
            DevNote("F5: not while a replay runs");
        } else if (stage && g_RoomStitch == 2) { // Auto never reloads the stage
            DevNote("Shift+F5: not with room_stitch Auto (2)");
        } else if (!(stage ? Cheat_ReloadLastStage() : Cheat_ReloadLastRoom())) {
            DevNote("F5: this room cannot load again now");
        }
    }
    if (on_map && tap[SDL_SCANCODE_F1] && KeyFree(SDL_SCANCODE_F1)) {
        dev_colors ^= 1;
    }
    if (on_map && tap[SDL_SCANCODE_F3] && KeyFree(SDL_SCANCODE_F3)) {
        dev_over = (dev_over + 1) & 3;
    }
    if (on_map && tap[SDL_SCANCODE_TAB] && KeyFree(SDL_SCANCODE_TAB)) {
        dev_typing = 1;
        dev_text[0] = 0;
        return 1;
    }
    return 0;
}
#endif

// the list line of a castle room: its stage, or a boss fought there
static int ItemHas(int it, const struct CastleRoom* rm) {
    if (it >= ITEM_ROOM) {
        return rm == &g_CastleRooms[it - ITEM_ROOM];
    }
    if (IS_BOSS(it)) {
        return rm->stage == g_CheatBosses[it - ITEM_BOSS].host &&
               rm->room == g_CheatBosses[it - ITEM_BOSS].host_room;
    }
    return it >= 0 && rm->stage == it;
}

// the first room at cell (cx, cy) of castle c of list item it (ITEM_ANY:
// of any stage with an area name), or NULL
static const struct CastleRoom* RoomAt(int cx, int cy, int c, int it) {
    const struct CastleRoom* r;
    int i;
    for (i = 0; i < g_CastleRoomCount; i++) {
        r = &g_CastleRooms[i];
        if ((r->stage & 0x20) == c && Owns(r, cx, cy) &&
            (it == ITEM_ANY ? *Castle_ZoneName(r->stage) != 0
                            : ItemHas(it, r))) {
            return r;
        }
    }
    return NULL;
}

// the first list line with a room at cell (cx, cy) of castle c, or -1
static int ItemAt(int cx, int cy, int c) {
    int k;
    for (k = 0; k < n_items; k++) {
        if (RoomAt(cx, cy, c, items[k])) {
            return k;
        }
    }
    return -1;
}

// the g_CheatBosses index fought at cell (cx, cy) of castle c, or -1
static int BossAt(int cx, int cy, int c) {
    int b;
    for (b = 0; b < g_CheatBossCount; b++) {
        if (RoomAt(cx, cy, c, ITEM_BOSS + b)) {
            return b;
        }
    }
    return -1;
}

// the mini map of the list page: cell (0, 0) at (mini_ox, mini_oy) in 1/16
// px, mini_s 1/16 px a cell, inside the frame rect mini_x0..mini_x1
static int mini_ox, mini_oy, mini_s, mini_castle;
static int mini_x0, mini_y0, mini_x1, mini_y1;

static int InMini(int x, int y) {
    return mini_s && x >= mini_x0 && x < mini_x1 && y >= mini_y0 &&
           y < mini_y1;
}

// the wheel over the mini map: zoom about frame point (x, y), from half the
// fit size to 16 px a cell
static void MiniZoom(int dir, int x, int y) {
    int ns = dir > 0 ? mini_s * 5 / 4 + 1 : mini_s * 4 / 5;
    ns = MAX(ns, mini_fit / 2);
    ns = MIN(ns, ZOOM_MAX);
    if (!mini_s || ns == mini_s) {
        return;
    }
    mini_ox = (x << 4) - (int)((long long)((x << 4) - mini_ox) * ns / mini_s);
    mini_oy = (y << 4) - (int)((long long)((y << 4) - mini_oy) * ns / mini_s);
    mini_s = ns;
    mini_user = 1;
    fprintf(stderr, "[menu] mini map zoom %d at %d,%d (fit %d)\n", mini_s, x,
            y, mini_fit);
}

// a pointer at frame (x, y) over the mini map selects the line of the room
// there and marks the cell; returns 1 inside the mini map
static int MiniPick(int x, int y) {
    int k;
    mark_cx = mark_cy = -1;
    if (!InMini(x, y) || CellAt(x, mini_ox, mini_s) < 0 ||
        CellAt(y, mini_oy, mini_s) < 0) {
        return 0;
    }
    mark_cx = CellAt(x, mini_ox, mini_s);
    mark_cy = CellAt(y, mini_oy, mini_s);
    mark_c = mini_castle;
    k = ItemAt(mark_cx, mark_cy, mark_c);
    if (k >= 0) {
        sel = k;
    }
    return 1;
}

// a click on a room of the mini map: a warp into that room, at that cell
// (of the rooms there the one of the selected line first)
static void MiniWarp(int x, int y) {
    const struct CastleRoom* r;
    const char* why;
    int i;
    if (!MiniPick(x, y)) {
        return;
    }
    r = sel < n_items ? RoomAt(mark_cx, mark_cy, mark_c, items[sel]) : NULL;
    for (i = 0; !r && i < g_CastleRoomCount; i++) {
        const struct CastleRoom* c = &g_CastleRooms[i];
        if ((c->stage & 0x20) == mark_c && Owns(c, mark_cx, mark_cy)) {
            r = c;
        }
    }
    if (!r) {
        return;
    }
    why = Cheat_Warp(r->stage, r->room, mark_cx, mark_cy);
    fprintf(stderr, "[menu] mini map click %d,%d: cell %d,%d %s room %d: %s\n",
            x, y, mark_cx, mark_cy, Castle_StageName(r->stage), r->room,
            why ? why : "warp");
    if (why) {
        MessageWhy(why); // shown in the header line
    } else {
        Close();
    }
}

// ---- pointer ----------------------------------------------------------------

static void Activate(void);

// the last text box drawn (Box); box_left = 1: Box puts it at box_x, box_y
static int box_x, box_y, box_w, box_h, box_left;

// the line of the text box under frame row y, or -1
static int BoxLineAt(int y, int count) {
    int top = box_y + BORDER;
    int i = (y - top + 3) / LINE_H;
    return y >= top - 3 && i >= 0 && i < count ? i : -1;
}

static int InBox(int x, int y) {
    return x >= box_x && x < box_x + box_w && y >= box_y && y < box_y + box_h;
}

#ifndef __SWITCH__
// PC: the mouse moved on the list page. Over a line it selects that line,
// as the D-pad does (its rooms go red on the mini map); over the mini map
// it selects the line of the room there (MiniPick). The box first: at 4:3
// the mini map lies behind it.
static void Hover(int x, int y) {
    int i, old = sel, old_cx = mark_cx, old_cy = mark_cy, b;
    const struct CastleRoom* r;
    if (InBox(x, y)) {
        mark_cx = mark_cy = -1;
        i = BoxLineAt(y, ListLines() + 1);
        if (i > 0) { // line 0 is the header
            sel = list_top + i - 1;
        }
    } else {
        MiniPick(x, y);
    }
    if (sel == old && mark_cx == old_cx && mark_cy == old_cy) {
        return;
    }
    b = mark_cx < 0 ? -1 : BossAt(mark_cx, mark_cy, mark_c);
    r = mark_cx < 0 ? NULL : RoomAt(mark_cx, mark_cy, mark_c, ITEM_ANY);
    fprintf(stderr,
            "[menu] pointer %d,%d: line %d item %X, map cell %d,%d place %s "
            "boss %d\n",
            x, y, sel, sel < n_items ? items[sel] : -1, mark_cx, mark_cy,
            r ? Castle_StageName(r->stage) : "-", b);
}
#endif

// The main page: the rows of the category on show. In the developer page
// one more line shows under the row of each server that is on (editor, FTP
// server): its address. Line -> row, -1 for an address line.
static int MainRows(void) {
    int n = 0;
    EnsureMenu();
    while (cat_rows[cat][n] >= 0) {
        n++;
    }
    return n;
}
static int CatItem(void) { return cat_rows[cat][MIN(sel, MainRows() - 1)]; }
static RowRole RoleOf(int it) {
    return menu_rows[it].h ? menu_rows[it].h->role : ROLE_NONE;
}
// the line of the row with this role in category c (0 if it is not there)
static int RowIn(int c, RowRole role) {
    int i;
    for (i = 0; cat_rows[c][i] >= 0; i++) {
        if (RoleOf(cat_rows[c][i]) == role) {
            return i;
        }
    }
    return 0;
}
// the address line of a server row (editor, FTP server), NULL: none
static const char* RowStatus(int it) {
    return menu_rows[it].var == &g_EditorOn ? Editor_Status()
           : menu_rows[it].var == &g_FtpOn  ? Ftp_Status()
                                            : NULL;
}
// the rows (at most 2) with an address line under them, in order
static int StatusRows(int e[2]) {
    int i, k = 0;
    for (i = 0; k < 2 && cat_rows[cat][i] >= 0; i++) {
        if (RowStatus(cat_rows[cat][i])) {
            e[k++] = i;
        }
    }
    return k;
}
static int MainLines(void) {
    int e[2];
    return MainRows() + StatusRows(e);
}
static int MainItemAt(int line) {
    int e[2], k = StatusRows(e), j;
    for (j = 0; j < k; j++) { // row e[j] is on line e[j] + j
        if (line <= e[j] + j) {
            return line - j;
        }
        if (line == e[j] + j + 1) {
            return -1;
        }
    }
    return line - k;
}
static int MainLineOf(int item) {
    int e[2], k = StatusRows(e), j, line = item;
    for (j = 0; j < k; j++) {
        line += item > e[j];
    }
    return line;
}
// the main page scrolls: MAIN_LINES on screen (with the hint and two help
// lines, which Box reserves on this page, they fit the stage rows 20..226 up
// to 11 lines), the first is main_top
#define MAIN_LINES 11
static int main_top;
static int MainVis(void) { return MIN(MAIN_LINES, MainLines()); }

// The mouse wheel over a box with more lines than it shows: the lines move
// by one, the selection stays on screen.
static void Scroll(int dir) {
    int *top, n, vis, lo, hi, line;
    if (page == PAGE_LIST) {
        top = &list_top, n = n_items, vis = ListLines();
    } else if (page == PAGE_CONTROLS) {
        top = &ctl_top, n = N_CTL, vis = CTL_LINES;
    } else if (page == PAGE_SHADER) {
        top = &sh_top, n = ShaderCount(), vis = CTL_LINES;
    } else if (page == PAGE_MAIN) {
        top = &main_top, n = MainLines(), vis = MainVis();
    } else {
        return;
    }
    *top = MAX(0, MIN(*top - dir, n - vis));
    lo = *top;
    hi = *top + vis - 1;
    if (page == PAGE_MAIN) {
        line = MAX(lo, MIN(MainLineOf(sel), hi));
        sel = MainItemAt(line) >= 0 ? MainItemAt(line) : MainItemAt(line - 1);
    } else {
        sel = MAX(lo, MIN(sel, hi));
    }
    fprintf(stderr, "[menu] wheel %s: page %d top %d of %d, line %d\n",
            dir > 0 ? "up" : "down", page, *top, n, sel);
}

// The map cell under frame point (x, y): 1 on the rooms area (between the
// text lines on top and the hints at the bottom), 0 elsewhere
static int MapCellAt(int x, int y, int* cx, int* cy) {
    int x0, y0, x1, y1;
    ViewRect(&x0, &y0, &x1, &y1);
    *cx = CellAt(x * map_m, ox16, zoom16);
    *cy = CellAt(y * map_m, oy16, zoom16);
    return x >= x0 && x < x1 && y >= y0 + 2 * LINE_H && y < map_bottom &&
           *cx >= 0 && *cx < 64 && *cy >= 0 && *cy < 64;
}

static void Tap(int x, int y) {
    int x0, y0, x1, y1, i, cx, cy;
    if (page == PAGE_HWTEST) {
        return; // buttons only
    }
    if (page == PAGE_MAP) {
        ViewRect(&x0, &y0, &x1, &y1);
        if (x >= x0 && x < x1 && y >= y0 && y < y0 + LINE_H) {
            SwitchCastle(); // a tap on the title line: "< NORMAL >"
        } else if (MapCellAt(x, y, &cx, &cy)) {
            free_on = 0;
            cur_x = cx;
            cur_y = cy;
            FindOwners(cx, cy);
            fprintf(stderr, "[menu] map click %d,%d: cell %d,%d, %d rooms\n",
                    x, y, cx, cy, n_owners);
            Teleport();
        }
        return;
    }
    if (page == PAGE_SPELLS) {
        SpellsClose(); // a tap anywhere
        return;
    }
    i = page == PAGE_MAIN       ? MainVis()
        : page == PAGE_CONTROLS ? CTL_LINES + 1
        : page == PAGE_SHADER   ? CTL_LINES + 1
        : page == PAGE_LIST     ? ListLines() + 1
                                : n_owners;
    if (page == PAGE_LIST && !InBox(x, y)) {
        MiniWarp(x, y); // a tap on a room of the mini map warps there
        return;
    }
    i = BoxLineAt(y, i);
    if (i >= 0 && page == PAGE_MAIN) {
        i += main_top;
    }
    if (page == PAGE_CONTROLS || page == PAGE_LIST || page == PAGE_SHADER) {
        if (i > 0 && !capture) { // line 0 is the header
            sel = (page == PAGE_LIST     ? list_top
                   : page == PAGE_SHADER ? sh_top
                                         : ctl_top) +
                  i - 1;
            Activate();
        }
        return;
    }
    if (i >= 0 && page == PAGE_MAIN) {
        i = MainItemAt(i);
        if (i < 0) {
            return; // the address line
        }
    }
    if (i < 0) {
        if (page == PAGE_CHOOSE) {
            page = PAGE_MAP; // a tap outside the list
        }
        return;
    }
    sel = i;
    click_act = 1; // a click on CHARACTER picks the next one, it does not apply
    Activate();
    click_act = 0;
}

static int WarpPointer(int n, const int* x, const int* y, int cancel);
static int WarpAt(int x, int y);
static void WarpSelect(int r);
static int warp_click = -1; // a room tapped: PortMenu_WarpPick warps there
static int warp_cancel;             // a right click: back out of the warp map
static long long focus_tick = -1000; // SDL ticks (ms) of the last focus gain

// x, y: frame pixels, on the painted map display pixels
static void PanFullMap(int x, int y) {
    if (CastleView_On()) {
        CastleView_Pan(x, y);
    } else {
        FullMap_Pan(&g_FullMapView, x, y);
    }
}

// Returns true when a gesture must not activate a portal on release.
static int FullMap_Touch(int n, const int* sx, const int* sy) {
    static int prev, px[2], py[2], startx, starty, moved, pinchDistance;
    int x[2], y[2], i, suppress;
    if (is_open || g_GameState != Game_Play || g_GameEngineStep != Engine_Map) {
        prev = moved = 0;
        return 0;
    }
    if (n > 2) {
        n = 2;
    }
    for (i = 0; i < n; i++) {
        x[i] = sx[i];
        y[i] = sy[i];
        if (!CastleView_On()) {
            Wide_ScreenToFrame(sx[i], sy[i], &x[i], &y[i]);
        }
    }
    if (n == 1 && prev != 1) {
        startx = x[0];
        starty = y[0];
        moved = prev == 2;
    } else if (n == 1) {
        if (abs(x[0] - startx) + abs(y[0] - starty) >
            (CastleView_On() ? 4 * ov_s : 4)) {
            moved = 1;
        }
        if (moved) {
            PanFullMap(x[0] - px[0], y[0] - py[0]);
        }
    } else if (n == 2) {
        int distance = abs(x[0] - x[1]) + abs(y[0] - y[1]);
        moved = 1;
        if (prev == 2) {
            int mx = (x[0] + x[1]) / 2, my = (y[0] + y[1]) / 2;
            PanFullMap(mx - (px[0] + px[1]) / 2, my - (py[0] + py[1]) / 2);
        }
        if (prev != 2 || pinchDistance <= 4) {
            pinchDistance = distance;
        } else if (5 * distance >= 6 * pinchDistance) {
            ZoomFullMap(1, (sx[0] + sx[1]) / 2, (sy[0] + sy[1]) / 2);
            pinchDistance = distance;
        } else if (6 * distance <= 5 * pinchDistance) {
            ZoomFullMap(-1, (sx[0] + sx[1]) / 2, (sy[0] + sy[1]) / 2);
            pinchDistance = MAX(5, distance);
        }
    }
    suppress = moved;
    for (i = 0; i < n; i++) {
        px[i] = x[i];
        py[i] = y[i];
    }
    prev = n;
    if (!n) {
        moved = 0;
    }
    return suppress;
}

// x, y: display pixels. The menu works in the overlay space (OvPoint).
void PortMenu_Touch(int n, const int* sx, const int* sy) {
    int i, d, pd, mx, my, x[2], y[2];
    int map_gesture = FullMap_Touch(n, sx, sy);
    if (WarpPointer(n, sx, sy, map_gesture)) { // the warp map: pick a room by pointer or touch
        pt_n = 0;
        return;
    }
    if (!is_open) {
        pt_n = 0;
        return;
    }
    n = n > 2 ? 2 : n;
    static int pinch; // the finger distance of the last zoom step
    if (n < 2) {
        pinch = 0;
    }
    for (i = 0; i < n; i++) {
        OvPoint(sx[i], sy[i], &x[i], &y[i]);
    }
    if (n == 1 && pt_n != 1) {
        pt_sx = x[0];
        pt_sy = y[0];
        pt_moved = pt_n == 2; // the end of a pinch is no tap
        // a drag that starts on the mini map pans it
        pt_mini = page == PAGE_LIST && InMini(x[0], y[0]) && !InBox(x[0], y[0]);
    } else if (n == 1) {
        if (abs(x[0] - pt_sx) + abs(y[0] - pt_sy) > 4) {
            pt_moved = 1;
        }
        if (pt_moved && page == PAGE_MAP) {
            Pan((x[0] - pt_x[0]) << 4, (y[0] - pt_y[0]) << 4);
        } else if (pt_moved && pt_mini && page == PAGE_LIST &&
                   (x[0] != pt_x[0] || y[0] != pt_y[0])) {
            mini_ox += (x[0] - pt_x[0]) << 4;
            mini_oy += (y[0] - pt_y[0]) << 4;
            if (!mini_user) {
                fprintf(stderr, "[menu] mini map drag from %d,%d\n", pt_sx,
                        pt_sy);
            }
            mini_user = 1;
        }
    } else if (n == 2 && pt_n == 2 && page == PAGE_MAP) {
        d = abs(x[0] - x[1]) + abs(y[0] - y[1]);
        pd = abs(pt_x[0] - pt_x[1]) + abs(pt_y[0] - pt_y[1]);
        mx = (x[0] + x[1]) / 2;
        my = (y[0] + y[1]) / 2;
        Pan((mx - (pt_x[0] + pt_x[1]) / 2) << 4,
            (my - (pt_y[0] + pt_y[1]) / 2) << 4);
        if (pinch <= 4) {
            pinch = pd; // the first move of this pinch
        }
        if (pinch > 4 && 5 * d >= 6 * pinch) {
            Zoom(1, mx, my);
            pinch = d;
        } else if (d > 4 && 6 * d <= 5 * pinch) {
            Zoom(-1, mx, my);
            pinch = d;
        }
    } else if (n == 0 && pt_n == 1 && !pt_moved) {
        Tap(pt_x[0], pt_y[0]);
    } else if (n == 0 && pt_n == 1 && pt_mini) {
        fprintf(stderr, "[menu] mini map drag to %d,%d: origin %d,%d\n",
                pt_x[0], pt_y[0], mini_ox >> 4, mini_oy >> 4);
    } else if (n == 0 && pt_n == 1 && page == PAGE_MAP) {
        fprintf(stderr, "[menu] map drag to %d,%d: origin %d,%d\n", pt_x[0],
                pt_y[0], ox16 >> 4, oy16 >> 4);
    }
    for (i = 0; i < n; i++) {
        pt_x[i] = x[i];
        pt_y[i] = y[i];
    }
    pt_n = n;
}

// The wheel: zoom the map about the pointer, the mini map too (outside the
// list box); over a box scroll it. x, y in the overlay space.
void PortMenu_Wheel(int dir, int x, int y) {
    if (!is_open) {
        return;
    }
    if (page == PAGE_MAP) {
        Zoom(dir > 0 ? 1 : -1, x, y);
        fprintf(stderr, "[menu] map zoom %d at %d,%d\n", zoom16, x, y);
    } else if (page == PAGE_LIST && !InBox(x, y) && InMini(x, y)) {
        MiniZoom(dir, x, y);
    } else if (InBox(x, y)) {
        Scroll(dir);
    }
}

#ifndef __SWITCH__
// PC: the mouse through the psyz SDL event hook. The Switch reads touch from
// libnx (switch_nx.c); the SDL-switch touch code is not used.
static PsyzOverlayEventCB_SDL3 prev_cb;
static int mouse_down, mouse_x, mouse_y;
static int mouse_seen = 1; // 0: a press not seen by a frame yet (fast click)

// SOTN_TEST_PAD=switch|xbox|ps|other (tests; any other value: switch): an
// SDL virtual pad of that type (vendor and product ids). switch-pair adds
// an idle pad first. Keypad 6, 2, 8, 4
// hold its right, bottom, top, left face button, keypad 5 its Start, keypad
// 0 its left shoulder, keypad . the click of its right stick; keypad
// 1, 3, 7, 9 push its left stick left, right, up, down; keypad /, *, -, +
// its right stick.
static SDL_Joystick* test_pad;
static void TestPadInit(void) {
    static const struct {
        const char* name;
        u16 vendor, product;
    } types[] = {{"switch", 0x057E, 0x2009}, // Switch Pro Controller
                 {"xbox", 0x045E, 0x028E},   // Xbox 360 Controller
                 {"ps", 0x054C, 0x09CC},     // DualShock 4
                 {"other", 0x1209, 0x0001}}; // a vendor SDL does not know
    SDL_VirtualJoystickDesc d;
    const char* want = getenv("SOTN_TEST_PAD");
    int t = 0;
    if (!want) {
        return;
    }
    while (t < LEN(types) - 1 && strcmp(want, types[t].name)) {
        t++;
    }
    t = strcmp(want, types[t].name) ? 0 : t;
    SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    d.naxes = SDL_GAMEPAD_AXIS_COUNT;
    d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    d.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
    d.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
    if (!strcmp(want, "switch-pair")) {
        // Leave slot one idle so keypad input exercises a later SDL device.
        d.name = "sotn idle test pad";
        d.vendor_id = types[1].vendor;
        d.product_id = types[1].product;
        if (!SDL_AttachVirtualJoystick(&d)) {
            fprintf(stderr, "[pad] idle test pad: %s\n", SDL_GetError());
            return;
        }
    }
    d.vendor_id = types[t].vendor;
    d.product_id = types[t].product;
    d.name = "sotn test pad";
    test_pad = SDL_OpenJoystick(SDL_AttachVirtualJoystick(&d));
    fprintf(stderr, "[pad] test pad %s: %s\n", types[t].name,
            test_pad ? "on" : SDL_GetError());
}
static void TestPadKey(const SDL_Event* e) {
    static const struct {
        SDL_Scancode key;
        SDL_GamepadButton button;
    } keys[] = {{SDL_SCANCODE_KP_6, SDL_GAMEPAD_BUTTON_EAST},
                {SDL_SCANCODE_KP_2, SDL_GAMEPAD_BUTTON_SOUTH},
                {SDL_SCANCODE_KP_8, SDL_GAMEPAD_BUTTON_NORTH},
                {SDL_SCANCODE_KP_4, SDL_GAMEPAD_BUTTON_WEST},
                {SDL_SCANCODE_KP_5, SDL_GAMEPAD_BUTTON_START},
                {SDL_SCANCODE_KP_0, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER},
                {SDL_SCANCODE_KP_PERIOD, SDL_GAMEPAD_BUTTON_RIGHT_STICK}};
    static const struct {
        SDL_Scancode key;
        u8 axis;
        s16 value;
    } sticks[] = {{SDL_SCANCODE_KP_1, SDL_GAMEPAD_AXIS_LEFTX, -32767},
                  {SDL_SCANCODE_KP_3, SDL_GAMEPAD_AXIS_LEFTX, 32767},
                  {SDL_SCANCODE_KP_7, SDL_GAMEPAD_AXIS_LEFTY, -32767},
                  {SDL_SCANCODE_KP_9, SDL_GAMEPAD_AXIS_LEFTY, 32767},
                  {SDL_SCANCODE_KP_DIVIDE, SDL_GAMEPAD_AXIS_RIGHTX, -32767},
                  {SDL_SCANCODE_KP_MULTIPLY, SDL_GAMEPAD_AXIS_RIGHTX, 32767},
                  {SDL_SCANCODE_KP_MINUS, SDL_GAMEPAD_AXIS_RIGHTY, -32767},
                  {SDL_SCANCODE_KP_PLUS, SDL_GAMEPAD_AXIS_RIGHTY, 32767}};
    int i, down = e->type == SDL_EVENT_KEY_DOWN;
    if (!test_pad ||
        (e->type != SDL_EVENT_KEY_DOWN && e->type != SDL_EVENT_KEY_UP)) {
        return;
    }
    for (i = 0; i < LEN(keys); i++) {
        if (e->key.scancode == keys[i].key) {
            SDL_SetJoystickVirtualButton(test_pad, keys[i].button, down);
            if (down && !e->key.repeat) {
                fprintf(stderr, "[pad] test pad button %d: down\n",
                        keys[i].button);
            }
        }
    }
    for (i = 0; i < LEN(sticks); i++) {
        if (e->key.scancode == sticks[i].key) {
            SDL_SetJoystickVirtualAxis(
                test_pad, sticks[i].axis, down ? sticks[i].value : 0);
        }
    }
}

static void OnSdlEvent(const SDL_Event* e) {
    int x, y;
    TestPadKey(e);
    // SDL gives window points; the present rect is in pixels (HiDPI)
    SDL_Window* w = SDL_GetWindowFromID(e->motion.windowID);
    float k = w ? SDL_GetWindowPixelDensity(w) : 1.0f;
    if (e->type == SDL_EVENT_MOUSE_MOTION) { // mouse_x, mouse_y: display px
        mouse_x = (int)floorf(e->motion.x * k);
        mouse_y = (int)floorf(e->motion.y * k);
    } else if (e->type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
               e->button.button == SDL_BUTTON_LEFT) {
        mouse_x = (int)floorf(e->button.x * k);
        mouse_y = (int)floorf(e->button.y * k);
        mouse_down = 1;
        mouse_seen = 0;
    } else if (e->type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
               e->button.button == SDL_BUTTON_RIGHT) {
        warp_cancel = g_WarpMapCursor[0] && !is_open &&
                      SDL_GetTicks() - focus_tick > 300;
    } else if (e->type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
        focus_tick = SDL_GetTicks(); // the click that focuses is no click
    } else if (e->type == SDL_EVENT_MOUSE_BUTTON_UP &&
               e->button.button == SDL_BUTTON_LEFT) {
        mouse_down = 0;
    } else if (e->type == SDL_EVENT_MOUSE_WHEEL && e->wheel.y != 0) {
        if (!is_open && g_GameState == Game_Play &&
            g_GameEngineStep == Engine_Map) {
            ZoomFullMap(e->wheel.y > 0 ? 1 : -1,
                        (int)floorf(e->wheel.mouse_x * k),
                        (int)floorf(e->wheel.mouse_y * k));
        } else {
            OvPoint((int)floorf(e->wheel.mouse_x * k),
                    (int)floorf(e->wheel.mouse_y * k), &x, &y);
            PortMenu_Wheel(e->wheel.y > 0 ? 1 : -1, x, y);
        }
    }
    if (prev_cb) {
        prev_cb(e);
    }
}
#endif

// ---- pad ----------------------------------------------------------------------

// left, right, or Cross on a value row: the handler of the row, else the
// generic work of its kind
// left, right, or OK on a value row: also the title screen options
static void ChangeRow(int it, int dir) {
    const MenuRow* r = &menu_rows[it];
    if (r->h && r->h->change) {
        r->h->change(it, dir);
        return;
    }
    switch (r->kind) {
    case KIND_TOGGLE:
        // hi 2, a cheat: OFF, ON, ON FOR THIS SESSION
        *r->var = r->hi == 2 ? (*r->var + (dir < 0 ? 2 : 1)) % 3 : *r->var ^ 1;
        fprintf(stderr, "[menu] %s = %d\n", r->id, *r->var);
        PortIni_Save();
        break;
    case KIND_NUMBER:
        *r->var = MAX(r->lo, MIN(r->hi, *r->var + dir * r->step));
        PortIni_Save();
        break;
    case KIND_CHOICE:
        *r->var = (MAX(*r->var, 0) + dir + r->hi) % r->hi;
        fprintf(stderr, "[menu] %s = %d\n", r->id, *r->var);
        PortIni_Save();
        break;
    default: // an action or a category: nothing to change
        break;
    }
}

static void Change(int dir) {
    if (page == PAGE_LIST) { // a page up or down, no wrap
        sel += dir * ListLines();
        sel = sel < 0 ? 0 : sel >= n_items ? n_items - 1 : sel;
        return;
    }
    if (page == PAGE_CONTROLS) {
        return;
    }
    if (page == PAGE_SHADER) {
        ShaderPageChange(dir);
        return;
    }
    ChangeRow(CatItem(), dir);
}

static void ChScale(int it, int dir) { // lo .. hi, then MAX
    int scale, lo, hi;
    (void)it;
    Wide_MenuGet(&scale, &lo, &hi);
    scale = scale == WIDE_SCALE_MAX ? (dir < 0 ? hi : 0)
            : scale                 ? scale + dir
                                    : (dir > 0 ? lo : hi);
    if (scale == hi + 1) {
        scale = WIDE_SCALE_MAX;
    }
    if (scale == WIDE_SCALE_MAX || (scale >= lo && scale <= hi)) {
        Wide_MenuSet(scale);
    }
}

#ifndef __SWITCH__
static void ChFullscreen(int it, int dir) {
    (void)it, (void)dir;
    g_Fullscreen = !Psyz_VideoGetFullscreen();
    Psyz_VideoSetFullscreen(g_Fullscreen);
    fprintf(stderr, "[video] menu: fullscreen %d\n", g_Fullscreen);
    PortIni_Save();
}
#endif

static void ChVoice(int it, int dir) {
    (void)it;
    // the next spoken line uses the new set
    // only the sets whose clips are there (PS1 always)
    do {
        g_VoiceSet = (g_VoiceSet + dir + VOICE_COUNT) % VOICE_COUNT;
    } while (!Voice_SetAvailable(g_VoiceSet));
    fprintf(stderr, "[voice] menu: voice %s\n", g_VoiceSetNames[g_VoiceSet]);
    PortIni_Save();
}

static void ChMusic(int it, int dir) {
    (void)it;
    if (Music_FilesAvailable()) { // the track restarts from the new source
        g_MusicFiles = Music_NextSource(g_MusicFiles, dir);
        Music_Switched();
        fprintf(stderr, "[music] menu: music_source %s\n",
                music_names[g_MusicFiles]);
        PortIni_Save();
    }
}

static void ChLanguage(int it, int dir) {
    (void)it, (void)dir;
    // saved only: the language of this run is fixed at boot
    g_LangNext = (g_LangNext + 1) % PCLANG_COUNT;
    fprintf(stderr, "[lang] menu: language %s at the next start\n",
            g_LangNext == PCLANG_UK   ? "uk"
            : g_LangNext == PCLANG_ES ? "es"
                                      : "en");
    PortIni_Save();
}

static void ChButtons(int it, int dir) {
    // AUTO, PLAYSTATION, XBOX, NINTENDO
    static const int order[] = {-1, BUTTONS_PSX, BUTTONS_XBOX, BUTTONS_SWITCH};
    int i = 0;
    (void)it;
    while (i < 3 && order[i] != g_ButtonPick) {
        i++;
    }
    g_ButtonPick = order[(i + dir + 4) % 4];
    Buttons_Update();
    fprintf(stderr, "[buttons] menu: buttons %s\n",
            g_ButtonPick < 0 ? "auto" : g_ButtonSetNames[g_ButtonPick]);
    PortIni_Save();
}

static void ChAspect(int it, int dir) {
    (void)it;
    Wide_SetAspect(g_Aspect + dir); // at the next vsync
}

static void ChBalanceSet(int it, int dir) {
    BalanceSet set = Balance_DisplayedSet();
    (void)it;
    if (set == BALANCE_CUSTOM) {
        set = dir > 0 ? BALANCE_PORT : BALANCE_SATURN;
    } else {
        set = (set + dir + BALANCE_CUSTOM) % BALANCE_CUSTOM;
    }
    Balance_Select(set);
    PortIni_Save();
}

static void ChBalance(int it, int dir) {
    (void)dir;
    Balance_Toggle(menu_rows[it].h->balance);
    PortIni_Save();
}

// Cross on an action row, or on a category that is not a list of rows
static int Restart(void);
// into a page. A page that is already above (two menus that open each other)
// goes back up to it, so BACK always ends at the top.
static void OpenCat(int to) {
    int i;
    for (i = 0; i < cat_depth; i++) {
        if (cat_up[i].cat == to) {
            cat_depth = i;
            cat = to;
            sel = 0;
            return;
        }
    }
    if (to != cat && cat_depth < MJ_MAX_CATS) {
        cat_up[cat_depth].cat = cat;
        cat_up[cat_depth++].sel = sel;
    }
    cat = to;
    sel = 0;
}

static void CatBack(void) {
    if (cat_depth > 0) {
        cat = cat_up[--cat_depth].cat;
        sel = cat_up[cat_depth].sel;
    } else {
        cat = CAT_TOP;
        sel = 0;
    }
}

static void ActCheats(int it) {
    int to = menu_rows[it].opens > 0 ? menu_rows[it].opens
                                     : PageOf(&mj, "cheats");
    if (to > 0 && cat_rows[to][0] >= 0) {
        OpenCat(to);
    }
}

// only the values that work; the rest are kept for later
static void ChCharacter(int it, int dir) {
    (void)it;
    g_Cheat.character = Cheat_CharacterNext(g_Cheat.character, dir);
    fprintf(stderr, "[cheat] menu: character %d\n", g_Cheat.character);
}

static void ActCharacter(int it) {
    const char* why;
    if (click_act) { // a click picks the next one, it does not apply
        ChCharacter(it, 1);
    } else if ((why = Cheat_ApplyCharacter())) {
        MessageWhy(why); // shown in the CHARACTER line
    } else {
        Close();
    }
}

static void ActTeleport(int it) {
    (void)it;
    if (g_GameState == Game_Play) { // else grey: the help line says why
#ifndef __SWITCH__
        dev_map = 0; // the plain map
#endif
        map_ready = 0;              // the map, on the player's room
        OpenMap();
    }
}

static void ActNone(int it) { (void)it; }

static void ActKeys(int it) {
    (void)it;
    page = PAGE_CONTROLS;
    sel = ctl_top = 0;
}

static void ActBack(int it) {
    (void)it;
    CatBack();
}

static void ActGlitchSave(int it) {
    (void)it;
    GlitchRing_Save();
    Close();
}

static void ActRumbleTest(int it) {
    (void)it;
    Haptic_StartTest(); // the menu stays open (sotn.c keeps it on)
}

static void ActHwTest(int it) {
    (void)it;
    HwTestOpen(sel); // back on this line after the page
}

// two presses, as EXIT: the test ends with a soft reset
static void ActBench(int it) {
    const char* why = Cheat_WarpRefusal();
    if (!why && exit_armed != it) {
        exit_armed = it;
        return;
    }
    exit_armed = NO_ROW;
    why = why ? why : Bench_Start();
    if (why) {
        MessageWhy(why);
    } else {
        Close();
    }
}

// The test page's input: a tap starts its slot's signal or pattern on that
// side only; L and R pick the mode, ZL and ZR the level, + (Start) leaves.
// With no gamepad button down the PS word counts (a PC keyboard), by the
// same positions.
static void HwTestPad(u16 pressed) {
    static const struct {
        int raw;
        u16 ps;
    } keys[] = {
        {SDL_GAMEPAD_BUTTON_DPAD_UP, PAD_UP},
        {SDL_GAMEPAD_BUTTON_DPAD_LEFT, PAD_LEFT},
        {SDL_GAMEPAD_BUTTON_DPAD_DOWN, PAD_DOWN},
        {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, PAD_RIGHT},
        {SDL_GAMEPAD_BUTTON_NORTH, PAD_TRIANGLE},
        {SDL_GAMEPAD_BUTTON_WEST, PAD_SQUARE},
        {SDL_GAMEPAD_BUTTON_SOUTH, PAD_CROSS},
        {SDL_GAMEPAD_BUTTON_EAST, PAD_CIRCLE},
        {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, PAD_L1},
        {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, PAD_R1},
        {SDL_GAMEPAD_BUTTON_COUNT, PAD_L2},
        {SDL_GAMEPAD_BUTTON_COUNT + 1, PAD_R2},
        {SDL_GAMEPAD_BUTTON_START, PAD_START},
    };
    unsigned now = gamepad_buttons, tap;
    if (!now) {
        for (int i = 0; i < LEN(keys); i++) {
            now |= pressed & keys[i].ps ? 1u << keys[i].raw : 0;
        }
    }
    tap = now & ~hw_prev;
    hw_prev = now;
#define HW_TAP(b) (tap & (1u << (b)))
    if (HW_TAP(SDL_GAMEPAD_BUTTON_START)) {
        if (keys_only) {
            Close();
        } else {
            HwTestClose();
        }
        return;
    }
    if (HW_TAP(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) {
        hw_mode = HW_SOUND;
    }
    if (HW_TAP(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) {
        hw_mode = HW_VIBRATION;
    }
    if (HW_TAP(SDL_GAMEPAD_BUTTON_COUNT) && hw_level > 0) {
        hw_level--;
    }
    if (HW_TAP(SDL_GAMEPAD_BUTTON_COUNT + 1) && hw_level < HWTEST_LEVELS - 1) {
        hw_level++;
    }
    for (int i = 0; i < 4; i++) {
        for (int side = 0; side < 2; side++) {
            if (!HW_TAP(side ? hw_slots[i].face : hw_slots[i].dpad)) {
                continue;
            }
            fprintf(stderr, "[hwtest] %s %s slot %d level %d\n",
                    hw_mode == HW_SOUND ? "sound" : "vibration",
                    side ? "right" : "left", i, hw_level);
            if (hw_mode == HW_SOUND) {
                hw_slot = i;
                hw_side = side;
                Psyz_AudioTest(side, hw_slots[i].signal, hw_db[hw_level],
                               hw_slots[i].ms);
            } else {
#ifdef __SWITCH__ // PC pads have a heavy and a light motor, no left and right
                Haptic_HwTestStart(side ? HAPTIC_RIGHT : HAPTIC_LEFT, i,
                                   Haptic_HwTestLevel(hw_level));
#endif
            }
        }
    }
#undef HW_TAP
}

static void ActShaderPage(int it) {
    (void)it;
    ShaderPageOpen(sel); // back on this line after the page
}

static void ActClose(int it) {
    (void)it;
    Close();
}

// EXIT and RESTART: the first press arms the row, the second one runs it
static void ActTwoPress(int it) {
    if (exit_armed == it) {
        if (RoleOf(it) == ROLE_EXIT) {
            Quit();
        } else {
            Restart();
        }
    }
    exit_armed = exit_armed == it ? NO_ROW : it;
}

static void SpellsClose(void) {
    if (keys_only) {
        Close();
    } else {
        page = PAGE_MAIN;
    }
}

// Cross, Circle or a tap on a line
static void Activate(void) {
    if (page == PAGE_MAIN) {
        const int it = CatItem();
        const MenuRow* r = &menu_rows[it];
        if (r->h && r->h->activate) {
            r->h->activate(it);
        } else if (r->kind == KIND_CATEGORY) {
            OpenCat(r->opens);
        } else {
            Change(1);
        }
    } else if (page == PAGE_CONTROLS) {
        if (sel < N_CTL_BUTTONS) {
            capture = CAPTURE_TIME;
            capture_armed = 0;
        } else if (sel == CTL_RESET) {
            Psyz_PadsMapReset();
            fprintf(stderr, "[controls] menu: defaults\n");
            PortIni_Save();
        } else if (keys_only) {
            Close();
        } else {
            page = PAGE_MAIN;
            sel = RowIn(cat, ROLE_KEYS); // back on the KEYS row
        }
    } else if (page == PAGE_SHADER) {
        ShaderPageActivate();
    } else if (page == PAGE_CHOOSE && sel < n_owners) {
        Go(owners[sel]);
    } else if (page == PAGE_LIST && sel < n_items) {
        int it = items[sel];
        const char* why = NULL;
        const struct CastleRoom* r;
        int cx, cy;
        if (list_stage < 0) {
            *(list_boss ? &boss_sel : &place_sel) = sel;
        }
        if (it == ITEM_MAP) {
            OpenMap();
            return;
        } else if (it == ITEM_BOSSES) {
            OpenList(1);
            return;
        } else if (it < ITEM_BOSS) { // an area: its room list
            OpenRooms(it);
            return;
        } else if (it >= ITEM_ROOM) {
            r = &g_CastleRooms[it - ITEM_ROOM];
            RoomCell(r, &cx, &cy);
#ifndef __SWITCH__
            if (dev_map) { // back from the developer map: its rules
                why = DevRefuse();
            }
#endif
            if (!why) {
                why = Cheat_Warp(r->stage, r->room, cx, cy);
            }
            if (!why && DEV_MAP) {
                Cheat_WarpStand();
            }
        } else {
            why = Cheat_WarpBoss(it - ITEM_BOSS);
        }
        if (why) {
            MessageWhy(why); // shown in the header line
        } else {
            Close();
        }
    }
}

// Set the input of the selected PS button; the PS button that had it gets
// this one's old input (a swap), so no input drives two PS buttons.
static void Bind(PsyzInputDevice dev, int code) {
    int bit = ctl_rows[sel].bit, old = Psyz_PadsMap(dev, bit, code), i;
    for (i = 0; i < PSYZ_PAD_BUTTONS; i++) {
        if (i != bit && Psyz_PadsMap(dev, i, PSYZ_INPUT_QUERY) == code) {
            Psyz_PadsMap(dev, i, old);
        }
    }
    fprintf(stderr, "[controls] menu: %s %s = %s\n", ctl_rows[sel].en,
            dev == PSYZ_INPUT_KEY ? "key" : "pad",
            Psyz_PadsInputName(dev, code));
    PortIni_Save();
}

// A capture: wait until every input is up, then take the first key (PC)
// or gamepad button pressed. The time out keeps the old input.
static void Capture(void) {
    int key = CTL_KEYS ? Psyz_PadsHeld(PSYZ_INPUT_KEY) : PSYZ_INPUT_NONE;
#ifdef __SWITCH__
    int pad = gamepad_buttons ? __builtin_ctz(gamepad_buttons) : PSYZ_INPUT_NONE;
#else
    int pad = Psyz_PadsHeld(PSYZ_INPUT_GAMEPAD);
#endif
    if (--capture <= 0) {
        capture = 0;
        prev = 0xFFFF;
    } else if (!capture_armed) {
        capture_armed = key < 0 && pad < 0;
    } else if (key >= 0 || pad >= 0) {
        capture = 0;
        prev = 0xFFFF; // its PS button may change: no tap until it is up
        if (key >= 0) {
            Bind(PSYZ_INPUT_KEY, key);
        } else {
            Bind(PSYZ_INPUT_GAMEPAD, pad);
        }
    }
}

// A D-pad press on the map: the cursor goes to the nearest other room in
// that direction. From the edge of the room under the cursor (along the
// press), every inked cell of another room ahead counts; the nearest one
// (straight-line distance) wins, on a tie the lower one. None ahead: the
// cursor stays (no wrap).
static void Jump(int dx, int dy) {
    const struct CastleRoom* a;
    int c = castle != 0, ex = cur_x, ey = cur_y, x, y, p, q, best = -1;
    int nx = cur_x, ny = cur_y;
    if (dx) {
        dy = 0;
    }
    FindOwners(cur_x, cur_y);
    a = n_owners ? owners[0] : NULL;
    while (a && ex + dx >= 0 && ex + dx < 64 && ey + dy >= 0 && ey + dy < 64 &&
           Owns(a, ex + dx, ey + dy)) {
        ex += dx;
        ey += dy;
    }
    for (y = 0; y < 64; y++) {
        for (x = 0; x < 64; x++) {
            if (cell_own[c][y][x] < 0 || (a && Owns(a, x, y))) {
                continue;
            }
            p = dx ? (x - ex) * dx : (y - ey) * dy;
            q = abs(dx ? y - ey : x - ex);
            if (p > 0 && (best < 0 || p * p + q * q < best ||
                          (p * p + q * q == best && y > ny))) {
                best = p * p + q * q;
                nx = x;
                ny = y;
            }
        }
    }
    cur_x = nx;
    cur_y = ny;
    KeepCursorVisible();
    FindOwners(cur_x, cur_y);
    fprintf(stderr, "[menu] map cursor %d,%d %s room %d\n", cur_x, cur_y,
            n_owners ? Castle_StageName(owners[0]->stage) : "-",
            n_owners ? owners[0]->room : -1);
}

// The left stick on the map: a free cursor at frame point (free_x16,
// free_y16) in 1/16 px moves like a pointer; the cell under it is the cursor
// cell, so its room is the selected one. Dead zone the owner's stick_dead;
// full tilt crosses the view in 90 frames (1.5 s); at the edge of the view
// the map pans. A D-pad press ends it (MapPad).
static void FreeCursor(void) {
    int sx, sy, x0, y0, x1, y1, cx, cy, nx, ny, over;
    float m, v, dead = g_StickDead / 100.0f;
    ReadStick(0, &sx, &sy);
    m = sqrtf((float)sx * sx + (float)sy * sy) / 32767;
    if (m <= dead && !free_on) {
        return;
    }
    ViewRect(&x0, &y0, &x1, &y1);
    y0 += 2 * LINE_H; // the text lines on top
    y1 = map_bottom;  // the hint lines at the bottom
    if (!free_on) { // from the centre of the cursor cell
        free_on = 1;
        free_x16 = (CellX(cur_x) + CellX(cur_x + 1)) << 3;
        free_y16 = (CellY(cur_y) + CellY(cur_y + 1)) << 3;
    }
    if (m > dead) {
        // full tilt: the castle's 64 cells (at this zoom) in 90 frames
        v = 64 * zoom16 / (90.0f * map_m) *((m > 1 ? 1 : m) - dead) / (1 - dead);
        nx = free_x16 + (int)(v * sx / (m * 32767));
        ny = free_y16 + (int)(v * sy / (m * 32767));
        // past the edge of the view the map moves instead, while the
        // cursor stays over the castle's 64 x 64 cells
        over = nx < x0 << 4 ? nx - (x0 << 4)
               : nx > (x1 - 1) << 4 ? nx - ((x1 - 1) << 4)
                                    : 0;
        int edgeCell = CellAt(((nx - over) >> 4) * map_m, ox16 - over * map_m,
                              zoom16);
        if (over && edgeCell >= 0 && edgeCell < 64) {
            ox16 -= over * map_m;
        }
        over = ny < y0 << 4 ? ny - (y0 << 4)
               : ny > (y1 - 1) << 4 ? ny - ((y1 - 1) << 4)
                                    : 0;
        edgeCell = CellAt(((ny - over) >> 4) * map_m, oy16 - over * map_m,
                          zoom16);
        if (over && edgeCell >= 0 && edgeCell < 64) {
            oy16 -= over * map_m;
        }
        free_x16 = MAX(x0 << 4, MIN((x1 - 1) << 4, nx));
        free_y16 = MAX(y0 << 4, MIN((y1 - 1) << 4, ny));
    }
    // and on the castle's cells: the cell under the cross is always the
    // selected one
    free_x16 = MAX(CellX(0) << 4, MIN((CellX(64) - 1) << 4, free_x16));
    free_y16 = MAX(CellY(0) << 4, MIN((CellY(64) - 1) << 4, free_y16));
    if (MapCellAt(free_x16 >> 4, free_y16 >> 4, &cx, &cy) &&
        (cx != cur_x || cy != cur_y)) {
        cur_x = cx;
        cur_y = cy;
        FindOwners(cx, cy);
        fprintf(stderr, "[menu] map stick %d,%d: cell %d,%d %s room %d\n",
                free_x16 >> 4, free_y16 >> 4, cx, cy,
                n_owners ? Castle_StageName(owners[0]->stage) : "-",
                n_owners ? owners[0]->room : -1);
    }
}

// the cursor on a blank cell goes to the nearest inked cell of a room
static void SnapToRoom(void) {
    int c = castle != 0, x, y, d, best = -1, nx = cur_x, ny = cur_y;
    if (cell_own[c][cur_y][cur_x] >= 0) {
        return;
    }
    for (y = 0; y < 64; y++) {
        for (x = 0; x < 64; x++) {
            d = (x - cur_x) * (x - cur_x) + (y - cur_y) * (y - cur_y);
            if (cell_own[c][y][x] >= 0 && (best < 0 || d < best)) {
                best = d;
                nx = x;
                ny = y;
            }
        }
    }
    cur_x = nx;
    cur_y = ny;
    KeepCursorVisible();
    fprintf(stderr, "[menu] map snap to cell %d,%d\n", cur_x, cur_y);
}

static void MapPad(u16 pressed, u16 tap) {
    int dx = 0, dy = 0;
    u16 dirs = pressed & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT);

    FreeCursor();

    // a held direction repeats after 12 frames, every 8 frames: a room a
    // step
    if (dirs && dirs == hold_dir) {
        hold++;
    } else {
        hold = 0;
        hold_dir = dirs;
    }
    if ((tap & dirs) || (hold > 12 && !(hold & 7))) {
        dx = (dirs & PAD_RIGHT ? 1 : 0) - (dirs & PAD_LEFT ? 1 : 0);
        dy = (dirs & PAD_DOWN ? 1 : 0) - (dirs & PAD_UP ? 1 : 0);
    }
    if (dx || dy) {
        // after the stick: the cursor first snaps to the nearest room (on a
        // room already: this press jumps as usual)
        if (free_on && cell_own[castle != 0][cur_y][cur_x] < 0) {
            SnapToRoom();
        } else {
            Jump(dx, dy);
        }
        free_on = 0;
    }
    if (tap & (PAD_L1 | PAD_L2)) {
        // one texel size down or up, about the stick's cross or the cursor
        // cell
        Zoom(-1,
             free_on ? free_x16 >> 4 : CellX(cur_x),
             free_on ? free_y16 >> 4 : CellY(cur_y));
    } else if (tap & (PAD_R1 | PAD_R2)) {
        Zoom(1, free_on ? free_x16 >> 4 : CellX(cur_x),
             free_on ? free_y16 >> 4 : CellY(cur_y));
        KeepCursorVisible();
    } else if (tap & (PAD_SQUARE | PAD_SELECT)) {
        SwitchCastle();
    } else if (tap & PAD_OK) {
        Teleport();
    } else if (tap & PAD_BACK) {
        // back on the line of the place under the cursor
        OpenList(0);
        dx = ItemAt(cur_x, cur_y, castle);
        sel = dx >= 0 ? dx : 0;
    }
}

// The menu opens where it was closed (this run only): cat, cat_up, sel and
// main_top stay. The teleport and key screens use sel for their own lines, so
// from them it is the row that opened them. A menu read again: the top.
static void ReturnToPlace(void) {
    if (page == PAGE_SHADER) {
        ShaderPageClose();
    } else if (page == PAGE_SPELLS) {
        page = PAGE_MAIN; // sel is still its row
    }
    if (menu_new) {
        menu_new = 0;
        cat = CAT_TOP;
        sel = cat_depth = main_top = 0;
    } else if (page != PAGE_MAIN) {
        sel = RowIn(cat, page == PAGE_CONTROLS ? ROLE_KEYS : ROLE_TELEPORT);
    }
    page = PAGE_MAIN;
    exit_armed = NO_ROW;
    msg_timer = 0;
}

// Called from ReadPads for pad 1. Returns the buttons the game sees.
u16 PortMenu_Pad(u16 pressed) {
    u16 tap;
    int count;
    const bool replay = Replay_IsPlaying();
    PortMenu_PollGamepad();
#ifdef __ANDROID__
    Android_Frame();
#endif
    SecondScreen_Frame();
    const bool touch = TouchUi_Frame();
    if (touch) {
        const unsigned bits = Touch_Pad();
        pressed |= replay ? 0 : bits;
    }
#ifdef __SWITCH__
    if (!replay) {
        int key_count;
        const bool* keys = SDL_GetKeyboardState(&key_count);
        // The psyz P1 word includes SDL's combined handheld/No. 1 slot.
        // Rebuild it from the physical pad and keep any mapped keyboard keys.
        pressed = 0;
        for (int bit = 0; keys && bit < PSYZ_PAD_BUTTONS; bit++) {
            int key = Psyz_PadsMap(PSYZ_INPUT_KEY, bit, PSYZ_INPUT_QUERY);
            if (key >= 0 && key < key_count && keys[key]) {
                pressed |= 1u << bit;
            }
        }
    }
#else
    if (!replay && !Rewind_Busy() && DevKeys()) {
        pressed = 0; // the keyboard types a room name (the developer map)
    }
#endif
    const u16 keys_word = pressed; // the keys, no gamepad and no stick
    const unsigned test_combo = (1u << SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) |
                                (1u << SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) |
                                (1u << SDL_GAMEPAD_BUTTON_NORTH);
    const bool test_held = g_DebugAudioHaptic && !is_open &&
                           (gamepad_buttons & test_combo) == test_combo;
    AudioHaptic_SetChord(test_held);
    for (int bit = 0; gamepad_buttons && bit < PSYZ_PAD_BUTTONS; bit++) {
        int code = Psyz_PadsMap(PSYZ_INPUT_GAMEPAD, bit, PSYZ_INPUT_QUERY);
        if (code >= 0 && code < SDL_GAMEPAD_BUTTON_COUNT + 2 &&
            (gamepad_buttons & (1u << code))) {
            if (test_held && (test_combo & (1u << code))) {
                pressed &= ~(1u << bit);
            } else {
                pressed |= 1u << bit;
            }
        }
    }
    if (Bench_Pad(&pressed)) { // the speed test: its buttons, not the player's
        wait_release = 1;
        gamepad_buttons = 0;
        prev = pressed;
        return pressed;
    }
    pressed = MenuButtons(pressed, is_open);
    // the stick in the game and in every menu; the D-pad and the keys win,
    // so the game never sees left and right (or up and down) at once
    // (on the teleport map the stick moves a free cursor: FreeCursor)
    if (!replay && !(pressed & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT)) &&
        (is_open ||
         !(g_GameState == Game_Play && g_GameEngineStep == Engine_Map)) &&
        !(is_open && page == PAGE_MAP)) {
        pressed |= StickDirs();
    }
    tap = pressed & ~prev;
#ifndef __SWITCH__
    static int hooked;
    if (!hooked) {
        hooked = 1;
        prev_cb = Psyz_OverlayEvent_SDL3(OnSdlEvent);
        TestPadInit();
    }
    // a press and release inside one frame still counts as a tap
    count = mouse_down || !mouse_seen;
    mouse_seen = 1;
    if (touch) { // the fingers that are on no button
        int tx[2], ty[2];
        PortMenu_Touch(Touch_Free(tx, ty, 2), tx, ty);
    } else {
        PortMenu_Touch(count, &mouse_x, &mouse_y);
    }
    {
        // the mouse over a line or the mini map selects; only when it
        // moves, so a resting pointer does not fight the D-pad
        static int hover_x, hover_y;
        int cx, cy, ox, oy;
        OvPoint(mouse_x, mouse_y, &ox, &oy);
        if (is_open && page == PAGE_LIST &&
            (mouse_x != hover_x || mouse_y != hover_y)) {
            Hover(ox, oy);
        }
        // on the map the cursor follows the pointer (not in a drag)
        if (is_open && page == PAGE_MAP && !mouse_down &&
            (mouse_x != hover_x || mouse_y != hover_y) &&
            MapCellAt(ox, oy, &cx, &cy) && (cx != cur_x || cy != cur_y)) {
            free_on = 0; // the pointer takes over from the stick
            cur_x = cx;
            cur_y = cy;
            FindOwners(cx, cy);
            fprintf(stderr, "[menu] map pointer %d,%d: cell %d,%d %s room %d\n",
                    ox, oy, cx, cy,
                    n_owners ? Castle_StageName(owners[0]->stage) : "-",
                    n_owners ? owners[0]->room : -1);
        }
        if (g_WarpMapCursor[0] && !is_open && !mouse_down &&
            (mouse_x != hover_x || mouse_y != hover_y)) {
            WarpSelect(WarpAt(mouse_x, mouse_y)); // the pointer picks
        }
        hover_x = mouse_x;
        hover_y = mouse_y;
    }
#endif
    prev = pressed;
    if (drawn > 0) {
        drawn--;
    }
    Buttons_Update();
    if (capture) { // the held input is no tap when the capture ends
        if (is_open && drawn) {
            Capture();
            return 0;
        }
        capture = 0;
    }

    {
        // L3 held 1 s alone (R3 up) saves the bug frames. L3+R3 is this
        // menu, L+R3 the rewind; the game does not read L3.
        static Uint64 bug_since;
        static bool bug_done;
        if ((pressed & (PAD_L3 | PAD_R3)) == PAD_L3 && !is_open) {
            if (!bug_since) {
                bug_since = SDL_GetTicks();
            } else if (!bug_done && SDL_GetTicks() - bug_since >= 1000) {
                bug_done = true;
                fprintf(stderr, "[glitch] L3: save\n");
                GlitchRing_Save();
            }
        } else {
            bug_since = 0;
            bug_done = false;
        }
    }
    if ((pressed & COMBO) == COMBO && (tap & COMBO)) {
        if (is_open) {
            Close();
        } else if (drawn > 0) {
            if (!capture && exit_armed == NO_ROW) { // never in a capture or a
                LoadMenu(0);                        // two-press confirm
            }
            is_open = 1;
            ReturnToPlace();
            Editor_RefreshAddress(); // the network may have changed
        }
        return 0;
    }
    if (is_open && !drawn) {
        Close(); // nothing draws the menu (load, movie): give the pad back
    }
    if (!is_open) {
        if (wait_release) {
            if (pressed) {
                return 0;
            }
            wait_release = 0;
        }
        return pressed;
    }

    if (page == PAGE_HWTEST) {
        HwTestPad(keys_word);
        return 0;
    }
    if (page == PAGE_SPELLS) { // nothing to pick
        if (tap & (PAD_OK | PAD_BACK)) {
            SpellsClose();
        }
        return 0;
    }
    if (tap) {
        mark_cx = -1; // the D-pad line has no map cell
    }
    if (page == PAGE_MAP) {
        MapPad(pressed, tap);
        return 0;
    }
    count = page == PAGE_MAIN       ? MainRows()
            : page == PAGE_CONTROLS ? N_CTL
            : page == PAGE_LIST     ? n_items
            : page == PAGE_SHADER   ? ShaderCount()
                                    : n_owners;
    if (tap & ~PAD_OK) {
        exit_armed = NO_ROW; // only a second OK on EXIT quits
    }
    if (count <= 0) {
        page = PAGE_MAP;
    } else if (tap & PAD_UP) {
        sel = (sel + count - 1) % count;
    } else if (tap & PAD_DOWN) {
        sel = (sel + 1) % count;
    } else if ((tap & (PAD_L1 | PAD_R1)) && page == PAGE_LIST) { // Page Up/Down
        Change(tap & PAD_L1 ? -1 : 1);
    } else if ((tap & (PAD_L1 | PAD_R1)) && page == PAGE_SHADER) {
        ShaderPageTurn(tap & PAD_L1 ? -1 : 1);
    } else if ((tap & (PAD_L2 | PAD_R2)) && // Ctrl+Home/End
               (page == PAGE_LIST || page == PAGE_SHADER)) {
        sel = tap & PAD_L2 ? 0 : count - 1;
    } else if ((tap & PAD_LEFT) && page != PAGE_CHOOSE) {
        Change(-1);
    } else if ((tap & PAD_RIGHT) && page != PAGE_CHOOSE) {
        Change(1);
    } else if (tap & PAD_OK) {
        Activate();
    } else if (tap & PAD_BACK) {
        if (page == PAGE_SHADER) {
            ShaderPageBack();
        } else if (page == PAGE_CONTROLS && keys_only) {
            Close();
        } else if (page == PAGE_CONTROLS) {
            sel = RowIn(cat, ROLE_KEYS);
            page = PAGE_MAIN;
        } else if (page == PAGE_MAIN && cat != CAT_TOP) {
            CatBack();
        } else if (page == PAGE_CHOOSE) {
            page = PAGE_MAP;
        } else if (page == PAGE_LIST && list_boss) {
            boss_sel = sel;
            OpenList(0);
            sel = 1; // the boss list line
        } else if (page == PAGE_LIST && list_stage >= 0) {
            OpenList(0); // back on the area line (place_sel)
        } else if (page == PAGE_LIST) {
            place_sel = sel;
            page = PAGE_MAIN; // the page with TELEPORT, on that row
            sel = RowIn(cat, ROLE_TELEPORT);
        } else {
            Close();
        }
    }
    return 0;
}

// ---- drawing ------------------------------------------------------------------

// 5x7 glyphs, '#' is a lit pixel, one string per row from the top.
#define G(a, b, c, d, e, f, g) a b c d e f g
static const struct {
    char c;
    const char* rows;
} font[] = {
    {'{', G("#####", "#...#", "#...#", "#...#", "#...#", "#...#", "#...#")},
    {'}', G("#.#.#", "#.#.#", "#.#.#", "#.#.#", "#.#.#", "#.#.#", "#####")},
    {'~', G(".....", ".....", ".###.", "#...#", "#....", "#...#", ".###.")},
    {'A', G(".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#")},
    {'B', G("####.", "#...#", "#...#", "####.", "#...#", "#...#", "####.")},
    {'C', G(".###.", "#...#", "#....", "#....", "#....", "#...#", ".###.")},
    {'D', G("####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####.")},
    {'E', G("#####", "#....", "#....", "####.", "#....", "#....", "#####")},
    {'F', G("#####", "#....", "#....", "####.", "#....", "#....", "#....")},
    {'G', G(".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".####")},
    {'H', G("#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#")},
    {'I', G(".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###.")},
    {'J', G("..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##..")},
    {'K', G("#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#")},
    {'L', G("#....", "#....", "#....", "#....", "#....", "#....", "#####")},
    {'M', G("#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#")},
    {'N', G("#...#", "#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#")},
    {'O', G(".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###.")},
    {'P', G("####.", "#...#", "#...#", "####.", "#....", "#....", "#....")},
    {'Q', G(".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#")},
    {'R', G("####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#")},
    {'S', G(".####", "#....", "#....", ".###.", "....#", "....#", "####.")},
    {'T', G("#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#..")},
    {'U', G("#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###.")},
    {'V', G("#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#..")},
    {'W', G("#...#", "#...#", "#...#", "#.#.#", "#.#.#", "#.#.#", ".#.#.")},
    {'X', G("#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#")},
    {'Y', G("#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#..")},
    {'Z', G("#####", "....#", "...#.", "..#..", ".#...", "#....", "#####")},
    // lower case: the x height is rows 2..6, a descender ends on row 6
    {'a', G(".....", ".....", ".###.", "....#", ".####", "#...#", ".####")},
    {'b', G("#....", "#....", "####.", "#...#", "#...#", "#...#", "####.")},
    {'c', G(".....", ".....", ".###.", "#....", "#....", "#...#", ".###.")},
    {'d', G("....#", "....#", ".####", "#...#", "#...#", "#...#", ".####")},
    {'e', G(".....", ".....", ".###.", "#...#", "#####", "#....", ".###.")},
    {'f', G("..##.", ".#..#", ".#...", "###..", ".#...", ".#...", ".#...")},
    {'g', G(".....", ".....", ".####", "#...#", ".####", "....#", ".###.")},
    {'h', G("#....", "#....", "#.##.", "##..#", "#...#", "#...#", "#...#")},
    {'i', G("..#..", ".....", ".##..", "..#..", "..#..", "..#..", ".###.")},
    {'j', G("...#.", ".....", "..##.", "...#.", "...#.", "#..#.", ".##..")},
    {'k', G("#....", "#....", "#..#.", "#.#..", "##...", "#.#..", "#..#.")},
    {'l', G(".##..", "..#..", "..#..", "..#..", "..#..", "..#..", ".###.")},
    {'m', G(".....", ".....", "##.#.", "#.#.#", "#.#.#", "#.#.#", "#.#.#")},
    {'n', G(".....", ".....", "#.##.", "##..#", "#...#", "#...#", "#...#")},
    {'o', G(".....", ".....", ".###.", "#...#", "#...#", "#...#", ".###.")},
    {'p', G(".....", ".....", "####.", "#...#", "####.", "#....", "#....")},
    {'q', G(".....", ".....", ".####", "#...#", ".####", "....#", "....#")},
    {'r', G(".....", ".....", "#.##.", "##..#", "#....", "#....", "#....")},
    {'s', G(".....", ".....", ".####", "#....", ".###.", "....#", "####.")},
    {'t', G(".#...", ".#...", "###..", ".#...", ".#...", ".#..#", "..##.")},
    {'u', G(".....", ".....", "#...#", "#...#", "#...#", "#..##", ".##.#")},
    {'v', G(".....", ".....", "#...#", "#...#", "#...#", ".#.#.", "..#..")},
    {'w', G(".....", ".....", "#...#", "#...#", "#.#.#", "#.#.#", ".#.#.")},
    {'x', G(".....", ".....", "#...#", ".#.#.", "..#..", ".#.#.", "#...#")},
    {'y', G(".....", ".....", "#...#", "#...#", ".####", "....#", ".###.")},
    {'z', G(".....", ".....", "#####", "...#.", "..#..", ".#...", "#####")},
    {'0',G(".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###.")},
    {'1', G("..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###.")},
    {'2', G(".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####")},
    {'3', G("#####", "...#.", "..#..", "...#.", "....#", "#...#", ".###.")},
    {'4', G("...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#.")},
    {'5', G("#####", "#....", "####.", "....#", "....#", "#...#", ".###.")},
    {'6', G("..##.", ".#...", "#....", "####.", "#...#", "#...#", ".###.")},
    {'7', G("#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#...")},
    {'8', G(".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###.")},
    {'9', G(".###.", "#...#", "#...#", ".####", "....#", "...#.", ".##..")},
    {':', G(".....", ".##..", ".##..", ".....", ".##..", ".##..", ".....")},
    {'<', G("...#.", "..#..", ".#...", "#....", ".#...", "..#..", "...#.")},
    {'>', G(".#...", "..#..", "...#.", "....#", "...#.", "..#..", ".#...")},
    {'-', G(".....", ".....", ".....", "#####", ".....", ".....", ".....")},
    {'+', G(".....", "..#..", "..#..", "#####", "..#..", "..#..", ".....")},
    {'=', G(".....", ".....", "#####", ".....", "#####", ".....", ".....")},
    {'_', G(".....", ".....", ".....", ".....", ".....", ".....", "#####")},
    {'.', G(".....", ".....", ".....", ".....", ".....", ".##..", ".##..")},
    {',', G(".....", ".....", ".....", ".....", ".##..", "..#..", ".#...")},
    {'/', G("....#", "...#.", "...#.", "..#..", ".#...", ".#...", "#....")},
    {'(', G("..#..", ".#...", "#....", "#....", "#....", ".#...", "..#..")},
    {')', G("..#..", "...#.", "....#", "....#", "....#", "...#.", "..#..")},
    {'[', G(".###.", ".#...", ".#...", ".#...", ".#...", ".#...", ".###.")},
    {']', G(".###.", "...#.", "...#.", "...#.", "...#.", "...#.", ".###.")},
    {'%', G("##..#", "##..#", "...#.", "..#..", ".#...", "#..##", "#..##")},
    {'\'', G("..#..", "..#..", ".#...", ".....", ".....", ".....", ".....")},
};
#undef G

static TILE tiles[2][MAX_TILES];
static int tile_buf;
static int tile_count, tile_peak, overlay_start;
static OT_TYPE overlay_ot[2]; // one entry per tile buffer
// the minimap has a finer pixel than the overlay: its own table and space
static OT_TYPE mini_ot[2];
// (not mini_s: the list page's mini map has that name, and C merges the two)
static int hud_s, hud_x, hud_y; // display px a unit and of (0, 0); 0: none
static OT_TYPE* tile_ot;
static bool mapDisplayPixels;
static int semi;         // 1: the next tiles are half transparent
static int clip_x0, clip_x1; // Rect keeps to [x0, x1) while x1 > x0 (Marquee)

// height of the music overlay block: what draws above it leaves it free
static int s_MusicRows;
static bool measure_only; // MoveCommandWidth: lay out, draw nothing

static void TileRect(int x, int y, int w, int h, u8 r, u8 g, u8 b) {
    TILE* t;
    if (measure_only) {
        return;
    }
    if (mapDisplayPixels && tile_ot == &overlay_ot[tile_buf]) {
        x -= map_cx; // the late screen of PortMenu_Present
        y -= map_cy;
    }
    if (tile_count >= MAX_TILES || w <= 0 || h <= 0) {
        return;
    }
    t = &tiles[tile_buf][tile_count++];
    setTile(t);
    setSemiTrans(t, semi);
    setRGB0(t, r, g, b);
    t->x0 = x;
    t->y0 = y;
    t->w = w;
    t->h = h;
    addPrim(tile_ot, t);
}

static int fat; // pixels round every rectangle: the dark edge of a text

static void Rect(int x, int y, int w, int h, u8 r, u8 g, u8 b) {
    x -= fat, y -= fat, w += 2 * fat, h += 2 * fat;
    if (clip_x1 > clip_x0) {
        if (x < clip_x0) {
            w -= clip_x0 - x;
            x = clip_x0;
        }
        w = MIN(w, clip_x1 - x);
    }
    int scale = mapDisplayPixels && tile_ot == &overlay_ot[tile_buf] ? map_m : 1;
    TileRect(x * scale, y * scale, w * scale, h * scale, r, g, b);
}

// A button mark: one tile per run of one colour, 11 rows from y - 2 (its
// row 9 on the baseline of the 5x7 glyphs), in its own colours
// (g_ButtonRgb): the text tint never colours a mark. Returns its width.
static int Mark(int x, int y, int b) {
    int row, col, run, w;
    u8 px[11][16];
    const u8* c;
    w = Buttons_Rows(g_ButtonSet, b, px);
    for (row = 0; row < 11; row++) {
        for (col = 0; col < w; col += run) {
            for (run = 1; col + run < w && px[row][col + run] == px[row][col];
                 run++) {
            }
            c = g_ButtonRgb[px[row][col]];
            if (px[row][col]) {
                Rect(x + col, y - 2 + row, run, 1, c[0], c[1], c[2]);
            }
        }
    }
    return w;
}

// the 5x7 rows of c for the second screen, or NULL
const char* PortMenu_Glyph(char c) {
    for (int i = 0; i < LEN(font); i++) {
        if (font[i].c == c) {
            return font[i].rows;
        }
    }
    return NULL;
}

// One tile per run of lit pixels in a glyph row.
// A byte 1..BUTTON_MARKS is a button mark (HINT_OK).
static void Text(int x, int y, const char* s, u8 r, u8 g, u8 b) {
    int i, row, col, run;
    const char* rows;
    for (; *s; s++, x += CELL_W) {
        if ((u8)*s <= BUTTON_MARKS) {
            x += Mark(x, y, *s - 1) + 1 - CELL_W;
            continue;
        }
        rows = NULL;
        for (i = 0; i < LEN(font); i++) {
            if (font[i].c == *s) {
                rows = font[i].rows;
            }
        }
        if (!rows) {
            continue; // space
        }
        for (row = 0; row < 7; row++) {
            for (col = 0; col < 5; col += run ? run : 1) {
                for (run = 0; col + run < 5 && rows[row * 5 + col + run] == '#';
                     run++) {
                }
                if (run) {
                    Rect(x + col, y + row, run, 1, r, g, b);
                }
            }
        }
    }
}

// ---- uk: one serif font -------------------------------------------------------
// Under uk every line of the menu is in the 8x11 serif cells of the pause
// menu font (Lang_MenuCell): the dialogue font's Cyrillic, and Latin
// letters, digits and marks drawn to match it (tools/lang/serif_latin.py).
// The words are the port table's (tools/lang/uk/ua_port.json, P_*). A uk
// line is cell codes with an FF end; MARK_ESC then 1 + b is the mark of PS
// button b. en lines stay ASCII in the 5x7 font, as does the debug overlay.
#undef P_OVERLAY // MinGW process.h defines it
#define P_CASTLE_MAP 74 // a status page word
enum {
    P_SCALE = 20,
    P_VOICE,
    P_LANGUAGE,
    P_BUTTONS,
    P_OVERLAY,
    P_EDITOR,
    P_CHEATS,
    P_EXIT,
    P_CLOSE,
    P_OFF,
    P_ON,
    P_OK,
    P_BACK,
    P_AUTO,
    P_RESTART,
    P_AGAIN, // EXIT armed: the OK mark follows
    P_REFILL,
    P_INVINCIBLE,
    P_WALLS,
    P_ITEMS,
    P_SKIP,
    P_MAP,
    P_CHARACTER,
    P_GAME,
    P_ALUCARD,
    P_RICHTER,
    P_MARIA,
    P_APPLY,
    P_TELEPORT,
    P_NO,
    P_ROOM,
    P_NORMAL = P_ROOM + 2, // 51 was "ROOMS", now unused

    P_INVERTED,
    P_GO,
    P_BOSS, // P_SAVE, P_WARP follow (mark_names)
};
// the Controls page; 201..208 the PS button words of ctl_rows
enum {
    P_CONTROLS = 200,
    P_BUTTON = 209,
    P_KEYBOARD,
    P_GAMEPAD,
    P_PRESS,
    P_DEFAULTS,
    P_FULLSCREEN, // the main page: after the Controls words
    P_MAX,
    P_CDROOMS, // the main page: SKIP CD ROOMS, LOADING TEXT
    P_LOADING,
    P_EDGEFADE, // ROOM EDGE FADE
    P_CONFIRM,  // MENU OK (menu_confirm)
    P_ASPECT,   // ASPECT
    P_LIST,     // the map hints: LIST, the mouse ones, MOVE (the D-pad)
    P_CLICK,
    P_WHEEL,
    P_DRAG,
    P_PAN,
    P_MOVE,
    P_SATURN, // the SS tag of the teleport lists (the legend)
    P_MUSIC,  // 228..231: the MUSIC line
    P_ORIGINAL,
    P_ENHANCED,
    P_NOFILES,
    P_WARP_GO = 232, // the warp map: Телепортуватись, Обрати, no other warp
    P_WARP_PICK,
    P_WARP_NONE,
    P_DIALOGSKIP,    // 235: DIALOGUE SKIP
    P_MENUFILL,      // 236: MENU FILL
    P_SESSION = 651, // a cheat on until the program closes
    P_LANG_EN,       // 652..654: the languages by name, in PCLANG order
    P_LANG_UK,
    P_LANG_ES,
    P_JAPANESE, // 655: the JP voice set
    P_JP_CARDS, // 656: the Japanese familiar cards
    P_STATE_ENHANCED = 689, // the music overlay's state, upper case
    P_STATE_ORIGINAL,
};
#define LINE_MAX 64
#define MARK_ESC 0xFE
#define SERIF_W 8
static int uk; // this frame: the port words and the serif cells are there

static int Len(const char* s) {
    int n = 0;
    if (!uk) {
        return (int)strlen(s);
    }
    while ((u8)s[n] != 0xFF) {
        n++;
    }
    return n;
}

static void Clear(char* line) { line[0] = uk ? (char)0xFF : 0; }

// ASCII onto the end of a line (bytes 1..BUTTON_MARKS are marks)
static void Add(char* line, const char* a) {
    char* d = line + Len(line);
    if (!uk) {
        snprintf(d, LINE_MAX - (d - line), "%s", a);
        return;
    }
    for (; *a && d < line + LINE_MAX - 3; a++) {
        if ((u8)*a <= BUTTON_MARKS) {
            *d++ = (char)MARK_ESC;
        }
        *d++ = (u8)*a <= BUTTON_MARKS ? *a
               : *a == '<'              ? MENU_CELL_LT
               : *a == '>'              ? MENU_CELL_GT
                                        : CH(*a);
    }
    *d = (char)0xFF;
}

// uk cells w (FF end) onto the end of a line, else the English en
static void AddCells(char* line, const char* w, const char* en) {
    char* d;
    if (!w) {
        Add(line, en);
        return;
    }
    for (d = line + Len(line); (u8)*w != 0xFF && d < line + LINE_MAX - 1;) {
        *d++ = *w++;
    }
    *d = (char)0xFF;
}

// the port word i under uk, else the English en
static void AddW(char* line, int i, const char* en) {
    AddCells(line, uk && i >= 0 ? Lang_Port(i) : NULL, en);
}

// A row's text: the translation file's tr (cells under uk and es, ASCII under
// en) when the file has one, else the port word, else the English text.
static void AddT(char* line, const char* tr, int word, const char* en) {
    if (tr) {
        AddCells(line, uk ? tr : NULL, tr);
    } else {
        AddW(line, word, en);
    }
}

static void LoadTranslation(void) {
    struct stat st;
    const char* path = tl_path_arg ? tl_path_arg : tl_path;
    const char* why = NULL;
    MlCoder coder;
    u32 n = 0;
    int rc;
    memset(&tl, 0, sizeof(tl));
    if (stat(path, &st)) {
        return; // no file: normal
    }
    memset(&coder, 0, sizeof(coder));
    coder.cells = Lang_Port(P_SCALE) && Lang_MenuCell(CH('A'));
    if (coder.cells) {
        coder.cmap = Lang_CellMap(&n);
        coder.n_cmap = coder.cmap ? n : 0;
    }
    rc = MenuLang_LoadFile(path, &coder, &tl, &why);
    if (rc < 0) {
        fprintf(stderr, "[menu] %s: %s, ignored\n", path, why);
    } else if (rc == 0) {
        fprintf(stderr, "[menu] %s: %d texts\n", path, tl.n);
    }
}

// the width of a line in pixels
static int Width(const char* s) {
    int i, w = 0, n = Len(s);
    for (i = 0; i < n; i++) {
        if (uk && (u8)s[i] == MARK_ESC) {
            if (i + 1 >= n) {
                break;
            }
            w += Buttons_Width(s[++i] - 1) + 1;
        } else if (!uk && (u8)s[i] <= BUTTON_MARKS) {
            w += Buttons_Width(s[i] - 1) + 1;
        } else {
            w += uk ? SERIF_W : CELL_W;
        }
    }
    return w;
}

// spaces up to x pixels
static void PadTo(char* line, int x) {
    while (Width(line) < x && Len(line) < LINE_MAX - 3) {
        Add(line, " ");
    }
}

// a serif cell's 11 rows from y: one tile per run of lit pixels
static void Cell(int x, int y, const u8* rows, u8 r, u8 g, u8 b) {
    int row, col, run;
    for (row = 0; rows && row < 11; row++) {
        for (col = 0; col < SERIF_W; col += run ? run : 1) {
#define INK(i) ((rows[row * 4 + (i) / 2] >> ((i) & 1) * 4) & 15)
            for (run = 0; col + run < SERIF_W && INK(col + run); run++) {
            }
#undef INK
            if (run) {
                Rect(x + col, y + row, run, 1, r, g, b);
            }
        }
    }
}

// a uk line: the cells' 11 rows from y - 2 (row 9 on the 5x7 baseline + 1)
static void SerifText(int x, int y, const char* s, u8 r, u8 g, u8 b) {
    static u8 warned[256];
    const u8* rows;
    int c;
    for (; (u8)*s != 0xFF; s++) {
        if ((u8)*s == MARK_ESC) {
            if ((u8)s[1] == 0xFF) { // a damaged text: no mark after it
                break;
            }
            s++;
            x += Mark(x, y, *s - 1) + 1;
            continue;
        }
        c = (u8)*s;
        rows = Lang_MenuCell(c);
        if (!rows && c != CH(' ') && !warned[c]) { // a cell with no design
            warned[c] = 1;
            fprintf(stderr, "[menu] no serif cell %02X\n", c);
        }
        Cell(x, y - 2, rows, r, g, b);
        x += SERIF_W;
    }
}

// a line of the menu in its language's font
static void Line(int x, int y, const char* s, u8 r, u8 g, u8 b) {
    if (uk) {
        SerifText(x, y, s, r, g, b);
    } else {
        Text(x, y, s, r, g, b);
    }
}

// A line in a field w px wide. A line that fits is drawn as it is. A longer one
// is cut to the field; with run it also scrolls: 1 s still, one pixel per 3
// frames to its end, 1 s still, again (the time starts when the text appears).
static int mq_now; // frames drawn
static struct {
    unsigned hash;
    int t0, seen;
} mq[6];
static void Marquee(int x, int y, int w, const char* s, u8 r, u8 g, u8 b,
                    int run) {
    int over = Width(s) - w, i, t = 0, off = 0, n = Len(s);
    unsigned h = 5381;
    if (over <= 0) {
        Line(x, y, s, r, g, b);
        return;
    }
    if (run) {
        for (i = 0; i < n; i++) {
            h = h * 33 + (u8)s[i];
        }
        for (i = 0; i < 6 && mq[i].hash != h; i++) {
        }
        if (i == 6 || mq[i].seen < mq_now - 1) { // new: the oldest slot
            if (i == 6) { // the slot not seen for the longest time
                for (i = 0, t = 1; t < 6; t++) {
                    i = mq[t].seen < mq[i].seen ? t : i;
                }
            }
            mq[i].hash = h;
            mq[i].t0 = mq_now;
        }
        mq[i].seen = mq_now;
        t = (mq_now - mq[i].t0) % (120 + over * 3);
        off = t < 60 ? 0 : MIN(over, (t - 60) / 3);
    }
    clip_x0 = x;
    clip_x1 = x + w;
    Line(x - off, y, s, r, g, b);
    clip_x0 = clip_x1 = 0;
}

// A centred box of text lines. The OT draws prims in insertion order
// inside one index (LIFO), so the text goes in first and the box last.
// Line hi is the selected one; a line in info (or -1) is light blue. The
// teleport list (box_left) also lights line box_mark, puts the lit lines on
// a red band and is at least box_min_w wide.
// A list longer than the box (sb_total lines, sb_top the first on screen,
// box lines sb_first.. show them) gets a scroll bar inside the right edge:
// a thumb as long as the part on screen, at its place.
static int box_mark = -1, box_min_w;
static int box_off = -1; // a greyed line (one frame): it does nothing
static int box_info2 = -1; // a second light blue line (one frame), as info
static int help_word = -1; // the help line under the box (one frame)
static const char* help_en;
static const char* help_tr; // its text from the translation file, or NULL
static int help_note;       // add "Needs a restart." to the help (one frame)
static int sb_first, sb_total, sb_top;
static void Box(char lines[][LINE_MAX], int count, int hi, int info) {
    char hint[LINE_MAX];
    int i, x, y, w, h, lit, vis = count - sb_first, ty, th, tl;
    int bar = sb_total > vis && vis > 0;
    u8 c;
    // the help: wider than the frame (uk: 32 cells = 256 px) it is two lines,
    // split at the last space that fits; a still wider line scrolls (Marquee)
    char hl[2][LINE_MAX];
    int fw = FbW() - 8, help_h = 0;
    Clear(hint);
    Add(hint, HINT_OK);
    Add(hint, ": ");
    AddW(hint, P_OK, "OK");
    Add(hint, "   ");
    Add(hint, HINT_BACK);
    Add(hint, ": ");
    AddW(hint, P_BACK, "Back");
    w = uk || box_left ? Width(hint) : TEXT_COLS * CELL_W;
    w = MAX(w, box_min_w);
    for (i = 0; i < count; i++) { // as wide as the longest line
        w = Width(lines[i]) > w ? Width(lines[i]) : w;
    }
    w += BORDER * 2 + (bar ? 6 : 0);
    if (!box_left) {
        w = MIN(w, FbW() - 8); // a wider line scrolls (Marquee)
    }
    h = count * LINE_H - 5 + BORDER * 2;
    if (help_en || help_note) {
        int n, k = -1;
        char sp = uk ? CH(' ') : ' ', end = uk ? (char)0xFF : 0;
        Clear(hl[0]);
        if (help_en) {
            AddT(hl[0], help_tr, help_word, help_en);
        }
        Clear(hl[1]);
        n = Len(hl[0]);
        for (i = 1; i < n; i++) {
            if (hl[0][i] == sp) {
                hl[0][i] = end;
                k = Width(hl[0]) <= fw ? i : k;
                hl[0][i] = sp;
            }
        }
        if (Width(hl[0]) > fw && k > 0) {
            memcpy(hl[1], hl[0] + k + 1, n - k - 1);
            hl[1][n - k - 1] = end;
            hl[0][k] = end;
        }
        if (help_note) { // the note: the last line, or alone
            char* to = Len(hl[0]) ? hl[1] : hl[0]; // no help: the note alone
            if (Len(hl[1])) { // a two-line help: the note ends it
                Add(hl[1], " ");
            }
            AddW(to, P_W_RESTART_NOTE, "Needs a restart.");
            if (Width(hl[1]) > fw) { // too long: the note alone
                Clear(hl[0]);
                Clear(hl[1]);
                AddW(hl[0], P_W_RESTART_NOTE, "Needs a restart.");
            }
        }
    }
    // reserved per page, not per row: the box must not move with the row
    help_h = page == PAGE_MAIN ? LINE_H : 0;
    x = box_left ? box_x : (FbW() - w) / 2;
    y = box_left ? box_y : (FbH() - h - help_h) / 2;
    if (help_h) {
        // Leave room below the box for the button hint and both help rows,
        // within the rows the display shows (800x600: 20..220).
        const int top = -(ov_y / ov_s), bottom = (ov_dh - ov_y) / ov_s;
        y = MAX(top, MIN(y, bottom - s_MusicRows - h - 3 * LINE_H - 4));
    }
    box_x = x;
    box_y = y;
    box_w = w;
    box_h = h;
    for (i = 0; i < count; i++) {
        lit = i == hi || (box_left && i == box_mark);
        c = lit ? 255 : 160;
        if (i == box_off) {
            Marquee(x + BORDER, y + BORDER + i * LINE_H,
                    w - BORDER * 2 - (bar ? 6 : 0), lines[i], 90, 90, 90,
                    i == hi);
            continue;
        }
        if ((i == info || i == box_info2) && !lit) {
            Marquee(x + BORDER, y + BORDER + i * LINE_H,
                    w - BORDER * 2 - (bar ? 6 : 0), lines[i], 128, 200, 255, 0);
            continue;
        }
        Marquee(x + BORDER, y + BORDER + i * LINE_H,
                w - BORDER * 2 - (bar ? 6 : 0), lines[i], c, c, lit ? 64 : c,
                i == hi);
    }
    if (bar) { // the thumb, then the track under it, over the red band
        ty = y + BORDER + sb_first * LINE_H - 2;
        tl = y + h - BORDER + 1 - ty;
        th = MAX(6, tl * vis / sb_total);
        ty += (tl - th) * sb_top / (sb_total - vis);
        Rect(x + w - 8, ty, 4, th, 220, 220, 220);
        Rect(x + w - 8, y + BORDER + sb_first * LINE_H - 2, 4, tl, 48, 48, 96);
    }
    sb_total = sb_first = 0;
    box_off = box_info2 = -1;
    // the button hint under the box; beside the mini map the box lets the
    // rooms under it show through, so its frame is four lines
    Line(x + BORDER, y + h + 4, hint, 255, 255, 64);
    if (help_en || help_note) { // the help, centred (split above)
        int hw, hx, l;
        for (l = 0; l < 2 && Len(hl[l]); l++) {
            hw = MIN(Width(hl[l]), fw);
            hx = (FbW() - hw) / 2;
            Marquee(hx, y + h + (l + 1) * LINE_H + 6, hw, hl[l], 128, 200, 255,
                    1);
            Rect(hx - 4, y + h + (l + 1) * LINE_H + 2, hw + 8, LINE_H + 2, 8, 8,
                 24);
        }
        help_en = NULL;
        help_tr = NULL;
        help_note = 0;
    }
    for (i = 0; box_left && i < count; i++) { // under the text, on the box
        if (i == hi || i == box_mark) {
            Rect(
                x + 2, y + BORDER + i * LINE_H - 2, w - 4, LINE_H, 150, 24, 24);
        }
    }
    semi = box_left;
    Rect(x, y + h, w, LINE_H + 2, 8, 8, 24);
    Rect(x + 2, y + 2, w - 4, h - 4, 16, 16, 48);
    semi = 0;
    if (box_left) {
        Rect(x, y, w, 2, 200, 200, 200);
        Rect(x, y + h - 2, w, 2, 200, 200, 200);
        Rect(x, y + 2, 2, h - 4, 200, 200, 200);
        Rect(x + w - 2, y + 2, 2, h - 4, 200, 200, 200);
        return;
    }
    Rect(x, y, w, h, 200, 200, 200);
}

// "< word >" onto a line
static void AddValue(char* line, int word, const char* en) {
    Add(line, "< ");
    AddW(line, word, en);
    Add(line, " >");
}

// The words of a value row and the value itself (the part after the label).
// the values at the first draw of the settings that wait for a restart, by
// variable: a menu.json reload may move or add rows
static struct {
    int* var;
    int val;
} boot_tab[MJ_MAX_ROWS];
static int n_boot;
static int BootVal(const MenuRow* r);
static int dump_mode; // --dump-menu: no window, no display to ask

static void AddOnOff(char* line, int on) {
    AddValue(line, on ? P_ON : P_OFF, on ? "On" : "Off");
}

static void ValScale(char* line, int it) {
    char tmp[40];
    int scale, lo, hi;
    (void)it;
    if (dump_mode) { // no display to ask: the setting as it is
        scale = g_IniScale;
        lo = 1;
    } else {
        Wide_MenuGet(&scale, &lo, &hi);
    }
    if (scale == WIDE_SCALE_MAX) {
        Add(line, "< ");
        AddW(line, P_MAX, "Max");
    } else if (scale) { // MAX follows hi
        sprintf(tmp, "%c %d >", scale > lo ? '<' : ' ', scale);
        Add(line, tmp);
    } else {
        Add(line, "< ");
        AddW(line, P_AUTO, "Auto");
    }
}

#ifndef __SWITCH__
static void ValFullscreen(char* line, int it) {
    (void)it;
    AddOnOff(line, dump_mode ? g_Fullscreen : Psyz_VideoGetFullscreen()); // F11 and Esc change it too
}
#endif

static void ValVoice(char* line, int it) {
    // languages by name, never a code (owner): PS1 ENGLISH, JAPANESE, PSP
    // ENGLISH
    static const char* const sets[VOICE_COUNT] = {"PS1 ", "", "PSP "};
    (void)it;
    Add(line, "< ");
    Add(line, sets[g_VoiceSet]);
    if (g_VoiceSet == 1) {
        AddW(line, P_JAPANESE, "Japanese");
    } else {
        AddW(line, P_LANG_EN, "English");
    }
    Add(line, " >");
}

static void ValMusic(char* line, int it) {
    (void)it;
    if (Music_FilesAvailable() && g_MusicFiles == 2) {
        AddValue(line, P_ALTERNATIVE, "Alternative");
    } else if (Music_FilesAvailable()) {
        AddValue(line, g_MusicFiles ? P_ENHANCED : P_ORIGINAL,
                 g_MusicFiles ? "Enhanced" : "Original");
    } else { // no files: the switch is off, the disc music plays
        Add(line, "  ");
        AddW(line, P_ORIGINAL, "Original");
        Add(line, " ");
        AddW(line, P_NOFILES, "No files");
    }
}

static void ValLanguage(char* line, int it) {
    static const char* const names[PCLANG_COUNT] = {
        "English", "Ukrainian", "Spanish"};
    (void)it;
    AddValue(line, P_LANG_EN + g_LangNext, names[g_LangNext]);
}

static void ValButtons(char* line, int it) {
    static const char* sets[BUTTON_SETS] = {"Nintendo", "Xbox", "PlayStation"};
    static const char* short_sets[BUTTON_SETS] = {"Nintendo", "Xbox", "PS"};
    (void)it;
    if (g_ButtonPick < 0) { // "< AUTO: XBOX >"
        Add(line, "< ");
        AddW(line, P_AUTO, "Auto");
        Add(line, ": ");
        Add(line, short_sets[g_ButtonSet]);
        Add(line, " >");
    } else {
        AddValue(line, -1, sets[g_ButtonPick]);
    }
}

static void ValAspect(char* line, int it) {
    (void)it;
    if (g_Aspect) {
        AddValue(line, -1, g_AspectNames[g_Aspect]);
    } else {
        AddValue(line, P_AUTO, "Auto");
    }
}

static void ValConfirm(char* line, int it) {
    (void)it;
    Add(line, "< "); // "< AUTO: (A) >": the mark that confirms
    if (g_MenuConfirm == MENU_CONFIRM_AUTO) {
        AddW(line, P_AUTO, "Auto");
        Add(line, ": ");
    }
    Add(line, HINT_OK);
    Add(line, " >");
}

static void ValPadLetters(char* line, int it) {
    (void)it;
    if (g_PadLetters) {
        Add(line, g_PadLetters == 1 ? "< Nintendo >" : "< Xbox >");
    } else {
        AddValue(line, P_AUTO, "Auto");
    }
}

static void ValSecondItems(char* line, int it) {
    (void)it;
    if (g_SecondItems) {
        AddValue(line, 1014, "Use");
    } else {
        AddValue(line, 380, "Pocket");
    }
}

static void ValLookRange(char* line, int it) {
    char tmp[40];
    (void)it;
    if (g_LookRange) {
        sprintf(tmp, "< %d >", g_LookRange);
        Add(line, tmp);
    } else {
        AddValue(line, P_OFF, "Off");
    }
}

static void ValMinimapSize(char* line, int it) {
    char tmp[40];
    (void)it;
    sprintf(tmp, "< %dx%d >", g_MinimapCells[g_MinimapSize][0],
            g_MinimapCells[g_MinimapSize][1]);
    Add(line, tmp);
}

static void ValMinimapLook(char* line, int it) {
    (void)it;
    AddValue(line, g_MinimapLook ? P_MINIMAP_PAINTED : P_MINIMAP_CLASSIC,
             g_MinimapLook ? "Painted" : "Classic");
}

static void ValCastleMap(char* line, int it) {
    static const char* const en[CASTLE_MAP_LOOKS] = {
        "Classic", "Living tiles", "Engraving",
        "Ink",     "Silhouette",   "Parchment"};
    (void)it;
    if (g_CastleMapLook && !CastleView_HasFiles()) { // the classic map shows
        AddValue(line, P_NOFILES, "No files");
        return;
    }
    AddValue(line, P_LOOK_CLASSIC + g_CastleMapLook, en[g_CastleMapLook]);
}

// the CRT names are the same in every language
static void AddShader(char* line, int shader) {
    static const struct {
        int word;
        const char* en;
    } v[] = {{P_OFF, "Off"},
             {P_SHADER_SCANLINES, "Scanlines"},
             {P_SHADER_LCD, "LCD grid"},
             {-1, "CRT zfast"},
             {-1, "CRT Easymode"},
             {-1, "CRT Geom"},
             {-1, "RetroArch"}};
    AddValue(line, v[shader].word, v[shader].en);
}

static void ValShader(char* line, int it) {
    (void)it;
    AddShader(line, Psyz_Shader);
}

// 0 is the shader of the game, then the values of shader without RetroArch
static void ValMovieFilter(char* line, int it) {
    (void)it;
    if (g_MovieFilter) {
        AddShader(line, g_MovieFilter - 1);
    } else {
        AddValue(line, P_MOVIE_AS_GAME, "As game");
    }
}

// RetroArch (the last value) only while a preset is chosen
static void ChShader(int it, int dir) {
    const int n = PSYZ_SHADER_PRESET + (g_ShaderPreset[0] != 0);
    (void)it;
    Psyz_Shader = (Psyz_Shader + dir + n) % n;
    fprintf(stderr, "[menu] shader = %d\n", Psyz_Shader);
    PortIni_Save();
}

static void ValPortraits(char* line, int it) {
    (void)it;
    AddValue(line,
             g_Portraits == 2   ? P_PORTRAITS_ORIGINAL
             : g_Portraits == 1 ? -1
                                : P_AUTO,
             g_Portraits == 2   ? "Original"
             : g_Portraits == 1 ? "HD"
                                : "Auto");
}

static void ValHudStyle(char* line, int it) {
    (void)it;
    AddValue(line, g_HudStyle ? P_HUD_IMPROVED : P_HUD_CLASSIC,
             g_HudStyle ? "Improved" : "Classic");
}

static void ValBestiary(char* line, int it) {
    static const char* const en[] = {"Buy", "From start", "Original"};
    int v = (u32)g_BestiaryMode < LEN(en) ? g_BestiaryMode : BESTIARY_BUY;

    (void)it;
    AddValue(line, P_BESTIARY_BUY + v, en[v]);
}

static void ValEasySpells(char* line, int it) {
    (void)it;
    AddValue(line,
             g_EasySpells == EASY_SPELLS_ALL       ? 945
             : g_EasySpells == EASY_SPELLS_LEARNED ? 944
                                                   : P_OFF,
             g_EasySpells == EASY_SPELLS_ALL       ? "All"
             : g_EasySpells == EASY_SPELLS_LEARNED ? "Learned"
                                                   : "Off");
}

// The list of short combos: lines of PAGE_SPELLS for the character, 0: none
// (Saturn Maria, or a backdash bound to attack or jump)
static int SpellsRows(void) {
    u8 mark[2];
    if (g_PlayableCharacter == PLAYER_ALUCARD) {
        return 8;
    }
    return (g_PlayableCharacter == PLAYER_RICHTER ||
            g_PlayableCharacter == PLAYER_MARIA) &&
                   SimpleSpells_HunterMarks(1, mark)
               ? 2
               : 0;
}

// OK opens the list; left and right change the value, and so does a tap
static void ActEasySpells(int it) {
    if (click_act || !SpellsRows()) {
        ChangeRow(it, 1);
    } else {
        page = PAGE_SPELLS;
    }
}

static void ValRelicSwitch(char* line, int it) {
    (void)it;
    AddValue(line, g_RelicToggle ? P_ORIGINAL : 262,
             g_RelicToggle ? "Stock" : "Modern");
}

static void ValRumble(char* line, int it) {
    (void)it;
    AddValue(line, g_RumbleEnabled == RUMBLE_SOUND ? P_RUMBLE_SOUND
                   : g_RumbleEnabled               ? P_RUMBLE_DAMAGE
                                                   : P_OFF,
             g_RumbleEnabled == RUMBLE_SOUND ? "Sound"
             : g_RumbleEnabled               ? "Damage"
                                             : "Off");
}

static void ValRumbleBalance(char* line, int it) {
    char tmp[40];
    (void)it;
    // short "< L100 R80 >": it fits beside the longest uk label
    Add(line, "< ");
    AddW(line, P_RUMBLE_L, "L");
    sprintf(tmp, "%d ", Haptic_BalancePercent(HAPTIC_LEFT));
    Add(line, tmp);
    AddW(line, P_RUMBLE_R, "R");
    sprintf(tmp, "%d >", Haptic_BalancePercent(HAPTIC_RIGHT));
    Add(line, tmp);
}

static void ValBalanceSet(char* line, int it) {
    static const char* const names[] = {"Port", "PS1", "Saturn", "Custom"};
    BalanceSet set = Balance_DisplayedSet();
    (void)it;
    AddValue(line, P_BALANCE_PORT + set, names[set]);
}

static void ValBalance(char* line, int it) {
    bool saturn = Balance_UsesSaturn(menu_rows[it].h->balance);
    AddValue(line, saturn ? P_BALANCE_SATURN : P_BALANCE_PS1,
             saturn ? "Saturn" : "PS1");
}

static void ValJpCards(char* line, int it) {
    (void)it;
    AddValue(line,
             g_JpCards == JP_CARDS_EXTRA ? 261
             : g_JpCards == JP_CARDS_OFF ? P_OFF
                                         : P_JP_CARDS,
             g_JpCards == JP_CARDS_EXTRA ? "Extra"
             : g_JpCards == JP_CARDS_OFF ? "Off"
                                         : "Japanese");
}

// room_edge: words 182..185 (ua_port.json, es_port.json). The row room_fill
// (words 186, 187) is a plain toggle: on, a room one map cell wide draws as
// room_edge 3 whatever this row says (wide.h Wide_EdgeMode).
static void ValRoomEdge(char* line, int it) {
    (void)it;
    AddValue(line,
             g_RoomEdge == 3   ? 185
             : g_RoomEdge == 2 ? 184
             : g_RoomEdge == 1 ? 183
                               : 182,
             g_RoomEdge == 3   ? "Seamless"
             : g_RoomEdge == 2 ? "Neighbours"
             : g_RoomEdge == 1 ? "Hybrid"
                               : "Black");
}

// room stitch is read when a stage loads. A change here loads the stage
// again when the menu closes (cheats.c Cheat_OnFrame, wide.h
// Wide_StitchReload); where that reload is refused (a boss room, a scene)
// the value waits for the next stage, and the row says so. Word 263
// (ua_port.json, es_port.json): the pairs of the list
static void ValStitch(char* line, int it) {
    (void)it;
    AddValue(line,
             g_RoomStitch == 2   ? P_AUTO
             : g_RoomStitch == 1 ? 263
                                 : P_OFF,
             g_RoomStitch == 2   ? "Auto"
             : g_RoomStitch == 1 ? "List"
                                 : "Off");
    if (g_RoomStitchUsed >= 0 && g_RoomStitchUsed != g_RoomStitch) {
        Add(line, " ");
        AddW(line, 265, "Next stage");
    }
}

static void ValCharacter(char* line, int it) {
    static const struct {
        int word;
        const char* en;
    } chars[CHEAT_CHAR_N] = {{P_GAME, "Game"},       {P_ALUCARD, "Alucard"},
                             {P_RICHTER, "Richter"},
                             {P_RICHTER_SATURN, "Richter (Saturn)"},
                             {P_MARIA_PSP, "Maria (PSP)"},
                             {P_MARIA_SATURN, "Maria (Saturn)"}};
    int shown = Cheat_CharacterNext(g_Cheat.character, 0);
    (void)it;
    AddValue(line, chars[shown].word, chars[shown].en);
}

static void ItemValue(char* line, int it) {
    const MenuRow* r = &menu_rows[it];
    char tmp[40];
    if (r->h && r->h->value) {
        r->h->value(line, it);
    } else if (r->kind == KIND_TOGGLE && r->hi == 2 && *r->var == 2) {
        AddValue(line, P_SESSION, "Session");
    } else if (r->kind == KIND_TOGGLE) {
        AddOnOff(line, *r->var);
    } else if (r->kind == KIND_NUMBER) {
        sprintf(tmp, r->fmt, *r->var); // one %d, checked by the parser
        Add(line, tmp);
    } else if (r->kind == KIND_CHOICE) { // the name of the ini value
        const char* name = *r->var >= 0 && *r->var < r->hi ? r->names[*r->var]
                                                            : "auto";
        snprintf(tmp, sizeof(tmp), "%s", name);
        // a capital first, but a multiplier stays "x2"
        if (tmp[0] >= 'a' && tmp[0] <= 'z' &&
            !(tmp[0] == 'x' && tmp[1] >= '0' && tmp[1] <= '9')) {
            tmp[0] -= 32;
        }
        AddValue(line, -1, tmp);
    }
}

// the settings that wait for a restart, as they are at the first draw
static void BootValues(void) {
    int it, k;
    EnsureMenu();
    for (it = 0; it < n_rows; it++) {
        if (!menu_rows[it].restart) {
            continue;
        }
        for (k = 0; k < n_boot && boot_tab[k].var != menu_rows[it].var; k++) {
        }
        if (k == n_boot && n_boot < MJ_MAX_ROWS) {
            boot_tab[n_boot].var = menu_rows[it].var;
            boot_tab[n_boot++].val = *menu_rows[it].var;
        }
    }
}
static int BootVal(const MenuRow* r) {
    int k;
    for (k = 0; k < n_boot; k++) {
        if (boot_tab[k].var == r->var) {
            return boot_tab[k].val;
        }
    }
    return *r->var;
}

// a setting read once at the start, changed since: it waits for a restart
// (the help line says so; the title Options restart by themselves)
static int RestartPending(const MenuRow* r) {
    if (r->h && r->h->value == ValLanguage) {
        return g_LangNext != g_Lang;
    }
    return r->restart && r->var && *r->var != BootVal(r);
}
static int AnyRestartPending(void) {
    int it;
    for (it = 0; it < n_rows; it++) {
        if (RestartPending(&menu_rows[it])) {
            return 1;
        }
    }
    return 0;
}

static void DrawMain(void) {
    char lines[MAX_CAT_ROWS + 2][LINE_MAX]; // + the server address lines
    int n = MainRows(), i, it, col = 0, line, vis, ed[2], ns = StatusRows(ed);
    int msg_line = -1; // a line that holds a message, not its row
    BootValues();
    for (i = 0; i < n; i++) {
        it = cat_rows[cat][i];
        Clear(lines[i]);
        if (RoleOf(it) == ROLE_CHARACTER && msg_timer > 0) { // why not
            msg_timer--;
            AddW(lines[i], msg_word, msg);
            msg_line = i;
            continue;
        }
        if (RoleOf(it) == ROLE_RESTART && msg_timer > 0) { // the restart did not start
            msg_timer--;
            AddW(lines[i], P_NO, "No:");
            Add(lines[i], " ");
            Add(lines[i], msg);
            continue;
        }
        if (exit_armed == it) {
            const int test = menu_rows[it].h->activate == ActBench;
            if (uk) {
                AddW(lines[i],
                     test                        ? 848
                     : RoleOf(it) == ROLE_EXIT ? P_AGAIN
                                                 : 264,
                     "Exit:");
                Add(lines[i], " ");
                Add(lines[i], HINT_OK);
            } else {
                int quit = RoleOf(it) == ROLE_EXIT;
                Add(lines[i], test ? "Test: " : quit ? "Exit: " : "Restart: ");
                Add(lines[i], HINT_OK);
                Add(lines[i], test   ? " again to start"
                              : quit ? " again to quit"
                                     : " again to restart");
            }
            continue;
        }
        AddT(lines[i], menu_rows[it].tr, menu_rows[it].word, menu_rows[it].en);
        if (HAS_VALUE(it) && Width(lines[i]) > col) {
            col = Width(lines[i]);
        }
    }
    col += uk ? SERIF_W : CELL_W; // the values in one column
    for (i = 0; i < n; i++) {
        it = cat_rows[cat][i];
        if (HAS_VALUE(it) && i != msg_line) {
            // a value too wide for the box (uk "< Додатково >") loses the
            // spaces inside its arrows, then moves left, never into the name
            char v[LINE_MAX];
            int st = col, k, n;
            // Box keeps 6 px of the right edge for the scroll bar
            int avail = FbW() - 8 - 2 * BORDER - (MainLines() > MainVis() ? 6 : 0);
            char sp = uk ? CH(' ') : ' ';
            char lt = uk ? MENU_CELL_LT : '<', gt = uk ? MENU_CELL_GT : '>';
            Clear(v);
            ItemValue(v, it);
            if (st + Width(v) > avail) {
                n = Len(v);
                for (k = n - 2; k > 0; k--) { // " >" before "<" " "
                    if (v[k] == sp && v[k + 1] == gt) {
                        memmove(v + k, v + k + 1, n - k);
                        n--;
                        break;
                    }
                }
                if (n > 1 && v[0] == lt && v[1] == sp) {
                    memmove(v + 1, v + 2, n - 1);
                }
                // PadTo works in whole cells: round down, never past avail
                k = uk ? SERIF_W : CELL_W;
                st = MAX(MIN(st, (avail - Width(v)) / k * k), Width(lines[i]));
            }
            PadTo(lines[i], st);
            AddCells(lines[i], uk ? v : NULL, v);
        }
    }
    // an address line goes under its server row; the lines after it move
    // down. The last first, so the rows above keep their lines.
    for (i = ns - 1; i >= 0; i--) {
        char tmp[40];
        int e = ed[i], lines_n = n + (ns - 1 - i);
        memmove(lines[e + 2], lines[e + 1], sizeof(lines[0]) * (lines_n - e - 1));
        Clear(lines[e + 1]);
        snprintf(tmp, sizeof(tmp), uk ? "%.28s" : "  %.29s",
                 RowStatus(cat_rows[cat][e]));
        Add(lines[e + 1], tmp);
    }
    i = ns ? ed[0] + 1 : -1; // light blue, the second one too (box_info2)
    // the help of the selected row
    it = CatItem();
    // the test keeps its "save first" line on the second press
    if (exit_armed != it || menu_rows[it].h->activate == ActBench) {
        help_word = menu_rows[it].help;
        help_en = menu_rows[it].help_en;
        help_tr = menu_rows[it].tr_help;
    }
    // ALL ITEMS gives less without the Saturn files: the pack word says so
    // (the shipped uk/es menu.json help says "all", so it must not win here)
    if (menu_rows[it].var == &g_Cheat.items && !Saturn_Installed()) {
        help_word = CHEAT_PS1_ITEMS_HELP_WORD;
        help_en = "You have all PS1 weapons, items and relics.";
        help_tr = NULL;
    }
    if (RoleOf(it) == ROLE_TELEPORT && g_GameState != Game_Play) {
        help_word = P_W_NOGAME;
        help_en = "Start or load a game to use the teleport.";
        help_tr = NULL;
    }
    help_note = RestartPending(&menu_rows[it]);
    // the lines on screen: main_top .. + MainVis(), the selected one in them
    col = MainLineOf(sel);
    if (col < main_top) {
        main_top = col;
    } else if (col >= main_top + MainVis()) {
        main_top = col - MainVis() + 1;
    }
    main_top = MAX(0, MIN(main_top, MainLines() - MainVis()));
    sb_total = MainLines();
    sb_top = main_top;
    vis = MainVis();
    line = col - main_top;
    for (it = 0; it < n && g_GameState != Game_Play; it++) {
        if (RoleOf(cat_rows[cat][it]) == ROLE_TELEPORT) {
            box_off = MainLineOf(it) - main_top; // grey: nowhere to go
        }
    }
    box_info2 = ns > 1 ? ed[1] + 2 - main_top : -1;
    Box(lines + main_top, vis, line, i < 0 ? -1 : i - main_top);
}

// --dump-menu <lang> (run.py test menu_dump): the text of every row, no
// window. One tab-separated line per row: category, row id, label, value
// ("-": the row has none), help. A line is printed raw, as ItemValue and
// AddW make it, before DrawMain fits it to the box. en: ASCII, a byte
// outside 32..126 as \xNN. uk and es: the cell codes in hex.
static void DumpField(const char* s) {
    int i, n = Len(s);
    for (i = 0; i < n; i++) {
        if (uk) {
            printf(i ? " %02X" : "%02X", (u8)s[i]);
        } else if (s[i] >= 32 && s[i] < 127) {
            putchar(s[i]);
        } else {
            printf("\\x%02X", (u8)s[i]);
        }
    }
}

static void DumpRow(const char* cat_name, int it) {
    char text[LINE_MAX];
    printf("%s\t%s\t", cat_name, menu_rows[it].id);
    Clear(text);
    AddT(text, menu_rows[it].tr, menu_rows[it].word, menu_rows[it].en);
    DumpField(text);
    printf("\t");
    if (HAS_VALUE(it)) {
        Clear(text);
        ItemValue(text, it);
        DumpField(text);
    } else {
        printf("-");
    }
    printf("\t");
    Clear(text);
    AddT(text, menu_rows[it].tr_help, menu_rows[it].help, menu_rows[it].help_en);
    DumpField(text);
    printf("\n");
}

// 0: done; 2: bad language; 3: the pack of that language is not there
int PortMenu_DumpMenu(const char* lang, bool switch_rows) {
    char used[MJ_MAX_ROWS] = {0};
    int want = !strcmp(lang, "en")   ? PCLANG_EN
               : !strcmp(lang, "uk") ? PCLANG_UK
               : !strcmp(lang, "es") ? PCLANG_ES
                                     : -1;
    int c, i, it;
    if (want < 0) {
        fprintf(stderr, "--dump-menu: the language is en, uk or es\n");
        return 2;
    }
    g_LangNext = want;
    Lang_Init();
    if (g_Lang != want) { // Lang_Init fell back to English
        fprintf(stderr, "[dump-menu] no %s pack: not dumped\n", lang);
        return 3;
    }
    dump_mode = 1;
    menu_view = switch_rows ? MJ_SWITCH : MJ_PC; // the rows of that platform
    LoadMenu(1);
    // the values a first run has: PortIni_Load resets these to the defaults
    g_IniScale = INI_DEFAULT_scale;
    g_RumbleEnabled = INI_DEFAULT_rumble;
    g_RumbleMin = INI_DEFAULT_rumble_min;
    g_RumbleMax = INI_DEFAULT_rumble_max;
    g_RumbleDistance = INI_DEFAULT_rumble_distance;
    g_RumbleBalance = INI_DEFAULT_rumble_balance;
    g_BalanceToggles = INI_DEFAULT_balance_toggles;
    PortMenu_LoadIniDefaults(); // menu.json "defaults" over the built-in values
    PortIni_ApplyDefaults();
    BootValues();
    uk = Lang_Port(P_SCALE) && Lang_MenuCell(CH('A'));
    i = PortMenu_ConfirmEast();
    hint_ok[0] = i ? 2 : 3;
    hint_back[0] = i ? 3 : 2;
    printf("# lang %s variant %s\n", lang, switch_rows ? "switch" : "pc");
    printf("# category\trow\tlabel\tvalue\thelp\n");
    for (c = 0; c < n_cats; c++) {
        for (i = 0; cat_rows[c][i] >= 0; i++) {
            it = cat_rows[c][i];
            used[it] = 1;
            DumpRow(mj.cats[c].id, it);
        }
    }
    for (it = 0; it < n_rows; it++) { // in no page: listed last
        // no id: a row of the other platform, or one that was skipped
        if (!used[it] && menu_rows[it].id) {
            DumpRow("none", it);
        }
    }
    fflush(stdout);
    return 0;
}

// ---- the Options of the title screen (title_options.h) ------------------------

int g_SelTitleReturn; // the file select asks for the title menu (sel.h)

int PortMenu_TitleMenuOn(void) {
    // a recording holds the presses of the menu it was made with: START
    // keeps its old meaning while one runs
    return g_TitleMenu && !Replay_IsActive();
}

// the submenus open above "title_options": the page, the row that opened it
// and its place among the rows shown. Not the stack of the L3+R3 menu.
static struct {
    int page, it, row;
} title_up[MJ_MAX_CATS];
static int title_depth, title_gen;

void PortMenu_TitleOpen(void) {
    LoadMenu(0);
    BootValues();
    title_depth = 0;
    title_gen = menu_gen;
    // the L3+R3 menu sets this when it draws; it may not have drawn yet
    uk = Lang_Port(P_SCALE) && Lang_MenuCell(CH('A'));
}

// 1: the row, or its ini key, is on page p or on a submenu under it
static int OnPage(const MjMenu* m, int p, const MenuRow* r, int depth) {
    int i;
    for (i = 0; i < m->cats[p].n_rows; i++) {
        const MjRow* d = &m->rows[m->cats[p].rows[i]];
        // by handler too: a renamed row with a developer handler (stitch,
        // balance_set ...) and some other ini key still does its work
        if (!strcmp(d->id, r->id) || (d->ini[0] && !strcmp(d->ini, r->ini)) ||
            (d->handler[0] && r->h && !strcmp(d->handler, r->h->name))) {
            return 1;
        }
        // depth: pages that open each other must not run for ever
        if (d->opens_cat >= 0 && depth < 3 &&
            OnPage(m, d->opens_cat, r, depth + 1)) {
            return 1;
        }
    }
    return 0;
}

// the cheats the title screen offers: they wait in memory for the game.
// Not TELEPORT (needs a room) and not CHARACTER (a new game and a load set it
// again, Cheat_ResetCharacter).
static int TitleCheat(const MenuRow* r) {
    static const char* const keys[] = {
        "cheat_refill", "cheat_invincible", "cheat_walls", "cheat_items",
        "cheat_map",          "cheat_max_level",      "cheat_luck",
        "cheat_hp",           "cheat_mp",             "cheat_hearts",
        "cheat_stats",        "cheat_str",            "cheat_con",
        "cheat_int",          "cheat_alucard_level",  "cheat_familiar_level",
        "cheat_gold_mult",    "cheat_exp_mult",
        "cheat_familiar_exp_mult"};
    size_t i;
    for (i = 0; r->ini && (r->kind == KIND_TOGGLE || r->kind == KIND_CHOICE) &&
                i < sizeof(keys) / sizeof(*keys);
         i++) {
        if (!strcmp(r->ini, keys[i])) {
            return 1;
        }
    }
    return 0;
}

// A plain setting, BACK, a submenu of title pages, a cheat, the key screen or
// the rumble test. Else no row or key of the built-in DEVELOPER page or its
// submenus and no denied key, even from a file edited by hand.
static int TitleAllowed(int it) {
    static MjMenu def;
    static int def_ok;
    const MenuRow* r = &menu_rows[it];
    int p;
    if (!r->id) { // skipped by the parser
        return 0;
    }
    if (r->h && (!strcmp(r->h->name, "back") || !strcmp(r->h->name, "keys") ||
                 !strcmp(r->h->name, "rumble_test") ||
                 !strcmp(r->h->name, "hw_test") ||
                 !strcmp(r->h->name, "shader_page") ||
                 !strcmp(r->h->name, "easy_spells"))) {
        return 1;
    }
    if (r->kind == KIND_CATEGORY) {
        return !r->h && r->opens > 0 &&
               MenuJson_IsTitlePage(mj.cats[r->opens].id);
    }
    if (TitleCheat(r)) { // before the next test: 100% MAP is a developer row
        return 1;
    }
    if (!HAS_VALUE(it) || (r->h && r->h->activate) || !r->ini ||
        PortIni_Denied(r->ini) || !strcmp(r->ini, "debug_audio_haptic")) {
        return 0;
    }
    if (!def_ok) {
        def_ok = !MenuJson_Parse(g_MenuDefault[0].text, g_MenuDefault[0].len,
                                 "built-in", menu_view, CheckRow, &def);
    }
    p = def_ok ? PageOf(&def, "developer") : -1;
    return p < 0 || !OnPage(&def, p, r, 0);
}

// the menu row of title row n, -1: none; *count: how many there are
static int TitleRow(int n, int* count) {
    int p, i, found = -1, c = 0;
    EnsureMenu();
    if (title_gen != menu_gen) { // read again: the page numbers changed
        title_gen = menu_gen;
        title_depth = 0;
    }
    p = title_depth ? title_up[title_depth - 1].page
                    : PageOf(&mj, "title_options");
    for (i = 0; p >= 0 && cat_rows[p][i] >= 0; i++) {
        if (TitleAllowed(cat_rows[p][i])) {
            if (c++ == n) {
                found = cat_rows[p][i];
            }
        }
    }
    if (count) {
        *count = c;
    }
    return found;
}

int PortMenu_TitleRows(void) {
    int n;
    TitleRow(-1, &n);
    return n;
}

// 1: a setting that is read once at the start was changed (title Options)
int PortMenu_TitleRestartPending(void) {
    return AnyRestartPending();
}

// sotn.ini first, then the same restart as the L3+R3 Restart row; 0: it
// could not start (the title menu stays open)
int PortMenu_TitleRestart(void) {
    PortIni_Save();
    return Restart();
}

int PortMenu_TitleBack(void) {
    TitleRow(-1, NULL); // drops a stale stack
    return title_depth ? title_up[--title_depth].row : -1;
}

int PortMenu_TitleConfirm(int row) {
    const int it = TitleRow(row, NULL);
    const MenuRow* r;
    int i, to;
    if (it < 0) {
        return TITLE_NOTHING;
    }
    r = &menu_rows[it];
    if (HAS_VALUE(it) && !(r->h && r->h->activate == ActEasySpells &&
                           SpellsRows())) {
        ChangeRow(it, 1);
        return TITLE_CHANGED;
    }
    if (r->kind == KIND_CATEGORY) {
        // a page that is already open above goes back up to it, so BACK
        // always ends
        to = r->opens;
        if (to == PageOf(&mj, "title_options")) {
            title_depth = 0;
            return TITLE_ENTERED;
        }
        for (i = 0; i < title_depth; i++) {
            if (title_up[i].page == to) {
                title_depth = i + 1;
                return TITLE_ENTERED;
            }
        }
        if (title_depth >= MJ_MAX_CATS) {
            return TITLE_NOTHING;
        }
        title_up[title_depth].page = to;
        title_up[title_depth].it = it;
        title_up[title_depth++].row = row;
        return TITLE_ENTERED;
    }
    if (!strcmp(r->h->name, "back")) {
        return TITLE_LEAVE;
    }
    if (!strcmp(r->h->name, "rumble_test")) {
        Haptic_StartTest();
    } else if (!strcmp(r->h->name, "hw_test")) { // the test page alone
        is_open = 1;
        keys_only = 1;
        exit_armed = NO_ROW;
        msg_timer = 0;
        HwTestOpen(sel);
    } else if (r->h->activate == ActEasySpells) { // the list alone
        is_open = 1;
        keys_only = 1;
        exit_armed = NO_ROW;
        msg_timer = 0;
        page = PAGE_SPELLS;
    } else if (!strcmp(r->h->name, "shader_page")) {
        is_open = 1;
        keys_only = 1;
        exit_armed = NO_ROW;
        msg_timer = 0;
        ShaderPageOpen(sel);
    } else { // "keys": the key screen of the port menu, over the title
        is_open = 1;
        keys_only = 1;
        page = PAGE_CONTROLS;
        sel = ctl_top = 0;
        capture = 0;
        exit_armed = NO_ROW;
        msg_timer = 0;
    }
    return TITLE_CHANGED;
}

char Buttons_FaceLetter(int b);

// a menu line (cells under uk and es, else ASCII) as UTF-8
static void LineUtf8(const char* line, char* out, int cap) {
    u32 n_map = 0;
    const u8* map = uk ? Lang_CellMap(&n_map) : NULL;
    int i, n = 0, len = Len(line);
    for (i = 0; i < len && n < cap - 3; i++) {
        const u8 c = line[i];
        u32 cp = c, k;
        if (uk && c == MARK_ESC) {
            if (i + 1 >= len) {
                break;
            }
            cp = (u8)line[++i];
        } else if (uk) {
            cp = c == (u8)MENU_CELL_LT   ? '<'
                 : c == (u8)MENU_CELL_GT ? '>'
                                         : c + 0x20;
            // the pack's own cells; a Cyrillic letter before its look-alike
            for (k = 0; map && k < n_map && c != (u8)MENU_CELL_LT &&
                        c != (u8)MENU_CELL_GT;
                 k++) {
                const u8* m = map + k * ML_CMAP_REC;
                const u32 v = m[0] | m[1] << 8 | m[2] << 16;
                if (m[4] == c) {
                    cp = v;
                    if (v >= 0x400 && v < 0x500) {
                        break;
                    }
                    while (++k < n_map) {
                        const u8* o = map + k * ML_CMAP_REC;
                        const u32 w = o[0] | o[1] << 8 | o[2] << 16;
                        if (o[4] == c && w >= 0x400 && w < 0x500) {
                            cp = w;
                            break;
                        }
                    }
                    break;
                }
            }
        }
        if (cp == 2 || cp == 3) {
            cp = Buttons_FaceLetter(cp - 1); // the title fonts use a letter
        }
        if (cp < 0x80) {
            if (cp >= 0x20) {
                out[n++] = (char)cp;
            }
        } else if (cp < 0x800) {
            out[n++] = (char)(0xC0 | cp >> 6);
            out[n++] = (char)(0x80 | (cp & 0x3F));
        } else {
            out[n++] = (char)(0xE0 | cp >> 12);
            out[n++] = (char)(0x80 | (cp >> 6 & 0x3F));
            out[n++] = (char)(0x80 | (cp & 0x3F));
        }
    }
    out[n] = 0;
}

void PortMenu_TitleRowText(int row, int part, char* out, int cap) {
    const int it = TitleRow(row, NULL);
    char line[LINE_MAX];
    out[0] = 0;
    if (it < 0) {
        return;
    }
    const MenuRow* r = &menu_rows[it];
    if (part == TITLE_ROW_VALUE && !HAS_VALUE(it)) {
        return;
    }
    Clear(line);
    if (part == TITLE_ROW_LABEL) {
        AddT(line, r->tr, r->word, r->en);
    } else if (part == TITLE_ROW_HELP) {
        AddT(line, r->tr_help, r->help, r->help_en);
    } else {
        ItemValue(line, it);
    }
    LineUtf8(line, out, cap);
    if (part == TITLE_ROW_VALUE && r->kind == KIND_TOGGLE) {
        // on and off are words here, with no "< >" (the restart note stays)
        char* end = strstr(out, " >");
        if (!strncmp(out, "< ", 2) && end) {
            memmove(end, end + 2, strlen(end + 2) + 1);
            memmove(out, out + 2, strlen(out + 2) + 1);
        }
    }
}

int PortMenu_TitleRowChange(int row, int dir) {
    const int it = TitleRow(row, NULL);
    if (it < 0 || !HAS_VALUE(it)) {
        return 0;
    }
    ChangeRow(it, dir);
    return 1;
}

int PortMenu_TitleSerif(int part) {
    EnsureMenu();
    return mj.title_serif[part];
}

void PortMenu_TitleHeading(char* out, int cap) {
    char line[LINE_MAX];
    out[0] = 0;
    TitleRow(-1, NULL);
    if (!title_depth) {
        return;
    }
    const MenuRow* r = &menu_rows[title_up[title_depth - 1].it];
    Clear(line);
    AddT(line, r->tr, r->word, r->en);
    LineUtf8(line, out, cap);
}

// What the code does: ON is saved in sotn.ini, so it stays after a restart;
// SESSION is saved as off. A cheat that is on applies to every game that is
// started or loaded, and a save keeps what it gave.
const char* PortMenu_TitleWarning(int row, int n) {
    static const char* const text[2][3][2] = {
        {{"Cheat on. It stays on, even after a restart, until turned off.",
          "A saved game keeps what the cheat gave."},
         {"Чит увімкнено. Діє й після перезапуску, доки не вимкнете.",
          "Збереження запам'ятає те, що дав чит."},
         {"Truco activo. Sigue tras reiniciar, hasta que lo quites.",
          "La partida guardada conserva lo que dio el truco."}},
        {{"Cheat on for this session. It is off after a restart.",
          "A saved game keeps what the cheat gave."},
         {"Чит увімкнено на сеанс. Після перезапуску вимкнеться.",
          "Збереження запам'ятає те, що дав чит."},
         {"Truco activo en esta sesión. Al reiniciar se quita.",
          "La partida guardada conserva lo que dio el truco."}}};
    const int it = TitleRow(row, NULL);
    if (it < 0 || !TitleCheat(&menu_rows[it]) || !*menu_rows[it].var) {
        return NULL;
    }
    // a multiplier's 2 is x5, not Session
    return text[menu_rows[it].kind == KIND_TOGGLE && *menu_rows[it].var == 2]
               [g_Lang == PCLANG_UK   ? 1
                : g_Lang == PCLANG_ES ? 2
                                      : 0][n & 1];
}

// a name onto a line, at most n characters, the first one a capital
static void AddCut(char* line, const char* s, int n) {
    char tmp[24];
    snprintf(tmp, MIN(n + 1, (int)sizeof(tmp)), "%s", s);
    tmp[0] -= tmp[0] >= 'a' && tmp[0] <= 'z' ? 32 : 0;
    Add(line, tmp);
}

// a gamepad input: the mark of its position in the button set, or a name
static void AddPadInput(char* line, int code) {
    static const struct {
        const char* sdl;
        s8 mark;
        s16 word;
        const char* en;
    } pads[] = {
        {"x", 0, -1, ""},         {"b", 1, -1, ""},
        {"a", 2, -1, ""},         {"y", 3, -1, ""},
        {"righttrigger", 4, -1, ""}, {"leftshoulder", 5, -1, ""},
        {"rightshoulder", 6, -1, ""}, {"lefttrigger", 7, -1, ""},
        {"back", 8, -1, ""},      {"start", 9, -1, ""},
        {"dpup", 10, 205, "Up"},  {"dpdown", 10, 206, "Down"},
        {"dpleft", 10, 207, "Left"}, {"dpright", 10, 208, "Right"},
    };
    const char* name = Psyz_PadsInputName(PSYZ_INPUT_GAMEPAD, code);
    char m[2] = {0, 0};
    int i;
    if (code < 0) {
        Add(line, "-");
        return;
    }
    for (i = 0; i < LEN(pads); i++) {
        if (!strcmp(name, pads[i].sdl)) {
            m[0] = 1 + pads[i].mark;
            Add(line, m);
            if (*pads[i].en) {
                Add(line, " ");
                AddW(line, pads[i].word, pads[i].en);
            }
            return;
        }
    }
    if (!strcmp(name, "leftstick") || !strcmp(name, "rightstick")) {
        Add(line, g_ButtonSet == BUTTONS_PSX ? (name[0] == 'l' ? "L3" : "R3")
                                             : (name[0] == 'l' ? "LS" : "RS"));
        return;
    }
    AddCut(line, name, 8);
}

static void AddPadOf(char* line, u16 mask) {
    int bit = 0;
    while (bit < 15 && !(mask >> bit & 1)) {
        bit++;
    }
    AddPadInput(line, Psyz_PadsMap(PSYZ_INPUT_GAMEPAD, bit, PSYZ_INPUT_QUERY));
}

static void AddKeyInput(char* line, int code) {
    AddCut(line, code < 0 ? "-" : Psyz_PadsInputName(PSYZ_INPUT_KEY, code),
           10);
}

// a line of PAGE_SPELLS: "name  [mark]+[mark]" with the marks in one column
static void SpellsLine(char* line, int col, const u8 mark[2]) {
    char m[4] = {(char)(mark[0] + 1), '+', (char)(mark[1] + 1), 0};
    PadTo(line, col);
    Add(line, m);
}

static void DrawSpells(void) {
    char lines[11][LINE_MAX];
    char cells[SPELL_NAME_CELLS + 2];
    const int rows = SpellsRows();
    const int jump = rows == 8; // Alucard: High jump under the spells
    const int cell = uk ? SERIF_W : CELL_W;
    int i, col = 0;
    u8 mark[2];

    for (i = 0; i <= rows + jump + 1; i++) {
        Clear(lines[i]);
    }
    AddW(lines[0], 942, "Easy spells");
    for (i = 0; i < rows; i++) {
        char* line = lines[i + 1];
        if (rows == 2) { // Richter and PSP Maria
            AddW(line, i ? 529 : 530, i ? "High jump" : "Blade dash");
        } else {
            Lang_SjisName(g_SpellDefs[i].name, cells);
            if (uk) {
                AddCells(line, cells, "");
            } else { // the English cells are ASCII - 0x20
                char* c;
                for (c = cells; (u8)*c != 0xFF; c++) {
                    *c += 0x20;
                }
                *c = 0;
                Add(line, cells);
            }
        }
        col = MAX(col, Width(line) + 2 * cell);
    }
    if (jump) {
        AddW(lines[rows + 1], 529, "High jump");
        col = MAX(col, Width(lines[rows + 1]) + 2 * cell);
    }
    for (i = 0; i < rows; i++) {
        if (rows == 2) {
            SimpleSpells_HunterMarks(i + 1, mark);
        } else {
            SimpleSpells_Marks(i, mark);
        }
        SpellsLine(lines[i + 1], col, mark);
    }
    if (jump) {
        SimpleSpells_HighJumpMarks(mark);
        SpellsLine(lines[rows + 1], col, mark);
    }
    AddW(lines[rows + jump + 1], P_BACK, "Back");
    Box(lines, rows + jump + 2, rows + jump + 1, 0);
}

static void DrawControls(void) {
    char lines[CTL_LINES + 1][LINE_MAX], cell[LINE_MAX], tmp[8];
    int i, k, w, col1 = 0, col2 = 0, gap = 2 * (uk ? SERIF_W : CELL_W);
    // the columns: as wide as their longest text on any line
    for (i = 0; i <= N_CTL_BUTTONS; i++) {
        Clear(cell);
        if (i < N_CTL_BUTTONS) {
            AddW(cell, ctl_rows[i].word, ctl_rows[i].en);
        } else {
            AddW(cell, P_BUTTON, "Button");
        }
        col1 = Width(cell) > col1 ? Width(cell) : col1;
        Clear(cell);
        if (i < N_CTL_BUTTONS) {
            AddKeyInput(cell, Psyz_PadsMap(PSYZ_INPUT_KEY, ctl_rows[i].bit,
                                           PSYZ_INPUT_QUERY));
        } else {
            AddW(cell, P_KEYBOARD, "Keyboard");
        }
        col2 = Width(cell) > col2 ? Width(cell) : col2;
    }
    col1 += gap;
    col2 = CTL_KEYS ? col1 + col2 + gap : col1;
    if (sel < ctl_top) {
        ctl_top = sel;
    } else if (sel >= ctl_top + CTL_LINES) {
        ctl_top = sel - CTL_LINES + 1;
    }
    // the header: the column names, or the capture prompt and its seconds
    Clear(lines[0]);
    if (capture) {
        AddW(lines[0], P_PRESS, "Press a key or button");
        sprintf(tmp, " %d", (capture + 59) / 60);
        Add(lines[0], tmp);
    } else {
        AddW(lines[0], P_BUTTON, "Button");
        PadTo(lines[0], col1);
        if (CTL_KEYS) {
            AddW(lines[0], P_KEYBOARD, "Keyboard");
            PadTo(lines[0], col2);
        }
        AddW(lines[0], P_GAMEPAD, "Gamepad");
    }
    for (i = 1; i <= CTL_LINES; i++) {
        k = ctl_top + i - 1;
        Clear(lines[i]);
        if (k == CTL_RESET) {
            AddW(lines[i], P_DEFAULTS, "Reset to defaults");
        } else if (k == CTL_BACK) {
            AddW(lines[i], P_BACK, "Back");
        } else {
            AddW(lines[i], ctl_rows[k].word, ctl_rows[k].en);
            PadTo(lines[i], col1);
            if (CTL_KEYS) {
                AddKeyInput(lines[i], Psyz_PadsMap(PSYZ_INPUT_KEY,
                                                   ctl_rows[k].bit,
                                                   PSYZ_INPUT_QUERY));
                PadTo(lines[i], col2);
            }
            w = Psyz_PadsMap(PSYZ_INPUT_GAMEPAD, ctl_rows[k].bit,
                             PSYZ_INPUT_QUERY);
            AddPadInput(lines[i], w);
        }
    }
    sb_first = 1;
    sb_total = N_CTL;
    sb_top = ctl_top;
    Box(lines, CTL_LINES + 1, sel - ctl_top + 1, 0);
}

// Which game has a place (CastleRoom.src): the Saturn only, the PlayStation
// only, or both. A stage is one if every room of it is; a boss fight takes
// the src of the room it is in.
static int StageSrc(int stage) {
    int i, src = -1;
    for (i = 0; i < g_CastleRoomCount; i++) {
        if (g_CastleRooms[i].stage == stage) {
            src = src < 0 || src == g_CastleRooms[i].src ? g_CastleRooms[i].src
                                                          : ROOM_BOTH;
        }
    }
    return src < 0 ? ROOM_BOTH : src;
}

static int ItemSrc(int id) {
    int i;
    if (id < 0) {
        return ROOM_BOTH;
    }
    if (id >= ITEM_ROOM) {
        return g_CastleRooms[id - ITEM_ROOM].src;
    }
    if (id < ITEM_BOSS) {
        return StageSrc(id);
    }
    for (i = 0; i < g_CastleRoomCount; i++) {
        if (ItemHas(id, &g_CastleRooms[i])) {
            return g_CastleRooms[i].src;
        }
    }
    return StageSrc(g_CheatBosses[id - ITEM_BOSS].stage);
}

// "[SS] " (Saturn only), "[PS] " (PlayStation only); both: blanks (pad) or
// nothing
static void AddTag(char* line, int src, int pad) {
    Add(line, src == ROOM_SATURN ? "[SS] " : src == ROOM_PSX ? "[PS] "
                                         : pad               ? "     "
                                                             : "");
}

// "[SS] SATURN  [PS] PSX": what the tags mean (no tag: in both games)
static void AddLegend(char* line) {
    Add(line, "[SS] ");
    AddW(line, P_SATURN, "Saturn");
    Add(line, "  [PS] PSX");
}

// "NO0   ROOM 3" onto a line
static void AddRoom(char* line, const struct CastleRoom* rm) {
    char tmp[16];
    sprintf(tmp, "%-5s ", Castle_StageName(rm->stage));
    Add(line, tmp);
    AddW(line, P_ROOM, "Room");
    sprintf(tmp, " %d", rm->room);
    Add(line, tmp);
}

static void DrawChoose(void) {
    char lines[MAX_OWNERS][LINE_MAX];
    int i;
    for (i = 0; i < n_owners; i++) {
        Clear(lines[i]);
        AddRoom(lines[i], owners[i]);
    }
    Box(lines, n_owners, sel, -1);
}

// an enemy name of g_EnemyDefs (cells, FF end; uk after Lang_Init)
static void AddEnemy(char* line, int id) {
    const u8* s;
    char tmp[32];
    int n = 0;

    // The Garden loads this enemy record after the boss list can open.
    if (id == 0x194) {
        AddW(line, P_SKELETON_LEADER, "Skeleton leader");
        return;
    }
    // CEN fills Maria's record (e_maria_pc.c); the Saturn stages reuse 400.
    // P_MARIA (enum below): the CHARACTER value "Maria"
    if (id == ENEMY_MARIA) {
        AddW(line, P_MARIA, "Maria");
        return;
    }
    s = (const u8*)g_EnemyDefs[id].name;
    if (!s) { // an enemy with no name: the boss list crashed on it (0.8.140)
        fprintf(stderr, "[menu] enemy %d has no name\n", id);
        Add(line, "???");
        return;
    }
    if (uk) {
        AddCells(line, (const char*)s, "");
        return;
    }
    for (; *s != 0xFF && n < (int)sizeof(tmp) - 1; s++) {
        tmp[n++] = *s + 0x20;
    }
    tmp[n] = 0;
    Add(line, tmp);
}

// "SLOGRA / GAIBON": the names of a boss fight; a third name is left out
// ("...")
static void AddNames(char* line, const struct CheatBoss* b) {
    AddEnemy(line, b->enemy[0]);
    if (b->enemy[1]) {
        Add(line, " / ");
        AddEnemy(line, b->enemy[1]);
    }
    if (b->enemy[2]) {
        Add(line, " ...");
    }
}

// "NZ0  SLOGRA / GAIBON": the castle stage of the fight and the names
static void AddBoss(char* line, const struct CheatBoss* b) {
    char tmp[8];
    sprintf(
        tmp, "%-4s ", Castle_StageName(b->host != 0xFF ? b->host : b->stage));
    Add(line, tmp);
    AddTag(line, ItemSrc(ITEM_BOSS + (int)(b - g_CheatBosses)), 1);
    AddNames(line, b);
}

// The bestiary picture of a boss (the librarian's, BIN/MONSTER.BIN: 96x112
// 15-bit pixels a record) at half size: one tile per run of one colour in a
// row. Read when the boss changes. Only a raw 0 pixel is clear (0x8000 is
// opaque black, the librarian draws it so); a half size pixel is the mean of
// the opaque ones of its 2x2, clear when 3 or 4 of them are clear. It lies on
// a dark box, so black art stays black (on the old grey box Doppleganger,
// mostly black, came out as grey holes).
#define PIC_W 48
#define PIC_H 56
static struct {
    u8 x, y, w, r, g, b;
} pic[3000];
static int pic_n, pic_of = -1;

static void LoadPicture(int bestiary) {
    static u16 px[0x5800 / 2];
    static int half[PIC_W]; // a row at half size, -1 clear, else 0x7FFF rgb
    int x, y, i, n, r, g, b, run;
    u16 c;
    pic_of = bestiary;
    pic_n = 0;
    if (FileReadToBuf(SOTN_DATA_DIR "/BIN/MONSTER.BIN", px, bestiary * 0x5800,
                      sizeof(px)) < 96 * 112 * 2) {
        fprintf(stderr, "[menu] no bestiary picture %d\n", bestiary);
        return;
    }
    for (y = 0; y < PIC_H; y++) {
        for (x = 0; x < PIC_W; x++) {
            n = r = g = b = 0;
            for (i = 0; i < 4; i++) {
                c = px[(y * 2 + (i >> 1)) * 96 + x * 2 + (i & 1)];
                if (c) {
                    n++;
                    r += c & 31;
                    g += c >> 5 & 31;
                    b += c >> 10 & 31;
                }
            }
            half[x] = n < 2 ? -1 : r / n | g / n << 5 | b / n << 10;
        }
        for (x = 0; x < PIC_W; x += run) {
            for (run = 1; x + run < PIC_W && half[x + run] == half[x]; run++) {
            }
            if (half[x] >= 0 && pic_n < LEN(pic)) {
                pic[pic_n].x = x;
                pic[pic_n].y = y;
                pic[pic_n].w = run;
                pic[pic_n].r = (half[x] & 31) << 3;
                pic[pic_n].g = (half[x] >> 5 & 31) << 3;
                pic[pic_n++].b = (half[x] >> 10 & 31) << 3;
            }
        }
    }
}

static void DrawPicture(int x, int y, int bestiary) {
    int i;
    if (bestiary != pic_of) {
        LoadPicture(bestiary);
    }
    for (i = 0; i < pic_n; i++) {
        Rect(x + pic[i].x, y + pic[i].y, pic[i].w, 1, pic[i].r, pic[i].g,
             pic[i].b);
    }
    if (pic_n) { // a dark box in a grey frame, under the picture
        Rect(x, y, PIC_W, PIC_H, 8, 8, 16);
        Rect(x - 2, y - 2, PIC_W + 4, PIC_H + 4, 200, 200, 200);
    }
}

static void ClipRect(int x, int y, int w, int h, int vx0, int vy0, int vx1,
                     int vy1, u8 r, u8 g, u8 b);
static void ClipTileRect(int x, int y, int w, int h, int vx0, int vy0, int vx1,
                         int vy1, u8 r, u8 g, u8 b, bool pixels);

// the room the player is in
static int IsHero(const struct CastleRoom* rm) {
    return g_LastRoom.active && rm->stage == g_LastRoom.stage &&
           rm->room == g_LastRoom.room;
}

// tint[cy][cx] = v on the cells room rm owns
static void TintRoom(u8 tint[64][64], const struct CastleRoom* rm, int v) {
    int x, y;
    for (y = rm->top; y <= rm->bottom && y < 64; y++) {
        for (x = rm->left; x <= rm->right && x < 64; x++) {
            if (Owns(rm, x, y)) {
                tint[y][x] = v;
            }
        }
    }
}

// the frame pixel of texel t of cells s/16 px from origin o16: four texels a
// cell, as even as whole pixels allow; the wall texel keeps a pixel (texel 0,
// or texel 3 in the inverted castle, turned 180 degrees: round down there)
static int TexPos(int o16, int s, int t, int inv) {
    int a = (o16 + (t >> 2) * s) >> 4, b = (o16 + ((t >> 2) + 1) * s) >> 4;
    return a + ((b - a) * (t & 3) + (inv ? 0 : 3)) / 4;
}

static const u8 red[3] = {255, 40, 40}, yellow[3] = {255, 240, 150},
                white[3] = {255, 255, 255};

// The game's map of castle c (0 normal, 1 inverted; map_px) from origin
// (ox, oy), cells s/16 px, clipped to x0..x1, y0..y1: one tile per run of
// one colour in a texel row. The room colour of a cell with tint 1 is hi,
// with tint 2 white; dim: two thirds bright.
static void DrawCastle(int c, int ox, int oy, int s, int x0, int y0, int x1,
                       int y1, u8 tint[64][64], const u8* hi, int dim,
                       bool pixels) {
#define KEY(X) (map_px[c][Y][X] == 1 ? 16 + tint[Y >> 2][(X) >> 2] : map_px[c][Y][X])
    const u8* rgb;
    int X, Y, e, k, py, ph, px;
    for (Y = 0; Y < 256; Y++) {
        py = TexPos(oy, s, Y, c);
        ph = TexPos(oy, s, Y + 1, c) - py;
        if (ph <= 0 || py + ph <= y0 || py >= y1) {
            continue;
        }
        for (X = 0; X < 256; X = e) {
            k = KEY(X);
            for (e = X + 1; e < 256 && KEY(e) == k; e++) {
            }
            if (!k) {
                continue;
            }
            rgb = k == 18 ? white : k == 17 ? hi : map_rgb[k >= 16 ? 1 : k];
#ifndef __SWITCH__
            if (k > 18) { // the developer map: tint 3 + a stage colour
                rgb = g_CmPalette[k - 19];
            }
#endif
            px = TexPos(ox, s, X, c);
            ClipTileRect(px, py, TexPos(ox, s, e, c) - px, ph, x0, y0, x1, y1,
                         dim ? rgb[0] * 2 / 3 : rgb[0],
                         dim ? rgb[1] * 2 / 3 : rgb[1],
                         dim ? rgb[2] * 2 / 3 : rgb[2], pixels);
        }
    }
#undef KEY
}

// The mini map of the list page: the game's map of one castle, dimmed, the
// rooms of the selected line red, the player's room white. It fits
// the view right of the list box; a narrow view (4:3) gets the whole view
// behind the half transparent box.
static void DrawMini(int it) {
    static int bbox_of = -1, l, t, r, bt;
    static u8 tint[64][64];
    const struct CastleRoom* rm;
    int i, x0, y0, x1, y1, vx0, vy0, vx1, vy1, x, y, w, h, hi;

    ViewRect(&vx0, &vy0, &vx1, &vy1);
    if (it >= ITEM_ROOM) {
        mini_castle = g_CastleRooms[it - ITEM_ROOM].stage & 0x20;
    } else if (IS_BOSS(it) && g_CheatBosses[it - ITEM_BOSS].host != 0xFF) {
        mini_castle = g_CheatBosses[it - ITEM_BOSS].host & 0x20;
    } else if (it >= 0 && it < ITEM_BOSS) {
        mini_castle = it & 0x20;
    } else if (it < 0) {
        mini_castle = g_StageId & 0x20;
    }
    if (bbox_of != mini_castle) { // the cells the castle's rooms cover
        bbox_of = mini_castle;
        mini_user = 0;
        l = t = 63;
        r = bt = 0;
        for (i = 0; i < g_CastleRoomCount; i++) {
            rm = &g_CastleRooms[i];
            if ((rm->stage & 0x20) == mini_castle) {
                l = MIN(l, rm->left);
                t = MIN(t, rm->top);
                r = MAX(r, rm->right);
                bt = MAX(bt, rm->bottom);
            }
        }
    }
    x0 = box_x + box_w + 6;
    x0 = vx1 - 4 - x0 < 150 ? vx0 + 4 : x0;
    x1 = vx1 - 4;
    y0 = vy0 + 4;
    y1 = vy1 - 4;
    mini_fit = r < l ? 0
                     : MIN(((x1 - x0) << 4) / (r - l + 1),
                           ((y1 - y0) << 4) / (bt - t + 1));
    if (!mini_user || !mini_s) {
        mini_s = mini_fit;
        mini_ox = (x1 << 4) - (r + 1) * mini_s; // right aligned, centred rows
        mini_oy = ((y0 + y1) << 3) - (t + bt + 1) * mini_s / 2;
    }
    if (!mini_user && mini_s) {
        // the rooms of the selected line must show beside the list box, not
        // behind it: centre their box in the free part of the view
        int fx0 = x0, fy0 = y0, hl = 99, ht = 99, hr = -1, hb = -1;
        if (x0 <= box_x + box_w) { // the map runs behind the box
            if (x1 - (box_x + box_w + 6) >= 40) {
                fx0 = box_x + box_w + 6; // right of the box
            } else {
                fy0 = box_y + box_h + 6; // under the box
            }
        }
        for (i = 0; i < g_CastleRoomCount; i++) {
            rm = &g_CastleRooms[i];
            if ((rm->stage & 0x20) == mini_castle && ItemHas(it, rm)) {
                hl = MIN(hl, rm->left);
                ht = MIN(ht, rm->top);
                hr = MAX(hr, rm->right);
                hb = MAX(hb, rm->bottom);
            }
        }
        if (hr >= 0) {
            int sx0 = (mini_ox + hl * mini_s) >> 4;
            int sx1 = (mini_ox + (hr + 1) * mini_s) >> 4;
            int sy0 = (mini_oy + ht * mini_s) >> 4;
            int sy1 = (mini_oy + (hb + 1) * mini_s) >> 4;
            if (sx0 < fx0 || sx1 > x1 || sy0 < fy0 || sy1 > y1) {
                mini_ox += (((fx0 + x1) << 3) - ((sx0 + sx1) << 3));
                mini_oy += (((fy0 + y1) << 3) - ((sy0 + sy1) << 3));
            }
        }
    }
    mini_x0 = x0;
    mini_y0 = y0;
    mini_x1 = x1;
    mini_y1 = y1;
    memset(tint, 0, sizeof(tint));
    for (i = 0; mini_s && i < g_CastleRoomCount; i++) {
        rm = &g_CastleRooms[i];
        hi = ItemHas(it, rm);
        if ((rm->stage & 0x20) != mini_castle || (!hi && !IsHero(rm))) {
            continue;
        }
        TintRoom(tint, rm, hi ? 1 : 2);
        x = (mini_ox + rm->left * mini_s) >> 4;
        y = (mini_oy + rm->top * mini_s) >> 4;
        w = ((mini_ox + (rm->right + 1) * mini_s) >> 4) - x;
        h = ((mini_oy + (rm->bottom + 1) * mini_s) >> 4) - y;
        // a red ring round a small boss room (a cell or two at 720p)
        if (hi && it >= ITEM_BOSS && w < 8 && h < 8) { // a boss or a room
            ClipRect(x - 4, y - 4, w + 8, 1, x0, y0, x1, y1, 255, 40, 40);
            ClipRect(x - 4, y + h + 3, w + 8, 1, x0, y0, x1, y1, 255, 40, 40);
            ClipRect(x - 4, y - 3, 1, h + 6, x0, y0, x1, y1, 255, 40, 40);
            ClipRect(x + w + 3, y - 3, 1, h + 6, x0, y0, x1, y1, 255, 40, 40);
        }
    }
    if (mini_s) {
        DrawCastle(mini_castle != 0, mini_ox, mini_oy, mini_s, x0, y0, x1, y1,
                   tint, red, 1, false);
    }
    Rect(vx0, vy0, vx1 - vx0, vy1 - vy0, 8, 8, 24); // the background last
}

// "MARBLE GALLERY": the area name of a stage
static void AddZone(char* line, int id) {
    const char* uk_name = uk ? Lang_Zone(id) : NULL;
    if (uk_name) {
        AddCells(line, uk_name, "");
    } else {
        AddCut(line, Castle_ZoneName(id), 23);
    }
}

// the line of list item id: "NO0  MARBLE GALLERY", "NZ0  SLOGRA / GAIBON"
static void ItemLine(char* line, int id) {
    char tmp[8];
    if (id == ITEM_MAP) {
        AddW(line, P_CASTLE_MAP, "Castle map");
    } else if (id == ITEM_BOSSES) {
        AddW(line, P_BOSS, "Boss");
        Add(line, " >");
    } else if (id >= ITEM_ROOM) { // "ROOM 3  2x1", or the boss fought there
        const struct CastleRoom* r = &g_CastleRooms[id - ITEM_ROOM];
        int b;
        AddW(line, P_ROOM, "Room");
        sprintf(tmp, " %-3d ", r->room);
        Add(line, tmp);
        for (b = 0; b < g_CheatBossCount; b++) {
            if (g_CheatBosses[b].host == r->stage &&
                g_CheatBosses[b].host_room == r->room) {
                AddNames(line, &g_CheatBosses[b]);
                return;
            }
        }
        sprintf(tmp, "%dx%d", r->right - r->left + 1, r->bottom - r->top + 1);
        Add(line, tmp);
    } else if (IS_BOSS(id)) {
        AddBoss(line, &g_CheatBosses[id - ITEM_BOSS]);
    } else {
        sprintf(tmp, "%-4s ", Castle_StageName(id));
        Add(line, tmp);
        AddTag(line, StageSrc(id), 1);
        AddZone(line, id);
    }
}

// The widest line of the list page, on screen or not: the box keeps that
// width while the list scrolls, so the mini map beside it stays put under
// the pointer.
static int ListWidth(void) {
    // [2]: the room list of stage w_stage
    static int w[3], w_uk[3] = {-1, -1, -1}, w_stage = -1;
    char line[LINE_MAX];
    int i, k = list_stage >= 0 ? 2 : list_boss, *pw = &w[k];
    if (w_uk[k] == uk && (k < 2 || w_stage == list_stage)) {
        return *pw;
    }
    w_uk[k] = uk;
    w_stage = k == 2 ? list_stage : w_stage;
    *pw = 0;
    for (i = 0; i < n_items; i++) {
        Clear(line);
        ItemLine(line, items[i]);
        *pw = MAX(*pw, Width(line));
    }
    return *pw;
}

// a line cut to w pixels (lines of plain cells, no button marks)
static void ClipTo(char* line, int w) {
    int n = Len(line);
    while (n > 0 && Width(line) > w) {
        line[--n] = uk ? (char)0xFF : 0;
    }
}

#include "shader_page.h" // PAGE_SHADER

// "NO0  MARBLE GALLERY" lines, or the boss list with the boss picture
static void DrawList(void) {
    char lines[CTL_LINES + 1][LINE_MAX], tmp[40];
    const struct CastleRoom* rm = NULL;
    int i, vx0, vy0, vx1, vy1, id, n = ListLines(), b = -1;
    if (sel < list_top) {
        list_top = sel;
    } else if (sel >= list_top + n) {
        list_top = sel - n + 1;
    }
    if (mark_cx >= 0 && list_boss) {
        rm = RoomAt(mark_cx, mark_cy, mark_c, ITEM_ANY);
    } else if (mark_cx >= 0) {
        b = BossAt(mark_cx, mark_cy, mark_c);
    }
    // the box keeps the width of its widest line, but not so wide that the
    // mini map (150 px from the box, DrawMini) must go behind it
    ViewRect(&vx0, &vy0, &vx1, &vy1);
    box_min_w = MIN(ListWidth(), vx1 - vx0 - 164 - BORDER * 2);
    Clear(lines[0]);
    if (msg_timer > 0) {
        msg_timer--;
        AddW(lines[0], msg_word, msg);
    } else if (rm) { // the place of the room under the pointer
        AddTag(lines[0], rm->src, 0);
        AddZone(lines[0], rm->stage);
        ClipTo(lines[0], box_min_w); // the header never widens the box
        box_mark = 0;
    } else if (b >= 0) { // the boss of the room under the pointer
        AddTag(lines[0], ItemSrc(ITEM_BOSS + b), 0);
        AddNames(lines[0], &g_CheatBosses[b]);
        ClipTo(lines[0], box_min_w);
        box_mark = 0;
    } else if (list_stage >= 0) { // the room list: its area
        AddTag(lines[0], StageSrc(list_stage), 0);
        AddZone(lines[0], list_stage);
        ClipTo(lines[0], box_min_w);
    } else {
        AddW(lines[0], list_boss ? P_BOSS : P_TELEPORT,
             list_boss ? "Boss" : "Teleport");
        Add(lines[0], "  ");
        AddLegend(lines[0]);
    }
    for (i = 1; i <= n; i++) {
        Clear(lines[i]);
        ItemLine(lines[i], items[list_top + i - 1]);
    }
    box_left = 1;
    box_x = vx0 + 4;
    box_y = vy0 + 4;
    sb_first = 1;
    sb_total = n_items;
    sb_top = list_top;
    Box(lines, n + 1, sel - list_top + 1, 0);
    box_left = box_min_w = 0;
    box_mark = -1;
    id = sel < n_items ? items[sel] : ITEM_MAP;
    if (IS_BOSS(id)) {
        DrawPicture(box_x + 4, box_y + box_h + LINE_H + 8,
                    g_CheatBosses[id - ITEM_BOSS].bestiary);
    }
    DrawMini(id);
}

// a rect clipped to the view
static void ClipTileRect(int x, int y, int w, int h, int vx0, int vy0, int vx1,
                         int vy1, u8 r, u8 g, u8 b, bool pixels) {
    if (x < vx0) {
        w -= vx0 - x;
        x = vx0;
    }
    if (y < vy0) {
        h -= vy0 - y;
        y = vy0;
    }
    if (x + w > vx1) {
        w = vx1 - x;
    }
    if (y + h > vy1) {
        h = vy1 - y;
    }
    if (pixels) {
        TileRect(x, y, w, h, r, g, b);
    } else {
        Rect(x, y, w, h, r, g, b);
    }
}

static void ClipRect(int x, int y, int w, int h, int vx0, int vy0, int vx1,
                     int vy1, u8 r, u8 g, u8 b) {
    ClipTileRect(x, y, w, h, vx0, vy0, vx1, vy1, r, g, b, false);
}

// MARK_BOSS, MARK_SAVE, MARK_WARP
static const char* mark_names[] = {"Boss", "Save", "Warp"};
static const u8 mark_rgb[][3] = {{255, 64, 255}, {230, 40, 40}, {255, 220, 0}};

// The hints under the map, over a band that hides the rooms: the pad
// buttons, then (PC) the mouse, packed into lines as wide as the view.
// Sets map_bottom, the top of the band.
static void DrawMapHints(int x0, int x1, int y1) {
    char seg[8][LINE_MAX], lines[6][LINE_MAX];
    int n = 0, n_pad, i, k = 0, wmax = x1 - x0 - 8, mouse = LEN(lines);
    const char* gap = uk ? " " : ": ";
    for (i = 0; i < LEN(seg); i++) {
        Clear(seg[i]);
    }
    Add(seg[n], HINT_OK), Add(seg[n], " "), AddW(seg[n++], P_GO, "Go");
    Add(seg[n], HINT_BACK), Add(seg[n], " "), AddW(seg[n++], P_LIST, "List");
    Add(seg[n], "\x0B "), AddW(seg[n++], P_MOVE, "Move"); // the D-pad
    Add(seg[n], "\x06/\x07 "), AddW(seg[n++], P_SCALE, "Zoom"); // L1/R1
    Add(seg[n], HINT_CASTLE), Add(seg[n], gap);
    AddW(seg[n++], castle ? P_NORMAL : P_INVERTED,
         castle ? "Normal" : "Inverted");
    n_pad = n;
#ifndef __SWITCH__
    AddW(seg[n], P_CLICK, "Click"), Add(seg[n], ": "), AddW(seg[n++], P_GO, "Go");
    AddW(seg[n], P_WHEEL, "Wheel"), Add(seg[n], ": ");
    AddW(seg[n++], P_SCALE, "Zoom");
    AddW(seg[n], P_DRAG, "Drag"), Add(seg[n], ": "), AddW(seg[n++], P_PAN, "Pan");
#endif
    // a line takes segments while they fit; the mouse starts a new line,
    // light blue
    Clear(lines[0]);
    for (i = 0; i < n; i++) {
        if (Len(lines[k]) && k + 1 < LEN(lines) &&
            (i == n_pad ||
             Width(lines[k]) + 2 * SERIF_W + Width(seg[i]) > wmax)) {
            Clear(lines[++k]);
        }
        if (i == n_pad) {
            mouse = k;
        }
        if (Len(lines[k])) {
            Add(lines[k], "  ");
        }
        AddCells(lines[k], uk ? seg[i] : NULL, seg[i]);
    }
    map_bottom = y1 - (k + 1) * LINE_H;
    for (i = 0; i <= k; i++) {
        Line(x0 + 4, map_bottom + i * LINE_H + 3, lines[i],
             i >= mouse ? 128 : 255, i >= mouse ? 200 : 255,
             i >= mouse ? 255 : 64);
    }
    Rect(x0, map_bottom, x1 - x0, y1 - map_bottom, 8, 8, 24);
}

static void DrawMap(void) {
    static u8 tint[64][64];
    static int view[4] = {-1}; // the logged zoom, origin and castle
    const struct CastleRoom* rm;
    char line[LINE_MAX], legend[3][LINE_MAX], tmp[24];
    int i, j, x0, y0, x1, y1, x, y, w, my0;

    ViewRect(&x0, &y0, &x1, &y1);
    my0 = y0 + 2 * LINE_H;

    // text first: drawn on top (LIFO)
    FindOwners(cur_x, cur_y);
    // the castle name looks like a menu toggle: a tap on it switches
    Clear(line);
    AddValue(line, castle ? P_INVERTED : P_NORMAL, castle ? "Inverted" : "Normal");
    Add(line, "  ");
    // every room of the cell: a cell of rooms of one size (NP3 over NO3 at
    // the entrance) names them all, A opens CHOOSE (C106: a room count alone
    // hid the names)
    for (i = 0; i < n_owners; i++) {
        sprintf(tmp, "%s%s ", i ? "  " : "", Castle_StageName(owners[i]->stage));
        Add(line, tmp);
        AddW(line, P_ROOM, "Room");
        sprintf(tmp, " %d", owners[i]->room);
        Add(line, tmp);
#ifndef __SWITCH__
        if (dev_map) { // the size in map cells and the kind
            static const char* const kinds[] = {"", " save", " load", " redir"};
            sprintf(tmp, " %dx%d%s", owners[i]->right - owners[i]->left + 1,
                    owners[i]->bottom - owners[i]->top + 1,
                    kinds[DevKind(owners[i])]);
            Add(line, tmp);
        }
#endif
    }
    if (!n_owners) {
        Add(line, "-");
    }
    Line(x0 + 4, y0 + 3, line, 255, 255, 255);
    Clear(legend[0]);
    AddLegend(legend[0]);
    x = x1 - 4 - Width(legend[0]);
    if (x >= x0 + 4 + Width(line) + 2 * SERIF_W) { // where it fits
        Line(x, y0 + 3, legend[0], 128, 200, 255);
    }
    DrawMapHints(x0, x1, y1);
#ifndef __SWITCH__
    if (dev_map && g_DevKeys) { // the developer keys: a line of their own over the hints
        char keys[LINE_MAX];
        map_bottom -= LINE_H;
        Clear(keys);
        Add(keys, "F1 colour  F3 overlay  Tab room  F2 close");
        Line(x0 + 4, map_bottom + 3, keys, 128, 255, 255);
        Rect(x0, map_bottom, x1 - x0, LINE_H, 8, 8, 24);
    }
#endif
    if (map_fit) {
        map_fit = 0;
        FitCastle(x0, my0, x1, map_bottom);
    }
    // line 2: a message, else the place or the boss of the room under the
    // cursor, and the legend right aligned where it fits
    Clear(line);
    if (msg_timer > 0) {
        msg_timer--;
        AddW(line, msg_word, msg);
        Line(x0 + 4, y0 + 3 + LINE_H, line, 255, 120, 80);
    } else if (n_owners) {
        i = BossAt(cur_x, cur_y, castle);
        if (i >= 0) {
            AddTag(line, ItemSrc(ITEM_BOSS + i), 0);
            AddNames(line, &g_CheatBosses[i]);
        } else if (*Castle_ZoneName(owners[0]->stage)) {
            AddTag(line, owners[0]->src, 0);
            AddZone(line, owners[0]->stage);
        } else {
            Add(line, Castle_StageName(owners[0]->stage));
        }
        Line(x0 + 4, y0 + 3 + LINE_H, line, 255, 240, 150);
    }
#ifndef __SWITCH__
    if (dev_map && dev_typing) { // under the place: the typed room
        Clear(line);
        Add(line, "Room (no1 10), Enter goes, Tab cancels: ");
        Add(line, dev_text);
        Add(line, frame & 16 ? "_" : " ");
        Line(x0 + 4, y0 + 3 + 2 * LINE_H, line, 128, 255, 255);
        Rect(x0, y0 + 2 * LINE_H, Width(line) + 8, LINE_H, 8, 8, 24);
    }
#endif
    if (msg_timer <= 0) { // the legend: each word in its marker colour
        for (w = 0, i = 0; i < 3; i++) {
            Clear(legend[i]);
            AddW(legend[i], P_BOSS + i, mark_names[i]);
            w += Width(legend[i]) + (i ? (uk ? SERIF_W : CELL_W) : 0);
        }
        x = x1 - 4 - w;
        for (i = 0; i < 3 && x >= x0 + 4 + Width(line) + 2 * SERIF_W; i++) {
            // save and teleporter in the map's own colours
            const u8* c = i ? map_rgb[i == 1 ? 4 : 5] : mark_rgb[MARK_BOSS];
            Line(x, y0 + 3 + LINE_H, legend[i], c[0], c[1], c[2]);
            x += Width(legend[i]) + (uk ? SERIF_W : CELL_W);
        }
    }
    // the stick's free cursor: a white cross with a black edge, over the
    // cursor frame
    if (free_on) {
        x = free_x16 >> 4;
        y = free_y16 >> 4;
        ClipRect(x - 4, y, 9, 1, x0, my0, x1, map_bottom, 255, 255, 255);
        ClipRect(x, y - 4, 1, 9, x0, my0, x1, map_bottom, 255, 255, 255);
        ClipRect(x - 5, y - 1, 11, 3, x0, my0, x1, map_bottom, 0, 0, 0);
        ClipRect(x - 1, y - 5, 3, 11, x0, my0, x1, map_bottom, 0, 0, 0);
    }
    // The cursor, the ring and the boss marks sit on the cells, so they are
    // drawn in map pixels, m of them a unit, clipped as the castle.
    const int m = map_m;
#define MARK_RECT(x, y, w, h, r, g, b)                                       \
    ClipTileRect(x, y, w, h, x0 * m, my0 * m, x1 * m, map_bottom * m, r, g,  \
                 b, true)
    // cursor: a blinking frame
    x = PxX(cur_x) - m;
    y = PxY(cur_y) - m;
    w = PxX(cur_x + 1) - PxX(cur_x) + 2 * m;
    if (frame & 16) {
        MARK_RECT(x, y, w, m, 255, 255, 0);
        MARK_RECT(x, y + w - m, w, m, 255, 255, 0);
        MARK_RECT(x, y, m, w, 255, 255, 0);
        MARK_RECT(x + w - m, y, m, w, 255, 255, 0);
    }
    // the hero room: a thin ring grows off its edge and fades, on its own
    // period (47 frames, sotn.ini), prime to the cursor blink (32)
    if (g_MapHeroPulse) {
        int t = frame % g_MapHeroPeriod, ex, hx, hy, hw, hh;
        u8 c;
        for (i = 0; i < g_CastleRoomCount; i++) {
            rm = &g_CastleRooms[i];
            if ((rm->stage & 0x20) != castle || !IsHero(rm)) {
                continue;
            }
            hx = PxX(rm->left);
            hy = PxY(rm->top);
            hw = PxX(rm->right + 1) - hx;
            hh = PxY(rm->bottom + 1) - hy;
            // grows by about a third of a cell (min 2 units), fades 255 -> 80
            ex = m + t * MAX(2 * m, (PxX(1) - PxX(0)) / 3) / g_MapHeroPeriod;
            c = 255 - 175 * t / g_MapHeroPeriod;
            MARK_RECT(hx - ex, hy - ex, hw + 2 * ex, m, c, c, c);
            MARK_RECT(hx - ex, hy + hh + ex - m, hw + 2 * ex, m, c, c, c);
            MARK_RECT(hx - ex, hy - ex, m, hh + 2 * ex, c, c, c);
            MARK_RECT(hx + hw + ex - m, hy - ex, m, hh + 2 * ex, c, c, c);
            break;
        }
    }
    // boss markers over the rooms: a square in the middle of each boss
    // room (save rooms and teleporters have their colours in the map)
    for (i = 0; i < g_CastleMarkCount; i++) {
        const struct CastleMark* mk = &g_CastleMarks[i];
        if ((mk->castle & 0x20) != castle || mk->kind != MARK_BOSS) {
            continue;
        }
        w = (PxX(mk->left + 1) - PxX(mk->left)) * 2 / 3;
        w = w < 3 * m ? 3 * m : w;
        x = (PxX(mk->left) + PxX(mk->right + 1) - w) / 2;
        y = (PxY(mk->top) + PxY(mk->bottom + 1) - w) / 2;
        MARK_RECT(x, y, w, w, mark_rgb[mk->kind][0], mark_rgb[mk->kind][1],
                  mark_rgb[mk->kind][2]);
    }
#ifndef __SWITCH__
    if (dev_map) {
        // the player: a blinking dot at his map pixel, a black edge round it
        if (g_LastRoom.active && (g_StageId & 0x20) == castle) {
            const int px = PLAYER.posX.i.hi + g_Tilemap.scrollX.i.hi;
            const int py = PLAYER.posY.i.hi + g_Tilemap.scrollY.i.hi;
            x = FullMap_Floor(
                ox16 + g_Tilemap.left * zoom16 + px * zoom16 / 256, 16);
            y = FullMap_Floor(
                oy16 + g_Tilemap.top * zoom16 + py * zoom16 / 256, 16);
            if (frame & 8) {
                MARK_RECT(x - m, y - m, 3 * m, 3 * m, 255, 0, 255);
            }
            MARK_RECT(x - 2 * m, y - 2 * m, 5 * m, 5 * m, 0, 0, 0);
        }
        // the stitch pairs: a bar on the seam of two side-by-side rooms.
        // Green merges (white: a built-in pair), yellow after its boss,
        // red does not merge
        for (i = 0; (dev_over & 1) && i < CM_LEN(g_CmSeams); i++) {
            static const u8 rgb[][3] = {
                {60, 255, 60}, {255, 220, 0}, {255, 60, 60}, {255, 255, 255}};
            const CmSeamRow* s = &g_CmSeams[i];
            j = DevStage(s->stage);
            if (j < 0 || (j & 0x20) != castle) {
                continue;
            }
            y = PxY(s->y0) + 2 * m;
            MARK_RECT(PxX(s->x) - m, y, 3 * m, PxY(s->y1 + 1) - m - y,
                      rgb[s->cls][0], rgb[s->cls][1], rgb[s->cls][2]);
        }
        // room_edge 3: a bar inside the room at the side of the class, on
        // its map row. Cyan seamless, orange near
        for (i = 0; (dev_over & 2) && i < CM_LEN(g_CmFills); i++) {
            const CmFillRow* f = &g_CmFills[i];
            j = DevStage(f->stage);
            if (j < 0 || (j & 0x20) != castle) {
                continue;
            }
            w = MAX(m, (PxX(f->x + 1) - PxX(f->x)) / 6);
            x = f->side ? PxX(f->x + 1) - w : PxX(f->x) + m;
            y = PxY(f->row) + 2 * m;
            if (f->cls == CM_FILL_SEAMLESS) {
                MARK_RECT(x, y, w, PxY(f->row + 1) - m - y, 0, 220, 255);
            } else {
                MARK_RECT(x, y, w, PxY(f->row + 1) - m - y, 255, 150, 0);
            }
        }
    }
#endif
#undef MARK_RECT
    // the game's map; the rooms under the cursor light yellow, the room of
    // the player white
    memset(tint, 0, sizeof(tint));
#ifndef __SWITCH__
    if (dev_map && dev_colors) { // each room in the colour of its stage
        memcpy(tint, dev_tint[castle != 0], sizeof(tint));
    }
#endif
    for (j = 0; j < n_owners; j++) {
        TintRoom(tint, owners[j], 1);
    }
    for (i = 0; i < g_CastleRoomCount; i++) {
        if ((g_CastleRooms[i].stage & 0x20) == castle &&
            IsHero(&g_CastleRooms[i])) {
            TintRoom(tint, &g_CastleRooms[i], 2);
        }
    }
    DrawCastle(castle != 0, ox16, oy16, zoom16, x0 * m, my0 * m, x1 * m,
               map_bottom * m, tint, yellow, 0, true);
    if (view[0] != zoom16 || view[1] != ox16 || view[2] != oy16 ||
        view[3] != castle) {
        view[0] = zoom16, view[1] = ox16, view[2] = oy16, view[3] = castle;
        fprintf(stderr, "[menu] map view: zoom16 %d origin %d,%d castle %d\n",
                zoom16, ox16 >> 4, oy16 >> 4, castle != 0);
    }
    // the background last
    Rect(x0, y0, x1 - x0, y1 - y0, 8, 8, 24);
}

// ---- debug overlay ------------------------------------------------------------

int g_OverlayOn = INI_DEFAULT_overlay, g_FpsOn = INI_DEFAULT_fps;
int g_MusicOverlayOn = INI_DEFAULT_music_overlay;
// show_loading_text off by default: too quick to read (owner, 2026-11-26)
int g_SkipCdRooms = INI_DEFAULT_skip_cd_rooms;
int g_ShowLoadingText = INI_DEFAULT_show_loading_text;
int g_RoomEdgeFade = INI_DEFAULT_room_edge_fade;
int g_DevKeys = INI_DEFAULT_dev_keys; // sotn.ini dev_keys: F2, F5, Shift+F5
int g_RoomEdge = INI_DEFAULT_room_edge;
int g_RoomFill = INI_DEFAULT_room_fill;
int g_RoomFillDim = INI_DEFAULT_room_fill_dim;
int g_RoomFillDamage = INI_DEFAULT_room_fill_damage;
int g_RoomSlide = INI_DEFAULT_room_slide;
int g_RoomSlideTime = INI_DEFAULT_room_slide_time;
int g_RoomFog = INI_DEFAULT_room_fog;
int g_RoomLight = INI_DEFAULT_room_light;
int g_ElevatorFront = INI_DEFAULT_elevator_front_ornaments;
int g_HudLiquidSim = INI_DEFAULT_hud_liquid_motion;
int g_HudStyle = INI_DEFAULT_hud_style;
u32 g_ElevatorOrnTimer;                       // the elevator entity, game.h
static int room_num = -1; // the index in g_api.o.rooms, as the teleport uses
int PortMenu_Room(void) { return room_num; }
static int fps;

static const char* StageLabel(int stage) {
    static char hex[8];
    const char* name = Castle_StageName(stage);
    if (name[0] != '?') {
        return name;
    }
    sprintf(hex, "ST%02X", stage & 0xFF);
    return hex;
}

struct WarpTarget g_LastRoom;

void PortMenu_OnRoom(const RoomLoadDef* def, int cx, int cy) {
    const RoomHeader* r = (const RoomHeader*)(def - 1);
    room_num = r - g_api.o.rooms;
    g_LastRoom = (struct WarpTarget){1, g_StageId, room_num, cx, cy};
    Wide_ClearRoomRebuild();
    // player position in the new room's pixels: the cell gives the high
    // byte, the player position on screen the low byte (the room change
    // wraps it to the cell the same way, 5087C.c)
    const char* zone = Castle_ZoneName(g_StageId); // "" for a boss stage
    fprintf(stderr, "[room] %s%s%s%s id %02X room %d cell %d,%d pos %d,%d\n",
            StageLabel(g_StageId), *zone ? " (" : "", zone, *zone ? ")" : "",
            g_StageId & 0xFF, room_num, cx, cy,
            (cx - r->left) * 256 + (PLAYER.posX.i.hi & 0xFF),
            (cy - r->top) * 256 + (PLAYER.posY.i.hi & 0xFF));
    PerfLog_OnRoom();
    void SaturnSfx_OnRoom(void); // saturn_sfx.c: its audio device, not in play
    SaturnSfx_OnRoom();
    fflush(stderr);
#ifdef __SWITCH__
    if (g_LogSync) { // the last line names the room if the game hangs
        fsync(fileno(stderr));
    }
#endif
}

// Frames drawn in the last second.
static void CountFps(void) {
    static struct timespec t0;
    static int frames;
    struct timespec t;
    long ms;
    clock_gettime(CLOCK_MONOTONIC, &t);
    frames++;
    ms = (t.tv_sec - t0.tv_sec) * 1000L + (t.tv_nsec - t0.tv_nsec) / 1000000;
    if (ms >= 1000) {
        fps = (frames * 1000 + ms / 2) / ms;
        frames = 0;
        t0 = t;
    }
}

// Bottom right corner of the display (the minimap is top right, the PAD box
// bottom left). A layer of its own:
// its place and size come from the display alone, never from the game frame,
// its aspect or the minimap (it draws over the minimap where they meet).
int Wide_Canvas(int* x0, int* y0, int* x1, int* y1);
// The music overlay (music_overlay): what plays, on its own row above
// bottom_margin. Returns the height it takes.
static int DrawMusicLine(int bottom_margin) {
    char text[64], state[LINE_MAX];
    int x0, y0, x1, y1;
    if (!g_MusicOverlayOn || !MusicHall_OverlayText(text, sizeof(text))) {
        return 0;
    }
    Clear(state);
    if (g_MusicFiles == 2) {
        AddW(state, P_STATE_ALTERNATIVE, "ALTERNATIVE");
    } else if (g_MusicFiles) {
        AddW(state, P_STATE_ENHANCED, "ENHANCED");
    } else {
        AddW(state, P_STATE_ORIGINAL, "ORIGINAL");
    }
    ViewRect(&x0, &y0, &x1, &y1);
    // "STATE - 30D [FLAC] Title": the fonts have no middle dot
    const int sw = Width(state), gap = 3 * CELL_W;
    MusicProgress p;
    const bool bar = MusicHall_Progress(&p);
    char times[16] = "";
    if (bar) {
        MusicBar_Times(&p, times, sizeof(times));
    }
    // on the file list the button hints are at the left
    const MusicBox m = MusicBar_Box(
        x0, y0, x1, y1, bottom_margin,
        g_GameState == Game_MainMenu ? 92 : x0, sw + gap, (int)strlen(text),
        CELL_W, (int)strlen(times) * CELL_W);
    text[m.chars] = 0;
    const int x = m.x, y = m.y, w = m.w, h = m.h, bw = m.bar_w;
    const int lx = x + (w - sw - gap - m.chars * CELL_W) / 2;
    // text first: drawn on top (LIFO)
    Line(lx, y, state, 255, 255, 255);
    Text(lx + sw + CELL_W, y, "-", 255, 255, 255);
    Text(lx + sw + gap, y, text, 255, 255, 255);
    if (bar) {
        int a, b, head;
        MusicBar_Layout(&p, bw, &a, &b, &head);
        const int by = y + 11;
        Text(x + bw + 4, by - 2, times, 200, 200, 200);
        Rect(x + head, by - 1, 1, 6, 255, 255, 255);
        Rect(x, by, a, 5, 80, 120, 220);              // intro
        if (b > a) {
            Rect(x + a, by, b - a, 5, 70, 180, 90);   // loop
        }
        if (bw > b) {
            Rect(x + b, by, bw - b, 5, 100, 100, 100); // tail, not played
        }
    }
    Rect(x - 2, y - 2, w + 4, h - 1, 8, 8, 24);
    return h;
}

// lift: rows at the bottom that the box leaves free
static void DrawOverlay(int lift) {
    char lines[6][40];
    u8 col[6][3];
    int n = 0, i, len, maxlen = 0, x0, y0, x1, y1;

    if (g_OverlayOn && g_GameState == Game_Play &&
        g_GameEngineStep == Engine_Normal) {
        sprintf(lines[n], "%s Room %d", StageLabel(g_StageId), room_num);
        col[n][0] = col[n][1] = col[n][2] = 255;
        n++;
        sprintf(lines[n], "Cell %d,%d %s",
                g_Tilemap.left +
                    ((PLAYER.posX.i.hi + g_Tilemap.scrollX.i.hi) >> 8),
                g_Tilemap.top +
                    ((PLAYER.posY.i.hi + g_Tilemap.scrollY.i.hi) >> 8),
                g_StageId & STAGE_INVERTEDCASTLE_FLAG ? "Inverted" : "Normal");
        col[n][0] = col[n][1] = col[n][2] = 255;
        n++;
        if (!g_MusicOverlayOn) { // else its own row says it
            s32 mid;
            const char* mf = Music_NowFile(&mid);
            if (*mf) {
                sprintf(lines[n], "Music: %.20s", mf);
            } else if (mid) {
                sprintf(lines[n], "Music: Original %03X", mid);
            } else {
                sprintf(lines[n], "Music: Original");
            }
            col[n][0] = col[n][1] = col[n][2] = 255;
            n++;
        }
        {
            const int all = g_Cheat.refill ||
                            (g_Cheat.hp && g_Cheat.mp && g_Cheat.hearts);
            snprintf(
                lines[n], sizeof(lines[n]), "%s%s%s%s%s%s%s%s%s%s%s",
                all ? " Refill" : "", !all && g_Cheat.hp ? " HP" : "",
                !all && g_Cheat.mp ? " MP" : "",
                !all && g_Cheat.hearts ? " Hrt" : "",
                g_Cheat.invincible ? " Inv" : "",
                g_Cheat.walls ? " Walls" : "", g_Cheat.items ? " Items" : "",
                g_Cheat.map ? " Map" : "",
                CHEAT_STAT(STAT_STR) || CHEAT_STAT(STAT_CON) ||
                        CHEAT_STAT(STAT_INT) || CHEAT_STAT(STAT_LCK)
                    ? " 999"
                    : "",
                g_Cheat.maxLevel || g_Cheat.alucardLevel || g_Cheat.familiarLevel
                    ? " Lv"
                    : "",
                g_Cheat.goldMult || g_Cheat.expMult || g_Cheat.familiarExpMult
                    ? " Mult"
                    : "");
        }
        if (lines[n][0]) {
            memmove(lines[n], lines[n] + 1, strlen(lines[n])); // lead space
            col[n][0] = col[n][1] = 255;
            col[n][2] = 64;
            n++;
        }
    }
    if (g_FpsOn) {
        int hd_draws, hd_uploads;
        sprintf(lines[n], "FPS %d", fps);
        col[n][0] = col[n][2] = 128;
        col[n][1] = 255;
        n++;
        if (Psyz_HdTexGetStats(&hd_draws, &hd_uploads) && n < 6) {
            sprintf(lines[n], "HD %d UP %d", hd_draws, hd_uploads);
            col[n][0] = col[n][2] = 128;
            col[n][1] = 255;
            n++;
        }
    }
    if (!n) {
        return;
    }
    ViewRect(&x0, &y0, &x1, &y1);
    y1 -= lift;
    // text first: drawn on top (LIFO); 9 px lines, right aligned
    for (i = 0; i < n; i++) {
        len = strlen(lines[i]);
        maxlen = len > maxlen ? len : maxlen;
        Text(x1 - (1 + len * CELL_W), y1 - (n - i) * 9 - 1, lines[i], col[i][0],
             col[i][1], col[i][2]);
    }
    Rect(x1 - (4 + maxlen * CELL_W), y1 - n * 9 - 3, maxlen * CELL_W + 4,
         n * 9 + 2, 8, 8, 24);
}

extern u8 D_800A2BC0[]; // 5087C.c: the secret passages of the game map

// The Select map's own picture (Minimap_Texel) around the hero at its own
// scale: a texel is Minimap_TexelPx display pixels, a cell 4 texels. It sits in
// the top right corner of the display (minimap_x, minimap_y move it). The window of texels is
// rebuilt only when it moves, the castle changes, g_CastleMap changes or a
// secret passage opens; a frame only sends its runs. The hero's cell is
// white over its room texels (the walls stay) and breathes (C146).
// The buttons of the map hint bar, wrapped to the view width; the count.
enum { HINT_LINES = 5 };
static int HintLines(const MapHintView* v, char lines[HINT_LINES][LINE_MAX]) {
    char seg[HINT_LINES][LINE_MAX];
    int n = 0, i, k = 0, x, y, right, bottom;
    u16 confirm = PortMenu_ConfirmEast() ? PAD_CIRCLE : PAD_CROSS;
    u16 back = PortMenu_ConfirmEast() ? PAD_CROSS : PAD_CIRCLE;
    ViewRect(&x, &y, &right, &bottom);
    for (i = 0; i < HINT_LINES; i++) {
        Clear(seg[i]);
    }
    if (v->ask) {
        AddPadOf(seg[n], PAD_TRIANGLE), Add(seg[n], " ");
        AddW(seg[n++], MAP_HINT_ASK, "confirm delete");
        AddPadOf(seg[n], back), Add(seg[n], " ");
        AddW(seg[n++], MAP_HINT_CANCEL, "cancel");
    } else {
        if (!v->open && v->can_set) {
            AddPadOf(seg[n], PAD_SQUARE), Add(seg[n], " ");
            AddW(seg[n++], MAP_HINT_NEW, "set hint");
        }
        if (v->pin) {
            AddPadOf(seg[n], PAD_TRIANGLE), Add(seg[n], " ");
            AddW(seg[n++], MAP_HINT_DELETE, "delete hint");
        }
        if (v->total) {
            AddPadOf(seg[n], PAD_L1), Add(seg[n], "/");
            AddPadOf(seg[n], PAD_R1), Add(seg[n], " \x0B"); // and the D-pad
            if (!v->open) { // the viewer keeps its rows for the picture
                Add(seg[n], " ");
                AddW(seg[n], MAP_HINT_HINT, "prev/next");
            }
            n++;
            AddPadOf(seg[n], v->open ? back : confirm), Add(seg[n], " ");
            AddW(seg[n++], v->open ? MAP_HINT_CLOSE : MAP_HINT_VIEW,
                 v->open ? "close" : "open");
        }
    }
    Clear(lines[0]);
    for (i = 0; i < n; i++) {
        if (Len(lines[k]) &&
            Width(lines[k]) + 2 * SERIF_W + Width(seg[i]) > right - x - 8) {
            Clear(lines[++k]);
        }
        if (Len(lines[k])) {
            Add(lines[k], "  ");
        }
        AddCells(lines[k], uk ? seg[i] : NULL, seg[i]);
    }
    return n ? k + 1 : 0;
}

static int HintRows(const MapHintView* v) {
    char lines[HINT_LINES][LINE_MAX];
    return v ? HintLines(v, lines) : 0;
}

static void DrawHintViewer(void) {
    const MapHintView* v = MapHints_View();
    if (!v) {
        return;
    }
    int x, y, right, bottom, caption, bar, rect[4];
    ViewRect(&x, &y, &right, &bottom);
    char lines[HINT_LINES][LINE_MAX], line[LINE_MAX];
    int n = HintLines(v, lines);
    bar = bottom - n * LINE_H;
    if (v->open) {
        const MapHint* h = v->pin;
        if (MapHints_ViewerLayout(x, y, right, bottom - (n - 1) * LINE_H,
                                  LINE_H, h->aspect_w, h->aspect_h, rect,
                                  &caption, &bar)) {
            MapHints_SetPictureRect(ov_x + rect[0] * ov_s, ov_y + rect[1] * ov_s,
                                    rect[2] * ov_s, rect[3] * ov_s);
        }
        char time[48];
        snprintf(time, sizeof(time), " %d/%d  %lld:%02lld:%02lld",
                 v->number, v->total, h->game_time / 3600,
                 h->game_time / 60 % 60, h->game_time % 60);
        Clear(line);
        AddZone(line, h->stage);
        if (!Len(line)) {
            AddCut(line, Castle_StageName(h->stage), 23);
        }
        Add(line, time);
        Line(x + 4, caption + 2, line, 255, 255, 255);
    }
    // the area the hero stands in: centred at the top, on the painted map in
    // the corner, off the rooms
    if (!v->open) {
        Clear(line);
        AddZone(line, g_StageId);
        if (!Len(line)) {
            AddCut(line, Castle_StageName(g_StageId), 23);
        }
        // the name never moves down; only right of a top-left preview
        int nx = x + (right - x - Width(line)) / 2, ny = y + 3;
        const bool preview =
            v->pin && MapHints_PreviewRect(x, y, right, bottom, v->pin->aspect_w,
                                           v->pin->aspect_h, rect);
        if (PaintedMap()) {
            nx = x + 4;
            ny = preview ? rect[1] + rect[3] + 5 : ny;
        } else if (preview && nx < rect[0] + rect[2] + 4) {
            nx = rect[0] + rect[2] + 4;
        }
        Line(nx, ny, line, 255, 255, 255);
        if (PaintedMap()) { // added last: under the text
            fat = 1;
            Line(nx, ny, line, 8, 7, 14);
            fat = 0;
        }
    }
    for (int i = 0; i < n; i++) {
        Line(x + 4, bar + i * LINE_H + 2, lines[i], 255, 255, 64);
    }
    Rect(x, v->open ? y : bar, right - x, bottom - (v->open ? y : bar), 8, 8, 24);
    if (!v->open && v->pin &&
        MapHints_PreviewRect(x, y, right, bottom, v->pin->aspect_w,
                             v->pin->aspect_h, rect)) {
        // zoom 1x cannot pan: a pin under the preview sends it to the right
        int px, py, size, onMap = 1;
        if (CastleView_On()) {
            CastleView_PointOf(v->pin->cx + v->pin->px / 256.f,
                               v->pin->cy + v->pin->py / 256.f, &px, &py);
            px = (px - ov_x) / ov_s;
            py = (py - ov_y) / ov_s - 9; // the head of the pin
            onMap = px >= x && py >= y;
        } else {
            MapHints_UncoverPin(rect[0] + rect[2] + 2, rect[1] + rect[3] + 2);
            onMap = MapHints_PinRect(&g_FullMapView, v->pin, &px, &py, &size);
        }
        if (onMap && px < rect[0] + rect[2] + 2 && py < rect[1] + rect[3] + 2) {
            rect[0] = right - rect[2] - 2;
        }
        MapHints_SetPictureRect(ov_x + rect[0] * ov_s, ov_y + rect[1] * ov_s,
                                rect[2] * ov_s, rect[3] * ov_s);
        if (!MapHints_PictureReady()) { // added first: over the frame
            Rect(rect[0], rect[1], rect[2], rect[3], 8, 8, 24);
        }
        Rect(rect[0] - 1, rect[1] - 1, rect[2] + 2, rect[3] + 2, 128, 128, 160);
    }
}

// the names of the known areas on the painted castle map, in its own pixels
static void DrawCastleLabels(void) {
    const int s = CastleView_LabelSize();
    OT_TYPE* const ot = tile_ot;
    char line[LINE_MAX];
    u8 c[3];
    if (!PaintedMap() || !s) {
        return;
    }
    // The tiles count in steps of s window pixels. From the map's own origin
    // in such steps, near the middle (a tile holds 11 bits): the names move
    // with the map by single pixels
    int ox, oy;
    CastleView_PointOf(0, 0, &ox, &oy);
    hud_s = s;
    hud_x = ox + FullMap_Floor(ov_dw / 2 - ox, s) * s;
    hud_y = oy + FullMap_Floor(ov_dh / 2 - oy, s) * s;
    tile_ot = &mini_ot[tile_buf];
    ClearOTag(tile_ot, 1);
    const int paper = g_CastleMapLook == CASTLE_MAP_PARCHMENT;
    for (int i = 0, stage, x, y; CastleView_Label(&i, &stage, &x, &y, c);) {
        if (abs(x - hud_x) > ov_dw * 3 / 4 || abs(y - hud_y) > ov_dh * 3 / 4) {
            continue; // far off the screen: a tile holds 11 bits
        }
        Clear(line);
        AddZone(line, stage);
        x = FullMap_Floor(x - hud_x, s) - Width(line) / 2;
        y = FullMap_Floor(y - hud_y, s) - 4;
        Line(x, y, line, c[0], c[1], c[2]);
        fat = 1; // added last: under the text
        Line(x, y, line, paper ? 205 : 8, paper ? 178 : 7, paper ? 131 : 14);
        fat = 0;
    }
    tile_ot = ot;
}

const unsigned char* PortMenu_MapColors(void) {
    if (!map_built) {
        BuildMaps();
    }
    return &map_rgb[0][0];
}

static void DrawMinimap(void) {
    enum { MAX_COLS = 11, MAX_ROWS = 7 };
    static u8 win[4 * MAX_ROWS + 1][4 * MAX_COLS + 1];
    static u8 seen[sizeof(g_CastleMap)];
    static int key[5] = {-1};
    const u8* p;
    int i, j, e, k, n, secrets = 0;

    if (!g_Minimap || g_GameState != Game_Play || g_GameStep != Play_Default ||
        (g_GameEngineStep != Engine_Normal && !g_CorridorArm) ||
        g_StageId == STAGE_ST0 || !g_canRevealMap || !g_PauseAllowed ||
        g_CutsceneHasControl || g_DemoMode != Demo_None || g_IsMoviePlaying) {
        return;
    }

    // Use the same world coordinates and castle bank as the pause map.
    const int cx = g_Tilemap.left + (Corridor_MapX() >> 8);
    const int cy = g_Tilemap.top + (g_PlayerY >> 8);
    if ((unsigned)cx >= MINIMAP_MAP_SIZE || (unsigned)cy >= MINIMAP_MAP_SIZE) {
        return;
    }
    if (!map_built) {
        BuildMaps(); // map_rgb: the game map's palette
    }
    const int inv = (g_StageId & STAGE_INVERTEDCASTLE_FLAG) != 0;
    const u8* bank = g_CastleMap + (inv ? sizeof(g_CastleMap) / 2 : 0);
    const u8* bp = (const u8*)CASTLE_MAP_PTR;
    const int cols = g_MinimapCells[g_MinimapSize][0];
    const int rows = g_MinimapCells[g_MinimapSize][1];
    const int fx = Minimap_FirstCell(cx, cols);
    const int fy = Minimap_FirstCell(cy, rows);
    const int w = 4 * cols + 1;
    const int h = 4 * rows + 1;
    // drawn in texels from the box corner; the place, margins and offsets
    // are overlay units, here in display pixels
    const int m = Minimap_TexelPx(ov_s);
    hud_s = m;
    hud_x = Minimap_Place(ov_dw - m * w - 3 * ov_s, g_MinimapX * ov_s, m * w,
                           m - 1, ov_dw - m + 1);
    hud_y = Minimap_Place(
        4 * ov_s, g_MinimapY * ov_s, m * h, m - 1, ov_dh - m + 1);
    // picture texel u of window column i: the inverted picture is turned
    // 180 degrees and sits one texel up and left (MapCursorAt, 5087C.c)
#define U(I, F) (inv ? 255 - (4 * (F) - 1 + (I)) : 4 * (F) + (I))

    for (n = 0, p = D_800A2BC0; *p; p += 5, n++) {
        if (p[3 + inv] != 0xFF && g_CastleFlags[p[3 + inv]]) {
            secrets |= 1 << n;
        }
    }
    if (key[0] != fx || key[1] != fy || key[2] != inv || key[3] != secrets ||
        key[4] != cols * 64 + rows || memcmp(seen, g_CastleMap, sizeof(seen))) {
        key[0] = fx, key[1] = fy, key[2] = inv, key[3] = secrets;
        key[4] = cols * 64 + rows;
        memcpy(seen, g_CastleMap, sizeof(seen));
        for (j = 0; j < h; j++) {
            for (i = 0; i < w; i++) {
                win[j][i] = Minimap_Texel(bp, bank, inv, U(i, fx), U(j, fy));
            }
        }
        // an open secret passage in a visited cell: its wall texel takes
        // the room texel inside it (DrawSecretPassageOnMap)
        for (n = 0, p = D_800A2BC0; *p; p += 5, n++) {
            int wu = 4 * p[0] + 2, wv = 4 * p[1] + 2, du = 0, dv = 0;
            if (!(secrets >> n & 1) ||
                !(Minimap_CellBits(bank, inv ? 63 - p[0] : p[0],
                                   inv ? 63 - p[1] : p[1]) & 1)) {
                continue;
            }
            du = p[2] == WALL_LEFT ? -1 : p[2] == WALL_RIGHT ? 1 : 0;
            dv = p[2] == WALL_TOP ? -1 : p[2] == WALL_BOTTOM ? 1 : 0;
            // the window column of the wall texel (U turned back)
            i = inv ? 256 - (wu + 2 * du) - 4 * fx : wu + 2 * du - 4 * fx;
            j = inv ? 256 - (wv + 2 * dv) - 4 * fy : wv + 2 * dv - 4 * fy;
            if (i >= 0 && i < w && j >= 0 && j < h) {
                win[j][i] = Minimap_Texel(bp, bank, inv, wu + du, wv + dv);
            }
        }
    }
#undef U

    // the painted rooms go under this page (castle_view.c)
    const bool painted =
        g_MinimapLook &&
        CastleView_Mini(
            hud_x, hud_y, m * w, m * h, fx, fy, cols, rows, secrets);

    // the hero's cell: texels hx..hx+4, hy..hy+4 of the window
    const int hx = 4 * (cx - fx), hy = 4 * (cy - fy);
    const int a = Minimap_Breath(g_GameTimer);
#define KEY(I)                                                                 \
    (win[j][I] | (win[j][I] && win[j][I] != 13 && win[j][I] != 14 &&           \
                          (I) >= hx && (I) <= hx + 4 && j >= hy && j <= hy + 4 \
                      ? 16                                                     \
                      : 0))
    OT_TYPE* const ot = tile_ot;
    tile_ot = &mini_ot[tile_buf];
    ClearOTag(tile_ot, 1);
    // A hint pin: a gold plus in the 3x3 inside of its cell (texels +1..+3),
    // added first so it is drawn on top. No blink. The hero's cell shows the
    // hero, not the pin.
    if (g_MinimapHints) {
        const MapHintSet* hs = MapHints_All();
        for (i = 0; i < hs->count; i++) {
            const MapHint* hn = &hs->hint[i];
            const int pc = hn->cx - fx, pr = hn->cy - fy;
            if (pc < 0 || pc >= cols || pr < 0 || pr >= rows ||
                (hn->cx == cx && hn->cy == cy) ||
                !MapHints_Shown(hn, inv, g_CastleMap)) {
                continue;
            }
            Rect(4 * pc + 2, 4 * pr + 1, 1, 3, 255, 208, 32);
            Rect(4 * pc + 1, 4 * pr + 2, 3, 1, 255, 208, 32);
        }
    }
    if (painted) { // only the hero's mark: breathing, grey to white
        Rect(hx + 1, hy + 1, 3, 3, MIN(a, 255), MIN(a, 255), MIN(a, 255));
    }
    // one tile per run of one colour in a texel row
    for (j = 0; !painted && j < h; j++) {
        for (i = 0; i < w; i = e) {
            k = KEY(i);
            for (e = i + 1; e < w && KEY(e) == k; e++) {
            }
            if (!k) {
                continue;
            }
            const u8* c = map_rgb[k & 15];
            if (k & 16) { // white over the room colour, alpha a / 256
                Rect(i, j, e - i, 1,
                     c[0] + ((255 - c[0]) * a >> 8),
                     c[1] + ((255 - c[1]) * a >> 8),
                     c[2] + ((255 - c[2]) * a >> 8));
            } else {
                Rect(i, j, e - i, 1, c[0], c[1], c[2]);
            }
        }
    }
#undef KEY

    Rect(-1, -1, w + 2, 1, 184, 148, 64);
    Rect(-1, h, w + 2, 1, 184, 148, 64);
    Rect(-1, 0, 1, h, 184, 148, 64);
    Rect(w, 0, 1, h, 184, 148, 64);
    if (!painted) { // the painted one has its ground under the rooms
        semi = 1;
        Rect(0, 0, w, h, 4, 4, 12);
        semi = 0;
    }
    tile_ot = ot;
}

// a game frame column (a sound source) to an overlay column
static int FrameToOverlayX(int fx) {
    PsyzRect g = Psyz_VideoGetDrawArea(), p = Psyz_VideoGetPresentArea();
    if (g.ex <= g.sx || p.ex <= p.sx) {
        return OV_W / 2;
    }
    float sx = p.sx + (float)(fx - g.sx) * (p.ex - p.sx) / (g.ex - g.sx);
    return (int)floorf((sx - ov_x) / ov_s);
}

// SFX meters L and R at the bottom corners, one overlay bar in the middle and
// a stripe per sound source mark. The ordering table draws the last rectangle
// first, so the foreground is added first and the plates last.
static void DrawAudioHaptic(int bottom_margin) {
    const AudioHapticDebug* a = &g_AudioHapticDebug;
    static const u8 mark_rgb[4][3] = {
        {255, 144, 32}, {64, 255, 96}, {255, 224, 64}, {255, 64, 255}};
    enum { METER = 48, BAR = 64 };
    char line[16];
    int x0, y0, x1, y1;
    const bool stage = !Wide_Canvas(&x0, &y0, &x1, &y1); // a stage frame
    ViewRect(&x0, &y0, &x1, &y1);
    const int T = 1;
    const int L = x0, R = x1, C = (L + R) / 2;
    const int row = y1 - bottom_margin - 9 * T;
    const SfxOverlay o = SfxPanel_Overlay(a->level[0], a->level[1], BAR);

    // markers
    for (int i = 0; i < SFX_MARKS; i++) {
        const SfxMark* m = &a->marks.m[i];
        int x, off = 0, w = T;
        if (!m->id || (!stage && m->kind != SFX_SRC_NONE)) {
            continue;
        }
        x = m->kind == SFX_SRC_NONE ? (x0 + x1) / 2
                                    : SfxPanel_ClampX(FrameToOverlayX(m->x),
                                                      x0, x1, &off);
        if (off) {
            w = 3 * T;
        }
        const int sx = x - (off && x == x1 - 1 ? 2 * T : 0);
        const int top = y0 + 4 * T, bottom = row - 12 * T;
        const int from = top + (bottom - top) * m->age / SFX_MARK_LIFE;
        const u8* c = mark_rgb[m->kind & 3];
        snprintf(line, sizeof(line), "%03X", m->id);
        const int lx = sx + 20 * T > R ? sx - 19 * T : sx + 2 * T;
        Text(lx, row - 21 * T - i * 8 * T, line, c[0], c[1], c[2]);
        Rect(sx, from, w, bottom - from, c[0], c[1], c[2]);
    }

    // number above the bar
    if (a->level[0] + a->level[1] > 0) {
        const int b = SfxPanel_Balance(a->level[0], a->level[1]);
        int n = b > 0   ? snprintf(line, sizeof(line), "L%d", b)
                : b < 0 ? snprintf(line, sizeof(line), "R%d", -b)
                        : snprintf(line, sizeof(line), "=");
        if (g_Settings.isSoundMono) {
            snprintf(line + n, sizeof(line) - n, " MONO");
            n += 5;
        }
        const int w = n * CELL_W * T;
        Text(C - w / 2, row - 9 * T, line, 255, 255, 255);
        Rect(C - w / 2 - 2 * T, row - 10 * T, w + 3 * T, 9 * T, 8, 8, 24);
    }

    // right meter (grows left), left meter (grows right), then the bar
    Text(R - 9 * T, row, "R", 64, 144, 255);
    const int pr = SfxPanel_Px(a->level[1], METER) * T;
    Rect(R - 11 * T - pr, row + T, pr, 5 * T, 64, 144, 255);
    if (a->hold[1] > 0) {
        Rect(R - 11 * T - SfxPanel_Px(a->hold[1], METER) * T, row + T, T, 5 * T,
             255, 255, 255);
    }
    Rect(R - 59 * T, row + T, METER * T, 5 * T, 44, 44, 58);
    Rect(R - 61 * T, row - T, 59 * T, 8 * T, 8, 8, 24);

    Text(L + 4 * T, row, "L", 255, 96, 64);
    const int pl = SfxPanel_Px(a->level[0], METER) * T;
    Rect(L + 11 * T, row + T, pl, 5 * T, 255, 96, 64);
    if (a->hold[0] > 0) {
        Rect(L + 11 * T + SfxPanel_Px(a->hold[0], METER) * T - T, row + T, T,
             5 * T, 255, 255, 255);
    }
    Rect(L + 11 * T, row + T, METER * T, 5 * T, 44, 44, 58);
    Rect(L + 2 * T, row - T, 59 * T, 8 * T, 8, 8, 24);

    Rect(C - 32 * T, row, o.both * T, 6 * T, 255, 255, 255);
    if (o.tip_left) {
        Rect(C - 32 * T + o.both * T, row, o.tip * T, 6 * T, 255, 96, 64);
    } else {
        Rect(C - 32 * T + o.both * T, row, o.tip * T, 6 * T, 64, 144, 255);
    }
    Rect(C - 32 * T, row, BAR * T, 6 * T, 44, 44, 58);
    Rect(C - 34 * T, row - T, (BAR + 4) * T, 8 * T, 8, 8, 24);
}

// Bottom left corner of the display, from the display alone (the recording
// takes the whole window).
static void DrawInputOverlay(int bottom_margin) {
    enum { TRIGGER_L = SDL_GAMEPAD_BUTTON_COUNT, TRIGGER_R };
    static const struct {
        int raw;
        u16 ps;
        const char* label;
        const char* ps_label;
        const char* nintendo;
    } keys[] = {
        {SDL_GAMEPAD_BUTTON_DPAD_UP, PAD_UP, "U", "U"},
        {SDL_GAMEPAD_BUTTON_DPAD_DOWN, PAD_DOWN, "D", "D"},
        {SDL_GAMEPAD_BUTTON_DPAD_LEFT, PAD_LEFT, "<", "<"},
        {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, PAD_RIGHT, ">", ">"},
        {SDL_GAMEPAD_BUTTON_SOUTH, PAD_CROSS, "A", "X", "B"},
        {SDL_GAMEPAD_BUTTON_EAST, PAD_CIRCLE, "B", "O", "A"},
        {SDL_GAMEPAD_BUTTON_WEST, PAD_SQUARE, "X", "SQ", "Y"},
        {SDL_GAMEPAD_BUTTON_NORTH, PAD_TRIANGLE, "Y", "TR", "X"},
        {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, PAD_L1, "L", "L1"},
        {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, PAD_R1, "R", "R1"},
        {TRIGGER_L, PAD_L2, "ZL", "L2"},
        {TRIGGER_R, PAD_R2, "ZR", "R2"},
        {SDL_GAMEPAD_BUTTON_LEFT_STICK, PAD_L3, "L3", "L3"},
        {SDL_GAMEPAD_BUTTON_RIGHT_STICK, PAD_R3, "R3", "R3"},
        {SDL_GAMEPAD_BUTTON_START, PAD_START, "+", "ST"},
        {SDL_GAMEPAD_BUTTON_BACK, PAD_SELECT, "-", "SE"},
    };
#ifdef __SWITCH__
    const bool nintendo = true;
#else
    const bool nintendo = Psyz_PadsFamily() == PSYZ_PAD_FAMILY_NINTENDO;
#endif
    const u16 ps = g_pads[0].pressed;
    int x0, y0, x1, y1;
    ViewRect(&x0, &y0, &x1, &y1);
    const int x = x0 + 4;
    const int y = y1 - bottom_margin - 19;
    char word[12];
    snprintf(word, sizeof(word), "PS %04X", ps);
    Text(x, y, "PAD", 176, 176, 192);
    Text(x, y + 9, word, 176, 176, 192);
    int raw_x = x + 4 * CELL_W, ps_x = x + 8 * CELL_W;
    for (int i = 0; i < LEN(keys); i++) {
        if (raw_gamepad_buttons & (1u << keys[i].raw)) {
            const char* label = nintendo && keys[i].nintendo
                                    ? keys[i].nintendo : keys[i].label;
            Text(raw_x, y, label, 104, 255, 172);
            raw_x += strlen(label) * CELL_W + 3;
        }
        if (ps & keys[i].ps) {
            Text(ps_x, y + 9, keys[i].ps_label, 255, 224, 104);
            ps_x += strlen(keys[i].ps_label) * CELL_W + 3;
        }
    }
    Rect(x - 2, y - 2, MAX(raw_x, ps_x) - x + 2, 20, 8, 8, 24);
}

// RUMBLE TEST (menu row or L+R+X): two lines at the top of the view while
// it runs and 5 s after, also with the panel off. 38 cells fit 256 px.
static void DrawRumbleTest(void) {
    const HapticDebug* h = &g_HapticDebug;
    char a[48], b[48], label[LINE_MAX];
    int x0, y0, x1, y1;
    if (!h->notice_frames) {
        return;
    }
    Clear(label);
    AddW(label, P_RUMBLE_TEST, "Rumble test");
    Add(label, ": ");
#ifdef __SWITCH__
    snprintf(a, sizeof(a), "LIBNX I=%08X H=%u", h->init_result, h->handles);
    snprintf(b, sizeof(b), "PAD=%02X/%02X SEND=%08X SYS=%d/%08X",
             (unsigned)h->pad_id & 0xFF, h->style, h->send_result,
             h->permitted, h->permit_result);
#elif defined(_WIN32)
    snprintf(a, sizeof(a), "SDL I=%08X H=%u", h->init_result, h->handles);
    snprintf(b, sizeof(b), "PAD=%d/%02X SEND=%08X", h->pad_id, h->style,
             h->send_result);
#else
    AddW(label, P_RUMBLE_NO_BACKEND, "No backend");
    a[0] = b[0] = 0;
#endif
    ViewRect(&x0, &y0, &x1, &y1);
    x0 += 4;
    int label_width = Width(label);
    int width = 38 * CELL_W;
    if (uk) {
        width = MAX(width, label_width + (int)strlen(a) * CELL_W);
    }
    Line(x0, y0 + 3, label, 255, 255, 64);
    Text(x0 + label_width, y0 + 3, a, 255, 255, 64);
    Text(x0, y0 + 12, b, 255, 255, 64);
    Rect(x0 - 2, y0 + 1, width + 4, 19, 8, 8, 24);
}

// The sound and vibration test page (HwTestPad): English text in the 5x7
// font, the title in the menu language. 40 cells fit 256 units.
static void DrawHwTest(void) {
    static const char* const level_names[HWTEST_LEVELS] = {"min", "mid", "max"};
    const bool sound = hw_mode == HW_SOUND;
    const bool playing = Psyz_AudioTestPlaying();
    char s[LINE_MAX];
    int x0, y0, x1, y1;
    ViewRect(&x0, &y0, &x1, &y1);
    const int x = x0 + 6, cw = CELL_W;
    int y = y0 + 6;
    Clear(s);
    AddW(s, P_HWTEST, "Sound and vibration test");
    Line(x, y, s, 255, 255, 64);
    y += LINE_H + 2;
    // the active mode yellow, the other grey
    Text(x, y, "L: Sound", sound ? 255 : 120, sound ? 255 : 120,
         sound ? 64 : 120);
    Text(x + 12 * cw, y, "R: Vibration", sound ? 120 : 255, sound ? 120 : 255,
         sound ? 120 : 64);
    y += LINE_H;
    if (sound) {
        snprintf(s, sizeof(s), "Level %s: %d dBFS  ZL/ZR: -/+",
                 level_names[hw_level], hw_db[hw_level]);
    } else {
        snprintf(s, sizeof(s), "Level %s: %.4f  ZL/ZR: -/+",
                 level_names[hw_level], Haptic_HwTestLevel(hw_level));
    }
    Text(x, y, s, 255, 255, 255);
    y += LINE_H + 4;
    Text(x, y, "Left side", 160, 160, 176);
    Text(x + 11 * cw, y, sound ? "Signal" : "Pattern", 160, 160, 176);
    Text(x + 28 * cw, y, "Right side", 160, 160, 176);
    for (int i = 0; i < 4; i++) {
        bool on[2];
        for (int side = 0; side < 2; side++) {
            on[side] = sound ? playing && hw_slot == i && hw_side == side
                             : Haptic_HwTestPattern(side ? HAPTIC_RIGHT
                                                         : HAPTIC_LEFT) == i;
        }
        y += LINE_H;
        Text(x, y, hw_slots[i].dpad_name, on[0] ? 104 : 255, 255,
             on[0] ? 172 : 255);
        Text(x + 11 * cw, y, sound ? hw_slots[i].sound : hw_slots[i].vibration,
             255, 255, 255);
        Text(x + 28 * cw, y, hw_slots[i].face_name, on[1] ? 104 : 255, 255,
             on[1] ? 172 : 255);
    }
    y += LINE_H + 4;
    if (sound) {
        if (Psyz_AudioIsPaused()) {
            Text(x, y, "Audio paused (a voice line):", 255, 96, 96);
            Text(x, y + LINE_H, "close the menu, try again.", 255, 96, 96);
        } else if (playing) {
            Text(x, y, hw_side ? "Right channel only" : "Left channel only",
                 104, 255, 172);
        }
        y += 2 * LINE_H;
        Text(x, y, "Raw: no swap, balance, volume.", 160, 160, 176);
        Text(x, y + LINE_H, "Game sound off while it plays.", 160, 160,
             176);
    } else {
#ifdef __SWITCH__
        const HapticDebug* h = &g_HapticDebug;
        for (unsigned i = 0; i < 2; i++) {
            const HapticValue* v = &h->sent[i];
            if (i < h->handles && v->freq_low > 0) { // sent on this page
                snprintf(s, sizeof(s), "%s lo %.4f/%.0f hi %.4f/%.0f",
                         h->sent_side[i] == HAPTIC_LEFT    ? "L"
                         : h->sent_side[i] == HAPTIC_RIGHT ? "R"
                                                           : "-",
                         v->amp_low, v->freq_low, v->amp_high, v->freq_high);
            } else {
                snprintf(s, sizeof(s), "Handle %u: %s", i,
                         i < h->handles ? "nothing sent" : "none");
            }
            Text(x, y + i * LINE_H, s, 255, 255, 255);
        }
        snprintf(s, sizeof(s), "Sent: rc %08X handles %u sys %d", h->send_result,
                 h->handles, h->permitted);
        Text(x, y + 2 * LINE_H, s, 160, 160, 176);
        Text(x, y + 3 * LINE_H, "Raw: no strength, balance, min, max.", 160,
             160, 176);
#else
        Text(x, y, "PC pads have no left and right", 255, 96, 96);
        Text(x, y + LINE_H, "motors: this test is for Switch.", 255, 96, 96);
#endif
    }
#ifdef __SWITCH__
    Text(x, y1 - LINE_H, "Exit: +", 255, 255, 64);
#else
    Text(x, y1 - LINE_H, "Exit: Start", 255, 255, 64);
#endif
    Rect(x0, y0, x1 - x0, y1 - y0, 8, 8, 24);
}

static void DrawHintNotice(void) {
    const MapHintNotice* n = MapHints_Notice();
    if (!n) return;
    int x, y, right, bottom;
    ViewRect(&x, &y, &right, &bottom);
    const GlitchNotice* g = GlitchRing_Notice();
    const MapHintView* v = MapHints_View(); // lines of the map bar below
    y = bottom - 14 - (g ? (g->folder[0] ? 3 : 1) : HintRows(v)) * LINE_H -
        s_MusicRows;
    char line[LINE_MAX];
    Clear(line), AddW(line, n->word, n->message);
    Line(x + 4, y, line, 255, 255, 64);
    Rect(x + 2, y - 2, Width(line) + 4, LINE_H, 8, 8, 24);
}

static void DrawGlitchNotice(void) {
    const GlitchNotice* notice = GlitchRing_Notice();
    if (!notice) {
        return;
    }
    int x0, y0, x1, y1;
    ViewRect(&x0, &y0, &x1, &y1);
    int x = x0 + 4;
    int y = y1 - 14;
    char line[LINE_MAX], num[16];
    Clear(line);
    if (notice->count) { // "SAVED 210 FRAMES", uk in the serif cells
        AddW(line, GLITCH_W_SAVED, "Saved");
        snprintf(num, sizeof(num), " %u ", notice->count);
        Add(line, num);
        AddW(line, GLITCH_W_FRAMES, "frames");
    } else {
        AddW(line, notice->word, notice->message);
    }
    int width = Width(line);
    const char* folder = notice->folder;
    if (folder[0]) {
        const int i = strlen(folder); // the PNG folder of the save
        y -= 18;
        width = MAX(width, (i + 1) * CELL_W);
        Text(x, y + 9, "recordings/", 255, 255, 255);
        Text(x, y + 18, folder, 255, 255, 255);
        Text(x + i * CELL_W, y + 18, "/", 255, 255, 255);
    }
    Line(x, y, line, 255, 255, 64);
    Rect(x - 2, y - 2, width + 4, y1 - y - 2, 8, 8, 24);
}

int g_WarpMapPick = INI_DEFAULT_warp_map; // warp_map: the portal picks the room on the map
s32 g_WarpMapCursor[3];
static int warp_here; // the room of the portal
static int warp_none; // no other room is open
static int warp_hint;

// The warp portal map (warp_map): the game's own map screen (Engine_Map) with
// the cursor on the open warp rooms. Cells of src/st/wrp/warp.c (normal
// castle) and src/st/rwrp/warp.c (inverted castle).
static const s16 warp_cell_n[6][2] = {{0x0F, 0x26}, {0x23, 0x2C}, {0x3B, 0x11},
                                      {0x28, 0x0C}, {0x25, 0x15}, {0x02, 0x2D}};
static const s16 warp_cell_r[5][2] = {
    {0x30, 0x19}, {0x1C, 0x13}, {0x04, 0x2E}, {0x17, 0x33}, {0x1A, 0x2A}};
static int warp_cur;
static FullMapArrows warp_arrows; // zeroed when the map opens
static int warp_inv; // the map of this portal: the inverted castle

#define WARP_COUNT() (warp_inv ? LEN(warp_cell_r) : LEN(warp_cell_n))
#define WARP_CELL(r) (warp_inv ? warp_cell_r[r] : warp_cell_n[r])

// A warp room can be picked when its own map cell is explored (the map cheat
// explores them all) or the castle warp flag of the original is set (the
// portal was used): the union, nothing the original allowed is lost.
static int WarpOpen(int room) {
    int cx, cy, idx;
    if (room < 0 || room >= WARP_COUNT()) {
        return 0;
    }
    if (!warp_inv && room == 5 && !SaturnStageHere(STAGE_ID_SATURN_WARP)) {
        return 0;
    }
    if (g_CastleFlags[warp_inv ? RWRP_UNLOCKS : WRP_UNLOCKS] & (1 << room)) {
        return 1;
    }
    cx = WARP_CELL(room)[0];
    cy = WARP_CELL(room)[1];
    idx = (cx >> 2) + cy * 16 +
          (warp_inv ? 2 * 4 * WIDTH_OF_MAP_ROW_IN_BYTES : 0);
    return (g_CastleMap[idx] >> ((3 - (cx & 3)) * 2) & 1) != 0;
}

// the area next to the map cell of a warp room (the warp room itself is a
// stage of its own, WRP or RWRP: the nearest other area names the place)
static int WarpZone(int room) {
    int i, best = g_StageId, bd = 9999, cx = WARP_CELL(room)[0],
           cy = WARP_CELL(room)[1];
    for (i = 0; i < g_CastleRoomCount; i++) {
        const struct CastleRoom* r = &g_CastleRooms[i];
        int dx = cx < r->left ? r->left - cx : cx > r->right ? cx - r->right : 0;
        int dy = cy < r->top ? r->top - cy : cy > r->bottom ? cy - r->bottom : 0;
        if (dx + dy < bd && (r->stage & ~STAGE_INVERTEDCASTLE_FLAG) != STAGE_WRP &&
            *Castle_ZoneName(r->stage) && !!(r->stage & STAGE_INVERTEDCASTLE_FLAG) == !!warp_inv) {
            bd = dx + dy;
            best = r->stage;
        }
    }
    return best;
}

// Opens the map with the cursor on this portal room; warp_none is set when no
// other room is open (the map then shows the place and a message). Returns 1.
// With exactly one other room open (two in all) there is nothing to pick:
// returns 0 and the portal goes there by its own cycle, as on the PS1.
int PortMenu_WarpOpen(int here) {
    int r, open = 0, other = -1;
    warp_inv = (g_StageId & STAGE_INVERTEDCASTLE_FLAG) != 0;
    warp_arrows = (FullMapArrows){0};
    warp_click = -1;
    warp_cancel = 0;
    if (here < 0 || here >= WARP_COUNT()) {
        here = 0;
    }
    warp_here = here;
    warp_cur = here;
    for (r = 1; r < WARP_COUNT(); r++) {
        if (WarpOpen((here + r) % WARP_COUNT())) {
            open++;
            other = other < 0 ? (here + r) % WARP_COUNT() : other;
        }
    }
    warp_none = open == 0;
    fprintf(stderr, "[warp] portal %d cell %d,%d, open mask %#x, %s\n", here,
            WARP_CELL(here)[0], WARP_CELL(here)[1],
            g_CastleFlags[warp_inv ? RWRP_UNLOCKS : WRP_UNLOCKS],
            warp_none ? "no other room open" : "other rooms open");
    if (open == 1) {
        // a room open only by its map cell has no castle flag: set it, so the
        // cycle of the portal finds it
        g_CastleFlags[warp_inv ? RWRP_UNLOCKS : WRP_UNLOCKS] |= 1 << other;
        return 0;
    }
    g_api.SetFadeMode(FADE_SHOW_MAP);
    D_800974A4 = 1;
    g_GameEngineStep = Engine_Map;
    return 1;
}

// The arrows move the cursor over the map: to the nearest room (this portal
// room or an open one) in that direction (FullMap_Jump); none: stay.
static long long jump_tick = -1000; // ms of the last arrow jump
static void WarpMove(u32 dir) {
    short cell[LEN(warp_cell_n)][2];
    int room[LEN(warp_cell_n)];
    int r, best, n = 0;
    int ux = dir & PAD_LEFT ? -1 : dir & PAD_RIGHT ? 1 : 0;
    int uy = ux ? 0 : dir & PAD_UP ? -1 : 1;
    for (r = 0; r < WARP_COUNT(); r++) {
        if (r == warp_here || WarpOpen(r)) {
            cell[n][0] = WARP_CELL(r)[0];
            cell[n][1] = WARP_CELL(r)[1];
            room[n++] = r;
        }
    }
    best = FullMap_Jump(cell, n, WARP_CELL(warp_cur)[0],
                        WARP_CELL(warp_cur)[1], ux, uy);
    if (best >= 0) {
        best = room[best];
        warp_cur = best;
        FullMap_FollowRoom(&g_FullMapView, WARP_CELL(best)[0], WARP_CELL(best)[1]);
        CastleView_Follow(WARP_CELL(best)[0] + .5f, WARP_CELL(best)[1] + .5f);
        jump_tick = SDL_GetTicks(); // a resting mouse must not undo the jump
        fprintf(stderr, "[warp] jump %s to room %d cell %d,%d\n",
                dir & PAD_LEFT ? "left" : dir & PAD_RIGHT ? "right"
                : dir & PAD_UP ? "up" : "down",
                best, WARP_CELL(best)[0], WARP_CELL(best)[1]);
    }
}

// ---- the warp map by pointer (PC mouse, SDL touch as mouse, Switch touch) ----

// the room whose map cell is nearest (within 12 map texels, 4 a cell) to the
// pointer (display pixels) among this portal room and the open ones, or -1
static int WarpAt(int x, int y) {
    int r, best = -1, bd = 12 * 12 + 1, px, py;
    if (CastleView_On()) {
        float cx, cy;
        CastleView_CellAt(x, y, &cx, &cy);
        px = FullMap_RoomX(0, warp_inv) + (int)(cx * 4 - 2);
        py = FullMap_RoomY(0, warp_inv) + (int)(cy * 4 - 2);
    } else {
        Wide_ScreenToFrame(x, y, &px, &py);
        px = FullMap_Unpoint(&g_FullMapView, px, 0);
        py = FullMap_Unpoint(&g_FullMapView, py, 1);
    }
    for (r = 0; r < WARP_COUNT(); r++) {
        int dx, dy;
        if (r != warp_here && !WarpOpen(r)) {
            continue;
        }
        dx = px - FullMap_RoomX(WARP_CELL(r)[0], warp_inv);
        dy = py - FullMap_RoomY(WARP_CELL(r)[1], warp_inv);
        if (dx * dx + dy * dy < bd) {
            bd = dx * dx + dy * dy;
            best = r;
        }
    }
    if (best >= 0 && CastleView_On()) { // close up 12 texels are too far
        CastleView_PointOf(
            WARP_CELL(best)[0] + .5f, WARP_CELL(best)[1] + .5f, &px, &py);
        if (abs(px - x) > ov_dh / 10 || abs(py - y) > ov_dh / 10) {
            best = -1;
        }
    }
    return best;
}

static void WarpSelect(int r) {
    if (r >= 0 && r != warp_cur && SDL_GetTicks() - jump_tick > 400) {
        warp_cur = r;
        fprintf(stderr, "[warp] cursor room %d cell %d,%d (pointer)\n", r,
                WARP_CELL(r)[0], WARP_CELL(r)[1]);
    }
}

// While the warp map is open the pointer is ours: touching or pressing selects
// the nearest room, lifting warps there; the hint bar cancels. 1 = handled.
// x, y, lx, ly: display pixels; oy: the overlay row (the hint bar).
static int WarpPointer(int n, const int* x, const int* y, int cancel) {
    static int down, blocked, lx, ly, oy;
    int x0, y0, x1, y1, r, ox;
    if (!g_WarpMapCursor[0] || g_GameEngineStep != Engine_Map || is_open) {
        down = 0;
        return 0;
    }
    if (cancel) {
        down = 0;
        return 1;
    }
    if (n >= 1) {
        if (!down) {
            down = 1;
            blocked = SDL_GetTicks() - focus_tick < 300;
        }
        lx = x[0];
        ly = y[0];
        OvPoint(x[0], y[0], &ox, &oy);
        if (!blocked) {
            WarpSelect(WarpAt(lx, ly));
        }
    } else if (down) {
        down = 0;
        ViewRect(&x0, &y0, &x1, &y1);
        if (!blocked) {
            if (oy >= y1 - LINE_H) {
                warp_cancel = 1;
            } else if ((r = WarpAt(lx, ly)) >= 0 && r != warp_here) {
                warp_click = r;
                fprintf(stderr, "[warp] pointer pick room %d\n", r);
            }
        }
    }
    return 1;
}

// Each frame while the map is open: -1 still open, -2 backed out, else the
// room picked (the map closes). The cursor starts on this portal room.
int PortMenu_WarpPick(int here) {
    u32 tap = g_pads[0].tapped;
    u32 dir = FullMap_Arrows(
        &warp_arrows,
        g_pads[0].pressed & (PAD_LEFT | PAD_RIGHT | PAD_UP | PAD_DOWN));
    int res = -1;
    int east = PortMenu_ConfirmEast();
    if (g_GameEngineStep != Engine_Map) { // START or SELECT closed it
        g_WarpMapCursor[0] = 0;
        g_PauseAllowed = true; // the map screen cleared it: START pauses again
        g_Player.demo_timer = 0;
        return -2;
    }
    if (dir) {
        WarpMove(dir);
    }
    if (warp_click >= 0) {
        res = warp_click;
        warp_click = -1;
    } else if (warp_cancel) {
        res = -2;
    } else if (tap & (east ? PAD_CIRCLE : PAD_CROSS)) {
        if (!warp_none && warp_cur != warp_here) {
            res = warp_cur;
        }
    } else if (tap & (east ? PAD_CROSS : PAD_CIRCLE)) {
        res = -2;
    }
    if (res != -1) {
        g_WarpMapCursor[0] = 0;
        if (res == -2) {
            g_PauseAllowed = true;
            g_Player.demo_timer = 0;
        }
        g_api.SetFadeMode(FADE_HIDE_MAP);
        D_800974A4 = 0;
        g_Player.padPressed |= PAD_SHAPES | PAD_SHOULDERS;
        g_GameEngineStep = Engine_Normal;
    } else {
        g_WarpMapCursor[0] = 1;
        g_WarpMapCursor[1] = WARP_CELL(warp_cur)[0];
        g_WarpMapCursor[2] = WARP_CELL(warp_cur)[1];
        warp_hint = 1;
    }
    return res;
}

static struct {
    s16 x, y;
    u8 b, cell; // cell 0: mark b
    u8 r, g, bl;
    u8 box; // 1: the cell on a black square (PortMenu_BoxedCell)
} queued[384]; // two file-select summaries, hints and marks on all card blocks
static int queued_count;

void PortMenu_Mark(int x, int y, int b) {
    if (queued_count < LEN(queued)) {
        queued[queued_count].x = x;
        queued[queued_count].y = y;
        queued[queued_count].cell = 0;
        queued[queued_count++].b = b;
    }
}

void PortMenu_BoxedCell(int x, int y, int cell, u32 rgb) {
    int n = queued_count;
    PortMenu_Cell(x, y, cell, rgb);
    if (queued_count > n) {
        queued[n].box = 1;
    }
}

void PortMenu_Cell(int x, int y, int cell, u32 rgb) {
    if (queued_count < LEN(queued) && cell) {
        queued[queued_count].x = x;
        queued[queued_count].y = y;
        queued[queued_count].cell = cell;
        queued[queued_count].box = 0;
        queued[queued_count].r = rgb >> 16;
        queued[queued_count].g = rgb >> 8;
        queued[queued_count++].bl = rgb;
    }
}

// The window icon: a loose icon.png next to the program (never in git), and
// on Windows the minimum size of the overlay (256x240). Tried once the window
// exists; no file, no icon change.
static void WindowIcon(void) {
    static int done;
    int n = 0;
    SDL_Window** w;
    char path[1024];
    const char* base;
    SDL_Surface* ic;
    if (done || !(w = SDL_GetWindows(&n))) {
        return;
    }
    if (n < 1) {
        SDL_free(w);
        return;
    }
    done = 1;
#ifdef _WIN32
    SDL_SetWindowMinimumSize(w[0], OV_W, OV_H);
#endif
    if ((base = SDL_GetBasePath())) { // NULL on some targets: no icon
        snprintf(path, sizeof(path), "%sicon.png", base);
        if ((ic = SDL_LoadPNG(path))) {
            SDL_SetWindowIcon(w[0], ic);
            SDL_DestroySurface(ic);
        }
    }
    SDL_free(w);
}

static void DrawQueued(OT_TYPE* ot) {
    tile_ot = &ot[0x1FF];
    // the queued cells and marks are game text in frame pixels: they go to
    // the game ordering table and keep the frame pixel shape, as the game's
    // own prims (the 4:3 select menus of 384 columns, rule43 in wide.c).
    // An open menu keeps them: it is drawn over the frame (the late pass),
    // so the game picture under it stays whole (no mark without its words).
    for (int i = 0; i < queued_count; i++) {
        if (queued[i].cell) {
            const u8* rows = Lang_MenuCellAny(queued[i].cell);
            if (!rows && !uk && queued[i].cell + 0x20 < 0x7F) {
                // en: no serif cell, so the 5x7 letter (quick item toast)
                char ch[2] = {queued[i].cell + 0x20, 0};
                Text(queued[i].x, queued[i].y + 2, ch, queued[i].r,
                     queued[i].g, queued[i].bl);
            } else {
                Cell(queued[i].x, queued[i].y, rows, queued[i].r,
                     queued[i].g, queued[i].bl);
            }
            if (queued[i].box) { // added later, drawn first: under the cell
                Rect(queued[i].x - 1, queued[i].y, SERIF_W + 2, 11, 0, 0, 0);
            }
        } else {
            Mark(queued[i].x, queued[i].y + 2, queued[i].b);
        }
    }
    queued_count = 0;
}

#include <maria_balance.h>
#include "move_list.h"

enum { MOVE_FRAME_RATE = 60 };

static bool MoveVisible(int player, const Move* move) {
#ifdef USE_SATURN_MARIA
    if (player == PLAYER_MARIA_SATURN) {
        return SatMariaMoveVisible(move->stats);
    }
#endif
    return true;
}

static bool MoveHasStats(MoveStats stats) {
    return stats.mp[0] > 0 || stats.damage[0] > 0 || stats.frames > 0;
}

// The move list is a 3-column table without borders: name, command,
// parameters (the small 5x7 letters). All cells are left aligned and centred
// vertically. A pass with draw = false measures.
enum {
    MOVE_GAP = 4,       // between the columns
    MOVE_NAME_ROW = 11, // serif line
    MOVE_CMD_ROW = 12,  // arrows and button marks
    MOVE_STAT_ROW = 9,  // 5x7 line
    MOVE_PAD = 3,       // least padding of a row
    MOVE_HEADER = 16,
    MOVE_FOOTER = 17,
};

typedef struct {
    int x, w, name, cmd, stat; // left edge, width, column widths
} MoveCols;

static int MoveText(int x, int y, int word, const char* en, bool accent);
static int MoveCommand(int x, int y, const char* command);

// the command of the active balance set
static const char* MoveInput(const Move* move) {
#ifdef USE_PLAYER_MARIA
    if (g_PlayableCharacter == PLAYER_MARIA &&
        move->stats == MOVE_BLADE_DASH && Balance_Maria()->bladeDashDoubleTap) {
        return "> > \x01"; // forward, forward, attack
    }
#endif
    return move->input;
}

static void MoveNameLine(const Move* move, char line[LINE_MAX]) {
    Clear(line);
    AddW(line, move->word, move->en);
}

// Word wraps the name into `width`. Returns the number of lines;
// *longest gets the width of the longest word.
static int MoveName(
    int x, int y, const Move* move, int width, int* longest, bool draw) {
    char line[LINE_MAX], part[LINE_MAX];
    const int cell = uk ? SERIF_W : CELL_W;
    const char space = uk ? (char)CH(' ') : ' ';
    const int room = width / cell;
    int start = 0, end = 0, lines = 0, word = 0, max = 0;
    MoveNameLine(move, line);
    const int len = Len(line);
    for (int i = 0; i <= len; i++) {
        if (i < len && line[i] != space) {
            continue;
        }
        max = MAX(max, i - word);
        if (end > start && i - start > room) { // this word starts a new line
            if (draw) {
                memcpy(part, line + start, end - start);
                part[end - start] = uk ? (char)0xFF : 0;
                Line(x, y + lines * MOVE_NAME_ROW, part, 238, 237, 229);
            }
            lines++;
            start = word;
        }
        end = i;
        word = i + 1;
    }
    if (draw) {
        memcpy(part, line + start, len - start);
        part[len - start] = uk ? (char)0xFF : 0;
        Line(x, y + lines * MOVE_NAME_ROW, part, 238, 237, 229);
    }
    if (longest) {
        *longest = max * cell;
    }
    return lines + 1;
}

// Draws or measures the command, wrapped at its spaces. Returns the number of
// lines; *longest gets the width of the widest unbreakable part.
static int MoveKeys(
    int x, int y, const char* input, int width, int* longest, bool draw) {
    int lines = 0, used = 0, max = 0;
    while (*input) {
        char token[32];
        // not strchr/strcspn on marks: '\n' is a line break in the table
        const int n = (int)strcspn(input, " \n");
        snprintf(token, sizeof(token), "%.*s", n, input);
        measure_only = true;
        const int w = MoveCommand(0, 0, token);
        measure_only = false;
        max = MAX(max, w);
        if (used && used + 3 + w > width) {
            lines++;
            used = 0;
        }
        used += used ? 3 : 0;
        if (draw) {
            MoveCommand(x + used, y + lines * MOVE_CMD_ROW, token);
        }
        used += w;
        input += n;
        if (*input == '\n') {
            lines++;
            used = 0;
        }
        input += *input != 0;
    }
    if (longest) {
        *longest = max;
    }
    return lines + 1;
}

// MP (green), damage (red) and duration, one under another. Returns the
// number of lines; *width gets the widest one.
static int MoveStatLines(
    int x, int y, MoveStats stats, int* width, bool draw) {
    static const u8 color[3][3] = {
        {120, 224, 120}, {244, 96, 80}, {242, 211, 145}};
    // {, } and ~ are the 5x7 cells of the Cyrillic П, Ш and с (uk only;
    // es has the serif cells too, but Latin labels)
    const bool cyr = uk && g_Lang == PCLANG_UK;
    const int* values[2] = {stats.mp, stats.damage};
    const char* label[2] = {cyr ? "M{" : uk ? "PM" : "MP", cyr ? "}k" : "Dmg"};
    int lines = 0, max = 0;
    for (int i = 0; i < 3; i++) {
        char text[32];
        int n = 0;
        if (i < 2) {
            if (values[i][0] <= 0) {
                continue;
            }
            n = snprintf(text, sizeof(text), "%s ", label[i]);
            for (int j = 0; j < 3 && values[i][j] > 0; j++) {
                n += snprintf(text + n, sizeof(text) - n, "%s%d",
                              j ? "/" : "", values[i][j]);
            }
        } else {
            if (stats.frames <= 0) {
                continue;
            }
            const int tenths =
                (stats.frames * 10 + MOVE_FRAME_RATE / 2) / MOVE_FRAME_RATE;
            n = snprintf(text, sizeof(text), "%d", tenths / 10);
            if (tenths % 10) {
                n += snprintf(text + n, sizeof(text) - n, "%c%d",
                              uk ? ',' : '.', tenths % 10);
            }
            snprintf(text + n, sizeof(text) - n, " %s", cyr ? "~" : "s");
        }
        if (draw) {
            Text(x, y + lines * MOVE_STAT_ROW, text, color[i][0], color[i][1],
                 color[i][2]);
        }
        max = MAX(max, (int)strlen(text) * CELL_W);
        lines++;
    }
    if (width) {
        *width = max;
    }
    return lines;
}

// Column widths of the page group of move `at` (a group starts at new_page).
static MoveCols MoveColumns(int at) {
    const int player = g_PlayableCharacter;
    const Move* moves = move_lists[player].moves;
    int x0, y0, x1, y1, first = at, name = 0, key = 0, stat = 0;
    MoveCols c;
    ViewRect(&x0, &y0, &x1, &y1);
    c.w = MIN(x1 - x0 - 8, 328);
    c.x = 128 - c.w / 2;
    while (first && !moves[first].new_page) {
        first--;
    }
    for (int i = first; i < move_lists[player].count; i++) {
        int n, k, s;
        if (i > first && moves[i].new_page) {
            break;
        }
        if (!MoveVisible(player, &moves[i])) {
            continue;
        }
        MoveName(0, 0, &moves[i], c.w, &n, false);
        MoveKeys(0, 0, MoveInput(&moves[i]), c.w, &k, false);
        MoveStatLines(
            0, 0, move_lists[player].stats(moves[i].stats), &s, false);
        name = MAX(name, n);
        key = MAX(key, k);
        stat = MAX(stat, s);
    }
    c.stat = stat;
    const int rest = c.w - stat - 2 * MOVE_GAP;
    c.name = MIN(MAX(name, rest * 52 / 100), rest - key);
    c.cmd = rest - c.name;
    return c;
}

// Draws or measures one table row; returns its height.
static int MoveRow(int at, int y, bool draw) {
    const int player = g_PlayableCharacter;
    const Move* move = &move_lists[player].moves[at];
    const MoveStats stats = move_lists[player].stats(move->stats);
    const MoveCols c = MoveColumns(at);
    const char* input = MoveInput(move);
    const int name = MoveName(0, 0, move, c.name, NULL, false) * MOVE_NAME_ROW;
    const int keys =
        MoveKeys(0, 0, input, c.cmd, NULL, false) * MOVE_CMD_ROW;
    const int stat =
        MoveStatLines(0, 0, stats, NULL, false) * MOVE_STAT_ROW;
    const int cell = MAX(MAX(name, keys), stat);
    if (draw) {
        const int top = y + (player == PLAYER_MARIA_SATURN ? 2 : 3);
        // serif cells and marks draw 2 rows above their y
        MoveName(c.x, top + (cell - name) / 2 + 2, move, c.name, NULL, true);
        MoveKeys(c.x + c.name + MOVE_GAP, top + (cell - keys) / 2 + 2, input,
                 c.cmd, NULL, true);
        MoveStatLines(c.x + c.w - c.stat, top + (cell - stat) / 2 + 1, stats,
                      NULL, true);
    }
    // Saturn Maria's lists are full: only the others get more air
    return cell + (player == PLAYER_MARIA_SATURN ? MOVE_PAD : 2 * MOVE_PAD);
}

// for the second screen: the i-th shown move of this hero, NULL past the end
const char* PortMenu_Move(int i, int* word, const char** en) {
    const int player = g_PlayableCharacter;
    if ((unsigned)player >= LEN(move_lists) || !move_lists[player].moves) {
        return NULL;
    }
    for (int k = 0; k < move_lists[player].count; k++) {
        const Move* move = &move_lists[player].moves[k];
        if (MoveVisible(player, move) && !i--) {
            *word = move->word;
            *en = move->en;
            return MoveInput(move);
        }
    }
    return NULL;
}

static int move_page;

bool MoveList_Active(void) {
    if (g_GameState != Game_Play) {
        return false;
    }
    return g_GameEngineStep == Engine_0x70 &&
           (unsigned)g_PlayableCharacter < LEN(move_lists) &&
           move_lists[g_PlayableCharacter].moves;
}

void MoveList_Reset(void) {
    move_page = 0;
}

static int MoveListPages(int* first, int* last) {
    const int player = g_PlayableCharacter;
    const int count = move_lists[player].count;
    const Move* moves = move_lists[player].moves;
    int x0, y0, x1, y1;
    ViewRect(&x0, &y0, &x1, &y1);
    const int room = y1 - y0 - MOVE_HEADER - MOVE_FOOTER;
    int page = 0, used = 0;
    bool break_here = false;
    if (first) {
        *first = 0;
        *last = count;
    }
    for (int i = 0; i < count; i++) {
        break_here |= moves[i].new_page; // also from a hidden move
        if (!MoveVisible(player, &moves[i])) {
            continue;
        }
        const int height = MoveRow(i, 0, false);
        if (used && (break_here || used + height > room)) {
            if (first && page == move_page) {
                *last = i;
            }
            page++;
            if (first && page == move_page) {
                *first = i;
            }
            used = 0;
        }
        used += height;
        break_here = false;
    }
    return page + 1;
}

bool MoveList_Resume(u16 tapped) {
    // Start or any face button but Square: the footer shows the back button.
    if (tapped & (PAD_START | PAD_CIRCLE | PAD_CROSS | PAD_TRIANGLE)) {
        wait_release = 1; // as Close: the press must not reach the game
        return true;
    }
    const int pages = MoveListPages(NULL, NULL);
    if (tapped & (PAD_LEFT | PAD_UP)) {
        move_page = (move_page + pages - 1) % pages;
    } else if (tapped & (PAD_RIGHT | PAD_DOWN)) {
        move_page = (move_page + 1) % pages;
    }
    return false;
}

static void MoveArrow(int x, int y, int dx, int dy) {
    // The shaft and the two wings meet at the head of the arrow.
    for (int i = 0; i < 7; i++) {
        Rect(x + 3 + (i - 3) * dx, y + 3 + (i - 3) * dy, 1, 1, 224, 211, 166);
    }
    const int tip_x = x + 3 + 3 * dx;
    const int tip_y = y + 3 + 3 * dy;
    const int scale = dx && dy ? 2 : 1;
    for (int i = 1; i <= 2; i++) {
        Rect(tip_x - i * (dx + dy) / scale, tip_y - i * (dy - dx) / scale,
             1, 1, 224, 211, 166);
        Rect(tip_x - i * (dx - dy) / scale, tip_y - i * (dy + dx) / scale,
             1, 1, 224, 211, 166);
    }
}

static int MoveText(int x, int y, int word, const char* en, bool accent) {
    char line[LINE_MAX];
    Clear(line);
    AddW(line, word, en);
    Line(x, y, line, accent ? 242 : 238, accent ? 211 : 237, accent ? 145 : 229);
    return Width(line);
}

static int MoveCommand(int x, int y, const char* command) {
    static const char arrows[] = "Uu>dDz<q";
    static const s8 dirs[][2] = {
        {0, -1}, {1, -1}, {1, 0}, {1, 1},
        {0, 1}, {-1, 1}, {-1, 0}, {-1, -1},
    };
    int start = x;
    for (; *command; command++) {
        const char* dir = strchr(arrows, *command);
        if (dir) {
            const s8* d = dirs[dir - arrows];
            MoveArrow(x, y, d[0], d[1]);
            x += 9;
        } else if (*command == '\n') { // before the marks: it is mark 9
            x = start;
            y += 11;
        } else if ((u8)*command <= BUTTON_MARKS) {
            x += Mark(x, y, *command - 1) + 1;
        } else if (*command == ' ') {
            x += 4;
        } else {
            switch (*command) {
            case '!': x += MoveText(x, y, 519, "Hold", true) + 4; break;
            case '~': x += MoveText(x, y, 520, "Release", true) + 4; break;
            case '#': x += MoveText(x, y, 521, "No direction", true); break;
            case 'a': x += MoveText(x, y, 564, "1 s", true) + 4; break;
            case 'b': x += MoveText(x, y, 565, "0.7 s", true) + 4; break;
            default: x += MoveText(x, y, -1, (char[]){*command, 0}, true); break;
            }
        }
    }
    return x;
}

static void DrawMoveList(void) {
    const int player = g_PlayableCharacter;
    int first, last;
    const int pages = MoveListPages(&first, &last);
    if (move_page >= pages) { // the view changed while open
        move_page = 0;
        MoveListPages(&first, &last);
    }
    int x0, y0, x1, y1;
    ViewRect(&x0, &y0, &x1, &y1);
    const MoveCols c = MoveColumns(first);
    const bool coat = player == PLAYER_RICHTER && g_RicSaturn;
    int w = MoveText(
        c.x, y0 + 4, coat ? P_RICHTER_SATURN : move_lists[player].word,
        coat ? "Richter (Saturn)" : move_lists[player].en, true);
    MoveText(c.x + w + 12, y0 + 4, 518, "Move list", false);
    char number[12];
    snprintf(number, sizeof(number), "%d/%d", move_page + 1, pages);
    char line[LINE_MAX];
    Clear(line);
    Add(line, number);
    const int page_x = c.x + c.w - Width(line); // right end of the title row
    Line(page_x, y0 + 4, line, 238, 237, 229);
    MoveCommand(page_x - 26, y0 + 4, "< >");
    Rect(c.x, y0 + 14, c.w, 1, 104, 86, 61);

    int y = y0 + MOVE_HEADER;
    for (int i = first; i < last; i++) {
        if (MoveVisible(player, &move_lists[player].moves[i])) {
            y += MoveRow(i, y, true);
        }
    }

    const int footer = y1 - 11 - s_MusicRows; // over the music line
    w = MoveText(c.x, footer, 522, "Facing", false);
    MoveArrow(c.x + w + 4, footer, 1, 0);
    w = MoveCommand(122 + Mark(121, footer, 9), footer, "/"); // Start
    w += Mark(w, footer, PortMenu_ConfirmEast() ? 2 : 1) + 4;
    MoveText(w, footer, P_CLOSE, "Close", false);
    Rect(c.x, footer - 5, c.w, 1, 104, 86, 61);
    Rect(x0, y0, x1 - x0, y1 - y0, 16, 16, 30); // also over the HUD
}

void PortMenu_Draw(OT_TYPE* ot) {
    int i;
    WindowIcon();
    drawn = 30;
    mq_now++;
    uk = Lang_Port(P_SCALE) && Lang_MenuCell(CH('A'));
    i = PortMenu_ConfirmEast();
    hint_ok[0] = i ? 2 : 3; // the mark of Circle (right) or Cross (bottom)
    hint_back[0] = i ? 3 : 2;
    OverlaySpace();
    CastleView_Step();
    mapDisplayPixels = is_open && (page == PAGE_MAP || page == PAGE_CHOOSE);
    tile_buf ^= 1;
    tile_count = 0;
    hud_s = 0;
    CountFps();
    if (ot) { // movies have no game ordering table
        DrawQueued(ot);
    }
    overlay_start = tile_count;
    tile_ot = &overlay_ot[tile_buf];
    ClearOTag(tile_ot, 1);
    // Game Over without the title menu art: plain rows
    {
        extern int g_GameOverChoice, g_GameOverPlain, g_GameOverItems;
        if (g_GameState == Game_GameOver && g_GameOverPlain) {
            char line[LINE_MAX];
            int x0, y0, x1, y1, x, y, i;
            ViewRect(&x0, &y0, &x1, &y1);
            x = (x0 + x1) / 2 - 64;
            y = y1 - 48 - s_MusicRows; // the row of the last frame
            for (i = 2 - g_GameOverItems; i < 2; i++) {
                const int c = g_GameOverChoice == i ? 255 : 144;
                Clear(line);
                if (i == 0) {
                    AddW(line, 665,
                         g_Lang == PCLANG_ES ? "Reintentar" : "Retry");
                } else {
                    AddW(line, 668,
                         g_Lang == PCLANG_ES ? "Men\xC3\xBA principal"
                                             : "Main menu");
                }
                Line(x + 8, y + i * 20, line, c, c, c);
                Rect(x, y + i * 20 - 3, 128, 18,
                     g_GameOverChoice == i ? 50 : 8,
                     g_GameOverChoice == i ? 38 : 8, 24);
            }
        }
    }
    // from here: the overlay space (OverlaySpace), drawn over the display
    const GlitchNotice* notice = GlitchRing_Notice();
    const int hover = !is_open && g_GameState == Game_Play &&
                              g_GameEngineStep == Engine_Normal
                          ? Cheat_Hovering()
                          : 0;
    const int bottom_margin = (warp_hint ? 2 * LINE_H : 0) +
                              (hover ? LINE_H : 0) +
                              (notice ? (notice->folder[0] ? 34 : 16) : 0);
    // added first: the ordering table draws it last, over every other layer
    // on every screen: title, file select, game, map, menus, movies. Over
    // the map screen's hint bar (DrawHintViewer)
    const MapHintView* hints = is_open ? NULL : MapHints_View();
    const int hint_rows = HintRows(hints) * LINE_H;
    const int music_row = DrawMusicLine(bottom_margin + hint_rows);
    s_MusicRows = music_row;
    if (!is_open && !(ot && MoveList_Active())) {
        DrawOverlay(music_row ? bottom_margin + hint_rows + music_row : 0);
    }
    DrawGlitchNotice();
    DrawHintNotice();
    DrawRumbleTest();
    if (g_DebugAudioHaptic) {
        DrawAudioHaptic(bottom_margin + hint_rows + music_row);
    }
    if (g_InputOverlay && !MoveList_Active()) {
        DrawInputOverlay(bottom_margin + hint_rows + music_row +
                         (g_DebugAudioHaptic ? 12 : 0));
    }
    if (warp_hint && !is_open) { // the warp portal map: name and buttons
        char s[LINE_MAX];
        int x0, y0, x1, y1;
        ViewRect(&x0, &y0, &x1, &y1);
        Clear(s);
        if (warp_none) {
            AddW(s, P_WARP_NONE, "No other warp unlocked yet");
            Line(x0 + 4, y1 - 2 * LINE_H + 3, s, 255, 160, 64);
        } else {
            AddZone(s, WarpZone(warp_cur));
            Line(x0 + 4, y1 - 2 * LINE_H + 3, s, 255, 255, 255);
        }
        Rect(x0, y1 - 2 * LINE_H, x1 - x0, LINE_H, 8, 8, 24);
        Clear(s);
        if (!warp_none) {
            Add(s, HINT_OK), Add(s, " "), AddW(s, P_WARP_GO, "Warp");
            Add(s, "  ");
        }
        Add(s, HINT_BACK), Add(s, " "), AddW(s, P_BACK, "Back");
        if (!warp_none) {
            Add(s, "  \x0B "), AddW(s, P_WARP_PICK, "Select");
        }
        Line(x0 + 4, y1 - LINE_H + 3, s, 255, 255, 64);
        Rect(x0, y1 - LINE_H, x1 - x0, LINE_H, 8, 8, 24);
    }
    warp_hint = 0;
#ifndef __SWITCH__
    if (dev_note_timer > 0 && !is_open) { // F2 or F5 refused (DevKeys)
        char s[LINE_MAX];
        int x0, y0, x1, y1;
        dev_note_timer--;
        ViewRect(&x0, &y0, &x1, &y1);
        Clear(s);
        Add(s, dev_note);
        Line(x0 + 4, y0 + 3, s, 255, 160, 64);
        Rect(x0, y0, Width(s) + 8, LINE_H, 8, 8, 24);
    }
#endif
    if (hover) { // a warp into a wall (Cheat_WarpHover)
        char s[LINE_MAX];
        int x0, y0, x1, y1;
        ViewRect(&x0, &y0, &x1, &y1);
        Clear(s);
        if (hover == 1) {
            AddW(s, P_HOVER_LAND, "Stick: move  Jump: land");
        } else {
            AddW(s, P_HOVER_WALL, "Stick: leave the wall");
        }
        Line(x0 + 4, y1 - LINE_H + 3, s, 255, 255, 64);
        Rect(x0, y1 - LINE_H, x1 - x0, LINE_H, 8, 8, 24);
    }
    const char* bench = Bench_Line();
    if (bench) {
        int x0, y0, x1, y1;
        ViewRect(&x0, &y0, &x1, &y1);
        Text(x0 + 4, y0 + 3, bench, 255, 255, 64);
        Rect(x0, y0, (int)strlen(bench) * CELL_W + 8, LINE_H, 8, 8, 24);
    }
    if (!is_open) {
        if (ot && MoveList_Active()) {
            DrawMoveList();
            return;
        }
        DrawHintViewer();
        DrawCastleLabels();
        DrawMinimap();
        return;
    }
    GlitchRing_MenuDrawn();
    frame++;
    if (page == PAGE_MAIN) {
        DrawMain();
    } else if (page == PAGE_CONTROLS) {
        DrawControls();
    } else if (page == PAGE_LIST) {
        DrawList();
    } else if (page == PAGE_HWTEST) {
        DrawHwTest();
    } else if (page == PAGE_SHADER) {
        DrawShaderPage();
    } else if (page == PAGE_SPELLS) {
        DrawSpells();
    } else {
        if (page == PAGE_CHOOSE) {
            DrawChoose();
        }
        DrawMap();
    }
    if (tile_count > tile_peak) { // MAX_TILES is the ceiling
        tile_peak = tile_count;
        fprintf(stderr, "[menu] tiles peak %d of %d\n", tile_peak, MAX_TILES);
    }
}

bool PortMenu_HasOverlay(void) { return tile_count > overlay_start; }

// The overlay is a psyz late pass: it never reaches VRAM or the canvas, and
// the present draws it over the frame and its HD pictures (C97). So no copy
// of the page (the game-over melt) and no later frame keeps it. A screen
// pass: the overlay space (OverlaySpace) over the whole display, whatever
// the frame size, canvas or 4:3 crop.
void PortMenu_Present(void) {
    static bool submitted;
    PerfLog_Mark(PERF_DRAW); // the main loop calls it after DrawOTag
    // the room picture of a map hint: no port overlay until it is copied
    const bool quiet = MapHints_Quiet();
    const bool overlay = !quiet && PortMenu_HasOverlay();
    const int flash = Wide_PhotoFlash();
    CastleView_Show(); // the page built last is on screen with the next present
    if (!overlay && !flash && !submitted) {
        return;
    }
    DRAWENV env;
    Wide_OverlayEnv(&env);
    PutDrawEnv(&env);
    if (Psyz_VideoSetLate(1)) {
        Psyz_VideoSetLateScreen(ov_s, ov_x, ov_y);
        OT_TYPE flash_ot;
        DR_TPAGE additive, restore;
        TILE tile;
        if (flash) {
            // Draw the flash over the entire display, under the debug overlay.
            ClearOTag(&flash_ot, 1);
            SetDrawTPage(&restore, 0, 0, env.tpage);
            addPrim(&flash_ot, &restore);
            setTile(&tile);
            setSemiTrans(&tile, flash != 0xFF);
            setRGB0(&tile, flash, flash, flash);
            tile.x0 = -(ov_x + ov_s - 1) / ov_s;
            tile.y0 = -(ov_y + ov_s - 1) / ov_s;
            tile.w = (ov_dw - ov_x + ov_s - 1) / ov_s - tile.x0;
            tile.h = (ov_dh - ov_y + ov_s - 1) / ov_s - tile.y0;
            addPrim(&flash_ot, &tile);
            SetDrawTPage(&additive, 0, 0, DRAW_TPAGE2);
            addPrim(&flash_ot, &additive);
            DrawOTag(&flash_ot);
        }
        if (overlay) {
            if (hud_s) { // under the rest of the overlay
                Psyz_VideoSetLateScreen(hud_s, hud_x, hud_y);
                DrawOTag(&mini_ot[tile_buf]);
            }
            if (mapDisplayPixels) { // map pixels: MapSpace
                Psyz_VideoSetLateScreen(
                    map_k, ov_x + map_cx * map_k, ov_y + map_cy * map_k);
            } else {
                Psyz_VideoSetLateScreen(ov_s, ov_x, ov_y);
            }
            DrawOTag(&overlay_ot[tile_buf]);
        }
        Psyz_VideoSetLate(0);
        submitted = overlay || flash;
    }
}
