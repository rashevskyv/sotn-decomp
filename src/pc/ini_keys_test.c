// SPDX-License-Identifier: AGPL-3.0-or-later
#include <assert.h>
#include <game.h>
#include "audio_haptic_debug.h"
#include "glitch_ring.h"
#include "haptic.h"
#include "ini_keys.h"
#include "sound_settings.h"
#include <psyz/input.h>
#include <psyz/video.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Settings that live in the menu, overlay, replay, and PsyZ in the game.
int g_MenuConfirm = INI_DEFAULT_menu_confirm;
int g_OverlayOn = INI_DEFAULT_overlay, g_FpsOn = INI_DEFAULT_fps;
int g_WarpMapPick = INI_DEFAULT_warp_map;
int g_SkipCdRooms = INI_DEFAULT_skip_cd_rooms;
int g_ShowLoadingText = INI_DEFAULT_show_loading_text;
int g_RoomEdgeFade = INI_DEFAULT_room_edge_fade;
int g_ElevatorFront = INI_DEFAULT_elevator_front_ornaments;
int g_HudLiquidSim = INI_DEFAULT_hud_liquid_motion;
int g_AutoRecord = INI_DEFAULT_auto_recording;
int g_DebugAudioHaptic = INI_DEFAULT_debug_audio_haptic;
int g_BackgroundInput = 1;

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
    // The low endpoint is enough except when it equals the default. In
    // that case take the high endpoint, or 1 for the build-dependent cheat.
#define NUMBER_FIXTURE(key, target, def, lo, hi, rule, save, desc)             \
    fixture[n++] = (FixtureKey) {                                              \
        #key, #def,                                                            \
            def != lo                     ? #lo                                \
            : !strcmp(#rule, "CHARACTER") ? "1"                                \
                                          : #hi,                               \
            save                                                               \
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
    char line[256];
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

int main(int argc, char** argv) {
    FixtureKey fixture[KEY_COUNT];
    assert(MakeFixture(fixture) == KEY_COUNT);
    assert(argc == 2 || argc == 3);
    const char* path = argv[1];
    for (int d = 0; d < 2; d++) {
        for (int b = 0; b < PSYZ_PAD_BUTTONS; b++) {
            binding[d][b] = b;
        }
    }

    if (argc == 3) {
        PortIni_Load(path);
        PortIni_Save();
        CheckSaved(path, fixture, 1, NULL);

        WriteSettings(
            path,
            "scale = max\r\nscale = 99\r\nmenu_confirm = right\r\n"
            "music_source = enhanced\r\nmusic_files = 0\r\n"
            "stick_dead = -3\r\nlook_stick_dead = 903\r\n"
            "look_stick_range_px = 900\r\nmap_hero_pulse_period = -1\r\n"
            "album_ring_fps = 999\r\nalbum_ring_secs = -12\r\n"
            "rumble_strength = 125\r\nrumble_balance = -99\r\ndebug_audio_haptic = -1\r\n"
            "cheat_character = 3\r\nwarp_map = -7\r\n"
            "voice = psp\r\nspawn = 123\r\n"
            "key_l2 = unknown key\r\n pad_l2 = lefttrigger  \t\r\n");
        PortIni_Load(path);
        assert(configured_scale == WIDE_SCALE_MAX);
        assert(g_MenuConfirm == MENU_CONFIRM_EAST && g_MusicFiles == 0);
        assert(g_StickDead == 5 && g_LookDead == 90 && g_LookRange == 120);
        assert(g_MapHeroPeriod == 16 && g_AlbumRingFps == 60);
        assert(g_AlbumRingSecs == 1 && g_RumbleStrength == 100);
        assert(g_RumbleBalance == -50);
        assert(g_DebugAudioHaptic == 0 && g_Cheat.character == 0);
        assert(g_WarpMapPick == 1 && g_VoiceSet == VOICE_JP);
        assert(!strcmp(g_IniSpawn, "marble-soul"));
        assert(
            Psyz_PadsMap(PSYZ_INPUT_KEY, 0, PSYZ_INPUT_QUERY) == ALT_BINDING);
        assert(Psyz_PadsMap(PSYZ_INPUT_GAMEPAD, 0, PSYZ_INPUT_QUERY) == 0);
        PortIni_Save();
        char line[256];
        FILE* saved = Open(path, "r");
        while (
            fgets(line, sizeof(line), saved) && strncmp(line, "scale =", 7)) {
        }
        assert(!strcmp(line, "scale = max\n"));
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
    return 0;
}
