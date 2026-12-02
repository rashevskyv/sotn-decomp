// SPDX-License-Identifier: AGPL-3.0-or-later
// libnx calls for switch.c. Kept apart because <switch.h> and <game.h>
// define the same type names (see switch_crash.c).
#include <switch.h>
#include <SDL3/SDL_gamepad.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "glitch_ring.h"
#include "haptic.h"

static AppletHookCookie audioResumeHook;
static bool audioResumePending;

static void SwitchNx_OnAppletEvent(AppletHookType type, void* param) {
    (void)param;
    if (type == AppletHookType_OnResume) {
        audioResumePending = true;
    }
}

void SwitchNx_InitAudioResume(void) {
    Result rc = appletSetRestartMessageEnabled(true);
    if (R_FAILED(rc)) {
        fprintf(stderr, "[audio] could not enable Switch resume events: 0x%x\n",
                rc);
        return;
    }
    appletHook(&audioResumeHook, SwitchNx_OnAppletEvent, NULL);
}

// The HOME menu (or sleep) puts the game in the background: save the bug
// frame ring. The hook runs on the main thread in the SDL event pump; the
// worker thread writes until the system suspends the game, then on resume.
static AppletHookCookie homeHook;

static void SwitchNx_OnHome(AppletHookType type, void* param) {
    (void)param;
    if (type == AppletHookType_OnFocusState &&
        appletGetFocusState() == AppletFocusState_Background) {
        fprintf(stderr, "[glitch] HOME: save the ring\n");
        GlitchRing_SaveHome();
    }
}

// sotn.ini album_ring_home = 0 keeps the libnx default mode and no hook.
void SwitchNx_InitHomeSave(void) {
    if (!g_AlbumRingHome) {
        return;
    }
    // Unverified on a console: the libnx header says only the Notify mode
    // still gets the focus hook while HOME suspends. Applications only
    // (title takeover); an applet launch keeps its mode.
    if (appletGetAppletType() == AppletType_Application ||
        appletGetAppletType() == AppletType_SystemApplication) {
        Result rc =
            appletSetFocusHandlingMode(AppletFocusHandlingMode_SuspendHomeSleepNotify);
        fprintf(stderr, "[glitch] HOME notify mode: 0x%x\n", rc);
    }
    appletHook(&homeHook, SwitchNx_OnHome, NULL);
}

bool SwitchNx_TakeAudioResume(void) {
    if (!audioResumePending ||
        appletGetFocusState() != AppletFocusState_InFocus) {
        return false;
    }
    audioResumePending = false;
    return true;
}

// The touch screen, read directly: the SDL-switch touch events are not used.
// Fills up to max contacts in 1280x720 screen pixels, returns the count.
int SwitchNx_Touches(float* x, float* y, int max) {
    HidTouchScreenState st;
    int i, n;
    if (!hidGetTouchScreenStates(&st, 1)) {
        return 0;
    }
    n = st.count < max ? st.count : max;
    for (i = 0; i < n; i++) {
        x[i] = st.touches[i].x;
        y[i] = st.touches[i].y;
    }
    return n;
}

// Read handheld and numbered pads separately. SDL's first Switch slot
// combines handheld and No. 1 but uses No. 1's button layout for both.
unsigned SwitchNx_Pad(int sticks[2][2]) {
    static const HidNpadButton standard[] = {
        [SDL_GAMEPAD_BUTTON_EAST] = HidNpadButton_A,
        [SDL_GAMEPAD_BUTTON_SOUTH] = HidNpadButton_B,
        [SDL_GAMEPAD_BUTTON_NORTH] = HidNpadButton_X,
        [SDL_GAMEPAD_BUTTON_WEST] = HidNpadButton_Y,
        [SDL_GAMEPAD_BUTTON_LEFT_SHOULDER] = HidNpadButton_L,
        [SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER] = HidNpadButton_R,
        [SDL_GAMEPAD_BUTTON_LEFT_STICK] = HidNpadButton_StickL,
        [SDL_GAMEPAD_BUTTON_RIGHT_STICK] = HidNpadButton_StickR,
        [SDL_GAMEPAD_BUTTON_START] = HidNpadButton_Plus,
        [SDL_GAMEPAD_BUTTON_BACK] = HidNpadButton_Minus,
        [SDL_GAMEPAD_BUTTON_DPAD_UP] = HidNpadButton_Up,
        [SDL_GAMEPAD_BUTTON_DPAD_DOWN] = HidNpadButton_Down,
        [SDL_GAMEPAD_BUTTON_DPAD_LEFT] = HidNpadButton_Left,
        [SDL_GAMEPAD_BUTTON_DPAD_RIGHT] = HidNpadButton_Right,
        // Psyz uses the two codes after the SDL buttons for L2 and R2.
        [SDL_GAMEPAD_BUTTON_COUNT] = HidNpadButton_ZL,
        [SDL_GAMEPAD_BUTTON_COUNT + 1] = HidNpadButton_ZR,
    };
    static const HidNpadButton left[] = {
        [SDL_GAMEPAD_BUTTON_EAST] = HidNpadButton_Down,
        [SDL_GAMEPAD_BUTTON_SOUTH] = HidNpadButton_Left,
        [SDL_GAMEPAD_BUTTON_NORTH] = HidNpadButton_Right,
        [SDL_GAMEPAD_BUTTON_WEST] = HidNpadButton_Up,
        [SDL_GAMEPAD_BUTTON_START] = HidNpadButton_StickL,
        [SDL_GAMEPAD_BUTTON_BACK] = HidNpadButton_Minus,
        [SDL_GAMEPAD_BUTTON_DPAD_UP] = HidNpadButton_StickLRight,
        [SDL_GAMEPAD_BUTTON_DPAD_DOWN] = HidNpadButton_StickLLeft,
        [SDL_GAMEPAD_BUTTON_DPAD_LEFT] = HidNpadButton_StickLUp,
        [SDL_GAMEPAD_BUTTON_DPAD_RIGHT] = HidNpadButton_StickLDown,
        [SDL_GAMEPAD_BUTTON_COUNT] = HidNpadButton_LeftSL,
        [SDL_GAMEPAD_BUTTON_COUNT + 1] = HidNpadButton_LeftSR,
    };
    static const HidNpadButton right[] = {
        [SDL_GAMEPAD_BUTTON_EAST] = HidNpadButton_X,
        [SDL_GAMEPAD_BUTTON_SOUTH] = HidNpadButton_A,
        [SDL_GAMEPAD_BUTTON_NORTH] = HidNpadButton_Y,
        [SDL_GAMEPAD_BUTTON_WEST] = HidNpadButton_B,
        [SDL_GAMEPAD_BUTTON_START] = HidNpadButton_StickR,
        [SDL_GAMEPAD_BUTTON_BACK] = HidNpadButton_Plus,
        [SDL_GAMEPAD_BUTTON_DPAD_UP] = HidNpadButton_StickRLeft,
        [SDL_GAMEPAD_BUTTON_DPAD_DOWN] = HidNpadButton_StickRRight,
        [SDL_GAMEPAD_BUTTON_DPAD_LEFT] = HidNpadButton_StickRDown,
        [SDL_GAMEPAD_BUTTON_DPAD_RIGHT] = HidNpadButton_StickRUp,
        [SDL_GAMEPAD_BUTTON_COUNT] = HidNpadButton_RightSL,
        [SDL_GAMEPAD_BUTTON_COUNT + 1] = HidNpadButton_RightSR,
    };
    _Static_assert(SDL_GAMEPAD_BUTTON_COUNT + 2 <= 32, "gamepad button mask");
    enum { PAD_SLOTS = 1 + HidNpadIdType_No8 - HidNpadIdType_No1 + 1 };
    static struct {
        PadState pad;
        u32 style;
        unsigned previous;
        unsigned blocked;
    } slots[PAD_SLOTS];
    static int initialized, active = -1, logged_handheld;
    if (!initialized) {
        for (int i = 0; i < PAD_SLOTS; i++) {
            HidNpadIdType id = i == 0 ? HidNpadIdType_Handheld
                                     : HidNpadIdType_No1 + i - 1;
            padInitialize(&slots[i].pad, id);
        }
        initialized = 1;
    }

    int next = -1;
    unsigned buttons[PAD_SLOTS] = {0};
    int strength[2] = {0};
    memset(sticks, 0, sizeof(int[2][2]));
    for (int i = 0; i < PAD_SLOTS; i++) {
        PadState* pad = &slots[i].pad;
        padUpdate(pad);
        if (!padIsConnected(pad)) {
            slots[i].style = 0;
            if (active == i) {
                active = -1;
            }
            continue;
        }

        u32 style = padGetStyleSet(pad);
        const HidNpadButton* mapping = standard;
        const char* name = i == 0 ? "handheld Joy-Con" : "controller";
        if (style & HidNpadStyleTag_NpadJoyLeft) {
            mapping = left;
            name = "Joy-Con (L)";
        } else if (style & HidNpadStyleTag_NpadJoyRight) {
            mapping = right;
            name = "Joy-Con (R)";
        } else if (style & HidNpadStyleTag_NpadJoyDual) {
            name = "Joy-Con pair";
        } else if (style & HidNpadStyleTag_NpadFullKey) {
            name = "Pro/full-size controller";
        }

        unsigned mask = 0;
        u64 raw = padGetButtons(pad);
        for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT + 2; b++) {
            if (raw & mapping[b]) {
                mask |= 1u << b;
            }
        }
        if (style != slots[i].style || mask != slots[i].previous) {
            fprintf(stderr, "[pad] %s slot %d mask 0x%08x\n", name, i, mask);
        }
        if (style != slots[i].style) {
            slots[i].style = style;
            slots[i].blocked = mask; // Ignore startup holds until they release.
        }
        slots[i].blocked &= mask;
        buttons[i] = mask & ~slots[i].blocked;
        if (next < 0 && (buttons[i] & ~slots[i].previous)) {
            next = i;
            if (i != active) {
                // A handover must not turn an old hold into a new tap.
                slots[i].blocked |= mask & slots[i].previous;
                buttons[i] &= ~slots[i].blocked;
            }
        }
        slots[i].previous = mask;

        // Single sideways Joy-Cons already expose their stick as D-pad bits.
        if (mapping == standard) {
            for (int j = 0; j < 2; j++) {
                HidAnalogStickState stick = padGetStickPos(pad, j);
                int total = abs(stick.x) + abs(stick.y);
                if (total > strength[j]) {
                    strength[j] = total;
                    sticks[j][0] = stick.x;
                    sticks[j][1] = stick.y == -32768 ? 32767 : -stick.y;
                }
            }
        }
    }
    if (next >= 0) {
        active = next;
    }
    if (active == 0 && !logged_handheld) {
        fprintf(stderr, "[pad] Switch handheld input active\n");
        logged_handheld = 1;
    }
    return active >= 0 ? buttons[active] : 0;
}

// Restart: asks the loader to start this NRO again with the same arguments
// once it ends (argv[0] is its path). 0 on success; nonzero when the loader
// cannot do it (the NRO was not started by hbloader).
int SwitchNx_Relaunch(int argc, char** argv) {
    char args[1024];
    size_t n = 0;
    int i;
    if (argc < 1 || !envHasNextLoad()) {
        return -1;
    }
    for (i = 0; i < argc && n < sizeof(args); i++) {
        n += snprintf(args + n, sizeof(args) - n, "%s\"%s\"", i ? " " : "",
                      argv[i]);
    }
    if (n >= sizeof(args)) {
        return -1;
    }
    return R_FAILED(envSetNextLoad(argv[0], args)) ? -1 : 0;
}

// The RomFS of the NRO (the HD picture packs): romfs:/ . 0 on success.
int SwitchNx_RomfsInit(void) {
    return (int)romfsInit();
}

// BSD sockets for the editor server: once, at the first switch on (sotn.ini
// editor = 1 or the port menu). Returns 0 on success.
int SwitchNx_NetInit(void) {
    static int done;
    Result rc;
    if (done) {
        return 0;
    }
    rc = socketInitializeDefault();
    if (R_FAILED(rc)) {
        fprintf(stderr, "[editor] socketInitializeDefault failed: 0x%x\n", rc);
        return -1;
    }
    done = 1;
    return 0;
}

// The console's IP address (nifm through gethostid). Returns -1 if there
// is no network: gethostid gives 127.0.0.1 then.
int SwitchNx_HostIp(char* ip, int size) {
    struct in_addr a;
    a.s_addr = (in_addr_t)gethostid();
    if (a.s_addr == 0 || a.s_addr == htonl(INADDR_LOOPBACK) ||
        a.s_addr == INADDR_LOOPBACK) {
        return -1;
    }
    snprintf(ip, size, "%s", inet_ntoa(a));
    return 0;
}

// The accelerometer of the console in handheld mode, else of the first
// controller (Pro, Joy-Con pair: right first, then left), in the raw units
// libnx gives. The caller latches the gravity sign once (pad_motion.h).
// The libnx headers declare the vector and Result types; they do not state
// the gravity direction or the units. Returns false without a sensor.
bool SwitchNx_Accel(float a[3], int* id) {
    static HidSixAxisSensorHandle h[4]; // handheld, full key, Joy-Con L, R
    static u32 started; // one bit per handle; set after a successful start
    static int logged = -1;
    HidSixAxisSensorState st;
    u32 sh = hidGetNpadStyleSet(HidNpadIdType_Handheld);
    u32 s1 = hidGetNpadStyleSet(HidNpadIdType_No1);
    Result rc;
    int k = -1, i, cand[2], nc = 0;

    if (!(sh & HidNpadStyleTag_NpadHandheld)) {
        started &= ~BIT(0);
    }
    if (!(s1 & HidNpadStyleTag_NpadFullKey)) {
        started &= ~BIT(1);
    }
    if (!(s1 & HidNpadStyleTag_NpadJoyDual)) {
        started &= ~(BIT(2) | BIT(3));
    }
    if ((sh & HidNpadStyleTag_NpadHandheld) && !(started & BIT(0))) {
        rc = hidGetSixAxisSensorHandles(&h[0], 1, HidNpadIdType_Handheld,
                                       HidNpadStyleTag_NpadHandheld);
        if (R_SUCCEEDED(rc)) {
            rc = hidStartSixAxisSensor(h[0]);
            if (R_SUCCEEDED(rc)) {
                started |= BIT(0);
            }
        }
    }
    if ((s1 & HidNpadStyleTag_NpadFullKey) && !(started & BIT(1))) {
        rc = hidGetSixAxisSensorHandles(&h[1], 1, HidNpadIdType_No1,
                                       HidNpadStyleTag_NpadFullKey);
        if (R_SUCCEEDED(rc)) {
            rc = hidStartSixAxisSensor(h[1]);
            if (R_SUCCEEDED(rc)) {
                started |= BIT(1);
            }
        }
    }
    if ((s1 & HidNpadStyleTag_NpadJoyDual) &&
        (!(started & BIT(2)) || !(started & BIT(3)))) {
        rc = hidGetSixAxisSensorHandles(&h[2], 2, HidNpadIdType_No1,
                                       HidNpadStyleTag_NpadJoyDual);
        if (R_SUCCEEDED(rc)) {
            for (i = 2; i < 4; i++) {
                if (started & BIT(i)) {
                    continue;
                }
                rc = hidStartSixAxisSensor(h[i]);
                if (R_SUCCEEDED(rc)) {
                    started |= BIT(i);
                }
            }
        }
    }
    if (sh & HidNpadStyleTag_NpadHandheld) {
        cand[nc++] = 0;
    } else if (s1 & HidNpadStyleTag_NpadFullKey) {
        cand[nc++] = 1;
    } else if (s1 & HidNpadStyleTag_NpadJoyDual) {
        cand[nc++] = 3; // right Joy-Con first
        cand[nc++] = 2; // then the left if the right has no data
    }
    for (i = 0; i < nc; i++) {
        k = cand[i];
        if ((started & BIT(k)) &&
            hidGetSixAxisSensorStates(h[k], &st, 1) != 0) {
            break;
        }
        k = -1;
    }
    if (k < 0) {
        return false;
    }
    *id = k + 1;
    a[0] = st.acceleration.x;
    a[1] = st.acceleration.y;
    a[2] = st.acceleration.z;
    if (logged != k) { // sotn.log: which sensor and its axes
        logged = k;
        fprintf(stderr, "[pad] six-axis sensor %d accel %.2f %.2f %.2f\n", k,
                a[0], a[1], a[2]);
    }
    return true;
}

enum { VIBRATION_SLOTS = 1 + HidNpadIdType_No8 - HidNpadIdType_No1 + 1 };

static struct {
    HidNpadStyleTag style;
    HidVibrationDeviceHandle handles[2];
    int count;
} vibration[VIBRATION_SLOTS];
static AppletHookCookie vibrationHook;

static void SwitchNx_OnHapticAppletEvent(AppletHookType type, void* param) {
    (void)param;
    if (type == AppletHookType_OnExitRequest ||
        (type == AppletHookType_OnFocusState &&
         appletGetFocusState() != AppletFocusState_InFocus)) {
        Haptic_Stop();
    }
}

void HapticBackend_Init(void) {
    appletHook(&vibrationHook, SwitchNx_OnHapticAppletEvent, NULL);
}

void HapticBackend_Shutdown(void) { appletUnhook(&vibrationHook); }

static void SwitchNx_StopVibration(int slot) {
    if (vibration[slot].count) {
        const HidVibrationValue silent[2] = {
            {0, 160, 0, 320}, {0, 160, 0, 320}};
        hidSendVibrationValues(
            vibration[slot].handles, silent, vibration[slot].count);
        vibration[slot].count = 0;
        vibration[slot].style = 0;
    }
}

void HapticBackend_Send(const HapticValue values[2]) {
    const bool active = (values[0].amp > 0.0f || values[1].amp > 0.0f) &&
                        appletGetFocusState() == AppletFocusState_InFocus;
    HidVibrationValue bands[2];
    for (int i = 0; i < 2; i++) {
        bands[i] = (HidVibrationValue){values[i].amp, values[i].freq_low,
                                       values[i].amp, values[i].freq_high};
    }
    for (int i = 0; i < VIBRATION_SLOTS; i++) {
        if (!active) {
            SwitchNx_StopVibration(i);
            continue;
        }
        HidNpadIdType id =
            i == 0 ? HidNpadIdType_Handheld : HidNpadIdType_No1 + i - 1;
        PadState pad;
        padInitialize(&pad, id);
        padUpdate(&pad);
        HidNpadStyleTag style = padIsConnected(&pad) ? padGetStyleSet(&pad) : 0;
        if (style != vibration[i].style) {
            SwitchNx_StopVibration(i);
            int count;
            switch (style) {
            case HidNpadStyleTag_NpadHandheld:
            case HidNpadStyleTag_NpadJoyDual:
            case HidNpadStyleTag_NpadFullKey:
                count = 2;
                break;
            case HidNpadStyleTag_NpadJoyLeft:
            case HidNpadStyleTag_NpadJoyRight:
                count = 1;
                break;
            default:
                continue;
            }
            if (R_FAILED(hidInitializeVibrationDevices(
                    vibration[i].handles, count, id, style))) {
                continue;
            }
            vibration[i].style = style;
            vibration[i].count = count;
        }
        if (vibration[i].count &&
            R_FAILED(hidSendVibrationValues(
                vibration[i].handles,
                &bands[style == HidNpadStyleTag_NpadJoyRight],
                vibration[i].count))) {
            SwitchNx_StopVibration(i);
        }
    }
}
