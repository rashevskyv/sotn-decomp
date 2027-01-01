// SPDX-License-Identifier: AGPL-3.0-or-later
// Easy spells: a held button (easy_spells_button, default Pocket) and a second
// button cast a spell; held + mist uses the Pocket item. A combo whose second
// button is the held one takes the Pocket button instead. A held button other
// than Pocket does its own action on release, if no combo used the hold. With
// the setting off the held button is Pocket: alone it uses the item, on
// release, and Pocket + mist does too.
// All bits of g_Player.pad* are logical (D_800ACE00): SQUARE right hand,
// CIRCLE left hand, CROSS jump, TRIANGLE backdash, R2 wolf, L1 mist, R1 bat,
// L2 Pocket.
#include "../dra/dra.h"
#include "../dra/dra_bss.h"
#include "ini_keys.h"
#include "pc.h"
#include "rewind.h"
#include "simple_spells.h"

extern int g_QuickEnabled; // src/pc/quick_item.c
extern s32 g_WingSmashButtonCounter, g_WingSmashButtonTimer;
int CastSpell(SpellIds spellId);
void PerformHellfire(void);
void PerformDarkMetamorphosis(void);
void PerformSoulSteal(void);
void PerformSummonSpirit(void);
void PerformTetraSpirit(void);
void PerformSwordBrothers(void);
void func_8010E7AC(void); // src/dra/6E42C.c: fall

int g_EasySpells = INI_DEFAULT_easy_spells;
int g_EasyButton = INI_DEFAULT_easy_spells_button; // index of actions[]
SimpleSpells g_Simple;

// the logical bits in the order of g_Settings.buttonConfig (D_800ACE00)
static const u16 actions[] = {PAD_SQUARE, PAD_CIRCLE, PAD_CROSS, PAD_TRIANGLE,
                              PAD_R2,     PAD_L1,     PAD_R1,    PAD_L2};
#define ALL_ACTIONS                                                           \
    (PAD_SQUARE | PAD_CIRCLE | PAD_CROSS | PAD_TRIANGLE | PAD_R2 | PAD_L1 |   \
     PAD_R1 | PAD_L2)
#define ITEM_BUTTON PAD_L1

// the second button of each spell, by SpellIds. Wolf Charge and Wing Smash
// (in the beast forms) take the right hand
static const u16 second[] = {PAD_TRIANGLE, PAD_SQUARE, PAD_R1,     PAD_R2,
                             PAD_SQUARE,   PAD_CIRCLE, PAD_SQUARE, PAD_CROSS};

static u16 Held(void) {
    return g_EasySpells ? actions[g_EasyButton & 7] : PAD_L2;
}

// a second button as it is pressed: the held one cannot be, Pocket takes over
static u16 Second(u16 button) { return button == Held() ? PAD_L2 : button; }

// Takes the buttons of own that go down while mod is held away from the game,
// until they are let go. Returns every new press of this frame.
static u16 Filter(bool sim, u16 mod, u16 own, u16* hit) {
    u16 raw = g_Player.padPressed;
    u16 tap;

    *hit = 0;
    if (g_Timer != g_Simple.frame + 1) { // a menu, the map, a load
        g_Simple.prev = 0xFFFF; // what is down now is no new press
        g_Simple.armed = 0;
    }
    g_Simple.frame = g_Timer;
    if (sim || g_DemoMode != Demo_None || g_DebugPlayer) {
        g_Simple.prev = 0xFFFF;
        g_Simple.armed = 0; // what is hidden stays so until let go
        return 0;
    }
    tap = raw & ~g_Simple.prev;
    g_Simple.prev = raw;
    if (raw & mod) {
        *hit = tap & own;
    }
    // padHeld is the masked padPressed of the last frame: a held button that
    // was let through again would look like a new press
    g_Simple.hidden = (g_Simple.hidden & raw) | *hit;
    g_Player.padPressed &= ~g_Simple.hidden;
    g_Player.padTapped &= ~g_Simple.hidden;
    return tap;
}

// where a tap may change the game
static bool CanAct(void) {
    return g_PlayableCharacter == PLAYER_ALUCARD && g_StageId != STAGE_ST0 &&
           g_GameState == Game_Play && g_GameStep == Play_Default &&
           g_GameEngineStep == Engine_Normal && g_DemoMode == Demo_None &&
           !g_CutsceneHasControl && !g_IsMoviePlaying && !g_Player.demo_timer &&
           g_PauseAllowed &&
           !g_DebugPlayer && !PortMenu_IsOpen() &&
           !(g_Player.status & (PLAYER_STATUS_DEAD | PLAYER_STATUS_UNK10000));
}

// where Alucard can cast: on his feet, or in a jump or a fall with no attack
// running. Not in a dive kick, and not in a gravity jump: its ceiling crunch
// leaves him turned over
static bool SpellStep(void) {
    switch (PLAYER.step) {
    case Player_Stand:
    case Player_Walk:
    case Player_Crouch:
        return true;
    case Player_Fall:
        return !g_Player.unk46;
    case Player_Jump:
        return !g_Player.unk46 && PLAYER.step_s <= 1;
    }
    return false;
}

// Summon Spirit ends in a crouch pose: not in a jump or a fall. The ground flag
// catches the frame he leaves a floor, before the step turns into a fall.
static bool AirRefused(int spell) {
    return spell == SPELL_SUMMON_SPIRIT &&
           (PLAYER.step == Player_Jump || PLAYER.step == Player_Fall ||
            !(g_Player.vram_flag & TOUCHING_GROUND));
}

// what CastSpell() and SimpleSpells_Cast() would refuse, with the reason
int SimpleSpells_Castable(int spell) {
    if ((unsigned)spell >= LEN(second)) {
        return CAST_NOT_NOW;
    }
    if (!(g_Status.spellsLearnt & (1 << spell))) {
        return CAST_NOT_LEARNED;
    }
    if (!CanAct() ||
        (g_Player.status & (PLAYER_STATUS_UNK8 | PLAYER_STATUS_AXEARMOR))) {
        return CAST_NOT_NOW;
    }
    if (spell == SPELL_WING_SMASH) {
        if (PLAYER.step != Player_MorphBat) {
            return CAST_AS_BAT;
        }
    } else if (spell == SPELL_WOLF_CHARGE) {
        if (PLAYER.step != Player_MorphWolf) {
            return CAST_AS_WOLF;
        }
    } else if (!SpellStep()) {
        return PLAYER.step == Player_MorphBat ||
                       PLAYER.step == Player_MorphMist ||
                       PLAYER.step == Player_MorphWolf
                   ? CAST_OWN_FORM
                   : CAST_NOT_NOW;
    } else if (AirRefused(spell)) {
        return CAST_NOT_NOW;
    }
    if (g_Status.mp < g_SpellDefs[spell].mpUsage) {
        return CAST_NO_MP;
    }
    if (spell == SPELL_WING_SMASH) {
        return PLAYER.step_s == 0 || PLAYER.step_s == 3 ||
                       (g_Player.padPressed & PAD_CROSS)
                   ? CAST_NOT_NOW
                   : CAST_OK;
    }
    if (spell == SPELL_WOLF_CHARGE) {
        return (g_Player.vram_flag & TOUCHING_GROUND) && PLAYER.step_s >= 1 &&
                       PLAYER.step_s <= 3 && IsRelicActive(RELIC_SKILL_OF_WOLF)
                   ? CAST_OK
                   : CAST_NOT_NOW;
    }
    if ((g_Player.unk46 & 0x8000) ||
        (g_Player.unk72 &&
         (spell == SPELL_DARK_METAMORPHOSIS || spell == SPELL_HELLFIRE ||
          spell == SPELL_SOUL_STEAL)) ||
        (spell == SPELL_SWORD_BROTHERS && g_Servant != FAM_ACTIVE_SWORD)) {
        return CAST_NOT_NOW;
    }
    return CAST_OK;
}

int SimpleSpells_Ask(int kind, int id) {
    int why = kind == ASK_CAST ? SimpleSpells_Castable(id)
              : CanAct()       ? CAST_OK
                               : CAST_NOT_NOW;
    if (why != CAST_OK) {
        return why;
    }
    // Rewind_NoSave() last: it makes the rewind keep a key with the request
    if (Replay_IsActive() || Rewind_NoSave()) {
        return CAST_NOT_NOW;
    }
    g_Simple.ask = kind;
    g_Simple.ask_id = id;
    g_Simple.ask_frame = g_Timer;
    return CAST_OK;
}

// the tap of the frame before; a later frame drops it
static void Tapped(bool sim) {
    const int kind = g_Simple.ask, id = g_Simple.ask_id;

    g_Simple.ask = g_Simple.use = g_Simple.tap = 0;
    if (!kind || sim || g_Timer != g_Simple.ask_frame + 1) {
        return;
    }
    if (kind == ASK_CAST) {
        if (SimpleSpells_Castable(id) == CAST_OK) {
            g_Simple.cast = Second(second[id]);
            g_Simple.tap = 1;
        }
    } else if (CanAct()) {
        if (kind == ASK_USE) {
            g_Simple.use = id; // src/dra/6FDF8.c
        } else if (QuickItem_Put(id)) {
            g_Simple.done = g_Timer;
        }
    }
}

void SimpleSpells_Pad(bool sim) {
    bool beast =
        PLAYER.step == Player_MorphBat || PLAYER.step == Player_MorphWolf;
    const u16 mod = Held();
    // a held button other than Pocket has an action of its own: it waits for
    // the release. Not while the game takes the controls away
    const bool later =
        mod != PAD_L2 && g_PauseAllowed && !g_CutsceneHasControl;
    u16 raw = g_Player.padPressed;
    u16 own = 0, tap, hit;
    u32 room = g_StageId | (u32)g_Tilemap.left << 8 | (u32)g_Tilemap.top << 16;

    if (g_EasySpells) {
        own = beast ? Second(PAD_SQUARE) : ALL_ACTIONS & ~mod;
    } else if (g_QuickEnabled) {
        own = beast ? 0 : ITEM_BUTTON;
    }
    tap = Filter(sim, mod, own, &hit);
    g_Simple.cast = hit;
    g_Simple.item = !beast && (hit & Second(ITEM_BUTTON));
    if (later && (tap & mod)) { // Filter keeps it hidden until let go
        g_Simple.hidden |= mod;
        g_Player.padPressed &= ~mod;
        g_Player.padTapped &= ~mod;
    }
    Tapped(sim);

    if (tap & mod) {
        g_Simple.armed = 1;
    }
    // what ends the hold as a use of the item, or as the button's own action;
    // L3, R3: rewind and the menus
    if ((g_EasySpells && !later) || hit || room != g_Simple.room ||
        (raw & (PAD_L3 | PAD_R3 | PAD_START | PAD_SELECT)) || PLAYER.hitParams ||
        PLAYER.step == Player_Hit || PLAYER.step == Player_Kill ||
        PLAYER.step == Player_KillWater || PLAYER.step == Player_StatusStone ||
        PLAYER.step == Player_BossGrab || !g_PauseAllowed ||
        g_CutsceneHasControl || sim) {
        g_Simple.armed = 0;
    }
    g_Simple.room = room;
    if (g_Simple.armed && !(raw & mod)) {
        g_Simple.armed = 0;
        if (later) { // one frame of the button, now
            g_Player.padPressed |= mod;
            g_Player.padTapped |= mod;
        } else {
            g_Simple.item = 1;
        }
    }
}

void SimpleSpells_Cast(void) {
    static const struct {
        u8 spell;
        u8 sold;  // bought in the Library: needs the learned bit
        u8 unk72; // refused while g_Player.unk72 is set
        void (*perform)(void);
    } spells[] = {
        {SPELL_DARK_METAMORPHOSIS, 1, 1, PerformDarkMetamorphosis},
        {SPELL_HELLFIRE, 1, 1, PerformHellfire},
        {SPELL_SUMMON_SPIRIT, 1, 0, PerformSummonSpirit},
        {SPELL_TETRA_SPIRIT, 1, 0, PerformTetraSpirit},
        {SPELL_SOUL_STEAL, 1, 1, PerformSoulSteal},
        {SPELL_SWORD_BROTHERS, 0, 0, PerformSwordBrothers},
    };
    u16 hit = g_Simple.cast;
    const bool tap = g_Simple.tap; // a tap works with easy spells off
    int i;

    g_Simple.cast = g_Simple.tap = 0;
    if (!hit || (!g_EasySpells && !tap) ||
        (g_Player.status & (PLAYER_STATUS_UNK8 | PLAYER_STATUS_AXEARMOR))) {
        return;
    }
    if (PLAYER.step == Player_MorphBat) {
        // the stock check of ControlBatForm does the rest on this frame
        if ((hit & Second(PAD_SQUARE)) && PLAYER.step_s != 3) {
            g_WingSmashButtonCounter = 7;
            g_WingSmashButtonTimer = 2;
        }
        return;
    }
    if (PLAYER.step == Player_MorphWolf) {
        // the quarter circle is done and the attack press goes back
        // on the ground in steps 1 to 3 only: elsewhere the press would
        // bite (func_8012CC30(1)) and cast nothing
        if ((hit & Second(PAD_SQUARE)) &&
            (g_Player.vram_flag & TOUCHING_GROUND) &&
            PLAYER.step_s >= 1 && PLAYER.step_s <= 3 &&
            IsRelicActive(RELIC_SKILL_OF_WOLF) &&
            g_Status.mp >= g_SpellDefs[SPELL_WOLF_CHARGE].mpUsage) {
            g_ButtonCombo[COMBO_QCF].buttonsCorrect = COMBO_COMPLETE;
            g_ButtonCombo[COMBO_QCF].timer = 2;
            g_Player.padTapped |= PAD_SQUARE;
        }
        return;
    }
    if (!SpellStep() || (g_Player.unk46 & 0x8000)) {
        return;
    }
    for (i = 0; i < LEN(spells); i++) {
        if (!(hit & Second(second[spells[i].spell]))) {
            continue;
        }
        if ((spells[i].unk72 && g_Player.unk72) ||
            AirRefused(spells[i].spell) ||
            (spells[i].spell == SPELL_SWORD_BROTHERS &&
             g_Servant != FAM_ACTIVE_SWORD) ||
            (spells[i].sold && g_EasySpells == EASY_SPELLS_LEARNED &&
             !(g_Status.spellsLearnt & (1 << spells[i].spell))) ||
            !CastSpell(spells[i].spell)) {
            return;
        }
        spells[i].perform();
        g_Simple.done = g_Timer;
        LearnSpell(spells[i].spell);
        if (spells[i].spell == SPELL_SWORD_BROTHERS) { // as 704D0.c does
            g_ButtonCombo[COMBO_SWORD_BROTHERS].buttonsCorrect = COMBO_COMPLETE;
            g_ButtonCombo[COMBO_SWORD_BROTHERS].timer = 20;
            g_Player.unk70 = 1;
        }
        return;
    }
}

// A spell step hovers and then puts him on his feet. In the air it ends in a
// fall instead, and a used double jump stays used (the fall would give it back).
void SimpleSpells_AirExit(void) {
    u16 used;

    // a cast on the ground is no double jump: the flag of an old one must not
    // stay for a floor that vanishes during the spell
    switch (PLAYER.step) {
    case Player_SpellDarkMetamorphosis:
    case Player_SpellSummonSpirit:
    case Player_SpellHellfire:
    case Player_SpellTetraSpirit:
    case Player_SpellSoulSteal:
    case Player_SpellSwordBrothers:
        if (g_Player.vram_flag & TOUCHING_GROUND) {
            g_Player.unk44 &= ~1;
        }
        break;
    }
    switch (g_Player.prev_step) {
    case Player_SpellDarkMetamorphosis:
    case Player_SpellSummonSpirit:
    case Player_SpellHellfire:
    case Player_SpellTetraSpirit:
    case Player_SpellSoulSteal:
    case Player_SpellSwordBrothers:
        break;
    default:
        return;
    }
    if ((PLAYER.step != Player_Stand && PLAYER.step != Player_Crouch) ||
        (g_Player.vram_flag & TOUCHING_GROUND)) {
        return;
    }
    used = g_Player.unk44 & 1;
    func_8010E7AC();
    g_Player.unk44 = used;
}

int SimpleSpells_List(u8 list[NUM_SPELLS]) {
    int i, n = 0;
    u32 listed = 0;

    while (n < NUM_SPELLS && (g_Status.spells[n] & SPELL_FLAG_KNOWN)) {
        list[n] = g_Status.spells[n];
        listed |= 1 << (list[n] & 7);
        n++;
    }
    for (i = n; i < NUM_SPELLS; i++) {
        list[i] = 0;
    }
    for (i = 0; i < NUM_SPELLS && g_EasySpells; i++) {
        bool can = i == SPELL_SWORD_BROTHERS ? g_Servant == FAM_ACTIVE_SWORD
                   : i == SPELL_WING_SMASH ? IsRelicActive(RELIC_SOUL_OF_BAT)
                   : i == SPELL_WOLF_CHARGE
                       ? IsRelicActive(RELIC_SOUL_OF_WOLF) &&
                             IsRelicActive(RELIC_SKILL_OF_WOLF)
                       : g_EasySpells == EASY_SPELLS_ALL;
        if (can && !(listed & (1 << i))) {
            list[n++] = i | SPELL_FLAG_KNOWN;
        }
    }
    return n;
}

void SimpleSpells_PadHunter(bool sim) {
    // Richter and Maria read the pad itself: the backdash binding of the
    // player is their free trigger, unless it is their attack or jump
    u16 mod = g_Settings.buttonMask[3];
    u16 hit;

    if (mod & (PAD_SQUARE | PAD_CROSS)) {
        mod = 0;
    }
    Filter(sim, mod, g_EasySpells ? PAD_SQUARE | PAD_CROSS : 0, &hit);
    g_Simple.cast = hit;
    g_Simple.armed = g_Simple.item = 0;
}

int SimpleSpells_Move(bool dashOk, bool jumpOk) {
    u16 hit = g_Simple.cast;

    g_Simple.cast = 0;
    if ((hit & PAD_SQUARE) && dashOk) {
        return 1;
    }
    if ((hit & PAD_CROSS) && jumpOk) {
        // Maria glides only while the jump button is down: give it back as
        // held (no padTapped), so no frame sees a new press
        g_Simple.hidden &= ~PAD_CROSS;
        g_Player.padPressed |= PAD_CROSS;
        return 2;
    }
    return 0;
}

// the mark of a logical button under the live button config
static u8 MarkOf(u16 button) {
    int i = 0;
    while (i < LEN(actions) - 1 && actions[i] != button) {
        i++;
    }
    return g_Settings.buttonConfig[i];
}

void SimpleSpells_Marks(SpellIds spell, u8 marks[2]) {
    marks[0] = MarkOf(Held());
    marks[1] = MarkOf(Second(second[spell]));
}

void SimpleSpells_ItemMarks(u8 marks[2]) {
    marks[0] = MarkOf(Held());
    marks[1] = MarkOf(Second(ITEM_BUTTON));
}

bool SimpleSpells_HunterMarks(int move, u8 marks[2]) {
    if (g_Settings.buttonMask[3] & (PAD_SQUARE | PAD_CROSS)) {
        return false; // SimpleSpells_PadHunter
    }
    marks[0] = g_Settings.buttonConfig[3];
    marks[1] = move == 1 ? 0 : 2; // the pad's own square and cross
    return true;
}

// What is down after a rewind is no new press and uses no item.
bool SimpleSpells_Cancel(void) {
    bool due = g_Simple.armed || g_Simple.ask;
    g_Simple.prev = 0xFFFF;
    g_Simple.armed = g_Simple.ask = 0;
    return due;
}
