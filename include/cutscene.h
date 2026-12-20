#ifndef CUTSCENE_H
#define CUTSCENE_H
#include "version.h"

typedef enum {
    CSOP_END_CUTSCENE,
    CSOP_LINE_BREAK,
    CSOP_SET_SPEED,
    CSOP_SET_WAIT,
    CSOP_HIDE_DIALOG,
    CSOP_SET_PORTRAIT,
    CSOP_NEXT_DIALOG,
    CSOP_SET_POS,
    CSOP_CLOSE_DIALOG,
    CSOP_PLAY_SOUND,
    CSOP_WAIT_FOR_SOUND,
    CSOP_SCRIPT_UNKNOWN_11,
    CSOP_SET_EVENTS,
    CSOP_SCRIPT_UNKNOWN_13,
    CSOP_SCRIPT_SWITCH,
    CSOP_SCRIPT_UNKNOWN_15,
    CSOP_WAIT_FOR_FLAG,
    CSOP_SET_FLAG,
    CSOP_STOP_EVENTS,
    CSOP_LOAD_PORTRAIT,
    CSOP_SCRIPT_UNKNOWN_20,
    CSOP_SCRIPT_UNKNOWN_21,
    CSOP_SCRIPT_UNKNOWN_22,
    CSOP_SCRIPT_UNKNOWN_23,
    CSOP_WAIT_FOR_FLAG_RESET,
} CutsceneOpcode;

typedef enum {
    CSOP_END_CREDITS,
    CSOP_SUBTEXT,
    CSOP_ENTRY,
    CSOP_SECTION,
} CreditOpcode;

enum ActorNameIndices {
    NAME_IDX_RICHTER,
    NAME_IDX_DRACULA,
    NAME_IDX_DEATH,
    NAME_IDX_ALUCARD,
    NAME_IDX_MARIA,
    NAME_IDX_LIBRARIAN,
    NAME_IDX_LISA,
    NAME_IDX_SUCCUBUS,
    NAME_IDX_FERRYMAN,
    NAME_IDX_SHAFT,
};

#define NAME_IDX_PAD 0

#define CUTSCENE_FLAG_NONE 0

#ifdef PLATFORM_PSYZ
void Cutscene_ClearTextRow(RECT* rect);
// 1 while a voice line plays: CSOP_NEXT_DIALOG waits (src/dra/sound.c).
// Then the next box comes from the script table of the voice set selected
// now (Lang_NextBox, src/pc/cutscene_pc.c).
bool Cutscene_VoiceBusy(void);
bool Cutscene_BoxAdvancing(void);
u8* Lang_NextBox(u8* p);
#define CS_VOICE_WAIT()                                                        \
    if (!Cutscene_BoxAdvancing() && Cutscene_VoiceBusy()) {                    \
        g_Dialogue.scriptCur--;                                                \
        return;                                                                \
    }                                                                          \
    g_Dialogue.scriptCur = Lang_NextBox(g_Dialogue.scriptCur);
u8* CutsceneAddrToPc(u32 psxAddr);
// Tracks the dialogue for the Start fast-forward (src/pc/voice.c); it no
// longer skips. It takes scriptCur, not &g_Dialogue: NO4 has a Dialogue3
// (scriptCur is at 0x00 in every Dialogue type).
#define CS_TRY_SKIP(self, skipping)                                            \
    do {                                                                       \
        if (Cutscene_TrySkip(self, g_Dialogue.scriptCur, skipping)) {          \
            (skipping) = true;                                                 \
        }                                                                      \
    } while (0)
// B reveals the text of the current box, then advances it.
void Cutscene_Fast(u8* timer, u8** script);
bool Cutscene_RevealMore(const u8* script);
#define CS_REVEAL_LOOP dialogue_text:
#define CS_REVEAL_MORE()                                                       \
    do {                                                                       \
        if (Cutscene_RevealMore(g_Dialogue.scriptCur)) {                       \
            goto dialogue_text;                                                \
        }                                                                      \
    } while (0)
#define CS_FF()                                                                \
    Cutscene_Fast(&g_Dialogue.nextCharTimer, (u8**)&g_Dialogue.scriptCur)
#define CS_NEXT(ptr) (u16*)CutsceneAddrToPc(ptr)
#define CS_PTR(ptr) CutsceneAddrToPc((u32)(uintptr_t)(ptr) + 0x100000)
// The wait after a char and a SET_WAIT inside the text: shorter while a
// voice line plays, so the box ends with the line (src/pc/voice.c).
u8 Cutscene_CharTimer(u8 n, const u8* p);
u8 Cutscene_WaitTimer(u8** p, u8 n);
#define CS_CHAR_TIMER(n) Cutscene_CharTimer(n, (const u8*)g_Dialogue.scriptCur)
#define CS_WAIT_TIMER()                                                        \
    Cutscene_WaitTimer((u8**)&g_Dialogue.scriptCur, g_Dialogue.unk17)
// The text line sprite: 200 px wide (24 cells after the 8 px lead), and
// moved left by Lang_DialogueTextShift (src/pc/lang.c).
s32 Lang_DialogueTextShift(void);
#define CS_TEXT_X(x) ((x) - Lang_DialogueTextShift())
#define CS_LINE_W 200
#elif TARGET == TARGET_PSP
#define CS_NEXT(ptr) (u8*)(ptr)
#define CS_PTR(ptr) (u8*)(ptr)
#else
#define CS_NEXT(ptr) (u16*)(ptr)
#define CS_PTR(ptr) ((u8*)ptr + 0x100000)
#endif
#ifndef CS_VOICE_WAIT
#define CS_VOICE_WAIT()
#endif
#ifndef CS_TRY_SKIP
#define CS_TRY_SKIP(self, skipping) ((void)0)
#endif
#ifndef CS_FF
#define CS_REVEAL_LOOP
#define CS_REVEAL_MORE() ((void)0)
#define CS_FF()
#endif
#ifndef CS_CHAR_TIMER
#define CS_CHAR_TIMER(n) (n)
#define CS_WAIT_TIMER() *g_Dialogue.scriptCur++
#define CS_TEXT_X(x) (x)
#define CS_LINE_W 192
#endif

#define script_half(x) (((x) & 0xFF0) >> 4), ((x) & 0xFF)
#define script_word(x) (x & 0xFF000) >> 12, (x & 0xFF00) >> 8, script_half(x)
#define SCRIPT_CASE(x) script_word(x)

#define END_CUTSCENE() CSOP_END_CUTSCENE
#define LINE_BREAK() CSOP_LINE_BREAK
#define SET_SPEED(x) CSOP_SET_SPEED, x
#define SET_WAIT(x) CSOP_SET_WAIT, x
#define HIDE_DIALOG() CSOP_HIDE_DIALOG
#define SET_PORTRAIT(clut, side) CSOP_SET_PORTRAIT, clut, side
#define NEXT_DIALOG() CSOP_NEXT_DIALOG
#define SET_POS(x, y) CSOP_SET_POS, x, y
#define CLOSE_DIALOG() CSOP_CLOSE_DIALOG
#define PLAY_SOUND(id) CSOP_PLAY_SOUND, script_half(id)
#define WAIT_FOR_SOUND() CSOP_WAIT_FOR_SOUND
#define SCRIPT_UNKNOWN_11() CSOP_SCRIPT_UNKNOWN_11
#define SET_EVENTS(x) CSOP_SET_EVENTS, script_word(x)
#define SCRIPT_SWITCH(x) CSOP_SCRIPT_SWITCH, script_word(x)
#define SCRIPT_UNKNOWN_15(x) CSOP_SCRIPT_UNKNOWN_15, script_word(x)
#define WAIT_FOR_FLAG(x) CSOP_WAIT_FOR_FLAG, x
#define SET_FLAG(x) CSOP_SET_FLAG, x
#define STOP_EVENTS() CSOP_STOP_EVENTS
#define LOAD_PORTRAIT(addr, id) CSOP_LOAD_PORTRAIT, script_word(addr), id
#define SCRIPT_UNKNOWN_20(x) CSOP_SCRIPT_UNKNOWN_20, script_half(x)
#define SCRIPT_UNKNOWN_21() CSOP_SCRIPT_UNKNOWN_21
#define SCRIPT_UNKNOWN_23() CSOP_SCRIPT_UNKNOWN_23
#define WAIT_FOR_FLAG_RESET(x) CSOP_WAIT_FOR_FLAG_RESET, x
#if VERSION < VER_USPROTO || TARGET == TARGET_PSP
#define CS_LINE_SPACING 16
#define CS_LINE_MAX 3
#else
#define CS_LINE_SPACING 12
#define CS_LINE_MAX 4
#endif
#define ASCII_SPACE 32

#define script_timer(x) (((x) & 0xFF00) >> 8), ((x) & 0xFF)
#define script_pos(x) (((x) & 0xFF0) >> 4), ((x) & 0xFF)

typedef enum {
    CSEV_SPAWN,
    CSEV_DESTROY,
    CSEV_WAIT_FOR_FLAG,
    CSEV_SET_FLAG,
} CutsceneEventOpcode;

#define EVENT_AT(timer) script_timer(timer)
#define EVENT_SPAWN_ENTITY(slot, id, x, y)                                     \
    CSEV_SPAWN, slot, id, script_pos(x), script_pos(y)
#define EVENT_DESTROY_ENTITY(slot) CSEV_DESTROY, slot
#define EVENT_WAIT_FLAG(flag) CSEV_WAIT_FOR_FLAG, flag
#define EVENT_SET_FLAG(flag) CSEV_SET_FLAG, flag
#define EVENT_END() 0xFF, 0xFF

#define END_CREDITS() CSOP_END_CREDITS
#define CREDITS_SUBTEXT(x) CSOP_SUBTEXT, x
#define CREDITS_ENTRY(x) CSOP_ENTRY, x
#define CREDITS_SECTION(x) CSOP_SECTION, x

// JP 1.0 dialogue code: text is 16px tall max
// SEL kept it in every JP release.
#if VERSION <= VER_JP10 || (defined(STAGE_IS_SEL) && REGION == REGION_JP)
#define CUTSCENE_EARLY_VER 1
#else
#define CUTSCENE_EARLY_VER 0
#endif

typedef struct {
    /* 0x00 */ u8* scriptCur;         // ptr to dialogue next character
    /* 0x04 */ s16 startX;            // starting x coord
    /* 0x06 */ s16 nextLineY;         // next line y coord
    /* 0x08 */ s16 startY;            // starting y coord
    /* 0x0A */ s16 nextCharX;         // next char x coord
    /* 0x0C */ s16 nextLineX;         // next line x coord
    /* 0x0E */ s16 nextCharY;         // next char y coord
    /* 0x10 */ s16 portraitAnimTimer; // portrait animation timer
    /* 0x12 */ u16 unk12;             // unknown
    /* 0x14 */ u16 clutIndex;         // CLUT index
    /* 0x16 */ u8 nextCharTimer;      // timer to next character
    /* 0x17 */ u8 unk17;              // unknown
// Of course, offsets beyond here won't be right in ST0_WEIRD_DIALOGUE.
#if VERSION < VER_USPROTO || TARGET == TARGET_PSP || CUTSCENE_EARLY_VER
    /* 0x18 */ Primitive* prim[4]; // one per text line
#else
    /* 0x18 */ Primitive* prim[5]; // one per text line
#endif
    /* 0x2C */ Primitive* primPortrait;
    /* 0x30 */ s32 primIndex[3]; // primIndices: unk, actorName, unk
    /* 0x3C */ u16 hasEvents;
    /* 0x3E */ u16 timer;    // global timer
    /* 0x40 */ u8* eventCur; // ptr into the event timeline
} Dialogue;                  // size = 0x44

#ifdef VERSION_PC
bool Cutscene_TrySkip(Entity* self, const u8* script, bool skipping);
u8* Lang_CreditsScript(u8* stock);
u16* Lang_CreditsGlyph(u8 ch);
#endif

// no4/cutscene
typedef struct {
    /* 0x00 */ u8* scriptCur;         // ptr to dialogue next character
    /* 0x04 */ s16 nextCharX;         // starting x coord
    /* 0x06 */ s16 nextCharY;         // next char y coord
    /* 0x08 */ s16 portraitAnimTimer; // portrait animation timer
    /* 0x0A */ u8 nextCharTimer;
    /* 0x0B */ u8 unk17;
    // Of course, offsets beyond here won't be right on PSP
#if TARGET == TARGET_PSP
    /* 0x0C */ Primitive* prim[4]; // one per text line
    /* 0x1C */ Primitive* primPortrait;
    /* 0x20 */ s32 nextLineX;
#elif defined(PLATFORM_PSYZ)
    // a 4th line, as on PSP: the PSP EN and JP texts have 4-line ferryman
    // boxes, and a 4th line on prim[3] of the PS1 layout is the portrait
    Primitive* prim[4]; // one per text line
    Primitive* primPortrait;
#else
    /* 0x0C */ Primitive* prim[3]; // one per text line
    /* 0x18 */ Primitive* primPortrait;
#endif
    /* 0x1C */ s32 primIndex[3]; // primIndices: unk, actorName, unk
    /* 0x30 */ s16 startX;
    /* 0x32 */ s16 nextLineY;
    /* 0x34 */ s16 startY;
    /* 0x36 */ u16 clutIndex;
    /* 0x38 */ u16 unk12;
    /* 0x3A */ s16 : 16;
    /* 0x3C */ u16 hasEvents;
} Dialogue3; // size = 0x28

// sel_psp/cutscene.c
typedef struct {
    /* 0x00 */ u8* scriptCur;         // ptr to dialogue next character
    /* 0x04 */ s16 startX;            // starting x coord
    /* 0x06 */ s16 nextLineY;         // next line y coord
    /* 0x08 */ s16 startY;            // starting y coord
    /* 0x0A */ s16 nextCharX;         // next char x coord
    /* 0x0C */ s16 nextLineX;         // next line x coord
    /* 0x0E */ u16 nextCharY;         // next char y coord
    /* 0x10 */ u16 portraitAnimTimer; // portrait animation timer
    /* 0x12 */ u16 unk12;             // unknown
    /* 0x14 */ u16 clutIndex;         // CLUT index
    /* 0x16 */ u16 nextCharTimer;     // timer to next character
    /* 0x18 */ Primitive* prim;       // for dialogue graphics rendering
    /* 0x1C */ s32 primIndex;         // primIndex: unk
} Dialogue4;                          // size = 0x20

#endif // CUTSCENE_H
