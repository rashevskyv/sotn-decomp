// SPDX-License-Identifier: AGPL-3.0-or-later
// Voice sets. PS1 EN plays the US XA sectors. JP and PSP EN play the clips
// voice/<set>/<ID>.pcm (raw s16le, mono, 37800 Hz) that
// tools/voicepack/extract_voice.py builds from the owner's PSP image. A
// missing clip plays the US sector. Music never comes here.
#include <game.h>
#include "ini_keys.h"
#include <psyz/cd.h>
#include <cutscene.h>
#include <sfx.h>
#include <stdio.h>
#include <stdlib.h>

int g_VoiceSet = INI_DEFAULT_voice;

// 1 if voice/<set>/ holds clips (358.pcm, the first voice id). PS1 is always
// there; JP and PSP EN need the owner's voice folder. A set without clips is
// not offered by the port menu and the ini cannot select it.
int Voice_SetAvailable(int v) {
    char path[32];
    FILE* f;

    if (v == VOICE_PS1) {
        return 1;
    }
    snprintf(path, sizeof(path), "voice/%s/358.pcm", g_VoiceSetNames[v]);
    f = fopen(path, "rb");
    if (f) {
        fclose(f);
    }
    return f != NULL;
}

// The PSP Maria boss scene (src/st/cen/e_maria_pc.c): its lines are the PSP
// game's in every voice set. voice/<set>/boss/<PSP id>.pcm, from
// tools/voicepack/extract_boss_voice.py; jp falls back to the psp clip.
// The scene plays a carrier XA id; Voice_Open swaps in the armed clip.
static char boss_clip[40];

// The boss scene in Japanese (text, clips and shouts): the jp voice set with
// the boss clips (voice/jp/boss, extract_boss_voice.py --saturn)
bool Voice_BossJp(void) {
    FILE* f;

    if (g_VoiceSet != VOICE_JP || !(f = fopen("voice/jp/boss/3B8.pcm", "rb"))) {
        return false;
    }
    fclose(f);
    return true;
}

bool Voice_BossClip(s32 pspId) {
    static const char* sets[] = {"jp", "psp"};
    FILE* f;
    s32 i;

    boss_clip[0] = 0;
    if (pspId <= 0) { // the scene's start: drop a clip no read took
        return false;
    }
    for (i = Voice_BossJp() ? 0 : 1; i < LEN(sets); i++) {
        snprintf(boss_clip, sizeof(boss_clip), "voice/%s/boss/%03X.pcm",
                 sets[i], pspId);
        f = fopen(boss_clip, "rb");
        if (f) {
            // an empty clip: Voice_Open would play the US sector of the
            // carrier id, another line
            long size = fseek(f, 0, SEEK_END) ? 0 : ftell(f);
            fclose(f);
            if (size > 0) {
                return true;
            }
        }
    }
    fprintf(stderr, "[voice] boss 0x%03X: no clip, silent\n", pspId);
    boss_clip[0] = 0;
    return false;
}

// CdSoundCommand4, before its CdlReadN, for every XA id. Arms the clip for
// that read and returns its length in vsyncs; 0: play the US sector.
s32 Voice_Open(s32 id, s32 isVoice) {
    char path[32];
    long size;

    Psyz_CdSetPcmOverride(NULL); // drop a clip that no read took
    if (!isVoice || id < 0x358) {
        return 0;
    }
    if (boss_clip[0]) {
        size = Psyz_CdSetPcmOverride(boss_clip);
        fprintf(stderr, "[voice] boss id=0x%03X file %s: %s\n", id, boss_clip,
                size > 0 ? "ok" : "missing");
        boss_clip[0] = 0;
        return size > 0 ? size / 1260 : 0;
    }
    if (g_VoiceSet == VOICE_PS1) {
        fprintf(stderr, "[voice] set=ps1 id=0x%03X file us xa: ok\n", id);
        return 0;
    }
    snprintf(path, sizeof(path), "voice/%s/%03X.pcm",
             g_VoiceSetNames[g_VoiceSet], id);
    size = Psyz_CdSetPcmOverride(path);
    fprintf(stderr, "[voice] set=%s id=0x%03X file %s: %s\n",
            g_VoiceSetNames[g_VoiceSet], id, path,
            size > 0 ? "ok" : "missing");
    // 37800 Hz x 2 bytes = 75600 bytes/s = 1260 bytes per 60 Hz vsync
    return size > 0 ? size / 1260 : 0;
}

// Typing pace of the cutscene boxes. A char waits unk17 + 1 frames (8 + 1
// at stock, SET_SPEED changes it). The PSP EN and JP-en scripts are the PSP
// game's: its engine ignores SET_SPEED and waits 2 + 1 frames, and its lines
// are longer. At our pace such a box types 2-3 times longer than its voice
// line. So while a voice line plays, each char (and each SET_WAIT before a
// char) gets its share of the time left to 90% of the clip, at most its
// stock wait. The share comes from the time left, so lag or a late voice
// start corrects itself on the next char. Boxes without voice keep the stock
// pace. SOTN_DLG_STOCK=1 keeps the stock pace always (the logs stay).
s32 Cutscene_VoiceClip(s32* start);

// stock frames from p to the last char of the box; *end: the op that ends it
// the argument bytes of each CSOP
static const u8 args[25] = {0, 0, 1, 1, 0, 2, 0, 2, 0, 2, 0, 0, 4,
                            0, 0, 4, 1, 1, 0, 5, 2, 0, 1, 0, 1};

static s32 BoxFrames(const u8* p, s32 speed, const u8** end) {
    s32 t = 0, tail = 0, i;
    for (i = 0; i < 1024; i++) {
        u8 c = *p++;
        if (c >= 0x20) {
            t += tail + speed + 1;
            tail = 0;
        } else if (c == CSOP_SET_SPEED) {
            speed = *p++;
        } else if (c == CSOP_SET_WAIT) {
            tail += *p++ + 1;
        } else if (c == CSOP_END_CUTSCENE || c == CSOP_HIDE_DIALOG ||
                   c == CSOP_SET_PORTRAIT || c == CSOP_NEXT_DIALOG ||
                   c == CSOP_SET_POS || c == CSOP_CLOSE_DIALOG ||
                   c == CSOP_SCRIPT_SWITCH || c == CSOP_SCRIPT_UNKNOWN_15 ||
                   c >= LEN(args)) {
            break;
        } else {
            p += args[c];
        }
    }
    *end = p - 1;
    return t;
}

// 1 if the script at p types more text before the dialogue closes or the
// script jumps
static bool TextAhead(const u8* p) {
    s32 i;
    for (i = 0; i < 1024; i++) {
        u8 c = *p++;
        if (c >= 0x20) {
            return true;
        }
        if (c == CSOP_END_CUTSCENE || c == CSOP_CLOSE_DIALOG ||
            c == CSOP_SCRIPT_SWITCH || c == CSOP_SCRIPT_UNKNOWN_15 ||
            c >= LEN(args)) {
            return false;
        }
        p += args[c];
    }
    return false;
}

static const u8 *box_first, *box_end; // the box now typing
static s32 box_voice = -1, last_voice = -1; // vsync the voice line began
static s32 box_due, box_frames, box_t0, box_v0, stock_pace = -1;
static Entity* dialogue_owner;
static u32 dialogue_frame;
static s32 dialogue_stage, dialogue_state;
static bool skip_fast, skip_press, skip_ff, skip_advance;
static u32 fast_t0; // the frame the rest of the box was shown at once
// Start: fast-forward. Each box shows in full for this many frames from
// its first char, or from when Start showed the rest of it, then
// advances; the script itself is not skipped.
#define FAST_HOLD 12

// frames this step (stock n) may take of the time left; n when not paced
static u8 Pace(s32 n, s32 rest) {
    s32 f;
    if (box_voice < 0 || stock_pace) {
        return n;
    }
    f = (n + 1) * (box_due - VSync(-1)) / (n + 1 + rest);
    return f > n ? n : f < 1 ? 0 : f - 1;
}

u8 Cutscene_CharTimer(u8 n, const u8* p) {
    s32 clip, start, rest, now = VSync(-1);
    const u8* end;
    if (stock_pace < 0) {
        stock_pace = getenv("SOTN_DLG_STOCK") != NULL;
    }
    if (p - 1 < box_first || p - 1 > box_end) { // the first char of a box
        if (box_voice >= 0) {
            last_voice = box_voice;
        }
        box_voice = -1;
        box_first = p - 1;
        box_frames = n + 1 + BoxFrames(p, n, &box_end);
        box_t0 = g_Timer;
        box_v0 = now;
    }
    rest = BoxFrames(p, n, &end);
    // a voice start an earlier box used is not this box's line
    if (box_voice < 0 && (clip = Cutscene_VoiceClip(&start)) > 0 &&
        start != last_voice && now - start < clip) {
        box_voice = start;
        box_due = start + clip * 9 / 10;
        fprintf(stderr,
                "[dlg] type: stock %d frames (%d ms), voice %d ms, "
                "%d ms in, typed by %d ms%s\n",
                box_frames, box_frames * 50 / 3, clip * 50 / 3,
                (now - start) * 50 / 3, clip * 15,
                stock_pace ? " (SOTN_DLG_STOCK: stock pace)" : "");
    }
    if (!rest) { // the last char
        fprintf(stderr,
                "[dlg] typed in %d frames, %d ms wall (stock %d frames); "
                "last char at voice ms %d (-1: no voice)\n",
                (s32)(g_Timer - box_t0), (now - box_v0) * 50 / 3, box_frames,
                box_voice < 0 ? -1 : (now - box_voice) * 50 / 3);
    }
    if (skip_ff && rest) {
        return 0;
    }
    return Pace(n, rest);
}

u8 Cutscene_WaitTimer(u8** pp, u8 n) {
    const u8* end;
    u8* p = *pp;
    u8 w = *(*pp)++;
    s32 rest;
    if (p <= box_first || p > box_end) { // before the box's first char
        return w;
    }
    rest = BoxFrames(p + 1, n, &end);
    if (skip_ff && rest) {
        return 0;
    }
    return rest ? Pace(w, rest) : w; // a wait after the last char stays
}

void Cutscene_SkipReset(void) {
    box_first = box_end = NULL;
    box_voice = last_voice = -1;
    dialogue_owner = NULL;
    skip_fast = skip_press = skip_ff = skip_advance = false;
}

// Tracks the running dialogue for Cutscene_PadFilter. It never skips: a
// skip jumped past the script's end, and the endings wait for that end.
// A script that waits (on a flag, a sound) outside a text box with no
// text ahead shows no dialogue, so Cross and Start stay the game's. The
// Librarian's script waits so the whole time the player is in his room
// and in his shop. A flag wait outside a box is the game's too, text
// ahead or not: ST0 waits for Richter at the throne with Dracula's lines
// ahead, and Richter must jump on the way (C168). Between two boxes the
// dialogue keeps them.
bool Cutscene_TrySkip(Entity* self, const u8* script, bool skipping) {
    if (self->step < 1 || self->step > 6 ||
        !(self->flags & FLAG_HAS_PRIMS) || skipping) {
        if (dialogue_owner == self) {
            Cutscene_SkipReset();
        }
        return false;
    }
    if (dialogue_owner != self) {
        Cutscene_SkipReset();
        dialogue_owner = self;
    }
    if (self->step == 1 &&
        !(box_first && script >= box_first && script <= box_end) &&
        (*script == CSOP_WAIT_FOR_FLAG ||
         *script == CSOP_WAIT_FOR_FLAG_RESET || !TextAhead(script))) {
        return false;
    }
    dialogue_frame = g_Timer;
    dialogue_stage = g_StageId;
    dialogue_state = g_GameState;
    return false;
}

void Cutscene_PadFilter(Pad* pad) {
    static u32 held, previous;
    const u32 buttons = pad->pressed & (PAD_START | PAD_CROSS);
    const u32 tapped = buttons & ~previous;
    previous = buttons;
    held &= buttons;
    if (g_DialogSkip && dialogue_owner && dialogue_stage == g_StageId &&
        dialogue_state == g_GameState && g_Timer - dialogue_frame <= 2) {
        held |= tapped;
        if ((tapped & PAD_START) && !skip_fast) {
            skip_fast = true;
            fprintf(stderr, "[dlg] fast on\n");
        }
        skip_press |= (tapped & PAD_CROSS) != 0;
    }
    pad->pressed &= ~held;
    pad->tapped &= ~held;
}

bool Cutscene_BoxAdvancing(void) { return skip_advance; }

bool Cutscene_RevealMore(const u8* script) {
    const u8* end;
    return skip_ff && BoxFrames(script, 0, &end);
}

void Cutscene_Fast(u8* timer, u8** script) {
    const u8* end;
    s32 start;
    const bool inbox = box_first && *script >= box_first && *script <= box_end;
    if (!inbox) {
        skip_advance = false;
    }
    if (skip_ff && !Cutscene_RevealMore(*script)) {
        skip_ff = false;
        fast_t0 = g_Timer;
    }
    // Start: press Cross for the player, once the box has been shown
    if (skip_fast && !skip_advance &&
        (BoxFrames(*script, 0, &end) ||
         (inbox && g_Timer - (fast_t0 > box_t0 ? fast_t0 : box_t0) >=
                      FAST_HOLD))) {
        skip_press = true;
    }
    if (skip_press) {
        if (BoxFrames(*script, 0, &end)) {
            skip_ff = true;
            skip_press = false;
        } else if (inbox) {
            skip_advance = true;
            skip_press = false;
            if (Cutscene_VoiceClip(&start) > 0) {
                g_api.PlaySfx(SET_STOP_MUSIC);
            }
        }
    }
    if (skip_ff || skip_advance) {
        *timer = 0;
    }
}
