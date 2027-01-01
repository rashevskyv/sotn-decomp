// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dra.h"
#include "dra_bss.h"
#ifdef USE_SATURN_MARIA
#include "../pc/saturn_maria_pc.h"
#endif
#ifdef PLATFORM_PSYZ
#include "../pc/sound_settings.h"
#include "../pc/audio_haptic_debug.h"
#include "../pc/sfx_rumble.h"
#include "../pc/room_music.h"
#include <lba.h>
#ifdef PLATFORM_PSYZ
#include <math.h> // the librarian tune's pitch bends
#endif
#include <stdio.h> // [xa] log lines: XA music start and loop seek
#include <string.h>
#endif

#ifdef PLATFORM_PSYZ
// The music overlay's bar: a music track is in its loop part (the intro and
// the loop part can be as long as each other), and that of a paused one
u8 s_XaLooped, s_XaLoopedSaved[8]; // not static: src/pc/rewind.c names them
#endif

u8 aPbav[] = {
#include GEN_VERSION(vh_0.h)
};
u8 aPbav_0[] = {
#include GEN_VERSION(vh_1.h)
};
u8 aPbav_2[] = {
#include GEN_VERSION(vh_2.h)
};
u8 aPbav_1[] = {
#include GEN_VERSION(vh_3.h)
};

// files included as headers as data should not be aligned by 4
#ifndef PLATFORM_PSYZ
__asm__(".pushsection .data\n"
        ".globl aPqes_1\n"
        "aPqes_1:\n"
        ".incbin \"assets/dra/sd_eve1.seq\"\n"
        ".globl aPqes\n"
        "aPqes:\n"
        ".incbin \"assets/dra/sd_eve3.seq\"\n"
        ".globl aPqes_0\n"
        "aPqes_0:\n"
        ".incbin \"assets/dra/sd_eve2.seq\"\n"
        ".popsection\n");
#endif

#if VERSION == VER_JP12
u8 D_800BD1E4 = 0;
#endif

s16 g_CdVolumeTable[] = {
    0,   2,   4,   6,   8,   10,  12,  14,  16,  18,  20,  22,  24,  26,  28,
    30,  32,  34,  36,  38,  40,  42,  44,  46,  48,  50,  52,  54,  56,  58,
    60,  62,  64,  65,  66,  67,  68,  69,  70,  71,  72,  73,  74,  75,  76,
    77,  78,  79,  80,  81,  82,  83,  84,  85,  86,  87,  88,  89,  90,  91,
    92,  93,  94,  95,  96,  96,  97,  97,  98,  98,  99,  99,  100, 100, 101,
    101, 102, 102, 103, 103, 104, 104, 105, 105, 106, 106, 107, 107, 108, 108,
    109, 109, 110, 110, 111, 111, 112, 112, 113, 113, 114, 114, 115, 115, 116,
    116, 117, 117, 118, 118, 119, 119, 120, 120, 121, 121, 122, 122, 123, 123,
    124, 124, 125, 125, 126, 126, 127, 127};

static s16 D_800BD17C[][2] = {
    {0x00, 0x7F}, {0x10, 0x7F}, {0x20, 0x7F}, {0x30, 0x7F}, {0x40, 0x7F},
    {0x50, 0x7F}, {0x60, 0x7F}, {0x70, 0x7F}, {0x7F, 0x7F}, {0x7F, 0x70},
    {0x7F, 0x60}, {0x7F, 0x50}, {0x7F, 0x40}, {0x7F, 0x30}, {0x7F, 0x20},
    {0x7F, 0x10}, {0x7F, 0x00}};

#ifdef PLATFORM_PSYZ
bool g_SfxSourceValid;
short g_SfxSourceX, g_SfxSourceY;
s16 g_SfxStrongPan[MAX_SND_COUNT];
#endif

s32 g_DebugEnabled = 0;
s32 D_800BD1C4 = 0;

#if IS_VER_INTL
s32 g_VabAddrs[] = {0x00001010, 0x00042CC0, 0x00050E50,
                    0x00060A40, 0x00060A40, 0x00060A40};
#else
s32 g_VabAddrs[] = {0x00001010, 0x00042CC0, 0x00050E90,
                    0x00060D40, 0x00060D40, 0x00060D40};
#endif

#ifdef PLATFORM_PSYZ
// On PSX, ids 0x2xx (MU_SEQ_LIBRARIAN, MU_SEQ_CONFESSIONAL_BELLS) write past
// the end of D_80138784 into g_SeqPointers[id & 0xFF], which PlaySeq reads.
// Separate arrays on PC: store it there, or PlaySeq opens a NULL sequence.
void func_80131EBC(const char* str, s16 id) {
    if ((id & 0xFF00) == 0x200) {
        g_SeqPointers[id & 0xFF] = (u_long*)str;
        return;
    }
    D_80138784[id + 1] = str;
}
#else
void func_80131EBC(const char* str, s16 id) { D_80138784[id + 1] = str; }
#endif

void SetCdPos(s32 value) { g_CurCdPos = value; }

void MuteCd(void) {
    g_MuteCd = 1;
    D_8013B694 = 0;
}

void UnMuteCd(void) {
    g_MuteCd = 0;
    D_8013B694++;
}

s32 func_80131F28(void) { return D_80138F7C; }

u16 func_80131F38(void) {
    if (g_SeqPlayingId == 0) {
        return 0;
    }
    return g_SeqPlayingId | 0x200;
}

// original name : xa_play_ck
bool func_80131F68(void) {
    bool ret;
    if (D_8013B61C) {
        ret = 1;
    } else {
        ret = (g_PlayingXaBgmId != 0);
    }
    return ret;
}

#ifdef PLATFORM_PSYZ
// the vsync of the last CdlReadN: the XA data of a looping track starts
// there, so its timer starts there too, not 2 frames later after the Nop
s32 xa_read_vsync; // not static: src/pc/rewind.c names it

// CSOP_NEXT_DIALOG of every cutscene asks this: 1 = a voice line still
// plays, so the box keeps its text and portrait. Only a one-shot XA (mode
// 2, the voices) counts; it ends on its timer. Looping music never holds a
// box. The uk boxes are shorter than the clips, and the JP and PSP clips
// are longer than the PS1 times.
bool Cutscene_VoiceBusy(void) {
    // a music file (music/<ID>.mp3) is not a voice line
    if (func_80131F68() && D_80139014 == 2 && !Music_Playing()) {
        return true;
    }
    fprintf(stderr, "[dlg] next box at vsync %d: xa %03X mode %d, %d of %d\n",
            VSync(-1), g_PlayingXaBgmId ? g_PlayingXaBgmId + 0x300 : 0,
            D_80139014, VSync(-1) - D_8013AEF4, D_8013AE90);
    return false;
}

// The voice line now playing, for the typing pace (src/pc/voice.c): its
// length in vsyncs (the 20 of the box hold off) and *start its first vsync.
// 0 while none plays or a new read is pending.
s32 Cutscene_VoiceClip(s32* start) {
    if (!g_PlayingXaBgmId || D_80139014 != 2 || D_801390A0 || Music_Playing()) {
        return 0;
    }
    *start = D_8013AEF4;
    return D_8013AE90 - 20;
}

// Where the XA music `id` (0x300..) is, by the game's loop timers: in vsyncs
// from the start of the intro, loopStart 0 for a track that plays once.
bool CdSound_XaProgress(int id, int* pos, int* loopStart, int* len) {
    const int cfg = id - 0x300;
    if (!g_PlayingXaBgmId || cfg != g_PlayingXaBgmId) {
        return false;
    }
    // 1: an intro, then the loop part (the next row); 2: plays once. Other
    // rows are loop parts alone: their place in a track is not known
    const u32 mode = g_XaMusicConfigs[cfg].unk230;
    if (mode != 1 && mode != 2) {
        return false;
    }
    const int intro = g_XaMusicConfigs[cfg].unk228;
    const bool once = mode == 2;
    const int loop = once ? 0 : g_XaMusicConfigs[cfg + 1].unk228;
    const int part = s_XaLooped ? loop : intro;
    const int timer = once ? D_8013AE90 - 20 : D_8013AE90;
    int at = part - timer + (VSync(-1) - D_8013AEF4) * 1000 / 999;
    at = at < 0 ? 0 : at > part ? part : at;
    *pos = s_XaLooped ? intro + at : at;
    *loopStart = once ? 0 : intro;
    *len = intro + loop;
    return *len > 0;
}
#endif

s16 GetCdVolume(void) { return g_CdVolume; }

void SetReverbDepth(short depth) { SsUtSetReverbDepth(depth, depth); }

void func_80131FCC(void) {
    switch (D_8013B680) {
    case 0:
        D_80138F7C = 0;
        break;
    case 1:
    case 2:
        D_80138F7C++;
        break;
    }
    D_8013B680 = 0;
}

#if VERSION == VER_JP12
u8 DoCdCommandF(u_char com, u_char* param, u_char* result) {
    g_CdCommandStatus = CdSync(CdlNop, g_CdCommandResult);

    if (D_800BD1E4 == CdlGetlocL) {
        if (g_CdCommandStatus != CdlComplete) {
            CdControlF(CdlNop, NULL);
            D_8013B680 = 2;
            return D_8013B680;
        }
    } else if (*g_CdCommandResult & CdlStatShellOpen) {
        CdControlF(CdlNop, NULL);
        D_8013B680 = 2;
        return D_8013B680;
    } else if (*g_CdCommandResult & CdlStatSeekError) {
        CdControlF(CdlNop, NULL);
        D_8013B680 = 2;
        return D_8013B680;
    }

    if (g_CdCommandStatus == CdlComplete) {
        CdControlF(com, param);
        D_800BD1E4 = com;
        D_8013B680 = 0;
        return D_8013B680;
    }

    D_8013B680 = 1;
    return D_8013B680;
}
#endif

u8 DoCdCommand(u_char com, u_char* param, u_char* result) {
    g_CdCommandStatus = CdSync(CdlNop, g_CdCommandResult);

    if (com == CdlGetlocL) {
        if (g_CdCommandStatus != CdlComplete) {
            CdControl(CdlNop, NULL, NULL);
            D_8013B680 = 2;
            return D_8013B680;
        }
    } else if (*g_CdCommandResult & CdlStatShellOpen) {
        CdControl(CdlNop, NULL, NULL);
        D_8013B680 = 2;
        return D_8013B680;
    } else if (*g_CdCommandResult & CdlStatSeekError) {
        CdControl(CdlNop, NULL, NULL);
        D_8013B680 = 2;
        return D_8013B680;
    }

    if (g_CdCommandStatus == CdlComplete) {
        if (CdControl(com, param, result)) {
            D_8013B680 = 0;
            return D_8013B680;
        }
    }

    D_8013B680 = 1;
    return D_8013B680;
}

void SetMaxVolume(void) {
    g_volumeL = 127;
    g_volumeR = 127;
    SsSetMVol(g_volumeL, g_volumeR);
}

void InitSoundVars3(void) {
    s32 i;

    for (i = 0; i < 4; i++) {
        g_SfxScriptVolume[i] = 0;
        g_SfxScriptDistance[i] = 0;
        g_CurrentSfxScriptSfxId[i] = 0;
        g_SfxScriptTimer[i] = 0;
        g_SfxScriptMode[i] = 0;
        g_CurrentSfxScript[i] = 0;
        g_CurrentSfxScriptSfxId2[i] = 0;
        g_SfxScriptUnk6[i] = 0;
    }
}

void InitSoundVars2(void) {
    s32 i;

    InitSoundVars3();
    D_8013B690 = 0;

    for (i = 0; i < NUM_CH_2; i++) {
        g_CurrentSfxId12_19[i] = 0;
        D_8013AED4[i] = 0;
    }
    g_CurSfxId22_23 = 0;
    g_CurSfxId20_21 = 0;
}

void InitSoundVars1(void) {
#ifdef PLATFORM_PSYZ
    Music_StopLibrarian();
#endif
    InitSoundVars2();
    g_CdSoundCommand16 = 0;
    for (D_80138454 = 0; D_80138454 < LEN(g_SeqPointers); D_80138454++) {
        g_SeqPointers[D_80138454] = 0;
    }
    for (D_80138454 = 0; D_80138454 < MAX_SND_COUNT; D_80138454++) {
        g_CdSoundCommandQueue[D_80138454] = 0;
    }

    g_CdSoundCommandQueuePos = 0;
    D_8013AEE8 = 0;
    for (D_80138454 = 0; D_80138454 < MAX_SND_COUNT; D_80138454++) {
        g_SoundCommandRingBuffer[D_80138454] = 0;
    }

    g_SoundCommandRingBufferReadPos = 0;
    g_SoundCommandRingBufferWritePos = 0;
    for (D_80138454 = 0; D_80138454 < MAX_SND_COUNT; D_80138454++) {
        g_SfxRingBuffer[D_80138454].sndId = 0;
        g_SfxRingBuffer[D_80138454].sndVol = 0;
        g_SfxRingBuffer[D_80138454].sndPan = 0;
#ifdef PLATFORM_PSYZ
        g_SfxStrongPan[D_80138454] = 0;
#endif
    }

    g_SfxRingBufferReadPos = 0;
    g_sfxRingBufferWritePos = 0;
    g_SeqIsPlaying = 0;
    g_CurSfxVol22_23 = 0;
    g_CurSfxDistance22_23 = 0;
    g_CurSfxVol20_21 = 0;
    g_CurSfxDistance20_21 = 0;
    D_80139A74 = 0;
    D_8013B69C = 0;
    g_SeqAccessNum = 0;
    D_80138FBC = 0;
    g_PlayingXaBgmId = 0;
    D_80139800 = 0;
    D_80138F80 = 0;
    D_80139014 = 0;
    D_8013B618 = 0;
    D_8013980C = 0;
    g_CdSoundCommandStep = 0;
    D_801390A0 = 0;
    g_XaVolumeMultiplier = 0x20;
    g_SfxVolumeMultiplier = 0x7F;
#ifdef PLATFORM_PSYZ
    if (g_SoundMode == SOUND_MODE_MONO && D_801390A8 == MONO_SOUND) {
        g_SfxVolumeMultiplier = 108;
    }
#endif
    g_SeqVolume1 = 0x70;
    g_SeqVolume2 = 0x70;
    D_8013B680 = 0;
    D_80138F7C = 0;
    D_801390D8 = 0;
    g_KeyOffChannels = 0;
    g_MuteCd = 0;
    D_8013B694 = 0;
    D_8013B61C = 0;
}

void SetCdVolume(s8 s_num, s16 arg1, s16 arg2) {
    s16 voll = g_CdVolumeTable[arg1];
    s16 volr = g_CdVolumeTable[arg2];

#ifdef USE_SATURN_MARIA
    voll = Music_ScaleMariaVolume(voll);
    volr = Music_ScaleMariaVolume(volr);
#endif
    SsSetSerialVol(s_num, voll, volr);
}

void SetMonoStereo(u8 soundMode) {
    CdlATV audioVolume;

    switch (soundMode) {
    case MONO_SOUND:
        if (D_801390A8 != MONO_SOUND) {
            SsSetMono();
            audioVolume.val2 = 128; // CD (R) --> SPU (R)
            audioVolume.val0 = 128; // CD (L) --> SPU (L)
            audioVolume.val3 = 128; // CD Right sound transferred to left
            audioVolume.val1 = 128; // CD Left sound transferred to right
            CdMix(&audioVolume);
            g_SfxVolumeMultiplier = 108;
            D_801390A8 = MONO_SOUND;
        }
        break;

    case STEREO_SOUND:
        if (D_801390A8 != STEREO_SOUND) {
            SsSetStereo();
            audioVolume.val2 = 224; // CD (R) --> SPU (R)
            audioVolume.val0 = 224; // CD (L) --> SPU (L)
            audioVolume.val3 = 0;
            audioVolume.val1 = 0;
            CdMix(&audioVolume);
            g_SfxVolumeMultiplier = 127;
            D_801390A8 = STEREO_SOUND;
        }
        break;
    }
}

#ifdef PLATFORM_PSYZ
static void SfxRumbleReadVoice(int voice, int* env, int* volL, int* volR);
#endif

void SoundInit(void) {
    g_SoundInitialized = 1;
    SsInitHot();
    SsSetTickMode(SS_TICK60);
    SetMonoStereo(STEREO_SOUND);
    SsSetReservedVoice(0x10);
    SsStart();
    SsSetTableSize(g_SeqTable, SEQ_TABLE_S_MAX, SEQ_TABLE_T_MAX);
    SsUtSetReverbType(SS_REV_TYPE_STUDIO_B);
    SpuClearReverbWorkArea(SS_REV_TYPE_STUDIO_B);
    SsUtReverbOn();
    SetMaxVolume();
    g_CdVolume = 0x78;
    SsSetSerialAttr(SS_SERIAL_A, SS_MIX, SS_SON);
    SetCdVolume(0, g_CdVolume, g_CdVolume);
    g_CdParam[0] = CdlModeSpeed | CdlModeRT | CdlModeSF;
    DoCdCommand(CdlSetmode, g_CdParam, 0);
    InitSoundVars1();
#ifdef PLATFORM_PSYZ
    if (g_SoundMode == SOUND_MODE_MONO) {
        g_Settings.isSoundMono = true;
        SetMonoStereo(MONO_SOUND);
    }
    SfxRumble_SetVoiceRead(SfxRumbleReadVoice);
#endif
    SetReverbDepth(10);
    SpuSetTransferMode(0);
    SpuSetIRQCallback(NULL);
    CdReadyCallback(NULL);
    SpuMallocWithStartAddr(0x1010, 0x10000);
}

u8 func_801326D8(void) {
    if (g_PlayingXaBgmId) {
        return 1;
    }
    if (g_SeqPlayingId) {
        return 3;
    }
    if (D_801390D8) {
        return 2;
    }
    return 0;
}

void SoundWait(void) {
    while (func_801326D8() != 0) {
        VSync(0);
        func_801361F8();
    }
}

void MuteSound(void) {
    SsSetMVol(0, 0);
    SsSetSerialAttr(SS_SERIAL_A, SS_MIX, SS_SOFF);
    SetCdVolume(SS_SERIAL_A, 0, 0);
    SetMaxVolume();
    InitSoundVars1();
}

#ifdef PLATFORM_PSYZ
#define SFX_METER_ID(id) , (id)

static void SfxVoiceKeyOn(s16 voice, s16 vabId, s16 prog, s16 tone, s16 note,
                          s16 fine, s16 volL, s16 volR, s16 sfxId) {
    if (SsUtKeyOnV(voice, vabId, prog, tone, note, fine, volL, volR) >= 0) {
        AudioHaptic_RecordKeyOn(sfxId + SFX_START, volL, volR);
        SfxRumble_OnKeyOn(sfxId + SFX_START, voice, volL, volR);
    }
}

unsigned short Psyz_SpuRead(unsigned int regOffset); // psyz/spu.h

// The live state of a voice for the SFX rumble, once per frame: its SPU
// registers (0x10 bytes per voice: +0 volume L, +2 volume R, +0xC ENVX).
// Sweep mode volumes (bit 15, not used by libsnd) read as 0.
static void SfxRumbleReadVoice(int voice, int* env, int* volL, int* volR) {
    const unsigned reg = (unsigned)voice * 0x10;
    *volL = (s16)Psyz_SpuRead(reg + 0x0);
    *volR = (s16)Psyz_SpuRead(reg + 0x2);
    *env = (s16)Psyz_SpuRead(reg + 0xC);
}

// The player's own sounds (the owner rule of SfxRumbleOnPlay below): the
// player and weapon entities below STAGE_ENTITY_START, not familiars
// (servant entities D0-DF). PlaySfx pans them with the softer own law.
static bool SfxIsOwn(void) {
    const Entity* e = g_CurrentEntity;
    return g_SfxSourceValid && e < &g_Entities[STAGE_ENTITY_START] &&
           !(e->entityId >= 0xD0 && e->entityId < 0xE0);
}

// SFX rumble at queue time (src/pc/sfx_rumble.c); reads the source, never
// changes it. Own sounds (no distance, screen pan by the player's X): the
// player and weapon entities below STAGE_ENTITY_START. Sounds with no
// source skip the distance only. Familiars (servant entities D0-DF,
// UpdatePlayerEntities) are other sounds at their own spot.
static void SfxRumbleOnPlay(s16 sfxId, u16 vol, u8 kind, s16 x, s16 y) {
    const Entity* e = g_CurrentEntity;
    SfxRumbleOwner owner = SFX_RUMBLE_OTHER;
    if (kind == SFX_SRC_NONE) {
        owner = SFX_RUMBLE_NEAR;
        x = SFX_SCREEN_CENTRE_X;
    } else if (g_SfxSourceValid && e < &g_Entities[STAGE_ENTITY_START]) {
        if (e->entityId >= 0xD0 && e->entityId < 0xE0) {
            x = e->posX.i.hi;
            y = e->posY.i.hi;
        } else {
            owner = SFX_RUMBLE_OWN;
        }
    }
    // the source stays at its place in the world (listener + offset)
    SfxRumble_SetListener(PLAYER.posX.i.hi + g_Tilemap.scrollX.i.hi,
                          PLAYER.posY.i.hi + g_Tilemap.scrollY.i.hi);
    SfxRumble_OnPlay(sfxId, vol & 0x7F, x, y, PLAYER.posX.i.hi,
                     PLAYER.posY.i.hi, g_WideX, owner);
}
#else
#define SFX_METER_ID(id)
#define SfxVoiceKeyOn SsUtKeyOnV
#endif

void KeyOnRange(s32 minVoice, s32 maxVoice, s16 vabId, s16 prog, s16 tone,
                s16 note, s16 voll, s16 volr
#ifdef PLATFORM_PSYZ
                , s16 sfxId
#endif
) {
    s32 i;

    s32 didStuff = 0;
    for (i = minVoice; i < maxVoice; i += 2) {
        if (!g_KeyStatus[i]) {
            SfxVoiceKeyOn(
                i, vabId, prog, tone, note, 0, voll,
                volr SFX_METER_ID(sfxId));
            SfxVoiceKeyOn(
                i + 1, vabId, prog, tone + 1, note, 0, voll,
                volr SFX_METER_ID(sfxId));
            didStuff++;
            if (i == (maxVoice - 2)) {
                D_8013AEDC = minVoice;
            } else {
                D_8013AEDC = i + 2;
            }
            break;
        }
    }
    if (!didStuff) {
        SfxVoiceKeyOn(
            D_8013AEDC, vabId, prog, tone, note, 0, voll,
            volr SFX_METER_ID(sfxId));
        SfxVoiceKeyOn(
            D_8013AEDC + 1, vabId, prog, tone + 1, note, 0, voll,
            volr SFX_METER_ID(sfxId));
    }
}

#ifdef USE_PLAYER_MARIA
#include <stdlib.h>
// SOTN_SFX_LOG=1 logs each sound ID and key-on (the Maria voice tests)
int s_SfxLogOn = -1; // not static: src/pc/rewind.c names it
static int SfxLog(void) {
    if (s_SfxLogOn < 0) {
        s_SfxLogOn = getenv("SOTN_SFX_LOG") != NULL;
    }
    return s_SfxLogOn;
}
#endif

#ifdef PLATFORM_PSYZ
static void SetStrongSfxVolumes(s16 volume, s16 pan) {
    s16 farVolume = volume;
    if (D_801390A8 != MONO_SOUND) {
        farVolume = volume * SoundPan_FarGain(pan) / SFX_PAN_UNITY;
    }
    g_VolL = pan > 0 ? farVolume : volume;
    g_VolR = pan < 0 ? farVolume : volume;
}
#endif

void func_80132A04(s16 voice, s16 vabId, s16 prog, s16 tone, s16 note,
                   s16 volume, s16 distance
#ifdef PLATFORM_PSYZ
                   , s16 sfxId
#endif
) {
#ifdef USE_PLAYER_MARIA
    if (SfxLog()) {
        fprintf(stderr, "[sfx] key-on voice %d vab %d prog %d tone %d note %d\n",
                voice, vabId, prog, tone, note);
    }
#endif
#ifdef PLATFORM_PSYZ
    if (SoundPan_IsStrong(distance)) {
        SetStrongSfxVolumes(volume, distance);
    } else
#endif
    if (!distance) {
        g_VolL = volume;
        g_VolR = volume;
    } else {
        g_VolR = (volume * (D_800BD17C + 8)[distance][0]) >> 7;
        g_VolL = (volume * (D_800BD17C + 8)[distance][1]) >> 7;
    }

    // hardware voices 0-24
    if (voice >= 0 && voice < 24) {
        SfxVoiceKeyOn(
            voice, vabId, prog, tone, note, 0, g_VolL,
            g_VolR SFX_METER_ID(sfxId));
        SfxVoiceKeyOn(
            voice + 1, vabId, prog, tone + 1, note, 0, g_VolL,
            g_VolR SFX_METER_ID(sfxId));
        return;
    }

    // virtual voices 30-33 map to hardware channels 0-4,4-8,8-12,14-18
    switch (voice) {
    case 30:
        KeyOnRange(0, 4, vabId, prog, tone, note, g_VolL,
                   g_VolR SFX_METER_ID(sfxId));
        break;

    case 31:
        KeyOnRange(4, 8, vabId, prog, tone, note, g_VolL,
                   g_VolR SFX_METER_ID(sfxId));
        break;

    case 32:
        KeyOnRange(8, 12, vabId, prog, tone, note, g_VolL,
                   g_VolR SFX_METER_ID(sfxId));
        break;

    case 33:
        KeyOnRange(14, 18, vabId, prog, tone, note, g_VolL,
                   g_VolR SFX_METER_ID(sfxId));
        break;
    }
}

static void AddCdSoundCommand(s16 arg0) {
    s32 i;
    s32 isFound;

    if (arg0 == CD_SOUND_COMMAND_6) {
        isFound = 0;
        for (i = 0; i < g_CdSoundCommandQueuePos; i++) {
            if (g_CdSoundCommandQueue[i] == CD_SOUND_COMMAND_12) {
                isFound = 1;
            }
        }
        if (isFound) {
            g_DebugEnabled++;
            g_CdSoundCommandQueue[g_CdSoundCommandQueuePos] =
                CD_SOUND_START_XA_PLAYBACK;
            g_CdSoundCommandQueuePos++;
            if (g_CdSoundCommandQueuePos == MAX_SND_COUNT) {
                D_8013AEE8++;
                for (i = 1; i < MAX_SND_COUNT; i++) {
                    g_CdSoundCommandQueue[i] = 0;
                }
                g_CdSoundCommandQueuePos = 1;
                g_CdSoundCommandQueue[g_CdSoundCommandQueuePos] =
                    CD_SOUND_START_XA_PLAYBACK;
                g_CdSoundCommandQueuePos++;
            }
        }
    }
    g_CdSoundCommandQueue[g_CdSoundCommandQueuePos] = arg0;
    g_CdSoundCommandQueuePos++;
    if (g_CdSoundCommandQueuePos == MAX_SND_COUNT) {
        D_8013AEE8++;
        for (i = 1; i < MAX_SND_COUNT; i++) {
            g_CdSoundCommandQueue[i] = 0;
        }
        g_CdSoundCommandQueuePos = 1;
    }
}

static void AdvanceCdSoundCommandQueue(void) {
    s32 i;

    for (i = 0; i < MAX_SND_COUNT - 1; i++) {
        g_CdSoundCommandQueue[i] = g_CdSoundCommandQueue[i + 1];
    }
    g_CdSoundCommandQueuePos--;
}

#define ENCODE_BCD(x) ((((x) / 10) << 4) + ((x) % 10))

void MakeCdLoc(u32 address, CdlLOC* cd_loc) {
    u32 minutes;
    cd_loc->sector = ENCODE_BCD(address % 75);
    cd_loc->second = ENCODE_BCD(address / 75 % 60);
    minutes = address / 75 / 60;
    cd_loc->minute = ENCODE_BCD(minutes);
}

void CdSoundCommand4(void) {
    u32 address;

    switch (g_CdSoundCommandStep) {
    case 0:
        D_801390A0 = 1;
        g_CurrentXaConfigId = g_QueuedXaBgmId;
#if REGION == REGION_JP
        if (g_QueuedXaBgmId < 0x3D) {
#else
        if (g_QueuedXaBgmId < 0x40) {
#endif
            g_CdSoundCommand16 = 0;
        }
        g_XaMusicVolume = g_XaMusicConfigs[g_CurrentXaConfigId].volume;
        g_CdVolume = g_XaMusicVolume;
        SetCdVolume(0, g_CdVolume, g_CdVolume);
        g_CdParam[0] = CdlModeSpeed | CdlModeRT | CdlModeSF;
        g_CdSoundCommandStep++;
        /* fallthrough */
    case 1:
        if (DoCdCommand(CdlSetmode, g_CdParam, NULL) == 0) {
            g_CdSoundCommandStep++;
        }
        break;

    case 2:
        g_CdParam[0] = g_XaMusicConfigs[g_CurrentXaConfigId].filter_file;
        g_CdParam[1] =
            g_XaMusicConfigs[g_CurrentXaConfigId].filter_channel_id % 16;
        g_CdSoundCommandStep++;
        /* fallthrough */
    case 3:
        if (DoCdCommand(CdlSetfilter, g_CdParam, NULL) == 0) {
            g_CdSoundCommandStep++;
        }
        break;

    case 4:
        address = g_XaMusicConfigs[g_CurrentXaConfigId].filter_channel_id +
                  g_XaMusicConfigs[g_CurrentXaConfigId].cd_addr + 150;
        D_80139014 = g_XaMusicConfigs[g_CurrentXaConfigId].unk230;
        if (D_80139014 == 2) {
            D_8013AE90 = g_XaMusicConfigs[g_CurrentXaConfigId].unk228 + 20;
        } else {
            D_8013AE90 = g_XaMusicConfigs[g_CurrentXaConfigId].unk228;
        }
#ifdef PLATFORM_PSYZ
        {
            // voice set JP or PSP EN: the clip replaces the sector read and
            // its real length replaces the table time
            s32 n = Voice_Open(g_CurrentXaConfigId + 0x300, D_80139014 == 2);
            if (n > 0) {
                D_8013AE90 = n + 20;
            } else {
                // music file: the length of a one-shot is the file's; the
                // looping file keeps the loop timers of the table
                n = Music_Start(g_CurrentXaConfigId + 0x300, D_80139014);
                if (n > 0 && D_80139014 == 2) {
                    D_8013AE90 = n + 20;
                }
            }
        }
#endif
        address += g_CurCdPos;
#ifdef PLATFORM_PSYZ
        fprintf(stderr,
                "[xa] start %03X sector %d, mode %d in %d frames, vsync %d, "
                "audio frame %u, wall %.1f ms\n",
                g_CurrentXaConfigId + 0x300, (s32)address - 150, D_80139014,
                D_8013AE90, VSync(-1), Psyz_SpuTicks(), Music_WallMs());
#endif
        MakeCdLoc(address, &D_8013B640);
        g_CdSoundCommandStep++;
        /* fallthrough */
    case 5:
        if (DoCdCommand(CdlSetloc, &D_8013B640, NULL) == 0) {
            g_CdSoundCommandStep++;
        }
        break;

    case 6:
        if (DoCdCommand(CdlReadN, NULL, NULL) == 0) {
#ifdef PLATFORM_PSYZ
            xa_read_vsync = VSync(-1);
#endif
            g_CdSoundCommandStep++;
        }
        break;

    case 7:
#if VERSION == VER_JP12
        if (DoCdCommandF(CdlNop, NULL, NULL) == 0) {
            g_CdSoundCommandStep++;
        }
        break;

    case 8:
        CdSync(CdlNop, g_CdCommandResult);
        if (*g_CdCommandResult & CdlStatSeek) {
            g_CdSoundCommandStep--;
        } else {
            g_CdSoundCommandStep++;
        }
        break;

    case 9:
#else
        if (DoCdCommand(CdlNop, NULL, g_CdCommandResult) == 0) {
            if ((*g_CdCommandResult & CdlStatSeek) == 0) {
                g_CdSoundCommandStep++;
            }
        }
        break;

    case 8:
#endif
        SsSetSerialAttr(SS_SERIAL_A, SS_MIX, SS_SON);
        D_8013AEF4 = VSync(-1);
#ifdef PLATFORM_PSYZ
        if (D_80139014 != 2) { // one-shots and voices keep their timer
            D_8013AEF4 = xa_read_vsync;
        }
#endif
        g_PlayingXaBgmId = g_CurrentXaConfigId;
#ifdef PLATFORM_PSYZ
        s_XaLooped = 0;
#endif
        D_801390A0 = g_CdSoundCommandStep = 0;
        AdvanceCdSoundCommandQueue();
        break;

    default:
        D_801390A0 = g_CdSoundCommandStep = 0;
        AdvanceCdSoundCommandQueue();
        break;
    }
}

#define CD_PREGAP_BLOCKS 150

void CdSoundCommand6(void) {
    u32 cd_pos;

    switch (g_CdSoundCommandStep) {
    case 0:
        D_801390A0 = 1;
        D_8013845C = g_QueuedXaBgmId;
        cd_pos = g_XaMusicConfigs[g_QueuedXaBgmId + 1].filter_channel_id +
                 g_XaMusicConfigs[g_QueuedXaBgmId + 1].cd_addr;
        cd_pos += CD_PREGAP_BLOCKS + g_CurCdPos;
#ifdef PLATFORM_PSYZ
        fprintf(stderr,
                "[xa] loop %03X seek to sector %d (start %d), vsync %d, "
                "audio frame %u\n",
                D_8013845C + 0x300, (s32)cd_pos - CD_PREGAP_BLOCKS,
                (s32)(g_XaMusicConfigs[D_8013845C].cd_addr +
                      g_XaMusicConfigs[D_8013845C].filter_channel_id +
                      g_CurCdPos),
                VSync(-1), Psyz_SpuTicks());
#endif
        MakeCdLoc(cd_pos, &D_8013B640);
        g_CdSoundCommandStep++;
        /* fallthrough */
    case 1:
#ifdef PLATFORM_PSYZ
        // psyz seeks at once: the loop read starts in this frame, not one
        // frame of silence after the end of the loop part
        if (DoCdCommand(CdlSetloc, &D_8013B640, NULL) != 0) {
            break;
        }
        g_CdSoundCommandStep++;
        /* fallthrough */
#else
        if (DoCdCommand(CdlSetloc, &D_8013B640, NULL) == 0) {
            g_CdSoundCommandStep++;
        }
        break;
#endif

    case 2:
#ifdef PLATFORM_PSYZ
        Voice_Open(0, 0); // music: no voice clip on this read
        Music_Loop();     // a music file loops by itself: keep its position
#endif
        if (DoCdCommand(CdlReadN, NULL, NULL) == 0) {
#ifdef PLATFORM_PSYZ
            xa_read_vsync = VSync(-1);
#endif
            g_CdSoundCommandStep++;
        }
        break;

    case 3:
#if VERSION == VER_JP12
        if (DoCdCommandF(CdlNop, NULL, NULL) == 0) {
            g_CdSoundCommandStep++;
        }
        break;

    case 4:
        CdSync(CdlNop, g_CdCommandResult);
        if (*g_CdCommandResult & CdlStatSeek) {
            g_CdSoundCommandStep--;
        } else {
            g_CdSoundCommandStep++;
        }
        break;

    case 5:
#else
        if (DoCdCommand(CdlNop, NULL, g_CdCommandResult) == 0) {
            if ((*g_CdCommandResult & CdlStatSeek) == 0) {
                g_CdSoundCommandStep++;
            }
        }
        break;

    case 4:
#endif
        D_8013AEF4 = VSync(-1);
#ifdef PLATFORM_PSYZ
        D_8013AEF4 = xa_read_vsync;
#endif
        D_8013AE90 = g_XaMusicConfigs[D_8013845C + 1].unk228;
        SetReverbDepth(g_ReverbDepth);
        g_PlayingXaBgmId = D_8013845C;
#ifdef PLATFORM_PSYZ
        s_XaLooped = 1; // the read of the loop part
#endif
        D_801390A0 = g_CdSoundCommandStep = 0;
        AdvanceCdSoundCommandQueue();
        break;

    default:
        D_801390A0 = g_CdSoundCommandStep = 0;
        AdvanceCdSoundCommandQueue();
        break;
    }
}

void CdFadeOut1(void) {
    switch (g_CdSoundCommandStep) {
    case 0:
        if (g_PlayingXaBgmId == 0) {
            SetMaxVolume();
            AdvanceCdSoundCommandQueue();
            break;
        }
        D_801390A0 = 1;
        g_CdVolume -= 0x20;
        if (g_CdVolume < 0) {
            g_CdVolume = 0;
        }
        SetCdVolume(0, g_CdVolume, g_CdVolume);
        if (g_CdVolume == 0) {
            g_CdSoundCommandStep++;
        }
        break;

    case 1:
        SsSetSerialAttr(SS_SERIAL_A, SS_MIX, SS_SOFF);
        g_CdSoundCommandStep++;
        /* fallthrough */
    case 2:
        if (DoCdCommand(CdlPause, NULL, NULL) == 0) {
            g_CdSoundCommandStep++;
        }
        break;

    case 3:
        g_PlayingXaBgmId = 0;
        SetMaxVolume();
        D_801390A0 = g_CdSoundCommandStep = 0;
        AdvanceCdSoundCommandQueue();
        break;

    default:
        D_801390A0 = g_CdSoundCommandStep = 0;
        AdvanceCdSoundCommandQueue();
        break;
    }
}

void CdFadeOut2(void) {
    switch (g_CdSoundCommandStep) {
    case 0:
        if (g_PlayingXaBgmId == 0) {
            AdvanceCdSoundCommandQueue();
            break;
        }
        D_801390A0 = 1;
        g_CdVolume -= 0x20;
        if (g_CdVolume < 0) {
            g_CdVolume = 0;
        }
        SetCdVolume(0, g_CdVolume, g_CdVolume);
        if (g_CdVolume == 0) {
            g_CdSoundCommandStep++;
        }
        break;

    case 1:
        SsSetSerialAttr(SS_SERIAL_A, SS_MIX, SS_SOFF);
        g_CdSoundCommandStep++;
        /* fallthrough */
    case 2:
        if (DoCdCommand(CdlPause, NULL, NULL) == 0) {
            g_CdSoundCommandStep++;
        }
        break;

    case 3:
        g_PlayingXaBgmId = 0;
        D_801390A0 = g_CdSoundCommandStep = 0;
        AdvanceCdSoundCommandQueue();
        break;

    default:
        D_801390A0 = g_CdSoundCommandStep = 0;
        AdvanceCdSoundCommandQueue();
        break;
    }
}

void EnableCdReverb(s8 arg0) {
    SsSetSerialAttr(SS_SERIAL_A, SS_REV, arg0 == SS_SON);
}

#ifdef PLATFORM_PSYZ
// PsyZ has no SEQ sequencer. For the DAI chime and the librarian's tune, play
// the note events of SEQ_DAI.SEQ and SEQ_LIB.SEQ on VAB 0, as libsnd does.
// ponytail: only what these two files use. The NRPN loop of the librarian's tune
// never ends.
static const u8 s_ChimeHeader[] = {
    'p', 'Q', 'E', 'S', 0, 0, 0, 1, 1, 0xE0}; // 480 ticks per quarter
#define SEQ_DATA_POS 15 // after the header's tempo and rhythm
// not static: src/pc/rewind.c names these
u8 s_ChimeData[SEQ_LIB_SEQ_LEN]; // the longer of the two
u16 s_ChimeNotes[24];  // channel << 8 | note + 1, of each voice it owns
u8 s_ChimeChan[16][4]; // program, volume, pan, pitch bend (MSB, 64: none)
// of each voice it keyed on: unbent pitch, pitch written, pbmin << 8 | pbmax,
// channel + 1. Kept after the note off: the bend goes on in the release
u16 s_ChimeVoice[24][4];
u16 s_ChimeLen, s_ChimeLoop, s_ChimePos;
u8 s_ChimeStatus;
u32 s_ChimeTempo; // microseconds per quarter
u64 s_ChimeTime, s_ChimeDue;

// libsnd's voice registers, which SsSeqCalledTbyT writes to the SPU. psyz has
// no SsUtPitchBend, so write the pitch here as libsnd's SpuVmPBVoice does
extern u16 _svm_sreg_buf[][8]; // [2]: pitch
extern char _svm_sreg_dirty[];

static void ChimeBend(int voice) {
    u16* v = s_ChimeVoice[voice];
    if (_svm_sreg_buf[voice][2] != v[1]) {
        return; // another sound took the voice
    }
    const int bend = s_ChimeChan[v[3] - 1][3] - 64;
    // the range of the tone in semitones, up and down
    const float semitones =
        bend > 0 ? bend * (v[2] & 0xFF) / 63.f : bend * (v[2] >> 8) / 64.f;
    const int pitch = (int)(v[0] * powf(2, semitones / 12) + 0.5f);
    v[1] = _svm_sreg_buf[voice][2] = pitch < 0x3FFF ? pitch : 0x3FFF;
    _svm_sreg_dirty[voice] |= 4;
}

static void ChimeKeyOff(int key) {
    for (int voice = 0; voice < LEN(s_ChimeNotes); voice++) {
        if (s_ChimeNotes[voice] && (key < 0 || s_ChimeNotes[voice] == key)) {
            SsUtKeyOffV(voice);
            s_ChimeNotes[voice] = 0;
        }
    }
}

static bool ChimeReadDelta(void) {
    u32 delta = 0;
    for (int i = 0; i < 4 && s_ChimePos < s_ChimeLen; i++) {
        u8 byte = s_ChimeData[s_ChimePos++];
        delta = (delta << 7) | (byte & 0x7F);
        if (!(byte & 0x80)) {
            s_ChimeDue += (u64)delta * s_ChimeTempo;
            return true;
        }
    }
    return false;
}

static bool ChimeRewind(void) {
    s_ChimeTempo =
        s_ChimeData[10] << 16 | s_ChimeData[11] << 8 | s_ChimeData[12];
    s_ChimePos = SEQ_DATA_POS;
    s_ChimeStatus = 0;
    return ChimeReadDelta();
}

static bool ChimeStart(bool library) {
    const s32 len = library ? SEQ_LIB_SEQ_LEN : SEQ_DAI_SEQ_LEN;
    const char* path = library ? SOTN_DATA_DIR "/ST/LIB/SEQ_LIB.SEQ"
                               : SOTN_DATA_DIR "/ST/DAI/SEQ_DAI.SEQ";
    if (FileReadToBuf(path, s_ChimeData, 0, len) != len ||
        memcmp(s_ChimeData, s_ChimeHeader, sizeof(s_ChimeHeader)) != 0) {
        return false;
    }
    for (int ch = 0; ch < LEN(s_ChimeChan); ch++) {
        s_ChimeChan[ch][0] = 0;
        s_ChimeChan[ch][1] = 127;
        s_ChimeChan[ch][2] = 64;
        s_ChimeChan[ch][3] = 64;
    }
    memset(s_ChimeVoice, 0, sizeof(s_ChimeVoice));
    s_ChimeLen = len;
    s_ChimeLoop = 0;
    s_ChimeTime = s_ChimeDue = 0;
    return ChimeRewind();
}

// the tones of the channel's program that cover the note
static void ChimeKeyOn(int ch, int note, int velocity) {
    const int vab = g_SeqInfo[g_SeqPlayingId].unk2 >> 4;
    const u8* chan = s_ChimeChan[ch];
    int volume = velocity * chan[1] / 127 * g_SeqVolume1 / 127;
    if (g_SeqPlayingId == (MU_SEQ_LIBRARIAN & 0xFF)) {
        volume = volume * g_MusicVolume / 100;
    }
    const int voll = chan[2] > 64 ? volume * (127 - chan[2]) / 63 : volume;
    const int volr = chan[2] < 64 ? volume * chan[2] / 64 : volume;
    ProgAtr prog;
    VagAtr tone;
    if (!volume || SsUtGetProgAtr(vab, chan[0], &prog)) {
        return;
    }
    // program 0 holds more instruments over the same notes: the chime is two
    const int tones =
        g_SeqPlayingId == (MU_SEQ_CONFESSIONAL_BELLS & 0xFF) ? 2 : prog.tones;
    for (int i = 0; i < tones; i++) {
        if (SsUtGetVagAtr(vab, chan[0], i, &tone) || note < tone.min ||
            note > tone.max) {
            continue;
        }
        int voice = SsUtKeyOn(vab, chan[0], i, note, 0, voll, volr);
        if (voice >= 0 && voice < LEN(s_ChimeNotes)) {
            s_ChimeNotes[voice] = ch << 8 | (note + 1);
            s_ChimeVoice[voice][0] = s_ChimeVoice[voice][1] =
                _svm_sreg_buf[voice][2];
            s_ChimeVoice[voice][2] = tone.pbmin << 8 | tone.pbmax;
            s_ChimeVoice[voice][3] = ch + 1;
            ChimeBend(voice);
        }
    }
}

static bool ChimeUpdate(void) {
    s_ChimeTime += 8000000; // 480 ticks per quarter * 1,000,000 / 60 Hz
    while (s_ChimeTime >= s_ChimeDue) {
        if (s_ChimePos >= s_ChimeLen) {
            return false;
        }
        if (s_ChimeData[s_ChimePos] & 0x80) {
            s_ChimeStatus = s_ChimeData[s_ChimePos++];
        }
        int len = (s_ChimeStatus & 0xF0) == 0xC0 ? 1 : 2;
        if (s_ChimePos + len > s_ChimeLen) {
            return false;
        }
        u8 a = s_ChimeData[s_ChimePos++];
        u8 b = len == 2 ? s_ChimeData[s_ChimePos++] : 0;
        if (a >= 0x80 || (b >= 0x80 && s_ChimeStatus != 0xFF)) {
            return false;
        }
        const int ch = s_ChimeStatus & 0x0F;
        switch (s_ChimeStatus == 0xFF ? 0xFF : s_ChimeStatus & 0xF0) {
        case 0x90:
            ChimeKeyOff(ch << 8 | (a + 1));
            if (b) {
                ChimeKeyOn(ch, a, b);
            }
            break;
        case 0xC0:
            s_ChimeChan[ch][0] = a;
            break;
        case 0xB0:
            if (a == 7) {
                s_ChimeChan[ch][1] = b;
            } else if (a == 10) {
                s_ChimeChan[ch][2] = b;
            } else if (a == 99 && b == 20) {
                s_ChimeLoop = s_ChimePos;
            } else if (a == 99 && b == 30 && s_ChimeLoop) {
                ChimeKeyOff(-1);
                s_ChimePos = s_ChimeLoop;
            }
            break;
        case 0xE0: // pitch bend: the MSB only, as libsnd
            s_ChimeChan[ch][3] = b;
            for (int voice = 0; voice < LEN(s_ChimeNotes); voice++) {
                if (s_ChimeVoice[voice][3] == ch + 1) {
                    ChimeBend(voice);
                }
            }
            break;
        case 0xFF:
            if (a == 0x51 && s_ChimePos + 2 <= s_ChimeLen) { // tempo
                s_ChimeTempo = b << 16 | s_ChimeData[s_ChimePos] << 8 |
                               s_ChimeData[s_ChimePos + 1];
                s_ChimePos += 2;
                break;
            }
            if (a != 0x2F || b != 0 || s_ChimeDue == 0) {
                return false;
            }
            ChimeKeyOff(-1);
            s_ChimeTime -= s_ChimeDue;
            s_ChimeDue = 0;
            if (!ChimeRewind()) {
                return false;
            }
            continue;
        default:
            return false;
        }
        if (!ChimeReadDelta()) {
            return false;
        }
    }
    return true;
}

// the sequences that the player above plays, by g_SeqPlayingId
static bool IsChimeSeq(u8 index) {
    return index == (MU_SEQ_CONFESSIONAL_BELLS & 0xFF) ||
           index == (MU_SEQ_LIBRARIAN & 0xFF);
}
#endif

void StopSeq(void) {
#ifdef PLATFORM_PSYZ
    Music_StopLibrarian();
#endif
    if (g_SeqPlayingId != 0) {
#ifdef PLATFORM_PSYZ
        if (IsChimeSeq(g_SeqPlayingId)) {
            ChimeKeyOff(-1);
        } else
#endif
        {
            SsSeqStop(g_SeqAccessNum);
            SsSeqClose(g_SeqAccessNum);
        }
        SetReleaseRate2();
        g_SeqPlayingId = 0;
        g_SeqIsPlaying = 0;
    }
}

void PlaySeq(s16 arg0) {
    s16 index;

    if (g_SeqPlayingId) {
        StopSeq();
    }
    index = (u8)(arg0 & 0xFF);
#ifdef PLATFORM_PSYZ
    if (arg0 == MU_SEQ_LIBRARIAN && g_StageId == STAGE_LIB) {
        if (g_PlayingXaBgmId && D_80139014 != 2) {
            AddCdSoundCommand(CD_SOUND_COMMAND_FADE_OUT_2);
        }
        // Alucard hears the Saturn theme, else (no file) the PS1 tune
        if (g_PlayableCharacter == PLAYER_ALUCARD && Music_StartLibrarian()) {
            return;
        }
    }
    Music_StopLibrarian();
    if (IsChimeSeq(index)) {
        g_SeqPlayingId = index; // ChimeStart and its notes read it
        if (ChimeStart(arg0 == MU_SEQ_LIBRARIAN)) {
            g_SeqIsPlaying = 0xE;
            g_SeqVolume1 = g_SeqVolume2 = g_SeqInfo[index].volume;
            g_ReverbDepth = g_SeqInfo[index].reverb_depth;
            SetReverbDepth(g_ReverbDepth);
        } else {
            g_SeqPlayingId = 0;
        }
        return;
    }
#endif
    g_SeqAccessNum =
        SsSeqOpen(g_SeqPointers[index], g_SeqInfo[index].unk2 >> 4);
    g_ReverbDepth = g_SeqInfo[index].reverb_depth;
    SetReverbDepth(g_ReverbDepth);
    g_SeqVolume1 = g_SeqInfo[index].volume;
    g_SeqVolume2 = g_SeqInfo[index].volume;
    SsSeqSetVol(g_SeqAccessNum, g_SeqVolume1, g_SeqVolume1);
    if ((g_SeqInfo[index].unk2 & 0xF) == 0) {
        SsSeqPlay(g_SeqAccessNum, 1, 1);
    } else {
        SsSeqPlay(g_SeqAccessNum, 1, 0);
    }
    g_SeqPlayingId = index;
    g_SeqIsPlaying = 0xE;
}

bool CdSoundCommandQueueEmpty(void) { return g_CdSoundCommandQueuePos == 0; }

bool func_80133950(void) { return !D_8013980C; }

void CdSoundCommand12(void) {
    s32 temp_a2;
    s32 i;
    s32 var_t0;

    switch (g_CdSoundCommandStep) {
    case 0:
        if (g_CdSoundCommand16 >= 2) {
            g_CdSoundCommand16 = 0;
        }
        if (g_PlayingXaBgmId == 0) {
            D_8013980C = 0;
            AdvanceCdSoundCommandQueue();
        } else {
            D_801390A0 = 1;
            g_CdSoundCommandStep++;
        }
        break;

    case 1:
        if (g_CdVolume > 0) {
            g_CdVolume -= 0xC;
        }
        if (g_CdVolume <= 0) {
            g_CdVolume = 0;
        }
        SetCdVolume(0, g_CdVolume, g_CdVolume);
        if (g_CdVolume == 0) {
            g_CdSoundCommandStep++;
        }
        break;

    case 2:
        if (DoCdCommand(CdlGetlocL, NULL, D_8013B688) == 0) {
            g_CdSoundCommandStep++;
        }
        break;

    case 3:
        temp_a2 = VSync(-1);
        for (i = 0; i < 8; i++) {
            D_8013B5F4[g_CdSoundCommand16].cdLoc[i] = D_8013B688[i];
        }
        var_t0 = D_8013AE90 - (temp_a2 - D_8013AEF4);
        if (var_t0 <= 0) {
            var_t0 = 1;
        }
        D_8013B5F4[g_CdSoundCommand16].unk8 = var_t0;
        D_8013B5F4[g_CdSoundCommand16].unkc = g_PlayingXaBgmId;
        D_8013B5F4[g_CdSoundCommand16].unke = D_80139014;
        SsSetSerialAttr(SS_SERIAL_A, SS_MIX, SS_SOFF);
        if (DoCdCommand(CdlPause, NULL, NULL) == 0) {
            g_CdSoundCommandStep++;
        }
        break;

    case 4:
#ifdef PLATFORM_PSYZ
        Music_Save(g_CdSoundCommand16); // a music file keeps its position
        s_XaLoopedSaved[g_CdSoundCommand16 & 7] = s_XaLooped;
#endif
        g_CdSoundCommand16++;
        g_PlayingXaBgmId = 0;
        D_801390A0 = 0;
        D_8013980C = 0;
        g_CdSoundCommandStep = 0;
        AdvanceCdSoundCommandQueue();
        break;

    default:
        D_8013980C = 0;
        D_801390A0 = g_CdSoundCommandStep = 0;
        AdvanceCdSoundCommandQueue();
        break;
    }
}

void CdSoundStartXaPlayback(void) {
    s32 i;

    switch (g_CdSoundCommandStep) {
    case 0:
        if (g_CdSoundCommand16 == 0 || g_CdSoundCommand16 > 2) {
            D_8013980C = 0;
            AdvanceCdSoundCommandQueue();
            break;
        }
        if (g_PlayingXaBgmId != 0) {
            D_8013980C = 0;
            AdvanceCdSoundCommandQueue();
            break;
        }
        D_801390A0 = 1;
        for (i = 0; i < 8; i++) {
            D_8013B688[i] = D_8013B5F4[g_CdSoundCommand16 - 1].cdLoc[i];
        }
        g_PlayingXaBgmId = D_8013B5F4[g_CdSoundCommand16 - 1].unkc;
#ifdef PLATFORM_PSYZ
        s_XaLooped = s_XaLoopedSaved[(g_CdSoundCommand16 - 1) & 7];
#endif
        g_XaMusicVolume = g_XaMusicConfigs[g_PlayingXaBgmId].volume;
        g_CdVolume = 0;
        SetCdVolume(0, 0, 0);
        g_CdParam[0] = CdlModeSF | CdlModeRT | CdlModeSpeed; // XA playback
        g_CdSoundCommandStep++;
        break;

    case 1:
        if (DoCdCommand(CdlSetmode, g_CdParam, NULL) == 0) {
            g_CdParam[0] = g_XaMusicConfigs[g_PlayingXaBgmId].filter_file;
            g_CdParam[1] =
                g_XaMusicConfigs[g_PlayingXaBgmId].filter_channel_id & 0xF;
            g_CdSoundCommandStep++;
        }
        break;

    case 2:
        if (DoCdCommand(CdlSetfilter, g_CdParam, NULL) == 0) {
            g_CdSoundCommandStep++;
        }
        break;

    case 3:
        if (DoCdCommand(CdlSetloc, D_8013B688, NULL) == 0) {
            g_CdSoundCommandStep++;
        }
        break;

    case 4:
#ifdef PLATFORM_PSYZ
        Voice_Open(0, 0); // resume by sector: no voice clip on this read
        Music_Resume(g_CdSoundCommand16 - 1); // or a music file at its frame
#endif
        if (DoCdCommand(CdlReadN, NULL, NULL) == 0) {
            g_CdSoundCommandStep++;
        }
        break;

    case 5:
#if VERSION == VER_JP12
        if (DoCdCommandF(CdlNop, NULL, NULL) == 0) {
            g_CdSoundCommandStep++;
        }
        break;

    case 6:
        CdSync(CdlNop, g_CdCommandResult);
        if (*g_CdCommandResult & CdlStatSeek) {
            g_CdSoundCommandStep--;
        } else {
            g_CdSoundCommandStep++;
        }
        break;

    case 7:
#else
        if (DoCdCommand(CdlNop, NULL, g_CdCommandResult) == 0) {
            if ((*g_CdCommandResult & CdlStatSeek) == 0) {
                g_CdSoundCommandStep++;
            }
        }
        break;

    case 6:
#endif
        D_8013AEF4 = VSync(-1);
        SsSetSerialAttr(SS_SERIAL_A, SS_MIX, SS_SON);
        D_8013AE90 = D_8013B5F4[g_CdSoundCommand16 - 1].unk8;
        D_80139014 = D_8013B5F4[g_CdSoundCommand16 - 1].unke;
        g_CdSoundCommandStep++;
        break;

#if VERSION == VER_JP12
    case 8:
#else
    case 7:
#endif
        if (g_CdVolume < g_XaMusicVolume) {
            g_CdVolume += 12;
        }
        if (g_CdVolume >= g_XaMusicVolume) {
            g_CdVolume = g_XaMusicVolume;
            g_CdSoundCommandStep++;
        }
        SetCdVolume(0, g_CdVolume, g_CdVolume);
        break;

#if VERSION == VER_JP12
    case 9:
#else
    case 8:
#endif
        g_CdSoundCommand16--;
        D_801390A0 = 0;
        D_8013980C = 0;
        g_CdSoundCommandStep = 0;
        AdvanceCdSoundCommandQueue();
        break;

    default:
        D_8013980C = 0;
        D_801390A0 = g_CdSoundCommandStep = 0;
        AdvanceCdSoundCommandQueue();
        break;
    }
}

#if VERSION < VER_JP12
const u32 padding_CdSoundCommand14 = 0;
#endif

void func_80133FCC(void) {
    if (g_PlayingXaBgmId == 0) {
        return;
    }

    if (D_801390A0 != 0) {
        return;
    }

    D_8013B65C = VSync(-1) - D_8013AEF4;
#ifdef PLATFORM_PSYZ
    if (D_80139014 != 2) {
        // the music times of g_XaMusicConfigs are the length of the XA data
        // at 60 vsyncs a second; psyz's VSync(-1) counts 59.94 (VSYNC_NTSC).
        // Unscaled, the loop part ends 0.1% before the loop read: 40-500 ms
        // of silence, then the track goes on from the loop sector.
        D_8013B65C = D_8013B65C * 1000 / 999;
    }
#endif

    if (D_8013AE90 >= D_8013B65C) {
        return;
    }

    switch (D_80139014) {
    case 2:
        AddCdSoundCommand(CD_SOUND_COMMAND_FADE_OUT_2);
        break;
    case 1:
        g_QueuedXaBgmId = g_PlayingXaBgmId;
        D_80139014 = g_XaMusicConfigs[g_QueuedXaBgmId + 1].unk230;
        D_8013AEF4 = VSync(-1);
#ifdef PLATFORM_PSYZ
        // the loop part follows the intro data with no seek: its timer starts
        // where the intro time ends, not at the frame that saw it end
        D_8013AEF4 = VSync(-1) - (D_8013B65C - D_8013AE90) * 999 / 1000;
        s_XaLooped = 1;
#endif
        D_8013AE90 = g_XaMusicConfigs[g_QueuedXaBgmId + 1].unk228;
#ifdef PLATFORM_PSYZ
        fprintf(stderr, "[xa] %03X intro end, mode %d in %d frames\n",
                g_QueuedXaBgmId + 0x300, D_80139014, D_8013AE90);
#endif
        break;
    case 0:
        g_QueuedXaBgmId = g_PlayingXaBgmId;
        SetReverbDepth(0x7F);
        AddCdSoundCommand(CD_SOUND_COMMAND_6);
        break;
    }
}

void SetReleaseRate1(void) {
    D_80138FB4->voice = 0xFFFFFF;
    D_80138FB4->mask = SPU_VOICE_ADSR_RR;
    D_80138FB4->rr = 14;
    SpuSetVoiceAttr(D_80138FB4);
    g_KeyOffChannels = 0xFFFFFF;
    InitSoundVars2();
}

void SetReleaseRate2(void) {
    D_80138FB4->voice = 0xFFFFFF;
    D_80138FB4->mask = SPU_VOICE_ADSR_RR;
    D_80138FB4->rr = 8;
    SpuSetVoiceAttr(D_80138FB4);
    g_KeyOffChannels = 0xFFFFFF;
    InitSoundVars2();
}

void CdSoundCommand10(void) {
    switch (g_CdSoundCommandStep) {
    case 0:
        D_801390A0 = 1;
        g_XaFadeCounter = 0;
        g_CdSoundCommandStep++;
        break;

    case 1:
        g_XaFadeCounter++;
        if (g_volumeL > 0) {
            g_volumeL =
                g_volumeR -
                (g_volumeR * g_XaVolumeMultiplier * g_XaFadeCounter) / 0x200;
            if (g_volumeL < 0) {
                g_volumeL = 0;
            }
        } else {
            g_volumeL = 0;
        }
        SsSetMVol(g_volumeL, g_volumeL);
        if (g_volumeL == 0) {
            g_CdSoundCommandStep++;
        }
        break;

    case 2:
        SetReverbDepth(0);
        StopSeq();
        AddCdSoundCommand(CD_SOUND_COMMAND_FADE_OUT_1);
        D_800BD1C4 = 3;
        g_CdSoundCommandStep++;
        break;

    case 3:
        D_800BD1C4--;
        if (D_800BD1C4 == 0) {
            SetReleaseRate2();
            D_8013B61C = 0;
            D_801390A0 = g_CdSoundCommandStep = 0;
            AdvanceCdSoundCommandQueue();
        }
        break;

    default:
        D_8013B61C = 0;
        D_801390A0 = g_CdSoundCommandStep = 0;
        AdvanceCdSoundCommandQueue();
        break;
    }
}

void CdSoundCommand8(void) {
    switch (g_CdSoundCommandStep) {
    case 0:
        D_801390A0 = 1;
        g_XaFadeCounter = 0;
        g_CdSoundCommandStep++;
        break;

    case 1:
        g_XaFadeCounter++;
        if (g_CdVolume > 0) {
            g_CdVolume =
                g_XaMusicVolume -
                (g_XaMusicVolume * g_XaVolumeMultiplier * g_XaFadeCounter) /
                    0x200;
            if (g_CdVolume < 0) {
                g_CdVolume = 0;
            }
        } else {
            g_CdVolume = 0;
        }
        SetCdVolume(0, g_CdVolume, g_CdVolume);
        if (g_CdVolume == 0) {
            g_CdSoundCommandStep++;
        }
        break;

    case 2:
        AddCdSoundCommand(CD_SOUND_COMMAND_FADE_OUT_2);
        D_8013B61C = 0;
        D_801390A0 = g_CdSoundCommandStep = 0;
        AdvanceCdSoundCommandQueue();
        break;

    default:
        D_8013B61C = 0;
        D_801390A0 = g_CdSoundCommandStep = 0;
        AdvanceCdSoundCommandQueue();
        break;
    }
}

#define MASK_22_23 ((1 << 22) | (1 << 23))
#define MASK_20_21 ((1 << 20) | (1 << 21))

void SetReleaseRateHigh20_21(void) {
    D_801390C8->voice = MASK_20_21;
    D_801390C8->mask = SPU_VOICE_ADSR_RR;
    D_801390C8->rr = 14;
    SpuSetVoiceAttr(D_801390C8);
    g_KeyOffChannels |= MASK_20_21;
}

void SetReleaseRateHigh22_23(void) {
    D_801390CC->voice = MASK_22_23;
    D_801390CC->mask = SPU_VOICE_ADSR_RR;
    D_801390CC->rr = 14;
    SpuSetVoiceAttr(D_801390CC);
    g_KeyOffChannels |= MASK_22_23;
}

void SetReleaseRateLow_20_21(void) {
    D_801390C8->voice = MASK_20_21;
    D_801390C8->mask = SPU_VOICE_ADSR_RR;
    D_801390C8->rr = 8;
    SpuSetVoiceAttr(D_801390C8);
    g_KeyOffChannels |= MASK_20_21;
}

void SetReleaseRateLow_22_23(void) {
    D_801390CC->voice = MASK_22_23;
    D_801390CC->mask = SPU_VOICE_ADSR_RR;
    D_801390CC->rr = 8;
    SpuSetVoiceAttr(D_801390CC);
    g_KeyOffChannels |= MASK_22_23;
}

s32 SetVolumeCommand22_23(s16 vol, s16 distance) {
    s32 ret = -2;
    if (g_CurSfxId22_23) {
        if (distance < -8 || distance > 8) {
            distance = 0;
            ret = -1;
        } else {
            ret = 0;
        }
        g_CurSfxVol22_23 = vol;
        g_CurSfxDistance22_23 = distance;
        g_SoundCommandRingBuffer[g_SoundCommandRingBufferWritePos] =
            SET_VOLUME_22_23;
        g_SoundCommandRingBufferWritePos++;
        if (g_SoundCommandRingBufferWritePos == MAX_SND_COUNT) {
            g_SoundCommandRingBufferWritePos = 0;
        }
    }
    return ret;
}

#ifdef PLATFORM_PSYZ
static s32 PlaySfxWithVolume(s16 sfxId, u16 sfxVol, s16 sfxPan, s16 strongPan,
                             u8 markKind, s16 markX, s16 markY) {
#else
s32 PlaySfxVolPan(s16 sfxId, u16 sfxVol, s16 sfxPan) {
#endif
    s32 ret = 0;

    if (!g_SoundInitialized) {
        return -2;
    }
#ifdef PLATFORM_PSYZ
    SfxRumbleOnPlay(sfxId, sfxVol, markKind, markX, markY);
    if (SaturnSfx_Play(&sfxId, sfxVol & 0x7F, strongPan ? strongPan : sfxPan)) {
        AudioHaptic_RecordSfx(sfxId, markKind, markX);
        return 0;
    }
#endif
    if (sfxId > SFX_START && sfxId <= SFX_LAST) {
#ifdef PLATFORM_PSYZ
        AudioHaptic_RecordSfx(sfxId, markKind, markX);
#endif
        g_SfxRingBuffer[g_sfxRingBufferWritePos].sndId = sfxId - SFX_START;
        g_SfxRingBuffer[g_sfxRingBufferWritePos].sndVol = sfxVol & 0x7F;
#ifdef PLATFORM_PSYZ
        g_SfxStrongPan[g_sfxRingBufferWritePos] = strongPan;
#endif
        if (sfxPan < -8 || sfxPan > 8) {
            g_SfxRingBuffer[g_sfxRingBufferWritePos].sndPan = 0;
            ret = -1;
        } else {
            g_SfxRingBuffer[g_sfxRingBufferWritePos].sndPan = sfxPan;
            ret = 0;
        }
        g_sfxRingBufferWritePos++;
        if (g_sfxRingBufferWritePos == MAX_SND_COUNT) {
            g_sfxRingBufferWritePos = 0;
        }
    } else {
        ret = -3;
    }
    return ret;
}

#ifdef PLATFORM_PSYZ
s32 PlaySfxVolPan(s16 sfxId, u16 sfxVol, s16 sfxPan) {
    u8 kind = SFX_SRC_NONE;
    s16 x = 0, y = PLAYER.posY.i.hi;
    if (g_SfxSourceValid) {
        kind = SFX_SRC_CALL;
        x = g_SfxSourceX;
        y = g_SfxSourceY;
    } else if (sfxPan != 0) {
        // A hand-authored pan estimates X only.
        kind = SFX_SRC_HANDPAN;
        x = SfxPanel_PanX(sfxPan, g_WideX);
    }
    return PlaySfxWithVolume(sfxId, sfxVol, sfxPan, 0, kind, x, y);
}

void SoundPan_PlayPositional(s16 id, u16 volume, s16 x, s16 y) {
    PlaySfxWithVolume(
        id, volume, 0, SoundPan_FromScreenX(x, g_WideX), SFX_SRC_CALL, x, y);
}
#endif

void PlaySfx(s16 sfxId) {
#ifdef PLATFORM_PSYZ
    s16 pan = 0;
    u8 markKind = SFX_SRC_NONE;
    s16 markX = 0, markY = PLAYER.posY.i.hi;
#endif
    if (!g_SoundInitialized) {
        return;
    }
#ifdef PLATFORM_PSYZ
    if (g_SfxSourceValid) {
        markX = g_CurrentEntity == &PLAYER ? PLAYER.posX.i.hi : g_SfxSourceX;
        markY = g_CurrentEntity == &PLAYER ? PLAYER.posY.i.hi : g_SfxSourceY;
        markKind = SFX_SRC_AUTO;
        if (g_StereoPan == STEREO_PAN_STRONG) {
            pan = SfxIsOwn()
                      ? SoundPan_OwnFromScreenX(markX, g_WideX, g_OwnPanDepth)
                      : SoundPan_FromScreenX(markX, g_WideX);
        }
    }
    SfxRumbleOnPlay(sfxId, 0x7F, markKind, markX, markY);
    if (SaturnSfx_Play(&sfxId, 0x7F, pan)) {
        AudioHaptic_RecordSfx(sfxId, markKind, markX);
        return;
    }
#endif
    if (sfxId > SFX_START && sfxId <= SFX_LAST) {
#ifdef PLATFORM_PSYZ
        AudioHaptic_RecordSfx(sfxId, markKind, markX);
#endif
        g_SfxRingBuffer[g_sfxRingBufferWritePos].sndId = sfxId - SFX_START;
        g_SfxRingBuffer[g_sfxRingBufferWritePos].sndVol = 0xFFFF;
        g_SfxRingBuffer[g_sfxRingBufferWritePos].sndPan = 0;
#ifdef PLATFORM_PSYZ
        g_SfxStrongPan[g_sfxRingBufferWritePos] = pan;
#endif
        g_sfxRingBufferWritePos++;
        if (g_sfxRingBufferWritePos == MAX_SND_COUNT) {
            g_sfxRingBufferWritePos = 0;
        }
    } else {
        switch (sfxId) {
        case 0x10:
        case 0x11:
            D_8013980C = 1;
            break;

        case 0x80:
        case 0x81:
        case 0x82:
        case 0x83:
        case 0x84:
        case 0x90:
        case 0x91:
        case 0x92:
        case 0x93:
        case 0x94:
            D_8013B61C = 1;
            break;
        }
        g_SoundCommandRingBuffer[g_SoundCommandRingBufferWritePos] = sfxId;
        g_SoundCommandRingBufferWritePos++;
        if (g_SoundCommandRingBufferWritePos == MAX_SND_COUNT) {
            g_SoundCommandRingBufferWritePos = 0;
        }
    }
}

void RestoreSfxScriptData(s16 arg0, s16 arg1) {
    g_CurrentSfxScriptSfxId[arg1] = g_CurrentSfxScriptSfxIdCopy[arg0];
    g_SfxScriptVolume[arg1] = g_SfxScriptVolumeCopy[arg0];
    g_SfxScriptDistance[arg1] = g_SfxScriptDistanceCopy[arg0];
    g_SfxScriptTimer[arg1] = g_SfxScriptTimerCopy[arg0];
    g_SfxScriptMode[arg1] = g_SfxScriptModeCopy[arg0];
    g_CurrentSfxScript[arg1] = g_CurrentSfxScriptCopy[arg0];
}

void PauseSfxScripts(void) {
    s16 i;

    for (i = 0; i < NUM_CH; i++) {
        if (!g_CurrentSfxScriptSfxId[i]) {
            continue;
        }
        if (g_SfxScriptMode[i] == SFX_MODE_SCRIPT_NO_PAUSE) {
            continue;
        }
        g_CurrentSfxScriptSfxIdCopy[i] = g_CurrentSfxScriptSfxId[i];
        g_SfxScriptVolumeCopy[i] = g_SfxScriptVolume[i];
        g_SfxScriptDistanceCopy[i] = g_SfxScriptDistance[i];
        g_SfxScriptTimerCopy[i] = g_SfxScriptTimer[i];
        g_SfxScriptModeCopy[i] = g_SfxScriptMode[i];
        g_CurrentSfxScriptCopy[i] = g_CurrentSfxScript[i];
        g_CurrentSfxScriptSfxId[i] = 0;
        g_SfxScriptVolume[i] = 0;
        g_SfxScriptDistance[i] = 0;
        g_SfxScriptTimer[i] = 0;
        g_SfxScriptMode[i] = 0;
        g_CurrentSfxScript[i] = 0;
        g_CurrentSfxScriptSfxId2[i] = 0;
        g_SfxScriptUnk6[i] = 0;
    }
    D_8013B690 = 1;
}

void UnpauseSfxScripts(void) {
    s16 i, j;

    for (i = 0; i < 3; i++) {
        if (!g_CurrentSfxScriptSfxIdCopy[i]) {
            continue;
        }
        for (j = 0; j < 3; j++) {
            if (!g_CurrentSfxScriptSfxId2[j]) {
                RestoreSfxScriptData(i, j);
                break;
            }
        }
        g_CurrentSfxScriptSfxIdCopy[i] = 0;
    }
    if (g_CurrentSfxScriptSfxIdCopy[3] && !g_CurrentSfxScriptSfxId2[3]) {
        RestoreSfxScriptData(3, 3);
        g_CurrentSfxScriptSfxIdCopy[3] = 0;
    }
    D_8013B690 = 0;
}

void KeyOnChannels20_21(void) {
    u16 volume;

    volume = (g_SfxVolumeMultiplier * g_SfxData[g_CurSfxId20_21].volume) >> 7;
    volume = (volume * g_CurSfxVol20_21) >> 7;
    func_80132A04(
        20, g_SfxData[g_CurSfxId20_21].vabid, g_SfxData[g_CurSfxId20_21].prog,
        g_SfxData[g_CurSfxId20_21].tone, g_SfxData[g_CurSfxId20_21].note,
        volume, g_CurSfxDistance20_21 SFX_METER_ID(g_CurSfxId20_21));
}

#ifdef PLATFORM_PSYZ
static void UpdateVoiceVolumes22_23(u16 volume) {
    s16 pan = g_CurSfxDistance22_23;
    if (SoundPan_IsStrong(pan)) {
        // SsUtSetVVol also squares its input. Keep the old near gain.
        SetStrongSfxVolumes((volume * 127) >> 8, pan);
    } else {
        g_VolR = (volume * (D_800BD17C + 8)[pan][0]) >> 8;
        g_VolL = (volume * (D_800BD17C + 8)[pan][1]) >> 8;
        if (g_SoundMode == SOUND_MODE_MONO) {
            g_VolL = g_VolR = MAX(g_VolL, g_VolR);
        }
    }
}
#endif

void KeyOnChannels22_23(void) {
    u16 volume;

    volume = (g_SfxVolumeMultiplier * g_SfxData[g_CurSfxId22_23].volume) >> 7;
    volume = (volume * g_CurSfxVol22_23) >> 7;
    func_80132A04(
        22, g_SfxData[g_CurSfxId22_23].vabid, g_SfxData[g_CurSfxId22_23].prog,
        g_SfxData[g_CurSfxId22_23].tone, g_SfxData[g_CurSfxId22_23].note,
        volume, g_CurSfxDistance22_23 SFX_METER_ID(g_CurSfxId22_23));
#ifdef PLATFORM_PSYZ
    UpdateVoiceVolumes22_23(volume);
#else
    g_VolR = (volume * (D_800BD17C + 8)[g_CurSfxDistance22_23][0]) >> 8;
    g_VolL = (volume * (D_800BD17C + 8)[g_CurSfxDistance22_23][1]) >> 8;
#endif
    SsUtSetVVol(22, g_VolL, g_VolR);
    SsUtSetVVol(23, g_VolL, g_VolR);
}

void SetVolume22_23(void) {
    u16 volume;

    volume = (g_SfxVolumeMultiplier * g_SfxData[g_CurSfxId22_23].volume) >> 7;
    volume = (volume * g_CurSfxVol22_23) >> 7;
#ifdef PLATFORM_PSYZ
    UpdateVoiceVolumes22_23(volume);
#else
    g_VolR = (volume * (D_800BD17C + 8)[g_CurSfxDistance22_23][0]) >> 8;
    g_VolL = (volume * (D_800BD17C + 8)[g_CurSfxDistance22_23][1]) >> 8;
#endif
    SsUtSetVVol(22, g_VolL, g_VolR);
    SsUtSetVVol(23, g_VolL, g_VolR);
}

void ExecSoundCommands(void) {
    s16 id;

    while (
        g_SoundCommandRingBufferReadPos != g_SoundCommandRingBufferWritePos) {
        id = g_SoundCommandRingBuffer[g_SoundCommandRingBufferReadPos];
        g_SoundCommandRingBuffer[g_SoundCommandRingBufferReadPos] = 0;
        g_SoundCommandRingBufferReadPos++;
        if (g_SoundCommandRingBufferReadPos == 0x100) {
            g_SoundCommandRingBufferReadPos = 0;
        }
        if (id > 0x200 && id < 0x206) {
            PlaySeq(id);
            continue;
        }

#ifdef PLATFORM_PSYZ
        if (id > 0x300 && id < SATURN_MUSIC_END) {
#elif REGION == REGION_JP
        if (id > 0x300 && id < 0x531) {
#elif TARGET == TARGET_PSP
        if (id > 0x300 && id < 0x532) {
#else
        if (id > 0x300 && id < 0x533) {
#endif
#ifdef PLATFORM_PSYZ
            // new stage music (not a voice line) ends the librarian theme
            // and its PS1 tune, as the room exit plays it (stopMusicFlag)
            if (g_XaMusicConfigs[id - 0x300].unk230 != 2) {
                Music_StopLibrarian();
                if (g_SeqPlayingId == (MU_SEQ_LIBRARIAN & 0xFF)) {
                    StopSeq();
                }
            }
            // the same track still waits for its start (boss room into a
            // save room: the exit and the entry both ask): do not restart
            if (RoomMusic_StartQueued(
                    g_CdSoundCommandQueue, g_CdSoundCommandQueuePos,
                    CD_SOUND_COMMAND_START_XA, g_QueuedXaBgmId, id - 0x300)) {
                continue;
            }
#endif
            if (g_PlayingXaBgmId != 0) {
                if (g_PlayingXaBgmId == (id - 0x300)) {
                    return;
                }
                AddCdSoundCommand(CD_SOUND_COMMAND_FADE_OUT_2);
            }
            g_QueuedXaBgmId = id - 0x300;
            AddCdSoundCommand(CD_SOUND_COMMAND_START_XA);
            continue;
        }
        switch (id) {
        case SET_SOUND_WAIT:
            SoundWait();
            break;

        case SET_SOUNDMODE_MONO:
            SetMonoStereo(MONO_SOUND);
            break;

        case SET_SOUNDMODE_STEREO:
            SetMonoStereo(STEREO_SOUND);
            break;

        case SET_STOP_SEQ:
            StopSeq();
            break;

        case 0x8:
            SetReleaseRate2();
            break;

        case SET_STOP_MUSIC:
            AddCdSoundCommand(CD_SOUND_COMMAND_FADE_OUT_2);
            break;

#ifdef USE_SATURN_MARIA
        case SET_MARIA_MUSIC_DUCK:
            Music_SetMariaDucking(true);
            break;

        case SET_MARIA_MUSIC_RESTORE:
            Music_SetMariaDucking(false);
            break;
#endif

        case SET_PAUSE_SFX_SCRIPTS:
            PauseSfxScripts();
            break;

        case SET_UNPAUSE_SFX_SCRIPTS:
            UnpauseSfxScripts();
            break;

        case 0x80:
            g_XaVolumeMultiplier = 0x20;
            AddCdSoundCommand(CD_SOUND_COMMAND_10);
            break;

        case 0x81:
            g_XaVolumeMultiplier = 8;
            AddCdSoundCommand(CD_SOUND_COMMAND_10);
            break;

        case 0x82:
            g_XaVolumeMultiplier = 4;
            AddCdSoundCommand(CD_SOUND_COMMAND_10);
            break;

        case 0x83:
            g_XaVolumeMultiplier = 2;
            AddCdSoundCommand(CD_SOUND_COMMAND_10);
            break;

        case 0x84:
            g_XaVolumeMultiplier = 1;
            AddCdSoundCommand(CD_SOUND_COMMAND_10);
            break;

        case 0x90:
            g_XaVolumeMultiplier = 0x80;
            AddCdSoundCommand(CD_SOUND_COMMAND_8);
            break;

        case 0x91:
            g_XaVolumeMultiplier = 8;
            AddCdSoundCommand(CD_SOUND_COMMAND_8);
            break;

        case 0x92:
            g_XaVolumeMultiplier = 4;
            AddCdSoundCommand(CD_SOUND_COMMAND_8);
            break;

        case 0x93:
            g_XaVolumeMultiplier = 2;
            AddCdSoundCommand(CD_SOUND_COMMAND_8);
            break;

        case 0x94:
            g_XaVolumeMultiplier = 1;
            AddCdSoundCommand(CD_SOUND_COMMAND_8);
            break;

        case 0xA0:
            SetReleaseRate1();
            break;

        case SET_RELEASE_RATE_HIGH_20_21:
            SetReleaseRateHigh20_21();
            g_CurSfxId20_21 = 0;
            break;

        case 0xA5:
            SetReleaseRateHigh22_23();
            g_CurSfxId22_23 = 0;
            break;

        case 0xA2:
            SetReleaseRateLow_20_21();
            g_CurSfxId20_21 = 0;
            break;

        case SET_RELEASE_RATE_LOW_20_21:
            if (g_CurSfxId20_21 != 0) {
                SetReleaseRateLow_20_21();
            }
            break;

        case SET_KEY_ON_20_21:
            if (g_CurSfxId20_21 != 0) {
                KeyOnChannels20_21();
            }
            break;

        case 0xA6:
            SetReleaseRateLow_22_23();
            g_CurSfxId22_23 = 0;
            break;

        case SET_RELEASE_RATE_LOW_22_23:
            if (g_CurSfxId22_23 != 0) {
                SetReleaseRateLow_22_23();
            }
            break;

        case SET_KEY_ON_22_23:
            if (g_CurSfxId22_23 != 0) {
                KeyOnChannels22_23();
            }
            break;

        case SET_VOLUME_22_23:
            SetVolume22_23();
            break;

        case SET_UNK_10:
            AddCdSoundCommand(CD_SOUND_COMMAND_12);
            break;

        case SET_XA_PLAYBACK:
            AddCdSoundCommand(CD_SOUND_START_XA_PLAYBACK);
            break;

        case SET_UNK_12:
            AddCdSoundCommand(CD_SOUND_COMMAND_16);
            break;

        case SET_UNK_0B:
            AddCdSoundCommand(CD_SOUND_COMMAND_FADE_OUT_2);
#if TARGET == TARGET_PSP
            func_psp_0892A620(0, false);
            func_psp_0892A620(1, false);
#endif
            StopSeq();
            SetReleaseRate2();
            break;

        case SET_UNK_0C:
            AddCdSoundCommand(CD_SOUND_COMMAND_FADE_OUT_2);
#if TARGET == TARGET_PSP
            func_psp_0892A620(0, false);
            func_psp_0892A620(1, false);
#endif
            StopSeq();
            SoundWait();
            SetReleaseRate2();
            break;

        case 0x5A:
            EnableCdReverb(1);
            break;

        case 0x5B:
            EnableCdReverb(0);
            break;

        case 0x5C:
            SetReverbDepth(8);
            break;

        case 0x5D:
            SetReverbDepth(0x10);
            break;

        case 0x5E:
            SetReverbDepth(0x18);
            break;

        case 0x5F:
            SetReverbDepth(0x20);
            break;

        case 0x60:
            SetReverbDepth(0x28);
            break;

        case 0x61:
            SetReverbDepth(0x30);
            break;

        case 0x62:
            SetReverbDepth(0x38);
            break;

        case 0x63:
            SetReverbDepth(0x40);
            break;

        case 0x64:
            SetReverbDepth(0x48);
            break;

        case 0x65:
            SetReverbDepth(0x50);
            break;

        case 0x66:
            SetReverbDepth(0x58);
            break;

        case 0x67:
            SetReverbDepth(0x60);
            break;

        case 0x68:
            SetReverbDepth(0x68);
            break;

        case 0x69:
            SetReverbDepth(0x70);
            break;

        case 0x6A:
            SetReverbDepth(0x78);
            break;

        case 0x6B:
            SetReverbDepth(0x7F);
            break;
        }
    }
}

void ExecCdSoundCommands(void) {
    if (g_CdSoundCommandQueuePos == 0) {
        return;
    }
    switch (g_CdSoundCommandQueue[0]) {
    case 0:
        AdvanceCdSoundCommandQueue();
        break;

    case CD_SOUND_COMMAND_FADE_OUT_2:
        CdFadeOut2();
        break;
    case CD_SOUND_COMMAND_FADE_OUT_1:
        CdFadeOut1();
        break;

    case CD_SOUND_COMMAND_START_XA:
        CdSoundCommand4();
        break;

    case CD_SOUND_COMMAND_6:
        CdSoundCommand6();
        break;

    case CD_SOUND_COMMAND_8:
        CdSoundCommand8();
        break;

    case CD_SOUND_COMMAND_10:
        CdSoundCommand10();
        break;

    case CD_SOUND_COMMAND_12:
        CdSoundCommand12();
        break;

    case CD_SOUND_START_XA_PLAYBACK:
        CdSoundStartXaPlayback();
        break;

    case CD_SOUND_COMMAND_16:
        g_CdSoundCommand16 = 0;
        AdvanceCdSoundCommandQueue();
        break;
    }
}

void PlaySfxScript(
    s16 arg0, s32 channel_group, bool do_key_off, u16 volume, s16 distance) {
    u16 calcVolume;
    s16 progId;

    if (do_key_off) {
        // do key off for 4 consecutive channels
        // channel_group 0 -> 0,1,2,3 etc.
        g_KeyOffChannels |=
            (1 << (channel_group * 4 + 0)) + (1 << (channel_group * 4 + 1)) +
            (1 << (channel_group * 4 + 2)) + (1 << (channel_group * 4 + 3));
    }

    if (volume == 0xFFFF) {
        g_SfxScriptVolume[channel_group] =
            (g_SfxVolumeMultiplier * g_SfxData[arg0].volume) >> 7;
#ifdef PLATFORM_PSYZ
        g_SfxScriptDistance[channel_group] = distance;
#else
        g_SfxScriptDistance[channel_group] = 0;
#endif
    } else {
        calcVolume = (g_SfxVolumeMultiplier * g_SfxData[arg0].volume) >> 7;
        g_SfxScriptVolume[channel_group] = (calcVolume * volume) >> 7;
        g_SfxScriptDistance[channel_group] = distance;
    }
    g_CurrentSfxScriptSfxId[channel_group] = arg0;
    g_SfxScriptMode[channel_group] = g_SfxData[arg0].mode;
    progId = g_SfxData[arg0].prog + 1;
    g_CurrentSfxScript[channel_group] = g_SfxScripts[progId];
    g_SfxScriptTimer[channel_group] = 0;
    g_CurrentSfxScriptSfxId2[channel_group] = arg0;
    g_SfxScriptUnk6[channel_group] = g_SfxData[arg0].unk6;
}

// channel group is 0-3 so play on one of these pairs:
// (12,13),(14,15),(16,17),(18,19)
void KeyOn12_19(
    s16 arg0, s32 channel_group, bool do_key_off, u16 volume, s16 distance) {
    if (do_key_off) {
        // do key off for two channels
        // channel_group 0 -> 12, 13 etc.
        g_KeyOffChannels |= (1 << ((channel_group + 6) * 2)) +
                            (1 << (((channel_group + 6) * 2) + 1));
    }
    func_80132A04(
        (channel_group * 2) + 12, g_SfxData[arg0].vabid, g_SfxData[arg0].prog,
        g_SfxData[arg0].tone, g_SfxData[arg0].note, volume,
        distance SFX_METER_ID(arg0));
    g_CurrentSfxId12_19[channel_group] = arg0;
    D_8013AED4[channel_group] = g_SfxData[arg0].unk6;
}

void func_8013572C(s16 arg0, u16 volume, s16 distance) {
    s32 i;

    if (!arg0) {
        return;
    }
#ifdef USE_PLAYER_MARIA
    if (SfxLog()) {
        fprintf(stderr, "[sfx] id %03X vab %d mode %d\n", arg0 + SFX_START,
                g_SfxData[arg0].vabid, g_SfxData[arg0].mode);
    }
#endif
    if (g_SfxData[arg0].vabid == 9) {
        if (!g_SeqIsPlaying) {
            for (i = 0; i < 3; i++) {
                if (arg0 == g_CurrentSfxScriptSfxId2[i]) {
                    PlaySfxScript(arg0, i, true, volume, distance);
                    return;
                }
            }
            for (i = 0; i < 3; i++) {
                if (g_CurrentSfxScriptSfxId2[i] == 0) {
                    PlaySfxScript(arg0, i, false, volume, distance);
                    return;
                }
            }
            for (i = 0; i < 3; i++) {
                if (g_SfxData[arg0].unk6 > g_SfxScriptUnk6[i]) {
                    PlaySfxScript(arg0, i, true, volume, distance);
                    return;
                }
            }
            for (i = 0; i < 3; i++) {
                if (g_SfxData[arg0].unk6 == g_SfxScriptUnk6[i]) {
                    PlaySfxScript(arg0, i, true, volume, distance);
                    return;
                }
            }
            return;
        }
        if (g_SfxData[arg0].unk6 >= g_SfxScriptUnk6[3]) {
            PlaySfxScript(arg0, 3, true, volume, distance);
        }
    } else {
        switch (g_SfxData[arg0].mode) {
        case SFX_MODE_CHANNELS_22_23:
            g_CurSfxId22_23 = arg0;
            if (volume == 0xFFFF) {
                g_CurSfxVol22_23 = 0x7F;
            } else {
                g_CurSfxVol22_23 = volume;
            }
            g_CurSfxDistance22_23 = distance;
            KeyOnChannels22_23();
            break;

        case SFX_MODE_CHANNELS_20_21:
            g_CurSfxId20_21 = arg0;
            if (volume == 0xFFFF) {
                g_CurSfxVol20_21 = 0x7F;
            } else {
                g_CurSfxVol20_21 = volume;
            }
            g_CurSfxDistance20_21 = distance;
            KeyOnChannels20_21();
            break;

        case SFX_MODE_RELEASE_22_23:
            SetReleaseRateLow_22_23();
            g_CurSfxId22_23 = 0;
            break;

        case SFX_MODE_CHANNELS_12_19:
            g_CurSfxVol12_19 =
                (g_SfxVolumeMultiplier * g_SfxData[arg0].volume) >> 7;
            if (volume == 0xFFFF) {
#ifdef PLATFORM_PSYZ
                g_CurSfxDistance12_19 = distance;
#else
                g_CurSfxDistance12_19 = 0;
#endif
            } else {
                g_CurSfxVol12_19 = (g_CurSfxVol12_19 * volume) >> 7;
                g_CurSfxDistance12_19 = distance;
            }
            if (!g_SeqIsPlaying) {
                for (i = 0; i < 4; i++) {
                    if (arg0 == g_CurrentSfxId12_19[i]) {
                        KeyOn12_19(arg0, i, true, g_CurSfxVol12_19,
                                   g_CurSfxDistance12_19);
                        return;
                    }
                }
                for (i = 0; i < 4; i++) {
                    if (g_CurrentSfxId12_19[i] == 0) {
                        KeyOn12_19(arg0, i, false, g_CurSfxVol12_19,
                                   g_CurSfxDistance12_19);
                        return;
                    }
                }
                for (i = 0; i < 4; i++) {
                    if (g_SfxData[arg0].unk6 > D_8013AED4[i]) {
                        KeyOn12_19(arg0, i, true, g_CurSfxVol12_19,
                                   g_CurSfxDistance12_19);
                        return;
                    }
                }
                for (i = 0; i < 3; i++) {
                    if (g_SfxData[arg0].unk6 == D_8013AED4[i]) {
                        KeyOn12_19(arg0, i, true, g_CurSfxVol12_19,
                                   g_CurSfxDistance12_19);
                        return;
                    }
                }
                return;
            }
            if (g_CurrentSfxId12_19[3] == 0) {
                KeyOn12_19(
                    arg0, 3, false, g_CurSfxVol12_19, g_CurSfxDistance12_19);
            } else if (g_SfxData[arg0].unk6 >= D_8013AED4[3]) {
                KeyOn12_19(
                    arg0, 3, true, g_CurSfxVol12_19, g_CurSfxDistance12_19);
            }
            break;
        }
    }
}

s16 IncrementRingBufferPos(s16 sfxBufPos) {
    if (++sfxBufPos == MAX_SND_COUNT) {
        sfxBufPos = 0;
    }

    return sfxBufPos;
}

void ExecSfx(void) {
    s16 sndId;
    s16 sfxBufPos;
    bool isFound;

    if (g_sfxRingBufferWritePos == g_SfxRingBufferReadPos) {
        return;
    }
    while (g_SfxRingBufferReadPos != g_sfxRingBufferWritePos) {
        sndId = g_SfxRingBuffer[g_SfxRingBufferReadPos].sndId;
        g_SfxRingBuffer[g_SfxRingBufferReadPos].sndId = 0;
        sfxBufPos = IncrementRingBufferPos(g_SfxRingBufferReadPos);
        isFound = false;
        while (sfxBufPos != g_sfxRingBufferWritePos) {
            if (sndId == g_SfxRingBuffer[sfxBufPos].sndId) {
                isFound = true;
                break;
            }
            sfxBufPos = IncrementRingBufferPos(sfxBufPos);
        }
        if (!isFound) {
#ifdef PLATFORM_PSYZ
            s16 pan = g_SfxStrongPan[g_SfxRingBufferReadPos];
            if (!pan) {
                pan = g_SfxRingBuffer[g_SfxRingBufferReadPos].sndPan;
            }
            func_8013572C(
                sndId, g_SfxRingBuffer[g_SfxRingBufferReadPos].sndVol, pan);
#else
            func_8013572C(sndId, g_SfxRingBuffer[g_SfxRingBufferReadPos].sndVol,
                          g_SfxRingBuffer[g_SfxRingBufferReadPos].sndPan);
#endif
        }
        g_SfxRingBufferReadPos = IncrementRingBufferPos(g_SfxRingBufferReadPos);
    }
}

void func_80135D8C(void) {
    s32 i;

    s16 vab;
    s16 prog;
    s16 tone;
    s16 note;
    s16 volume;
    s16 distance;

    if (g_SeqIsPlaying == 0) {
        for (i = 0; i < 3; i++) {
            if (!g_CurrentSfxScriptSfxId[i]) {
                continue;
            }
            if (g_SfxScriptTimer[i] == 0) {
                vab = *g_CurrentSfxScript[i]++;
                if (vab == -1) {
                    g_CurrentSfxScriptSfxId[i] = 0;
                } else {
                    prog = *g_CurrentSfxScript[i]++;
                    note = *g_CurrentSfxScript[i]++;
                    tone = *g_CurrentSfxScript[i]++;
                    volume = *g_CurrentSfxScript[i]++;
                    volume = (g_SfxScriptVolume[i] * volume) >> 7;
                    g_SfxScriptTimer[i] = *g_CurrentSfxScript[i]++;
                    distance = g_SfxScriptDistance[i];
                    func_80132A04(
                        i + 30, vab, prog, tone, note, volume,
                        distance SFX_METER_ID(g_CurrentSfxScriptSfxId[i]));
                }
            } else {
                g_SfxScriptTimer[i]--;
            }
        }
    } else {
        if (g_CurrentSfxScriptSfxId[3] != 0) {
            if (g_SfxScriptTimer[3] == 0) {
                vab = *g_CurrentSfxScript[3]++;
                if (vab == -1) {
                    g_CurrentSfxScriptSfxId[3] = 0;
                } else {
                    prog = *g_CurrentSfxScript[3]++;
                    note = *g_CurrentSfxScript[3]++;
                    tone = *g_CurrentSfxScript[3]++;
                    volume = *g_CurrentSfxScript[3]++;
                    volume = (g_SfxScriptVolume[3] * volume) >> 7;
                    g_SfxScriptTimer[3] = *g_CurrentSfxScript[3]++;
                    distance = g_SfxScriptDistance[3];
                    func_80132A04(
                        33, vab, prog, tone, note, volume,
                        distance SFX_METER_ID(g_CurrentSfxScriptSfxId[3]));
                }
            } else {
                g_SfxScriptTimer[3]--;
            }
        }
    }
}

void func_80136010(void) {
    s32 i;
    s8 sum;

    SpuGetAllKeysStatus(g_KeyStatus);
    if (g_SeqIsPlaying == 0) {
        for (i = 0; i < 4; i++) {
            sum = g_KeyStatus[i * 2 + 12] + g_KeyStatus[i * 2 + 13];
            if (sum == 0) {
                g_CurrentSfxId12_19[i] = 0;
                D_8013AED4[i] = 0;
            }
        }
    } else {
        sum = g_KeyStatus[18] + g_KeyStatus[19];
        if (sum == 0) {
            g_CurrentSfxId12_19[3] = 0;
            D_8013AED4[3] = 0;
        }
    }
    if (g_SeqIsPlaying == 0) {
        for (i = 0; i < 3; i++) {
            if (g_CurrentSfxScriptSfxId[i] == 0) {
                sum = g_KeyStatus[i * 4 + 0] + g_KeyStatus[i * 4 + 1] +
                      g_KeyStatus[i * 4 + 2] + g_KeyStatus[i * 4 + 3];
                if (sum == 0) {
                    g_CurrentSfxScriptSfxId2[i] = 0;
                    g_SfxScriptUnk6[i] = 0;
                }
            }
        }
        return;
    }
    if (g_CurrentSfxScriptSfxId[3] == 0) {
        sum = g_KeyStatus[14] + g_KeyStatus[15] + g_KeyStatus[16] +
              g_KeyStatus[17];
        if (sum == 0) {
            g_CurrentSfxScriptSfxId2[3] = 0;
            g_SfxScriptUnk6[3] = 0;
        }
    }
}

void func_801361F8(void) {
    if (g_SoundInitialized != 0) {
        func_80136010();
        ExecSfx();
        func_80135D8C();
        ExecSoundCommands();
#ifdef PLATFORM_PSYZ
        if (IsChimeSeq(g_SeqPlayingId) &&
            (g_StageId != (g_SeqPlayingId == (MU_SEQ_LIBRARIAN & 0xFF)
                               ? STAGE_LIB
                               : STAGE_DAI) ||
             !ChimeUpdate())) {
            StopSeq();
        }
#endif
        func_80133FCC();
        ExecCdSoundCommands();
        SpuSetKey(SPU_OFF, g_KeyOffChannels);
        g_KeyOffChannels = 0;
        func_80131FCC();

#ifdef USE_SATURN_MARIA
        Music_UpdateMariaVolume();
#endif
#ifdef PLATFORM_PSYZ
        Music_LogLoop();
        Music_DuckLibrarian(g_PlayingXaBgmId && D_80139014 == 2, g_volumeL);
#endif

        if (g_MuteCd) {
            SetCdVolume(0, 0, 0);
        } else {
            SetCdVolume(0, g_CdVolume, g_CdVolume);
        }
    }
}

void nullsub_10(void) {}
