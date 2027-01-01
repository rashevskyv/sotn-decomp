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
#include "audio_haptic_debug.h"

void Editor_Suspend(const char* reason);
void PortIni_Flush(void); // ini_keys.c
void SwitchLog_Sync(void); // switch_log.c

#ifdef __SWITCH2__
// Every ioctl of the GL driver comes here (--wrap=nvIoctl). The refused query
// is the size of the ZCULL context buffer: without it OunceVK leaves ZCULL
// off, which a 2D game does not need. With ZCULL on (OunceVK 20261123.1) an
// exit can end with a GPU error inside eglTerminate; the system then closes
// the process and shows an error. github.com/ouncebrew/ouncevk/issues/7
Result __real_nvIoctl(u32 fd, u32 request, void* argp);
__attribute__((used)) Result __wrap_nvIoctl(u32 fd, u32 request, void* argp) {
    if (request == 0x80044701) {
        return MAKERESULT(Module_Libnx, LibnxError_NotFound);
    }
    return __real_nvIoctl(fd, request, argp);
}
#endif

static AppletHookCookie lifecycleHook;
static bool audioResumeEnabled, audioResumePending;

bool SwitchNx_EditorForeground(void) {
    return appletGetFocusState() != AppletFocusState_Background;
}

static void SwitchNx_OnAppletEvent(AppletHookType type, void* param) {
    (void)param;
    if (type == AppletHookType_OnResume) {
        audioResumePending = audioResumeEnabled;
        Editor_Suspend("resume");
    } else if (type == AppletHookType_OnFocusState &&
               !SwitchNx_EditorForeground()) {
        Editor_Suspend("background");
        PortIni_Flush(); // HOME can close the game without an exit
        SwitchLog_Sync();
    } else if (type == AppletHookType_OnExitRequest) {
        PortIni_Flush();
    }
}

void SwitchNx_InitAppletEvents(void) {
    Result rc = appletSetRestartMessageEnabled(true);
    audioResumeEnabled = R_SUCCEEDED(rc);
    if (!audioResumeEnabled) {
        fprintf(stderr, "[audio] could not enable Switch resume events: 0x%x\n",
                rc);
    }
    appletHook(&lifecycleHook, SwitchNx_OnAppletEvent, NULL);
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

static void SwitchNx_EnableBackgroundNotifications(void) {
    static bool attempted;
    if (attempted) {
        return;
    }
    attempted = true;
    // Notify mode keeps suspension and delivers the background focus hook.
    if (appletGetAppletType() == AppletType_Application ||
        appletGetAppletType() == AppletType_SystemApplication) {
        Result rc = appletSetFocusHandlingMode(
            AppletFocusHandlingMode_SuspendHomeSleepNotify);
        fprintf(stderr, "[switch] HOME/sleep notify mode: 0x%x\n", rc);
    }
}

void SwitchNx_InitHomeSave(void) {
    if (!g_AlbumRingHome) {
        return;
    }
    SwitchNx_EnableBackgroundNotifications();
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

// Match libnx's style-bit priority, even if HID reports extra style bits.
static HidNpadStyleTag SwitchNx_VibrationStyle(u32 style) {
    static const HidNpadStyleTag supported[] = {
        HidNpadStyleTag_NpadFullKey, HidNpadStyleTag_NpadHandheld,
        HidNpadStyleTag_NpadJoyDual, HidNpadStyleTag_NpadJoyLeft,
        HidNpadStyleTag_NpadJoyRight,
    };
    for (unsigned i = 0; i < sizeof(supported) / sizeof(supported[0]); i++) {
        if (style & supported[i]) {
            return supported[i];
        }
    }
    return 0;
}

static struct {
    HidNpadIdType id;
    HidNpadStyleTag style;
    u32 sides;
    u32 raw_style; // padGetStyleSet of the pad, for the init log
} haptic_pad;

// Read handheld and numbered pads separately. SDL's first Switch slot
// combines handheld and No. 1 but uses No. 1's button layout for both.
unsigned SwitchNx_Pad(int sticks[2][2], unsigned* raw_buttons) {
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

    int next = -1, first_rumble = -1;
    unsigned buttons[PAD_SLOTS] = {0};
    int strength[2] = {0};
    memset(sticks, 0, sizeof(int[2][2]));
    if (raw_buttons) {
        *raw_buttons = 0;
    }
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
        if (first_rumble < 0 && SwitchNx_VibrationStyle(style)) {
            first_rumble = i;
        }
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
            if (raw_buttons && (raw & standard[b])) {
                *raw_buttons |= 1u << b;
            }
        }
        extern int g_LogSync; // sotn.ini
        if (g_LogSync &&
            (style != slots[i].style || mask != slots[i].previous)) {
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
    int target = active >= 0 && SwitchNx_VibrationStyle(slots[active].style)
                     ? active : first_rumble;
    haptic_pad.raw_style = target >= 0 ? slots[target].style : 0;
    haptic_pad.style =
        target >= 0 ? SwitchNx_VibrationStyle(slots[target].style) : 0;
    haptic_pad.id = target == 0 ? HidNpadIdType_Handheld
                               : HidNpadIdType_No1 + target - 1;
    haptic_pad.sides = target >= 0
        ? padGetAttributes(&slots[target].pad) &
              (HidNpadAttribute_IsLeftConnected |
               HidNpadAttribute_IsRightConnected)
        : 0;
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

// The editor owns this BSD client and can reopen it after sleep.
static int netDone;
int SwitchNx_NetInit(void) {
    Result rc;
    if (netDone) {
        return 0;
    }
    SwitchNx_EnableBackgroundNotifications();
    // the web watcher and FTP wait inside a session: one each, and spares
    SocketInitConfig cfg = *socketGetDefaultInitConfig();
    cfg.num_bsd_sessions = 5;
    rc = socketInitialize(&cfg);
    if (R_FAILED(rc)) {
        fprintf(stderr, "[editor] socketInitialize failed: 0x%x\n", rc);
        return -1;
    }
    netDone = 1;
    return 0;
}

// Call only after the editor and its recording worker closed their sockets.
void SwitchNx_NetExit(void) {
    if (netDone) {
        socketExit();
        netDone = 0;
        fprintf(stderr, "[editor] socket service closed\n");
    }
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

static struct {
    HidNpadIdType id;
    HidNpadStyleTag style;
    u32 sides;
    HidVibrationDeviceHandle handles[2];
    HidVibrationDevicePosition positions[2];
    bool vibrating;
    bool test_session;
    bool test_session_attempted;
} vibration;
static AppletHookCookie vibrationHook;
static bool vibrationPermissionRead;

static bool SwitchNx_HapticFocused(void) {
    AppletFocusState focus = appletGetFocusState();
    AppletType type = appletGetAppletType();
    // A foreground library applet can run while its host has lost focus.
    return focus == AppletFocusState_InFocus ||
           (focus != AppletFocusState_Background &&
            type == AppletType_LibraryApplet);
}

static void SwitchNx_ReadVibrationPermission(void) {
    vibrationPermissionRead = true;
    bool permitted = false;
    Result result = hidIsVibrationPermitted(&permitted);
    g_HapticDebug.permit_result = result;
    g_HapticDebug.permitted = R_SUCCEEDED(result) ? (int)permitted : -1;
}

static void SwitchNx_OnHapticAppletEvent(AppletHookType type, void* param) {
    (void)param;
    if (type == AppletHookType_OnExitRequest ||
        (type == AppletHookType_OnFocusState && !SwitchNx_HapticFocused())) {
        Haptic_Stop();
    } else if (type == AppletHookType_OnFocusState ||
               type == AppletHookType_OnResume) {
        SwitchNx_ReadVibrationPermission();
    }
}

void HapticBackend_Init(void) {
    SwitchNx_ReadVibrationPermission();
    appletHook(&vibrationHook, SwitchNx_OnHapticAppletEvent, NULL);
}

static const char* SwitchNx_VibrationPositionName(
    HidVibrationDevicePosition position) {
    switch (position) {
    case HidVibrationDevicePosition_Left:
        return "left";
    case HidVibrationDevicePosition_Right:
        return "right";
    default:
        return "unknown";
    }
}

static void SwitchNx_SendVibration(const HapticValue values[2]) {
    const unsigned count = g_HapticDebug.handles;
    const unsigned before = g_HapticDebug.send_result;
    HidVibrationValue ordered[2] = {0};
    for (unsigned i = 0; i < count; i++) {
        const HidVibrationDevicePosition position = vibration.positions[i];
        const HapticSide side = position == HidVibrationDevicePosition_Left
                                    ? HAPTIC_LEFT
                                : position == HidVibrationDevicePosition_Right
                                    ? HAPTIC_RIGHT
                                    : 0;
        const HapticValue value =
            Haptic_ForMotor(values, side, count == 1, g_HapticDebug.testing);
        ordered[i] = (HidVibrationValue){value.amp_low, value.freq_low,
                                         value.amp_high, value.freq_high};
        // the hardware test page shows the last vibration of each handle
        // (a stop keeps it), so left and right can be compared after it
        if (value.amp_low > 0.0f || value.amp_high > 0.0f) {
            g_HapticDebug.sent[i] = value;
            g_HapticDebug.sent_side[i] = side;
        }
    }
    g_HapticDebug.send_result =
        hidSendVibrationValues(vibration.handles, ordered, count);
    g_HapticDebug.send_count++;
    // the first 8 sends of a run and every change of the result
    if (g_HapticDebug.send_count <= 8 || g_HapticDebug.send_result != before) {
        fprintf(stderr,
                "[haptic] send %u: rc 0x%x amp %.2f+%.2f/%.2f+%.2f handles %u "
                "test %d\n",
                g_HapticDebug.send_count, g_HapticDebug.send_result,
                ordered[0].amp_low, ordered[0].amp_high, ordered[1].amp_low,
                ordered[1].amp_high, count, g_HapticDebug.testing);
    }
}

static void SwitchNx_StopVibration(void) {
    if (vibration.vibrating) {
        const HapticValue silent[2] = {
            {0, 160, 0, 320}, {0, 160, 0, 320}};
        SwitchNx_SendVibration(silent);
        vibration.vibrating = false;
    }
}

static void SwitchNx_EndVibrationTestSession(void) {
    if (vibration.test_session) {
        hidEndPermitVibrationSession();
        vibration.test_session = false;
    }
    vibration.test_session_attempted = false;
}

void HapticBackend_Shutdown(void) {
    SwitchNx_StopVibration();
    SwitchNx_EndVibrationTestSession();
    appletUnhook(&vibrationHook);
}

static void SwitchNx_UpdateVibrationPad(bool retry) {
    const bool changed = haptic_pad.id != vibration.id ||
                         haptic_pad.style != vibration.style ||
                         haptic_pad.sides != vibration.sides;
    if (changed) {
        SwitchNx_StopVibration();
        vibration.id = haptic_pad.id;
        vibration.style = haptic_pad.style;
        vibration.sides = haptic_pad.sides;
        g_HapticDebug.handles = 0;
        g_HapticDebug.init_result = 0;
        g_HapticDebug.pad_id = vibration.style ? (int)vibration.id : -1;
        g_HapticDebug.style = vibration.style;
    }
    if (vibration.style && (changed || (retry && !g_HapticDebug.handles))) {
        const int count = vibration.style == HidNpadStyleTag_NpadJoyLeft ||
                                  vibration.style == HidNpadStyleTag_NpadJoyRight
                              ? 1 : 2;
        g_HapticDebug.init_result = hidInitializeVibrationDevices(
            vibration.handles, count, vibration.id, vibration.style);
        if (R_SUCCEEDED(g_HapticDebug.init_result)) {
            Result rc[2] = {0};
            for (int i = 0; i < count; i++) {
                HidVibrationDeviceInfo info = {0};
                rc[i] = hidGetVibrationDeviceInfo(vibration.handles[i], &info);
                vibration.positions[i] =
                    R_SUCCEEDED(rc[i]) &&
                            (info.position == HidVibrationDevicePosition_Left ||
                             info.position == HidVibrationDevicePosition_Right)
                        ? info.position
                        : HidVibrationDevicePosition_None;
            }
            // no clear left/right from the system: the order before C175,
            // handle 0 left and 1 right, one Joy-Con by its style
            const bool fallback =
                vibration.positions[0] == HidVibrationDevicePosition_None ||
                (count == 2 &&
                 (vibration.positions[1] == HidVibrationDevicePosition_None ||
                  vibration.positions[0] == vibration.positions[1]));
            if (fallback) {
                vibration.positions[0] =
                    vibration.style == HidNpadStyleTag_NpadJoyRight
                        ? HidVibrationDevicePosition_Right
                        : HidVibrationDevicePosition_Left;
                vibration.positions[1] = HidVibrationDevicePosition_Right;
            }
            g_HapticDebug.handles = count;
            fprintf(stderr,
                    "[haptic] motor mapping%s: id %d style 0x%x "
                    "handle 0 %s (rc 0x%x), handle 1 %s (rc 0x%x)\n",
                    fallback ? " fallback" : "", (int)vibration.id,
                    (unsigned)vibration.style,
                    SwitchNx_VibrationPositionName(vibration.positions[0]), rc[0],
                    count == 2
                        ? SwitchNx_VibrationPositionName(vibration.positions[1])
                        : "absent",
                    rc[1]);
        }
        // a retry after a failed init repeats each frame: log 8 per run
        static unsigned logged;
        if (changed || logged < 8) {
            logged++;
            fprintf(stderr,
                    "[haptic] init: id %d style 0x%x raw style 0x%x sides 0x%x "
                    "handles %d rc 0x%x focus %d applet %d permitted %d\n",
                    (int)vibration.id, (unsigned)vibration.style,
                    (unsigned)haptic_pad.raw_style, (unsigned)vibration.sides,
                    count, g_HapticDebug.init_result,
                    (int)appletGetFocusState(), (int)appletGetAppletType(),
                    g_HapticDebug.permitted);
        }
    }
}

void SwitchNx_UpdateVibration(void) {
    if (g_RumbleEnabled && g_RumbleStrength > 0 && SwitchNx_HapticFocused()) {
        SwitchNx_UpdateVibrationPad(false);
    } else if (g_DebugAudioHaptic) {
        g_HapticDebug.pad_id = haptic_pad.style ? (int)haptic_pad.id : -1;
        g_HapticDebug.style = haptic_pad.style;
    }
    if (g_DebugAudioHaptic && !vibrationPermissionRead) {
        SwitchNx_ReadVibrationPermission();
    }
}

void HapticBackend_Send(const HapticValue values[2]) {
    static bool logged_focus, logged_handles; // each drop cause once a run
    const bool silent = values[0].amp_low <= 0.0f && values[0].amp_high <= 0.0f &&
                        values[1].amp_low <= 0.0f && values[1].amp_high <= 0.0f;
    if (silent || !SwitchNx_HapticFocused()) {
        if (!silent && !logged_focus) {
            logged_focus = true;
            fprintf(stderr, "[haptic] drop: not focused (focus %d applet %d)\n",
                    (int)appletGetFocusState(), (int)appletGetAppletType());
        }
        SwitchNx_StopVibration();
        SwitchNx_EndVibrationTestSession();
        return;
    }
    if (!g_HapticDebug.testing) {
        SwitchNx_EndVibrationTestSession();
    }
    SwitchNx_UpdateVibrationPad(true);
    if (!g_HapticDebug.handles) {
        if (!logged_handles) {
            logged_handles = true;
            fprintf(stderr,
                    "[haptic] drop: no handles (style 0x%x raw 0x%x init rc "
                    "0x%x)\n",
                    (unsigned)vibration.style, (unsigned)haptic_pad.raw_style,
                    g_HapticDebug.init_result);
        }
        return;
    }
    // The explicit diagnostic can check the motors even with the system
    // preference off. The applet session never rewrites that preference.
    if (g_HapticDebug.testing && g_HapticDebug.permitted == 0 &&
        !vibration.test_session_attempted) {
        vibration.test_session_attempted = true;
        g_HapticDebug.permit_result = hidBeginPermitVibrationSession();
        vibration.test_session = R_SUCCEEDED(g_HapticDebug.permit_result);
        fprintf(stderr, "[haptic] test: system vibration off, session rc 0x%x\n",
                g_HapticDebug.permit_result);
    }
    SwitchNx_SendVibration(values);
    vibration.vibrating = true;
}

// The real CPU, GPU and memory clocks and the window's surface, read only
// (speed test, perf_log): clkrst from firmware 8.0.0, pcv before it.
void SwitchNx_Clocks(char* out, int size) {
    static const PcvModuleId ids[3] = {PcvModuleId_CpuBus, PcvModuleId_GPU,
                                       PcvModuleId_EMC};
    static const PcvModule modules[3] = {PcvModule_CpuBus, PcvModule_GPU,
                                         PcvModule_EMC};
    const bool clkrst = hosversionAtLeast(8, 0, 0);
    u32 hz[3] = {0}, w = 0, h = 0;
    Result rc = clkrst ? clkrstInitialize() : pcvInitialize();
    if (R_SUCCEEDED(rc)) {
        for (int i = 0; i < 3 && R_SUCCEEDED(rc); i++) {
            ClkrstSession s;
            if (!clkrst) {
                rc = pcvGetClockRate(modules[i], &hz[i]);
            } else if (R_SUCCEEDED(rc = clkrstOpenSession(&s, ids[i], 3))) {
                rc = clkrstGetClockRate(&s, &hz[i]);
                clkrstCloseSession(&s);
            }
        }
        if (clkrst) {
            clkrstExit();
        } else {
            pcvExit();
        }
    }
    nwindowGetDimensions(nwindowGetDefault(), &w, &h);
    if (R_FAILED(rc)) {
        snprintf(out, size, "clocks: not readable (0x%x), surface %ux%u", rc, w,
                 h);
    } else {
        snprintf(out, size,
                 "clocks: CPU %.1f GPU %.1f EMC %.1f MHz, surface %ux%u",
                 hz[0] / 1e6, hz[1] / 1e6, hz[2] / 1e6, w, h);
    }
}

// no automatic sleep and no dimming while a test runs without input
void Nx_KeepAwake(bool on) {
    appletSetMediaPlaybackState(on);
    if (!on) {
        appletReportUserIsActive(); // the idle time starts now
    }
}

// for the speed test's report name (bench.c)
int Nx_Docked(void) {
    return appletGetOperationMode() == AppletOperationMode_Console;
}
