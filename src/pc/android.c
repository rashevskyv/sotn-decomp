// SPDX-License-Identifier: AGPL-3.0-or-later
// Android glue: runs in the app's external files folder (the player copies
// data/ there), log file, default cue sheet and sotn.ini, audio focus.
#include <game.h>
#include <SDL3/SDL.h>
#include <jni.h>
#include <psyz/audio.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include "android.h"
#include "second_screen.h"

int Psyz_AudioIsPaused(void);

static SDL_AtomicInt focus_lost;

// SotnActivity.java, on the UI thread
JNIEXPORT void JNICALL Java_org_sotnnative_sotn_SotnActivity_nativeAudioFocus(
    JNIEnv* env, jclass cls, jboolean has) {
    (void)env, (void)cls;
    SDL_SetAtomicInt(&focus_lost, !has);
}

// SecondScreen.java, on the UI thread
JNIEXPORT void JNICALL Java_org_sotnnative_sotn_SecondScreen_nativeOpen(
    JNIEnv* env, jclass cls, jint w, jint h) {
    (void)env, (void)cls;
    SecondScreen_Open(w, h);
}

JNIEXPORT void JNICALL Java_org_sotnnative_sotn_SecondScreen_nativeClose(
    JNIEnv* env, jclass cls) {
    (void)env, (void)cls;
    SecondScreen_Close();
}

JNIEXPORT jint JNICALL Java_org_sotnnative_sotn_SecondScreen_nativeCopy(
    JNIEnv* env, jclass cls, jobject buf, jint serial) {
    (void)cls;
    void* rgba = (*env)->GetDirectBufferAddress(env, buf);
    return rgba ? SecondScreen_Copy(rgba, serial) : serial;
}

JNIEXPORT void JNICALL Java_org_sotnnative_sotn_SecondScreen_nativeTap(
    JNIEnv* env, jclass cls, jint x, jint y) {
    (void)env, (void)cls;
    SecondScreen_Tap(x, y);
}

JNIEXPORT jboolean JNICALL Java_org_sotnnative_sotn_SecondScreen_nativeEnabled(
    JNIEnv* env, jclass cls) {
    (void)env, (void)cls;
    return SecondScreen_Enabled() != 0;
}

// The pad built into an AYN handheld in its Nintendo layout: by the checksum of
// its Android descriptor, which SDL keeps in the GUID. psyz asks for each pad.
// The player's setting: 1 says the built-in pad has them, 2 that no pad has.
bool Psyz_PadHasNintendoCodes(SDL_JoystickID id) {
    const int letters = PadLetters_Get();
    if (letters == 2) {
        fprintf(stderr, "[pad] Nintendo letters: off by the setting\n");
        return false;
    }
    JNIEnv* env = SDL_GetAndroidJNIEnv();
    jobject activity = SDL_GetAndroidActivity();
    Uint16 want = 0, crc = 0;
    if (!env || !activity) {
        return false;
    }
    jclass cls = (*env)->GetObjectClass(env, activity);
    jmethodID get = (*env)->GetStaticMethodID(
        env, cls, "nintendoPad", "(Z)Ljava/lang/String;");
    jstring s = get ? (*env)->CallStaticObjectMethod(
                          env, cls, get, (jboolean)(letters == 1))
                    : NULL;
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        s = NULL;
    }
    const char* desc = s ? (*env)->GetStringUTFChars(env, s, NULL) : NULL;
    if (desc) {
        want = SDL_crc16(0, desc, SDL_strlen(desc));
        (*env)->ReleaseStringUTFChars(env, s, desc);
        SDL_GetJoystickGUIDInfo(
            SDL_GetJoystickGUIDForID(id), NULL, NULL, NULL, &crc);
    }
    (*env)->DeleteLocalRef(env, s);
    (*env)->DeleteLocalRef(env, cls);
    (*env)->DeleteLocalRef(env, activity);
    fprintf(stderr, "[pad] built-in pad with Nintendo letters: %s\n",
            desc && want == crc ? "yes" : "no");
    return desc && want == crc;
}

void Android_Frame(void) {
    static int lost, resume;
    extern int g_BackgroundInput; // psyz: off would drop the pad the same way
    g_BackgroundInput = 1;
    const int now = SDL_GetAtomicInt(&focus_lost);
    if (now == lost) {
        return;
    }
    lost = now;
    if (now) {
        resume = !Psyz_AudioIsPaused();
        Psyz_AudioPause();
    } else if (resume) {
        Psyz_AudioUnpause();
    }
}

// Called first in main(), as Win_Init: the folder, the log, --disk and --ini.
void Android_Init(int* argc, char*** argv) {
    static char* args[64];
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1"); // the port menu
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0"); // a thumb is no click
    // a tap on the second screen takes the focus from SDL's window
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    // else SDL asks for every orientation: its window is resizable
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    const char* dir = SDL_GetAndroidExternalStoragePath();
    if (!dir || chdir(dir) != 0) {
        SDL_Log("no external files folder: %s", SDL_GetError());
        SDL_ShowSimpleMessageBox(
            SDL_MESSAGEBOX_ERROR, "sotn-native",
            "The app storage is not available, so the game cannot start.\n\n"
            "Restart the phone and try again.",
            NULL);
        exit(1);
    }
    mkdir("data", 0775); // the folder the player fills
    remove("sotn.prev.log");
    rename("sotn.log", "sotn.prev.log");
    freopen("sotn.log", "w", stderr);
    freopen("sotn.out.log", "w", stdout);
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

    const char* cue = "sotn-xa.cue";
    const char* xa = "data/SD/XA_STR1";
    bool audio = access(xa, R_OK) == 0;
    if (!audio && access("data/SD/XA_STR1.", R_OK) == 0) {
        xa = "data/SD/XA_STR1."; // the extractor keeps the ISO 9660 dot
        audio = true;
    }
    if (audio) {
        FILE* f = fopen(cue, "w");
        audio = f != NULL;
        if (f) {
            fprintf(f, "FILE \"%s\" BINARY\n"
                       "  TRACK 01 MODE2/2352\n"
                       "    INDEX 01 00:00:00\n", xa);
            audio = fclose(f) == 0;
        }
    }
    fprintf(stderr, "[boot] folder %s, cd audio %s\n", dir,
            audio ? "found" : "MISSING, music off");

    int n = 0;
    args[n++] = (*argv)[0];
    if (audio) {
        args[n++] = "--disk";
        args[n++] = "sotn-xa.cue";
    }
    args[n++] = "--ini";
    args[n++] = "sotn.ini";
    for (int i = 1; i < *argc && n < 63; i++) {
        args[n++] = (*argv)[i];
    }
    args[n] = NULL;
    *argc = n;
    *argv = args;
}
