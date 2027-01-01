// SPDX-License-Identifier: AGPL-3.0-or-later
#include <assert.h>
#include <game.h>
#include "audio_haptic_debug.h"
#include "glitch_ring.h"
#include "haptic.h"
#include "ini_keys.h"
#include "menu_json.h"
#include "sound_settings.h"
#include <psyz/input.h>
#include <psyz/video.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Settings that live in the menu, overlay, replay, and PsyZ in the game.
int g_MenuConfirm = INI_DEFAULT_menu_confirm;
int g_OverlayOn = INI_DEFAULT_overlay, g_FpsOn = INI_DEFAULT_fps;
int g_MusicOverlayOn = INI_DEFAULT_music_overlay;
int g_WarpMapPick = INI_DEFAULT_warp_map;
int g_SkipCdRooms = INI_DEFAULT_skip_cd_rooms;
int g_ShowLoadingText = INI_DEFAULT_show_loading_text;
int g_RoomEdgeFade = INI_DEFAULT_room_edge_fade;
int g_RoomEdge = INI_DEFAULT_room_edge;
int g_RoomFill = INI_DEFAULT_room_fill;
int g_RoomPatchBuiltin = INI_DEFAULT_room_patch_builtin;
int g_RoomFillDim = INI_DEFAULT_room_fill_dim;
int g_RoomFillDamage = INI_DEFAULT_room_fill_damage;
int g_RoomSlide = INI_DEFAULT_room_slide;
int g_RoomSlideTime = INI_DEFAULT_room_slide_time;
int g_RoomFog = INI_DEFAULT_room_fog;
int g_RoomLight = INI_DEFAULT_room_light;
int g_ElevatorFront = INI_DEFAULT_elevator_front_ornaments;
int g_HudLiquidSim = INI_DEFAULT_hud_liquid_motion;
int g_HudStyle = INI_DEFAULT_hud_style;
int g_HdMovies = INI_DEFAULT_hd_movies;
int g_MovieFilter = INI_DEFAULT_movie_filter;
int g_AutoRecord = INI_DEFAULT_auto_recording;
int g_CastleMapLook = INI_DEFAULT_castle_map;
int Psyz_Shader = INI_DEFAULT_shader;
int Psyz_ShaderCurve = INI_DEFAULT_shader_curve;
int g_DebugAudioHaptic = INI_DEFAULT_debug_audio_haptic;
int g_DevKeys = INI_DEFAULT_dev_keys;
int g_BackgroundInput = 1;
int Psyz_AudioSwapLR = INI_DEFAULT_audio_swap_lr;
int Psyz_AudioBalance = INI_DEFAULT_audio_balance;
int Psyz_AudioSfxVolume = INI_DEFAULT_sfx_volume;
// perf_log.c is not linked: PortIni_Save times itself
void PerfLog_SubBegin(int sub) { (void)sub; }
void PerfLog_SubEnd(int sub) { (void)sub; }
s32 g_PlayableCharacter;
int g_RicSaturn, g_RicSaturnSave; // ric_saturn.c
int RicSaturnHere(void) { return 0; }
PlayerStatus g_Status;
Equipment g_EquipDefs[NUM_HAND_IDS];

// C176: a guest hero's gear goes back to the save's inventory, once
static void TestGuestGear(void) {
    enum { SWORD = 5, GREATSWORD = 7, ARMOR = 3 };
    PlayerStatus save;

    g_EquipDefs[GREATSWORD].itemCategory = ITEM_TWOHAND;
    g_PlayableCharacter = PLAYER_RICHTER;
    Cheat_ResetCharacter(); // Richter owns the game, empty hands
    Cheat_SwapGear(PLAYER_ALUCARD);
    g_Status.equipment[0] = g_Status.equipment[1] = GREATSWORD;
    g_Status.wornEquipment[1] = ARMOR;
    save = g_Status;
    Cheat_SaveGear(&save);
    assert(save.equipment[0] == ITEM_EMPTY_HAND && save.equipment[1] == 0);
    assert(save.wornEquipment[1] == ITEM_NO_ARMOR);
    assert(save.equipHandCount[GREATSWORD] == 1);
    assert(save.equipBodyCount[ARMOR] == 1);
    assert(g_Status.equipHandCount[GREATSWORD] == 0); // the game is not changed

    Cheat_SwapGear(PLAYER_RICHTER); // Alucard's gear waits in memory
    assert(g_Status.equipment[0] == ITEM_EMPTY_HAND);
    save = g_Status;
    Cheat_SaveGear(&save);
    assert(save.equipHandCount[GREATSWORD] == 1);
    assert(save.equipBodyCount[ARMOR] == 1);

    Cheat_SwapGear(PLAYER_ALUCARD); // two one-handed swords are two items
    assert(g_Status.equipment[0] == GREATSWORD);
    g_Status.equipment[0] = g_Status.equipment[1] = SWORD;
    save = g_Status;
    Cheat_SaveGear(&save);
    assert(save.equipHandCount[SWORD] == 2);
    memset(&g_Status, 0, sizeof(g_Status));

    // a 999 stat stays out of the save; the base stats do not change
    for (int i = 0; i < 4; i++) {
        g_Status.statsBase[i] = 10;
        g_Status.statsEquip[i] = 2;
        g_Status.statsTotal[i] = 999;
    }
    save = g_Status;
    Cheat_SaveGear(&save);
    assert(save.statsTotal[STAT_STR] == 12 && save.statsTotal[STAT_CON] == 26);
    assert(save.statsTotal[STAT_INT] == 18 && save.statsTotal[STAT_LCK] == 12);
    assert(save.statsBase[STAT_CON] == 10);
    memset(&g_Status, 0, sizeof(g_Status));
}

static int configured_scale, applied_fullscreen;
void Wide_Config(int scale) { configured_scale = scale; }
void Psyz_VideoSetFullscreen(int on) { applied_fullscreen = on; }

#define SKIP(...)
#define KEY_NAME(key, bit, keyboard, gamepad) [bit] = keyboard,
#define PAD_NAME(key, bit, keyboard, gamepad) [bit] = gamepad,
static const char* const binding_defaults[2][PSYZ_PAD_BUTTONS] = {
    {PORT_INI_KEYS(SKIP, SKIP, SKIP, KEY_NAME)},
    {PORT_INI_KEYS(SKIP, SKIP, SKIP, PAD_NAME)},
};
#undef KEY_NAME
#undef PAD_NAME

// Stand in for SDL's keyboard and gamepad mapping API.
enum { ALT_BINDING = PSYZ_PAD_BUTTONS };
static int binding[2][PSYZ_PAD_BUTTONS];
static const char* const binding_alt[] = {"Left Shift", "none"};

int Psyz_PadsMap(PsyzInputDevice dev, int bit, int code) {
    int old = binding[dev][bit];
    if (code != PSYZ_INPUT_QUERY) {
        binding[dev][bit] = code;
    }
    return old;
}

const char* Psyz_PadsInputName(PsyzInputDevice dev, int code) {
    return code == ALT_BINDING ? binding_alt[dev] : binding_defaults[dev][code];
}

int Psyz_PadsInputFromName(PsyzInputDevice dev, const char* name) {
    if (!strcmp(name, binding_alt[dev])) {
        return ALT_BINDING;
    }
    for (int i = 0; i < PSYZ_PAD_BUTTONS; i++) {
        if (!strcmp(name, binding_defaults[dev][i])) {
            return i;
        }
    }
    return PSYZ_INPUT_UNKNOWN;
}

typedef struct {
    const char* key;
    const char* def;
    const char* other;
    int read_only;
} FixtureKey;

#define CHOICE_FIXTURE(name, target, def, rule, desc, names, ...)              \
    extern const char* const names[];
PORT_INI_KEYS(SKIP, CHOICE_FIXTURE, SKIP, SKIP)
#undef CHOICE_FIXTURE

static const char* FixtureChoice(const char* const* choices, int index) {
    return index < 0 ? "auto" : choices[index];
}

static size_t MakeFixture(FixtureKey* fixture) {
    size_t n = 0;
    enum { SAVE = 0, DESKTOP = 0, LEGACY = 1 };
    // Use the endpoint that differs from the default.
#define NUMBER_FIXTURE(key, target, def, lo, hi, rule, save, desc)             \
    fixture[n++] = (FixtureKey) {                                              \
        #key, #def,                                                            \
        /* a SESSION key never saves its 2: TestSessionCheats */               \
        !strcmp(#rule, "SESSION") ? "1" : def != lo ? #lo : #hi, save          \
    };
#define CHOICE_FIXTURE(key, target, def, rule, desc, names, ...)               \
    fixture[n++] = (FixtureKey){#key, FixtureChoice(names, def),               \
                                FixtureChoice(names, def == 0 ? 1 : 0), 0};
#define TEXT_FIXTURE(key, target, def, len, desc)                              \
    fixture[n++] = (FixtureKey) { #key, def, "marble-soul", 0 };
#define BIND_FIXTURE(key, bit, keyboard, gamepad)                              \
    fixture[n++] = (FixtureKey) { "key_" #key, keyboard, binding_alt[0], 0 };  \
    fixture[n++] = (FixtureKey) { "pad_" #key, gamepad, binding_alt[1], 0 };
    PORT_INI_KEYS(NUMBER_FIXTURE, CHOICE_FIXTURE, TEXT_FIXTURE, BIND_FIXTURE)
#undef NUMBER_FIXTURE
#undef CHOICE_FIXTURE
#undef TEXT_FIXTURE
#undef BIND_FIXTURE
    return n;
}

#undef SKIP
#define COUNT_ROW(...) +1
#define COUNT_BIND(...) +2
enum {
    KEY_COUNT = 0 PORT_INI_KEYS(COUNT_ROW, COUNT_ROW, COUNT_ROW, COUNT_BIND)
};
#undef COUNT_ROW
#undef COUNT_BIND

static FILE* Open(const char* path, const char* mode) {
    FILE* file = fopen(path, mode);
    assert(file);
    return file;
}

static void CheckSaved(const char* path, const FixtureKey* fixture, int changed,
                       const char* override) {
    char line[1024];
    const FixtureKey* next = fixture;
    FILE* file = Open(path, "r");
    while (fgets(line, sizeof(line), file)) {
        if (line[0] == ';' || line[0] == '\n') {
            assert(strcmp(line, "; user comment\n"));
            continue;
        }
        char* value = strstr(line, " = ");
        assert(value);
        *value = '\0';
        value += 3;
        value[strcspn(value, "\r\n")] = '\0';
        while (next < fixture + KEY_COUNT && next->read_only) {
            next++;
        }
        if (next == fixture + KEY_COUNT || strcmp(line, next->key)) {
            fprintf(stderr, "Unexpected key in saved INI: %s\n", line);
            exit(1);
        }
        const FixtureKey* key = next++;
        const char* expected = changed || (override && !strcmp(override, line))
                                   ? key->other
                                   : key->def;
        if (strcmp(value, expected)) {
            fprintf(stderr, "%s: expected '%s', saved '%s'\n", line, expected,
                    value);
            exit(1);
        }
    }
    assert(next == fixture + KEY_COUNT);
    fclose(file);
}

static void WriteSettings(const char* path, const char* text) {
    FILE* file = Open(path, "w");
    fputs(text, file);
    fclose(file);
}

static void TestBalanceMigration(const char* path) {
    WriteSettings(path, "saturn_balance = 0\n");
    PortIni_Load(path);
    assert(g_BalanceSet == BALANCE_PS1 && g_BalanceToggles == -1);
    WriteSettings(path, "saturn_balance = 1\n");
    PortIni_Load(path);
    assert(g_BalanceSet == BALANCE_SATURN && g_BalanceToggles == -1);
    WriteSettings(path, "balance_set = port\nsaturn_balance = 1\n"
                        "balance_toggles = 16\n");
    PortIni_Load(path);
    assert(g_BalanceSet == BALANCE_PORT && g_BalanceToggles == 16);
    PortIni_Save();
    PortIni_Load(path);
    assert(g_BalanceSet == BALANCE_PORT && g_BalanceToggles == 16);
    WriteSettings(path, "");
    PortIni_Load(path);
    assert(g_BalanceSet == BALANCE_PORT && g_BalanceToggles == -1);
}

static void TestInputOverlayMigration(const char* path) {
    WriteSettings(path, "glitch_ring = 1\n");
    PortIni_Load(path);
    assert(g_GlitchRing == 1 && g_InputOverlay == 1);
    WriteSettings(path, "glitch_ring = 0\n");
    PortIni_Load(path);
    assert(g_GlitchRing == 0 && g_InputOverlay == 0);
    WriteSettings(path, "glitch_ring = 1\ninput_overlay = 0\n");
    PortIni_Load(path);
    assert(g_GlitchRing == 1 && g_InputOverlay == 0);
    PortIni_Save();
    PortIni_Load(path);
    assert(g_GlitchRing == 1 && g_InputOverlay == 0);
    WriteSettings(path, "glitch_ring = 0\ninput_overlay = 1\n");
    PortIni_Load(path);
    assert(g_GlitchRing == 0 && g_InputOverlay == 1);
    WriteSettings(path, "");
    PortIni_Load(path);
    assert(g_InputOverlay == 0);
    g_GlitchRing = INI_DEFAULT_glitch_ring;
    remove(path);
}

extern int g_MinimapSize, g_MinimapX, g_MinimapY;
static void TestMinimapMigration(const char* path) {
    const char* old = "minimap_size = 4x4\nminimap_x = 0\nminimap_y = 0\n";
    WriteSettings(path, old);
    PortIni_Load(path);
    assert(g_MinimapSize == 3 && g_MinimapX == -4 && g_MinimapY == 2);
    // the marker is saved: the old values chosen again stay
    PortIni_Save();
    PortIni_Load(path);
    assert(g_MinimapSize == 3 && g_MinimapX == -4 && g_MinimapY == 2);
    g_MinimapSize = 1;
    g_MinimapX = g_MinimapY = 0;
    PortIni_Save();
    PortIni_Load(path);
    assert(g_MinimapSize == 1 && !g_MinimapX && !g_MinimapY);
    WriteSettings(path, "minimap_size = 4x4\nminimap_x = 6\nminimap_y = 0\n");
    PortIni_Load(path);
    assert(g_MinimapSize == 1 && g_MinimapX == 6 && !g_MinimapY);
    WriteSettings(path, "minimap_x = 0\nminimap_y = 0\n"); // not all three
    PortIni_Load(path);
    assert(!g_MinimapX && !g_MinimapY);
    remove(path);
}

// menu.json "defaults": under sotn.ini, over the built-in values
static int FileHas(const char* path, const char* line) {
    char text[256];
    FILE* file = Open(path, "r");
    int found = 0;
    while (fgets(text, sizeof(text), file)) {
        found |= !strcmp(text, line);
    }
    fclose(file);
    return found;
}

extern int g_HdTextures, g_MusicFiles, g_Aspect;
static void LoadFresh(void) { // the ini is not there: the defaults are in use
    remove("no_such.ini");
    PortIni_Load("no_such.ini");
}

// a cheat: 0 and 1 are saved, 2 (ON FOR THIS SESSION) works now, saves as 0
static void TestSessionCheats(void) {
    const char* ini = "session.ini";
    WriteSettings(ini, "cheat_items = 1\ncheat_max_level = 2\ncheat_walls = 7\n");
    PortIni_Load(ini);
    assert(g_Cheat.items == 1 && g_Cheat.maxLevel == 2 && g_Cheat.walls == 1);
    assert(Cheat_Used());
    PortIni_Save();
    assert(FileHas(ini, "cheat_items = 1\n"));
    assert(FileHas(ini, "cheat_max_level = 0\n"));
    PortIni_Load(ini); // the next start
    assert(g_Cheat.items == 1 && g_Cheat.maxLevel == 0);
    WriteSettings(ini, "cheat_items = 0\ncheat_walls = 0\n");
    PortIni_Load(ini);

    // the single switches and the multipliers (saved by name, no Session)
    WriteSettings(ini, "cheat_items = 0\ncheat_hp = 2\ncheat_con = 1\n"
                       "cheat_gold_mult = x5\ncheat_exp_mult = 5\n");
    PortIni_Load(ini);
    assert(g_Cheat.hp == 2 && g_Cheat.stat[STAT_CON] == 1 && !g_Cheat.mp);
    // a bare number is not a name: x1
    assert(g_CheatMult[g_Cheat.goldMult] == 5 && g_Cheat.expMult == 0);
    PortIni_Save();
    assert(FileHas(ini, "cheat_hp = 0\n") && FileHas(ini, "cheat_con = 1\n"));
    assert(FileHas(ini, "cheat_gold_mult = x5\n"));
    WriteSettings(ini, "cheat_hp = 0\ncheat_con = 0\ncheat_gold_mult = x5\n");
    PortIni_Load(ini);
    Cheat_ResetCharacter(); // a clean game
    assert(Cheat_Used());   // x5 marks it
    WriteSettings(ini, "cheat_gold_mult = x1\n");
    PortIni_Load(ini);
    Cheat_ResetCharacter();
    assert(!Cheat_Used());
    WriteSettings(ini, "cheat_items = 0\ncheat_walls = 0\n");
    PortIni_Load(ini);
}

static void TestDefaults(void) {
    const char* ini = "dflt.ini";
    const char* json = "dflt_menu.json";

    WriteSettings(
        json,
        "{\"version\":1,\"defaults\":{\"all\":{\"glitch_ring\":1,\"rewind\":0,"
        "\"overlay\":1,\"scale\":3,\"aspect\":\"16:9\",\"cheat_walls\":1,"
        "\"balance_set\":\"saturn\",\"editor\":1,\"nokey\":1,\"stick_dead\":999,"
        "\"language\":1,\"spawn\":\"np3\",\"key_l2\":\"Q\",\"fps\":\"1\","
        "\"hd_textures\":\"yes\",\"saturn_balance\":1,\"music_files\":1,"
        "\"menu_confirm\":\"bottom\",\"cheat_map\":2},"
        "\"pc\":{\"overlay\":0,\"album_ring_fps\":15},"
        "\"switch\":{\"overlay\":1,\"album_ring_fps\":45}}}");

    // a missing sotn.ini: the defaults are used and written
    remove(ini);
    PortIni_LoadDefaults(json, MJ_PC, NULL, 0);
    PortIni_Load(ini);
    assert(g_GlitchRing == 1 && g_InputOverlay == 0 && g_Rewind == 0 && g_OverlayOn == 0);
    assert(g_IniScale == 3 && g_Aspect == 3 && g_Cheat.walls == 1);
    assert(g_BalanceSet == BALANCE_SATURN && g_AlbumRingFps == 15);
    assert(g_FpsOn == 1 && g_MenuConfirm == MENU_CONFIRM_SOUTH);
    // refused: a denied key, an unknown key, out of range, wrong kind
    assert(g_EditorOn == 0 && g_StickDead == INI_DEFAULT_stick_dead);
    assert(g_LangNext == INI_DEFAULT_language && !g_IniSpawn[0]);
    assert(g_HdTextures == 1 && g_Cheat.map == 0 && g_MusicFiles == 0);
    assert(FileHas(ini, "glitch_ring = 1\n") && FileHas(ini, "scale = 3\n"));
    assert(FileHas(ini, "editor = 0\n") && FileHas(ini, "aspect = 16:9\n"));
    assert(!PortIni_CheckDefault("overlay", "1"));
    assert(PortIni_CheckDefault("editor", "1") && PortIni_CheckDefault("spawn", "x"));
    assert(PortIni_CheckDefault("hd_dump", "1") &&
           PortIni_CheckDefault("auto_recording", "1"));
    assert(PortIni_CheckDefault("cheat_items", "1") &&
           PortIni_CheckDefault("cheat_map", "1"));
    assert(!PortIni_CheckDefault("cheat_walls", "1") &&
           !PortIni_CheckDefault("elevator_front_ornaments", "0"));
    assert(PortIni_CheckDefault("key_l2", "Q") && PortIni_CheckDefault("nokey", "1"));
    assert(PortIni_CheckDefault("music_files", "1") && PortIni_CheckDefault("scale", "9"));
    assert(!PortIni_CheckDefault("scale", "max") && !PortIni_CheckDefault("buttons", "auto"));
    assert(PortIni_CheckDefault("aspect", "2") && PortIni_CheckDefault("overlay", ""));

    // a key that sotn.ini holds keeps its value; a key it lacks takes the default
    WriteSettings(ini, "glitch_ring = 0\nscale = 8\n");
    PortIni_Load(ini);
    assert(g_GlitchRing == 0 && g_IniScale == 8);
    assert(g_Rewind == 0 && g_Cheat.walls == 1 && g_Aspect == 3);

    // the Switch view: its section, no pc section
    remove(ini);
    PortIni_LoadDefaults(json, MJ_SWITCH, NULL, 0);
    PortIni_Load(ini);
    assert(g_OverlayOn == 1 && g_AlbumRingFps == 45 && g_GlitchRing == 1);

    // the built-in Switch value, and the menu.json value over it
    g_GlitchRing = 0; // a key that is not listed keeps its value over a reload
    PortIni_LoadDefaults("no_such_menu.json", MJ_SWITCH, NULL, 0);
    LoadFresh();
    assert(g_Rewind == 0 && g_GlitchRing == 0);
    WriteSettings(json, "{\"version\":1,\"defaults\":{\"switch\":{\"rewind\":1}}}");
    PortIni_LoadDefaults(json, MJ_SWITCH, NULL, 0);
    LoadFresh();
    assert(g_Rewind == 1);
    PortIni_LoadDefaults("no_such_menu.json", MJ_PC, NULL, 0);
    LoadFresh();
    assert(g_Rewind == INI_DEFAULT_rewind);

    // a broken file is ignored as a whole
    WriteSettings(json, "{\"version\":1,\"defaults\":{\"all\":{\"glitch_ring\":1}");
    g_GlitchRing = 0;
    PortIni_LoadDefaults(json, MJ_PC, NULL, 0);
    LoadFresh();
    assert(g_GlitchRing == 0);
    WriteSettings(json, "{\"version\":2,\"defaults\":{\"all\":{\"glitch_ring\":1}}}");
    PortIni_LoadDefaults(json, MJ_PC, NULL, 0);
    LoadFresh();
    assert(g_GlitchRing == 0);

    // a legacy ini that sets saturn_balance beats the default balance_set
    WriteSettings(json, "{\"version\":1,\"defaults\":{\"all\":{\"balance_set\":\"ps1\"}}}");
    PortIni_LoadDefaults(json, MJ_PC, NULL, 0);
    WriteSettings(ini, "saturn_balance = 1\n");
    PortIni_Load(ini);
    assert(g_BalanceSet == BALANCE_SATURN);
    WriteSettings(ini, "");
    PortIni_Load(ini);
    assert(g_BalanceSet == BALANCE_PS1);

    // legacy glitch_ring = 1 keeps input_overlay = 1 even under menu.json defaults
    WriteSettings(json, "{\"version\":1,\"defaults\":{\"all\":{\"input_overlay\":0}}}");
    PortIni_LoadDefaults(json, MJ_PC, NULL, 0);
    WriteSettings(ini, "glitch_ring = 1\n");
    PortIni_Load(ini);
    assert(g_GlitchRing == 1 && g_InputOverlay == 1);
    WriteSettings(ini, "glitch_ring = 1\ninput_overlay = 0\n");
    PortIni_Load(ini);
    assert(g_GlitchRing == 1 && g_InputOverlay == 0);
    WriteSettings(ini, "");
    PortIni_Load(ini);
    assert(g_InputOverlay == 0);
    g_GlitchRing = INI_DEFAULT_glitch_ring;

    PortIni_LoadDefaults("no_such_menu.json", MJ_PC, NULL, 0);
    remove(ini);
    remove("no_such.ini");
    remove(json);
}

int main(int argc, char** argv) {
    FixtureKey fixture[KEY_COUNT];
    assert(MakeFixture(fixture) == KEY_COUNT);
    TestGuestGear();
    assert(argc == 2 || argc == 3);
    const char* path = argv[1];
    for (int d = 0; d < 2; d++) {
        for (int b = 0; b < PSYZ_PAD_BUTTONS; b++) {
            binding[d][b] = b;
        }
    }

    if (argc == 3 && !strcmp(argv[2], "defaults")) { // a fresh process
        TestDefaults();
        TestSessionCheats();
        return 0;
    }
    if (argc == 3) {
        PortIni_Load(path);
        PortIni_Save();
        CheckSaved(path, fixture, 1, NULL);
    TestBalanceMigration("balance.ini");
    TestInputOverlayMigration("input_overlay.ini");
    TestMinimapMigration("minimap.ini");

        WriteSettings(
            path,
            "scale = max\r\nscale = 99\r\nmenu_confirm = right\r\n"
            "music_source = enhanced\r\nmusic_files = 0\r\n"
            "stick_dead = -3\r\nlook_stick_dead = 903\r\n"
            "look_stick_range_px = 900\r\nmap_hero_pulse_period = -1\r\n"
            "album_ring_fps = 999\r\nalbum_ring_secs = -12\r\n"
            "rumble_strength = 125\r\nrumble_balance = -99\r\ndebug_audio_haptic = -1\r\n"
            "cheat_character = 1\r\nwarp_map = -7\r\n"
            "voice = psp\r\nspawn = 123\r\n"
            "key_l2 = unknown key\r\n pad_l2 = lefttrigger  \t\r\n");
        PortIni_Load(path);
        assert(configured_scale == WIDE_SCALE_MAX);
        assert(g_MenuConfirm == MENU_CONFIRM_EAST && g_MusicFiles == 0);
        assert(g_StickDead == 5 && g_LookDead == 90 && g_LookRange == 120);
        assert(g_MapHeroPeriod == 16 && g_AlbumRingFps == 60);
        assert(g_AlbumRingSecs == 1 && g_RumbleStrength == 100);
        assert(g_RumbleBalance == -50);
        assert(g_DebugAudioHaptic == 0 && g_Cheat.character == CHEAT_CHAR_GAME);
        assert(g_WarpMapPick == 1 && g_VoiceSet == VOICE_JP);
        assert(!strcmp(g_IniSpawn, "marble-soul"));
        assert(
            Psyz_PadsMap(PSYZ_INPUT_KEY, 0, PSYZ_INPUT_QUERY) == ALT_BINDING);
        assert(Psyz_PadsMap(PSYZ_INPUT_GAMEPAD, 0, PSYZ_INPUT_QUERY) == 0);
        g_Cheat.character = CHEAT_CHAR_RICHTER;
        PortIni_Save();
        assert(g_Cheat.character == CHEAT_CHAR_RICHTER);
        char line[1024];
        int savedMax = 0;
        FILE* saved = Open(path, "r");
        while (fgets(line, sizeof(line), saved)) {
            assert(strncmp(line, "cheat_character", 15));
            savedMax |= !strcmp(line, "scale = max\n");
        }
        assert(savedMax);
        fclose(saved);

        WriteSettings(
            path,
            "scale = 0\nmenu_confirm = bottom\nmusic_files = 1\n"
            "stick_dead = 200\nlook_stick_dead = -1\n"
            "look_stick_range_px = -5\nmap_hero_pulse_period = 600\n"
            "album_ring_fps = -12\nalbum_ring_secs = 991\n"
            "rumble_strength = -1\nrumble_balance = 28\naspect = unknown\n"
            "sound_mode = unknown\nstereo_pan = unknown\nbuttons = unknown\n");
        PortIni_Load(path);
        assert(configured_scale == 5 && g_MenuConfirm == MENU_CONFIRM_SOUTH);
        assert(g_MusicFiles == 1 && g_StickDead == 90 && g_LookDead == 5);
        assert(g_LookRange == 0 && g_MapHeroPeriod == 240);
        assert(g_AlbumRingFps == 0 && g_AlbumRingSecs == 30);
        assert(g_RumbleStrength == 0 && g_RumbleEnabled == RUMBLE_SOUND);
        assert(g_RumbleBalance == 25);
        assert(g_Aspect == 0 && g_SoundMode == SOUND_MODE_STEREO);
        assert(g_StereoPan == STEREO_PAN_STRONG && g_ButtonPick == -1);
        return 0;
    }

    PortIni_Load(path);
    assert(configured_scale == 5 && applied_fullscreen == 0);
    CheckSaved(path, fixture, 0, NULL);
    PortIni_Load(path);
    PortIni_Save();
    CheckSaved(path, fixture, 0, NULL);

    WriteSettings(path, "; user comment\nunknown_key = 5\n fullscreen = 1\n");
    PortIni_Load(path);
    assert(applied_fullscreen == 1);
    PortIni_Save();
    CheckSaved(path, fixture, 0, "fullscreen");

    FILE* file = Open(path, "w");
    for (size_t i = 0; i < KEY_COUNT; i++) {
        fprintf(file, "%s = %s\n", fixture[i].key, fixture[i].other);
    }
    fclose(file);
    PortIni_Load(path);
    PortIni_Save();
    CheckSaved(path, fixture, 1, NULL);
    TestBalanceMigration("balance.ini");
    TestInputOverlayMigration("input_overlay.ini");
    TestMinimapMigration("minimap.ini");
    return 0;
}
