// SPDX-License-Identifier: AGPL-3.0-or-later
#include <game.h>
#include "room_music.h"
#include "audio_haptic_debug.h"
#include "bestiary.h"
#include "castle_view.h"
#include "glitch_ring.h"
#include "haptic.h"
#include "ini_keys.h"
#include "android.h"
#if defined(__SWITCH__) || defined(INI_ASYNC)
#include "ini_writer.h"
#define INI_ON_A_THREAD
#endif
#include "menu_json.h"
#include "music_files.h"
#include "pc.h"
#include "room_stitch.h"
#include "simple_spells.h"
#include "sound_settings.h"
#include <ctype.h>
#include <limits.h>
#include <psyz/input.h>
#include <psyz/video.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int g_IniScale;
int g_Aspect = INI_DEFAULT_aspect;
int g_Fullscreen = INI_DEFAULT_fullscreen;
int g_StickDpad = INI_DEFAULT_stick_dpad;
int g_StickDead = INI_DEFAULT_stick_dead;
int g_LookRange = INI_DEFAULT_look_stick_range_px;
int g_LookDead = INI_DEFAULT_look_stick_dead;
int g_TouchSize = INI_DEFAULT_touch_size;
int g_TouchOpacity = INI_DEFAULT_touch_opacity;
int g_SecondScreen = INI_DEFAULT_second_screen;
int g_SecondItems = INI_DEFAULT_second_screen_items;
int g_PadLetters = INI_DEFAULT_pad_letters;
int PadLetters_Get(void) { return g_PadLetters; }
int g_MapHeroPulse = INI_DEFAULT_map_hero_pulse;
int g_MapHeroPeriod = INI_DEFAULT_map_hero_pulse_period;
int g_JpCards = INI_DEFAULT_jp_cards;
int g_BalanceSet = INI_DEFAULT_balance_set;
int g_BalanceToggles = INI_DEFAULT_balance_toggles;
static int legacy_balance;
int g_RelicToggle = INI_DEFAULT_relic_toggle;
int g_RelicHint = INI_DEFAULT_relic_hint;
int g_Minimap = INI_DEFAULT_minimap;
int g_MinimapSize = INI_DEFAULT_minimap_size;
int g_MinimapLook = INI_DEFAULT_minimap_look;
int g_MinimapX = INI_DEFAULT_minimap_x;
int g_MinimapY = INI_DEFAULT_minimap_y;
int g_MinimapHints = INI_DEFAULT_minimap_hints;
int g_MinimapV2 = INI_DEFAULT_minimap_v2;
int g_HdTextures = INI_DEFAULT_hd_textures;
int g_HdMovies = INI_DEFAULT_hd_movies; // fmv.c
int g_MovieFilter = INI_DEFAULT_movie_filter; // fmv.c
int g_HdDump = INI_DEFAULT_hd_dump;
int g_HdStats = INI_DEFAULT_hd_stats;
int g_Portraits = INI_DEFAULT_portraits; // sotn.c
int g_PerfLog = INI_DEFAULT_perf_log; // perf_log.c
int g_GlFinish = INI_DEFAULT_gl_finish; // sotn.c
int g_Dithering = INI_DEFAULT_dithering; // sotn.c
int g_GlassFx = INI_DEFAULT_glass_fx; // src/pc/glass_glare.h
int g_Sharp3d = INI_DEFAULT_sharp_3d; // src/pc/save_light.c
int g_MusicFiles = INI_DEFAULT_music_source;
int g_DialogSkip = INI_DEFAULT_dialogue_skip;
int g_NoPause = INI_DEFAULT_no_pause;
int g_MariaBoss = INI_DEFAULT_maria_boss; // src/st/cen/e_maria_pc.c
int g_PrologueFF = INI_DEFAULT_prologue_fast_forward;
int g_MenuFill = INI_DEFAULT_menu_fill_screen;
int g_EquipSortHand = INI_DEFAULT_equip_sort_hand;
int g_EquipSortBody = INI_DEFAULT_equip_sort_body;
int g_EquipSortHandRev = INI_DEFAULT_equip_sort_hand_reverse;
int g_EquipSortBodyRev = INI_DEFAULT_equip_sort_body_reverse;
int g_GlitchRing = INI_DEFAULT_glitch_ring;
int g_InputOverlay = INI_DEFAULT_input_overlay;
int g_AlbumRingFps = INI_DEFAULT_album_ring_fps;
int g_AlbumRingSecs = INI_DEFAULT_album_ring_secs;
int g_AlbumRingHome = INI_DEFAULT_album_ring_home;
int g_Rewind = INI_DEFAULT_rewind; // Switch_Init sets 0 before the load
int g_LogSync = INI_DEFAULT_log_sync;

extern int g_BackgroundInput; // default and storage in PsyZ
extern int g_WarpMapPick;
extern int Psyz_AudioSwapLR; // PsyZ sdl3_audio.c
extern int Psyz_AudioBalance; // PsyZ sdl3_audio.c
extern int Psyz_AudioSfxVolume; // PsyZ psyz_spu.c
extern int g_AutoRecord;
extern int g_DevKeys; // port_menu.c

static const char* ini_path;
static int ini_saw_glitch_ring, ini_saw_input_overlay;
static int ini_saw_minimap; // bits: size, x, y, the marker

typedef enum {
    INI_BOOL,
    INI_SESSION, // 0, 1, or 2: this run only, saved as 0
    INI_ONE,
    INI_CLAMP,
    INI_SCALE,
    INI_DEFAULT,
    INI_LOG_DEFAULT,
    INI_VOICE,
    INI_CONFIRM,
    INI_RUMBLE,
    INI_TEXT,
    INI_BINDING,
} IniRule;

typedef enum { INI_SAVE, INI_DESKTOP, INI_LEGACY } IniSave;

typedef struct {
    const char* key;
    const char* description;
    IniRule rule;
    IniSave save;
    int* number;
    int min, max;
    int default_value;
    const char* const* names;
    char* text;
    PsyzInputDevice device;
    int button;
} IniKey;

#define IGNORE_ROW(...)
#define CHOICE_NAMES(key, target, def, rule, desc, names, ...)                 \
    const char* const names[] = {__VA_ARGS__};
#define TEXT_STORAGE(key, target, def, limit, desc)                            \
    char target[limit + 1] = def;
PORT_INI_KEYS(IGNORE_ROW, CHOICE_NAMES, TEXT_STORAGE, IGNORE_ROW)
#undef TEXT_STORAGE
#undef CHOICE_NAMES
#undef IGNORE_ROW

#define NUMBER_ROW(row_key, target, def, lo, hi, read_rule, save_rule, desc)   \
    {.key = #row_key,                                                          \
     .description = desc,                                                      \
     .rule = INI_##read_rule,                                                  \
     .save = INI_##save_rule,                                                  \
     .number = &target,                                                        \
     .min = lo,                                                                \
     .max = hi,                                                                \
     .default_value = def},
#define CHOICE_ROW(row_key, target, def, read_rule, desc, choices, ...)        \
    {.key = #row_key,                                                          \
     .description = desc,                                                      \
     .rule = INI_##read_rule,                                                  \
     .number = &target,                                                        \
     .default_value = def,                                                     \
     .names = choices,                                                         \
     .max = sizeof(choices) / sizeof(*choices) - 1},
#define TEXT_ROW(row_key, target, def, limit, desc)                            \
    {.key = #row_key,                                                          \
     .description = desc,                                                      \
     .rule = INI_TEXT,                                                         \
     .text = target,                                                           \
     .max = limit},
#define BIND_ROWS(row_key, bit, keyboard, gamepad)                             \
    {.key = "key_" #row_key,                                                   \
     .rule = INI_BINDING,                                                      \
     .button = bit,                                                            \
     .device = PSYZ_INPUT_KEY,                                                 \
     .max = 47,                                                                \
     .description =                                                            \
         "Keyboard binding for PS " #row_key " (SDL key name or none)."},      \
        {.key = "pad_" #row_key,                                               \
         .rule = INI_BINDING,                                                  \
         .button = bit,                                                        \
         .device = PSYZ_INPUT_GAMEPAD,                                         \
         .max = 47,                                                            \
         .description = "Gamepad binding for PS " #row_key                     \
                        " (SDL button name or none)."},

static const IniKey keys[] = {
    PORT_INI_KEYS(NUMBER_ROW, CHOICE_ROW, TEXT_ROW, BIND_ROWS)};

#undef NUMBER_ROW
#undef CHOICE_ROW
#undef TEXT_ROW
#undef BIND_ROWS

static const char* ChoiceName(const IniKey* key, int value) {
    return value < 0 ? "auto" : key->names[value];
}

static void ReadChoice(const IniKey* key, char* word) {
    if (key->rule == INI_CONFIRM) {
        if (!strcmp(word, "right")) {
            strcpy(word, "east");
        } else if (!strcmp(word, "bottom")) {
            strcpy(word, "south");
        }
    }
    for (int i = 0; i <= key->max; i++) {
        if (!strcmp(word, key->names[i])) {
            if (key->rule != INI_VOICE || Voice_SetAvailable(i)) {
                *key->number = i;
            }
            return;
        }
    }
    if (key->rule == INI_VOICE || key->rule == INI_RUMBLE) {
        return;
    }
    *key->number = key->default_value;
    if (key->rule == INI_LOG_DEFAULT || key->rule == INI_CONFIRM) {
        fprintf(stderr, "[ini] %s = %s: unknown, using %s\n", key->key, word,
                ChoiceName(key, key->default_value));
    }
}

static int ParseNumber(const char* text, int* number) {
    char* end;
    long n = strtol(text, &end, 10);
    if (end == text) {
        return 0;
    }
    *number = n < INT_MIN ? INT_MIN : n > INT_MAX ? INT_MAX : (int)n;
    return 1;
}

static void ReadValue(const IniKey* key, const char* value) {
    char word[48];
    int n;

    if (key->names) {
        if (sscanf(value, "%15s", word) == 1) {
            ReadChoice(key, word);
        }
        return;
    }
    if (key->rule == INI_BINDING) {
        size_t len = strcspn(value, "\r\n");
        if (len > (size_t)key->max) {
            len = key->max;
        }
        while (len && (value[len - 1] == ' ' || value[len - 1] == '\t')) {
            len--;
        }
        if (!len) {
            return;
        }
        memcpy(word, value, len);
        word[len] = '\0';
        n = Psyz_PadsInputFromName(key->device, word);
        if (n == PSYZ_INPUT_UNKNOWN) {
            fprintf(stderr, "[ini] %s = %s: unknown, kept\n", key->key, word);
        } else {
            Psyz_PadsMap(key->device, key->button, n);
        }
        return;
    }

    if (key->rule == INI_TEXT) {
        size_t len;
        if (key->text == g_IniSpawn) {
            // The previous parser ignored spawn values starting with a number.
            len = strcspn(value, " \t\r\n\v\f");
            if (!len || ParseNumber(value, &n)) {
                return;
            }
        } else { // a path or a list: the whole line, spaces kept
            len = strcspn(value, "\r\n");
            while (len && (value[len - 1] == ' ' || value[len - 1] == '\t')) {
                len--;
            }
        }
        if (len > (size_t)key->max) {
            len = key->max;
        }
        memcpy(key->text, value, len);
        key->text[len] = '\0';
        return;
    }
    if (!ParseNumber(value, &n)) {
        if (key->rule == INI_SCALE && sscanf(value, "%15s", word) == 1 &&
            !strcmp(word, "max")) {
            *key->number = WIDE_SCALE_MAX;
        }
        return;
    }
    switch (key->rule) {
    case INI_BOOL:
        *key->number = n != 0;
        break;
    case INI_SESSION:
        *key->number = n == 2 ? 2 : n != 0;
        break;
    case INI_ONE:
        *key->number = n == 1;
        break;
    case INI_CLAMP:
        *key->number = n < key->min ? key->min : n > key->max ? key->max : n;
        break;
    case INI_SCALE:
        if (n >= key->min && n <= key->max) {
            *key->number = n;
        }
        break;
    default:
        break;
    }
}

// ---- Defaults from menu.json (docs/MENU_JSON.md, "Defaults") ----------------
// Layers, the last one wins: the compiled value, the built-in value of the
// platform, the menu.json "defaults" (all, then the platform), sotn.ini.
// They are applied at the start of PortIni_Load, so sotn.ini only has to
// win for the keys it holds.

// keys that never take a default, whatever the file says: a network server,
// file writes without a user action, a change the save keeps. One line each
// (tools/pc/gen_ini_defaults.py reads them).
// clang-format off
static const struct {
    const char* key;
    const char* why;
} denied[] = {
    {"editor", "denied: it opens the tile editor server without a password"},
    {"ftp_server", "denied: it opens an FTP server without a password"},
    {"hd_dump", "denied: it writes pictures to data/textures/dump/ without end"},
    {"auto_recording", "denied: it writes input recordings at every start"},
    {"perf_log", "denied: it writes logs/perf.log at every start"},
    {"cheat_items", "denied: the save keeps the items it gives"},
    {"cheat_map", "denied: the save keeps the map it reveals"},
    {"cheat_max_level", "denied: the save keeps the level it gives"},
    {"cheat_alucard_level", "denied: the save keeps the level it gives"},
    {"cheat_familiar_level", "denied: the save keeps the level it gives"},
};
// clang-format on

// built-in values of one platform that differ from the table
static const struct {
    int view;
    const char* key;
    const char* value;
} platform_builtin[] = {
    {MJ_SWITCH, "rewind", "0"}, // no keyframe read-back each second
    // the hitch hunt of 0.8.28x: the owner plays the Switch build, so the log
    // is there without a menu visit. A capped file, written every 5 s
    {MJ_SWITCH, "perf_log", "1"},
};

#ifdef __SWITCH__
static int defaults_view = MJ_SWITCH;
#else
static int defaults_view = MJ_PC;
#endif
static struct {
    const IniKey* key;
    char value[MJ_DEFAULT_VALUE];
} defaults[MJ_MAX_DEFAULTS];
static int n_defaults;

static const IniKey* FindKey(const char* name) {
    for (size_t i = 0; i < sizeof(keys) / sizeof(*keys); i++) {
        if (!strcmp(name, keys[i].key)) {
            return &keys[i];
        }
    }
    return NULL;
}

// a whole text that is an integer: no space, no trailing letter
static int WholeInt(const char* text, long* n) {
    char* end;
    if (!*text || isspace((unsigned char)*text)) {
        return 0;
    }
    *n = strtol(text, &end, 10);
    return !*end;
}

// NULL: the ini parser takes this value for this key. Else why it does not.
// Stricter than the ini on purpose: a number outside min..max is refused here
// (the ini clamps it), a word that is no name is refused (the ini falls back).
const char* PortIni_CheckDefault(const char* name, const char* value) {
    const IniKey* key = FindKey(name);
    long n;
    if (!key) {
        return "not a key of sotn.ini";
    }
    for (size_t i = 0; i < sizeof(denied) / sizeof(*denied); i++) {
        if (!strcmp(name, denied[i].key)) {
            return denied[i].why;
        }
    }
    if (key->save == INI_LEGACY) {
        return "a legacy key";
    } else if (key->rule == INI_BINDING) {
        return "a key binding has no default here";
    } else if (key->rule == INI_TEXT) {
        return "a text key (a name or a path) has no default here";
    }
    if (key->names) {
        if (key->rule == INI_CONFIRM && (!strcmp(value, "right") ||
                                         !strcmp(value, "bottom"))) {
            return NULL;
        }
        if (key->default_value < 0 && !strcmp(value, "auto")) {
            return NULL;
        }
        for (int i = 0; i <= key->max; i++) {
            if (!strcmp(value, key->names[i])) {
                return NULL;
            }
        }
        return "not one of the names of this key";
    }
    if (!WholeInt(value, &n)) {
        return key->rule == INI_SCALE && !strcmp(value, "max")
                   ? NULL
                   : "not an integer";
    }
    return n < key->min || n > key->max ? "out of range for this key" : NULL;
}

static MjDefaults default_list;

static void TakeDefaults(const char* name) {
    for (int i = 0; i < default_list.n; i++) {
        defaults[n_defaults].key = FindKey(default_list.list[i].key);
        strcpy(defaults[n_defaults++].value, default_list.list[i].value);
    }
    if (n_defaults) {
        fprintf(stderr, "[defaults] %s: %d defaults\n", name, n_defaults);
    }
}

// Read the defaults of menu.json (at path) for the platform `view`. A file
// that is not there is normal: then the built-in menu text (may be NULL)
// gives them. A broken one is ignored whole, with one line, and the built-in
// text gives them too.
void PortIni_LoadDefaults(const char* path, int view, const char* builtin,
                          int builtin_len) {
    const char* why = NULL;
    int rc = MenuJson_LoadDefaults(path, view, PortIni_CheckDefault,
                                   &default_list, &why);
    n_defaults = 0;
    defaults_view = view;
    if (rc < 0) {
        fprintf(stderr, "[defaults] menu.json: %s, defaults ignored\n", why);
    }
    if (rc == 0) {
        TakeDefaults("menu.json");
    } else if (builtin &&
               !MenuJson_ParseDefaults(builtin, builtin_len, "built-in", view,
                                       PortIni_CheckDefault, &default_list)) {
        TakeDefaults("built-in");
    }
}

// Set every key to its built-in value for the platform, then the menu.json
// defaults over it. PortIni_Load calls this, then reads sotn.ini over it.
void PortIni_ApplyDefaults(void) {
    for (size_t i = 0; i < sizeof(platform_builtin) / sizeof(*platform_builtin);
         i++) {
        if (platform_builtin[i].view == defaults_view) {
            ReadValue(FindKey(platform_builtin[i].key),
                      platform_builtin[i].value);
        }
    }
    for (int i = 0; i < n_defaults; i++) {
        ReadValue(defaults[i].key, defaults[i].value);
    }
}

// the number and choice keys a menu row can edit (a menu.json row)
int g_TitleMenu = INI_DEFAULT_title_menu; // the menu after START (title_menu.h)

int PortIni_Denied(const char* name) {
    for (size_t i = 0; i < sizeof(denied) / sizeof(*denied); i++) {
        if (!strcmp(name, denied[i].key)) {
            return 1;
        }
    }
    return 0;
}

int PortIni_Find(const char* name, PortIniMenuKey* out) {
    for (size_t i = 0; i < sizeof(keys) / sizeof(*keys); i++) {
        const IniKey* key = &keys[i];
        if (!key->number || key->save == INI_LEGACY ||
            key->rule == INI_BINDING || key->rule == INI_TEXT ||
            strcmp(name, key->key)) {
            continue;
        }
        out->number = key->number;
        out->names = key->names;
        out->min = key->names ? 0 : key->min;
        out->max = key->max;
        out->session = key->rule == INI_SESSION;
        return 1;
    }
    return 0;
}

static const char* SkipSpace(const char* s) {
    while (isspace((unsigned char)*s)) {
        s++;
    }
    return s;
}

static void ReadLine(const char* line) {
    const char* name = SkipSpace(line);
    size_t len = strcspn(name, " \t\r\n\v\f=");
    const char* equals = SkipSpace(name + len);
    if (!len || *equals != '=') {
        return;
    }
    for (size_t i = 0; i < sizeof(keys) / sizeof(*keys); i++) {
        const IniKey* key = &keys[i];
        if (len == strlen(key->key) && !strncmp(name, key->key, len)) {
            if (key->number == &g_GlitchRing) {
                ini_saw_glitch_ring = 1;
            } else if (key->number == &g_InputOverlay) {
                ini_saw_input_overlay = 1;
            }
            ini_saw_minimap |= (key->number == &g_MinimapSize) |
                               (key->number == &g_MinimapX) << 1 |
                               (key->number == &g_MinimapY) << 2 |
                               (key->number == &g_MinimapV2) << 3;
            ReadValue(key, SkipSpace(equals + 1));
            return;
        }
    }
}

static void WriteKey(FILE* file, const IniKey* key) {
    fprintf(file, "; %s\n%s = ", key->description, key->key);
    if (key->rule == INI_BINDING) {
        int code = Psyz_PadsMap(key->device, key->button, PSYZ_INPUT_QUERY);
        fprintf(file, "%s\n", Psyz_PadsInputName(key->device, code));
    } else if (key->rule == INI_TEXT) {
        fprintf(file, "%s\n", key->text);
    } else if (key->names) {
        fprintf(file, "%s\n", ChoiceName(key, *key->number));
    } else if (key->rule == INI_SCALE && *key->number == WIDE_SCALE_MAX) {
        fputs("max\n", file);
    } else if (key->rule == INI_SESSION && *key->number == 2) {
        fputs("0\n", file); // off at the next start
    } else {
        fprintf(file, "%d\n", *key->number);
    }
}

// Waits until the last PortIni_Save is in the file (the Switch writes it on a
// thread).
void PortIni_Flush(void) {
#ifdef INI_ON_A_THREAD
    IniWriter_Flush();
#endif
}

void PortIni_Shutdown(void) {
#ifdef INI_ON_A_THREAD
    IniWriter_Stop();
#endif
}

// the crash handler: a write that runs gets 200 ms
void PortIni_CrashWait(void) {
#ifdef INI_ON_A_THREAD
    IniWriter_CrashWait(200);
#endif
}

static void IniWrite(void) {
#ifdef INI_ON_A_THREAD
    char* text = NULL;
    size_t length = 0;
    FILE* file = ini_path ? open_memstream(&text, &length) : NULL;
#else
    FILE* file = ini_path ? fopen(ini_path, "w") : NULL;
#endif
    if (!file) {
        return;
    }
    fputs(
        "; Castlevania: SOTN native port settings.\n"
        "; The port menu (L3+R3 in game) can write this file.\n"
        "; Lines are key = value. A line that starts with ; is a comment.\n\n",
        file);
    for (size_t i = 0; i < sizeof(keys) / sizeof(*keys); i++) {
        const IniKey* key = &keys[i];
        if (key->save == INI_LEGACY) {
            continue;
        }
#ifdef __SWITCH__
        if (key->save == INI_DESKTOP) {
            continue;
        }
#endif
        WriteKey(file, key);
    }
#ifdef INI_ON_A_THREAD
    if (!fclose(file) && text) {
        IniWriter_Put(ini_path, text, length);
    } else { // the old file stays
        fprintf(stderr, "[ini] no memory for %s, not saved\n", ini_path);
        free(text);
    }
#else
    fclose(file);
#endif
}

int g_IniLocked;

// timed for perf.log: on the Switch only the part of the game thread
void PortIni_Save(void) {
    if (!g_IniLocked) {
        PERF_PART(PERF_SUB_INI, IniWrite());
    }
}

void PortIni_Load(const char* path) {
    char line[1024]; // shader_params holds up to 900 characters
    int default_balance_set;
    PortIni_Flush();
#ifdef INI_ON_A_THREAD
    IniWriter_Recover(path);
#endif
    FILE* file = fopen(path, "r");
    const int missing = file == NULL;

    ini_path = path;
    // These settings reset on every load. The others keep their current
    // values when absent, which are the startup defaults on the first load.
    g_IniScale = INI_DEFAULT_scale;
    g_RumbleEnabled = INI_DEFAULT_rumble;
    g_RumbleStrength = INI_DEFAULT_rumble_strength;
    g_RumbleMin = INI_DEFAULT_rumble_min;
    g_RumbleMax = INI_DEFAULT_rumble_max;
    g_RumbleDistance = INI_DEFAULT_rumble_distance;
    g_RumbleTexture = INI_DEFAULT_rumble_texture;
    g_RumbleBalance = INI_DEFAULT_rumble_balance;
    g_DebugAudioHaptic = INI_DEFAULT_debug_audio_haptic;
    g_DevKeys = INI_DEFAULT_dev_keys;
    g_InputOverlay = INI_DEFAULT_input_overlay;
    ini_saw_glitch_ring = 0;
    ini_saw_input_overlay = 0;
    ini_saw_minimap = 0;
    legacy_balance = INI_DEFAULT_saturn_balance;
    g_BalanceSet = -1;
    g_BalanceToggles = INI_DEFAULT_balance_toggles;
    PortIni_ApplyDefaults(); // sotn.ini below wins for the keys it holds
    default_balance_set = g_BalanceSet < 0 ? BALANCE_PORT : g_BalanceSet;
    g_BalanceSet = -1; // not set by sotn.ini yet
    if (file) {
        while (fgets(line, sizeof(line), file)) {
            // the rest of a longer line is no line of its own
            if (!strchr(line, '\n')) {
                int c;
                while ((c = fgetc(file)) != EOF && c != '\n') {
                }
            }
            ReadLine(line);
        }
        fclose(file);
    }
    // Older sotn.ini files used glitch_ring for both the bug frame ring and
    // the pressed-buttons overlay (C140). Keep the overlay on until sotn.ini
    // sets input_overlay explicitly.
    if (ini_saw_glitch_ring && g_GlitchRing && !ini_saw_input_overlay) {
        g_InputOverlay = 1;
    }
    // Once: a sotn.ini from before minimap_v2 that still holds all three old
    // built-in values (4x4, 0, 0) takes the new ones. Other values stay.
    if (ini_saw_minimap == 7 && g_MinimapSize == 1 && !g_MinimapX &&
        !g_MinimapY) {
        g_MinimapSize = INI_DEFAULT_minimap_size;
        g_MinimapX = INI_DEFAULT_minimap_x;
        g_MinimapY = INI_DEFAULT_minimap_y;
    }
    if (g_BalanceSet < 0) {
        g_BalanceSet = legacy_balance < 0 ? default_balance_set
                       : legacy_balance   ? BALANCE_SATURN
                                          : BALANCE_PS1;
    }
    g_RumbleBalance -= g_RumbleBalance % 5;
    Psyz_AudioBalance -= Psyz_AudioBalance % 5;

    fprintf(stderr,
            "[video] settings: scale %d fullscreen %d aspect %s menu_confirm "
            "%s\n",
            g_IniScale, g_Fullscreen, g_AspectNames[g_Aspect],
            g_MenuConfirmNames[g_MenuConfirm]);
#ifndef __SWITCH__
    Psyz_VideoSetFullscreen(g_Fullscreen);
#endif
    fprintf(
        stderr, "[voice] settings: voice %s\n", g_VoiceSetNames[g_VoiceSet]);
    fprintf(stderr,
            "[music] settings: music_source %s, %d files, %d loops.txt lines\n",
            music_names[g_MusicFiles], MusicFiles_Count(),
            MusicFiles_LoopLines());
    fprintf(stderr, "[lang] settings: language %s\n",
            language_names[g_LangNext]);
    fprintf(stderr, "[buttons] settings: buttons %s\n",
            g_ButtonPick < 0 ? "auto" : g_ButtonSetNames[g_ButtonPick]);
    fprintf(stderr, "[relics] settings: jp_cards %s relic_toggle %s\n",
            g_JpCardsNames[g_JpCards], relic_toggle_names[g_RelicToggle]);
    fprintf(stderr,
            "[cheat] settings: refill %d invincible %d walls %d items %d "
            "map %d hp %d mp %d hearts %d stats %d str %d con %d int %d "
            "luck %d max_level %d alucard_level %d familiar_level %d "
            "gold %s exp %s familiar_exp %s skip_prologue %d character %d "
            "editor %d overlay %d fps %d\n",
            g_Cheat.refill, g_Cheat.invincible, g_Cheat.walls, g_Cheat.items,
            g_Cheat.map, g_Cheat.hp, g_Cheat.mp, g_Cheat.hearts,
            g_Cheat.stats, g_Cheat.stat[STAT_STR], g_Cheat.stat[STAT_CON],
            g_Cheat.stat[STAT_INT], g_Cheat.stat[STAT_LCK], g_Cheat.maxLevel,
            g_Cheat.alucardLevel, g_Cheat.familiarLevel,
            g_GoldMultNames[g_Cheat.goldMult], g_ExpMultNames[g_Cheat.expMult],
            g_FamiliarExpMultNames[g_Cheat.familiarExpMult],
            g_Cheat.skipPrologue, g_Cheat.character, g_EditorOn, g_OverlayOn,
            g_FpsOn);
    Wide_Config(g_IniScale);
    if (missing) {
        PortIni_Save();
        fprintf(stderr, "[video] %s missing: wrote the defaults\n", path);
    }
}
