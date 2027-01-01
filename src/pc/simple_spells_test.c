// SPDX-License-Identifier: AGPL-3.0-or-later
// The inputs of easy spells and the Pocket button (simple_spells.c), on a
// model of the pad code of src/dra/692E8.c.
#include "../dra/dra.h"
#include "../dra/dra_bss.h"
#include "simple_spells.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

PlayerState g_Player;
Entity g_Entities[TOTAL_ENTITY_COUNT];
u32 g_Timer;
u32 g_StageId;
Tilemap g_Tilemap;
DemoMode g_DemoMode = Demo_None;
s32 g_DebugPlayer;
bool g_PauseAllowed = true;
s32 g_CutsceneHasControl;
GameSettings g_Settings;
PlayerStatus g_Status;
s32 g_Servant;
ButtonComboState g_ButtonCombo[COMBO_NUM];
SpellDef g_SpellDefs[28];
s32 g_WingSmashButtonCounter, g_WingSmashButtonTimer;
int g_QuickEnabled = 1;
GameState g_GameState = Game_Play;
u32 g_GameStep = Play_Default, g_GameEngineStep = Engine_Normal;
s32 g_PlayableCharacter = PLAYER_ALUCARD, g_IsMoviePlaying;
static int s_menu, s_replay, s_rewind, s_puts, s_put;
int PortMenu_IsOpen(void) { return s_menu; }
bool Replay_IsActive(void) { return s_replay; }
int Rewind_NoSave(void) { return s_rewind; }
bool QuickItem_Put(u32 id) { return s_puts++, s_put = id, true; }
static int s_casts, s_performed, s_items, s_swings;

int CastSpell(SpellIds id) {
    if (g_Status.mp < 20) {
        return 0;
    }
    g_Status.mp -= 20;
    s_casts++;
    return 1;
}
void LearnSpell(s32 id) { g_Status.spellsLearnt |= 1 << id; }
static bool s_relics = true;
bool IsRelicActive(RelicIds id) { return s_relics; }
static int s_falls;
void func_8010E7AC(void) { // as src/dra/6E42C.c
    s_falls++;
    PLAYER.step = Player_Fall;
    g_Player.unk44 = 16;
}
#define PERFORM(name)                                                          \
    void name(void) { s_performed++; }
PERFORM(PerformHellfire)
PERFORM(PerformDarkMetamorphosis)
PERFORM(PerformSoulSteal)
PERFORM(PerformSummonSpirit)
PERFORM(PerformTetraSpirit)
PERFORM(PerformSwordBrothers)

#define M PAD_L1 // mist: with the held button, the Pocket item

// one frame with these buttons down
static void Frame(u16 buttons) {
    g_Timer++;
    g_Player.padHeld = g_Player.padPressed;
    g_Player.padPressed = buttons;
    g_Player.padTapped = (g_Player.padHeld ^ buttons) & buttons;
    SimpleSpells_Pad(false);
    SimpleSpells_Cast();
    s_items += g_Simple.item;
    s_swings += (g_Player.padTapped & PAD_SQUARE) != 0;
}

static void Reset(int mode) {
    g_EasySpells = mode;
    g_EasyButton = 7; // Pocket
    memset(&g_Simple, 0, sizeof(g_Simple));
    PLAYER.step = Player_Stand;
    PLAYER.hitParams = 0;
    PLAYER.step_s = 0;
    g_Player.vram_flag = TOUCHING_GROUND;
    g_Player.unk46 = 0;
    g_Player.unk44 = 0;
    g_Status.mp = 100;
    g_Status.spellsLearnt = 0;
    Frame(0);
    Frame(0);
    s_casts = s_performed = s_items = s_swings = 0;
}

// the same for Richter and Maria, whose trigger is the backdash button
static int Hunter(u16 buttons, bool jumpOk) {
    g_Timer++;
    g_Player.padHeld = g_Player.padPressed;
    g_Player.padPressed = buttons;
    g_Player.padTapped = (g_Player.padHeld ^ buttons) & buttons;
    SimpleSpells_PadHunter(false);
    return SimpleSpells_Move(true, jumpOk);
}

#define L PAD_L2
#define T PAD_TRIANGLE

// casting in a jump or a fall, and what comes after the spell
static void Air(void) {
    static const u16 press[] = {PAD_TRIANGLE, PAD_SQUARE, PAD_R1,
                                PAD_R2,       PAD_CIRCLE, PAD_CROSS};
    static const int air[] = {Player_Jump, Player_Fall};

    g_Servant = FAM_ACTIVE_SWORD;
    for (int s = 0; s < LEN(air); s++) {
        for (int i = 0; i < LEN(press); i++) {
            Reset(EASY_SPELLS_ALL);
            PLAYER.step = air[s];
            Frame(L), Frame(L | press[i]), Frame(L | press[i]);
            if (press[i] != PAD_SQUARE) { // Summon Spirit, below
                assert(s_casts == 1 && s_performed == 1 && g_Status.mp == 80);
            }
        }

        // Summon Spirit: no cast, no MP, no attack, not after landing either
        Reset(EASY_SPELLS_ALL);
        PLAYER.step = air[s];
        Frame(L), Frame(L | PAD_SQUARE);
        assert(!s_casts && !s_swings && g_Status.mp == 100);
        PLAYER.step = Player_Stand;
        Frame(L | PAD_SQUARE), Frame(PAD_SQUARE);
        assert(!s_casts && !s_swings && !s_items);
        assert(!(g_Player.padPressed & PAD_SQUARE));

        // and a tap on the second screen
        PLAYER.step = air[s];
        g_Status.spellsLearnt = 0xFF;
        g_StageId = STAGE_NO3;
        assert(SimpleSpells_Castable(SPELL_SUMMON_SPIRIT) == CAST_NOT_NOW);
        assert(SimpleSpells_Ask(ASK_CAST, SPELL_SUMMON_SPIRIT) ==
               CAST_NOT_NOW);
        assert(SimpleSpells_Castable(SPELL_HELLFIRE) == CAST_OK);
    }

    // a tap on the ground, and he is in the air on the next frame
    Reset(EASY_SPELLS_ALL);
    g_Status.spellsLearnt = 0xFF;
    assert(SimpleSpells_Ask(ASK_CAST, SPELL_SUMMON_SPIRIT) == CAST_OK);
    PLAYER.step = Player_Jump;
    Frame(0);
    assert(!s_casts && g_Status.mp == 100);

    // he leaves a floor: still Stand for one frame, but no ground under him
    Reset(EASY_SPELLS_ALL);
    g_Player.vram_flag = 0;
    Frame(L), Frame(L | PAD_SQUARE);
    assert(!s_casts && !s_swings && g_Status.mp == 100);
    g_Status.spellsLearnt = 0xFF;
    assert(SimpleSpells_Castable(SPELL_SUMMON_SPIRIT) == CAST_NOT_NOW);
    assert(SimpleSpells_Castable(SPELL_HELLFIRE) == CAST_OK);

    // the same after a tap on the ground
    Reset(EASY_SPELLS_ALL);
    g_Status.spellsLearnt = 0xFF;
    assert(SimpleSpells_Ask(ASK_CAST, SPELL_SUMMON_SPIRIT) == CAST_OK);
    g_Player.vram_flag = 0;
    Frame(0);
    assert(!s_casts && g_Status.mp == 100);

    // Pocket + jump: no frame gives the game a jump, so no double jump
    Reset(EASY_SPELLS_ALL);
    PLAYER.step = Player_Jump;
    Frame(L);
    for (int i = 0; i < 3; i++) {
        Frame(i < 2 ? L | PAD_CROSS : PAD_CROSS);
        assert(!(g_Player.padTapped & PAD_CROSS) &&
               !(g_Player.padPressed & PAD_CROSS));
    }
    assert(s_casts == 1);

    // an air attack, a dive kick and a gravity jump refuse
    static const struct {
        int step, step_s, unk46;
    } no[] = {{Player_Jump, 0x41, 0},
              {Player_Jump, 0x70, 0},
              {Player_Jump, 0, 1},
              {Player_Fall, 0, 1},
              {Player_HighJump, 0, 0}};
    for (int i = 0; i < LEN(no); i++) {
        Reset(EASY_SPELLS_ALL);
        PLAYER.step = no[i].step;
        PLAYER.step_s = no[i].step_s;
        g_Player.unk46 = no[i].unk46;
        Frame(L), Frame(L | PAD_R2);
        assert(!s_casts && g_Status.mp == 100);
    }

    // the end: a fall in the air, the stock end on the ground or after a hit
    static const struct {
        int prev, step, ground, used, falls;
    } end[] = {
        {Player_SpellHellfire, Player_Stand, 0, 0, 1},
        {Player_SpellSummonSpirit, Player_Crouch, 0, 1, 1},
        {Player_SpellSoulSteal, Player_Stand, 1, 0, 0},
        {Player_SpellSoulSteal, Player_Hit, 0, 0, 0},
        {Player_SpellSoulSteal, Player_SpellSoulSteal, 0, 0, 0},
        {Player_Jump, Player_Stand, 0, 0, 0},
    };
    for (int i = 0; i < LEN(end); i++) {
        s_falls = 0;
        g_Player.prev_step = end[i].prev;
        PLAYER.step = end[i].step;
        g_Player.vram_flag = end[i].ground ? TOUCHING_GROUND : 0;
        g_Player.unk44 = 0x10 | end[i].used;
        SimpleSpells_AirExit();
        assert(s_falls == end[i].falls);
        assert(g_Player.unk44 == (end[i].falls ? end[i].used
                                               : 0x10 | end[i].used));
    }
}

// a ground cast clears the flag of a used double jump
static void Ground(void) {
    PLAYER.step = Player_SpellHellfire;
    g_Player.prev_step = Player_SpellHellfire;
    g_Player.vram_flag = TOUCHING_GROUND;
    g_Player.unk44 = 0x11;
    SimpleSpells_AirExit();
    assert(g_Player.unk44 == 0x10);
    g_Player.vram_flag = 0;
    g_Player.unk44 = 0x11;
    SimpleSpells_AirExit();
    assert(g_Player.unk44 == 0x11);
}

// every choice of the held button: six spells and the item on seven other
// buttons; a combo that had the held button takes Pocket
static void Choice(void) {
    static const u16 bit[] = {PAD_SQUARE, PAD_CIRCLE, PAD_CROSS, PAD_TRIANGLE,
                              PAD_R2,     PAD_L1,     PAD_R1,    PAD_L2};
    static const int spell[] = {SPELL_SUMMON_SPIRIT, SPELL_SOUL_STEAL,
                                SPELL_SWORD_BROTHERS,
                                SPELL_DARK_METAMORPHOSIS, SPELL_TETRA_SPIRIT,
                                -1 /* the item */, SPELL_HELLFIRE};

    g_Servant = FAM_ACTIVE_SWORD;
    for (int i = 0; i < 8; i++) {
        g_Settings.buttonConfig[i] = i;
    }
    for (int c = 0; c < 8; c++) {
        const u16 held = bit[c];
        int used = 0;

        for (int a = 0; a < 7; a++) {
            const u16 press = a == c ? PAD_L2 : bit[a];
            u8 mark[2];

            Reset(EASY_SPELLS_ALL);
            g_EasyButton = c;
            if (spell[a] < 0) {
                SimpleSpells_ItemMarks(mark);
            } else {
                SimpleSpells_Marks(spell[a], mark);
            }
            assert(mark[0] == c && bit[mark[1]] == press && mark[1] != c);
            used |= 1 << mark[1];
            Frame(held), Frame(held | press), Frame(held | press);
            if (c != 7) { // its own action waits
                assert(!(g_Player.padPressed & held));
            }
            if (spell[a] < 0) {
                assert(s_items == 1 && !s_casts);
            } else {
                assert(!s_items && s_casts == 1 &&
                       g_Status.spellsLearnt == 1 << spell[a]);
            }
            Frame(0); // a used hold gives nothing on release
            assert(!(g_Player.padTapped & held));
            assert(s_items == (spell[a] < 0));
        }
        int n = 0;
        for (int b = 0; b < 8; b++) {
            n += (used >> b) & 1;
        }
        assert(n == 7);

        // alone: one frame of the button on release; Pocket does nothing
        Reset(EASY_SPELLS_ALL);
        g_EasyButton = c;
        Frame(held);
        assert(c == 7 || !(g_Player.padPressed & held));
        Frame(held);
        assert(!(g_Player.padTapped & held));
        Frame(0);
        assert(!(g_Player.padTapped & held) == (c == 7));
        Frame(0);
        assert(!(g_Player.padPressed & held) && !s_items && !s_casts);

        // a hit ends the hold: nothing on release
        Reset(EASY_SPELLS_ALL);
        g_EasyButton = c;
        Frame(held), PLAYER.step = Player_Hit, Frame(held);
        PLAYER.step = Player_Stand;
        Frame(0);
        assert(!(g_Player.padTapped & held) && !s_items);

        // a tap on the second screen, and the wolf and bat forms
        Reset(EASY_SPELLS_ALL);
        g_EasyButton = c;
        g_Status.spellsLearnt = 0xFF;
        g_StageId = STAGE_NO3;
        assert(SimpleSpells_Ask(ASK_CAST, SPELL_SUMMON_SPIRIT) == CAST_OK);
        Frame(0);
        assert(s_casts == 1);
        const u16 attack = c == 0 ? PAD_L2 : PAD_SQUARE;
        Reset(EASY_SPELLS_ALL);
        g_EasyButton = c;
        g_SpellDefs[SPELL_WOLF_CHARGE].mpUsage = 10;
        PLAYER.step = Player_MorphWolf;
        PLAYER.step_s = 1;
        g_Player.vram_flag = TOUCHING_GROUND;
        Frame(held), Frame(held | attack);
        assert(s_swings == 1 && !s_items);
        Reset(EASY_SPELLS_ALL);
        g_EasyButton = c;
        g_WingSmashButtonCounter = 0;
        PLAYER.step = Player_MorphBat;
        Frame(held), Frame(held | attack);
        assert(g_WingSmashButtonCounter == 7 && !s_items);

        // easy spells off: Pocket whatever the choice
        Reset(EASY_SPELLS_OFF);
        g_EasyButton = c;
        Frame(L), Frame(0);
        assert(s_items == 1);
        Reset(EASY_SPELLS_OFF);
        g_EasyButton = c;
        Frame(L), Frame(L | M), Frame(L), Frame(0);
        assert(s_items == 1 && !(g_Player.padPressed & M));
    }
}

// the rows of the Magic page
static void List(void) {
    u8 list[NUM_SPELLS];
    PlayerStatus before;

    memset(g_Status.spells, 0, sizeof(g_Status.spells));
    g_Status.spells[0] = SPELL_FLAG_KNOWN | SPELL_SOUL_STEAL;
    g_Servant = 0;
    s_relics = false;
    before = g_Status;
    g_EasySpells = EASY_SPELLS_OFF;
    assert(SimpleSpells_List(list) == 1 && list[0] == g_Status.spells[0] &&
           !list[1]);
    g_EasySpells = EASY_SPELLS_LEARNED;
    assert(SimpleSpells_List(list) == 1);
    g_Servant = FAM_ACTIVE_SWORD;
    assert(SimpleSpells_List(list) == 2 &&
           list[1] == (SPELL_FLAG_KNOWN | SPELL_SWORD_BROTHERS));
    s_relics = true; // Wing Smash and Wolf Charge need no learning
    assert(SimpleSpells_List(list) == 4);
    g_EasySpells = EASY_SPELLS_ALL;
    assert(SimpleSpells_List(list) == NUM_SPELLS);
    int seen = 0;
    for (int i = 0; i < NUM_SPELLS; i++) {
        seen |= 1 << (list[i] ^ SPELL_FLAG_KNOWN);
    }
    assert(seen == 0xFF && list[0] == g_Status.spells[0]);
    assert(!memcmp(&before, &g_Status, sizeof(before)));
}

// the taps of the second screen
static void Taps(void) {
    Reset(EASY_SPELLS_OFF);
    g_StageId = STAGE_NO3;
    g_Status.mp = 100;
    g_SpellDefs[SPELL_HELLFIRE].mpUsage = 15;
    PLAYER.step = Player_Stand;
    Frame(0);

    assert(SimpleSpells_Castable(8) == CAST_NOT_NOW);
    assert(SimpleSpells_Ask(ASK_CAST, SPELL_HELLFIRE) == CAST_NOT_LEARNED);
    g_Status.spellsLearnt = 0xFF;

    // every refusal, and nothing is stored
#define REFUSED(set, unset, why)                                              \
    set;                                                                       \
    assert(SimpleSpells_Ask(ASK_CAST, SPELL_HELLFIRE) == why && !g_Simple.ask);  \
    unset
    REFUSED(g_Status.mp = 14, g_Status.mp = 100, CAST_NO_MP);
    REFUSED(PLAYER.step = Player_HighJump, PLAYER.step = Player_Stand,
            CAST_NOT_NOW);
    REFUSED(PLAYER.step = Player_MorphBat, PLAYER.step = Player_Stand,
            CAST_OWN_FORM);
    REFUSED(g_PauseAllowed = false, g_PauseAllowed = true, CAST_NOT_NOW);
    REFUSED(s_menu = 1, s_menu = 0, CAST_NOT_NOW);
    REFUSED(s_replay = 1, s_replay = 0, CAST_NOT_NOW);
    REFUSED(s_rewind = 1, s_rewind = 0, CAST_NOT_NOW);
    REFUSED(g_CutsceneHasControl = 1, g_CutsceneHasControl = 0, CAST_NOT_NOW);
    REFUSED(g_IsMoviePlaying = 1, g_IsMoviePlaying = 0, CAST_NOT_NOW);
    REFUSED(g_GameEngineStep = Engine_Menu, g_GameEngineStep = Engine_Normal,
            CAST_NOT_NOW);
    REFUSED(g_Player.status = PLAYER_STATUS_DEAD, g_Player.status = 0,
            CAST_NOT_NOW);
    REFUSED(g_Player.status = PLAYER_STATUS_AXEARMOR, g_Player.status = 0,
            CAST_NOT_NOW);
    REFUSED(g_Player.unk72 = 1, g_Player.unk72 = 0, CAST_NOT_NOW);
    REFUSED(g_PlayableCharacter = PLAYER_RICHTER,
            g_PlayableCharacter = PLAYER_ALUCARD, CAST_NOT_NOW);
    assert(SimpleSpells_Castable(SPELL_WING_SMASH) == CAST_AS_BAT);
    assert(SimpleSpells_Castable(SPELL_WOLF_CHARGE) == CAST_AS_WOLF);
    assert(SimpleSpells_Castable(SPELL_SWORD_BROTHERS) == CAST_NOT_NOW);

    // stored, cast once by the next frame, with easy spells off
    s_performed = 0;
    assert(SimpleSpells_Ask(ASK_CAST, SPELL_HELLFIRE) == CAST_OK);
    Frame(0);
    assert(s_performed == 1 && g_Simple.done == g_Timer);
    Frame(0);
    assert(s_performed == 1);

    // an old request (a pause, a hit, a load) and a rewound one are dropped
    assert(SimpleSpells_Ask(ASK_CAST, SPELL_HELLFIRE) == CAST_OK);
    g_Timer += 5;
    Frame(0);
    assert(s_performed == 1 && !g_Simple.ask);
    assert(SimpleSpells_Ask(ASK_CAST, SPELL_HELLFIRE) == CAST_OK);
    assert(SimpleSpells_Cancel() && !g_Simple.ask);

    // the items: use is left to the player code, the Pocket is set here
    assert(SimpleSpells_Ask(ASK_USE, 159) == CAST_OK);
    Frame(0);
    assert(g_Simple.use == 159);
    Frame(0);
    assert(!g_Simple.use);
    assert(SimpleSpells_Ask(ASK_PUT, 160) == CAST_OK);
    Frame(0);
    assert(s_puts == 1 && s_put == 160 && g_Simple.done == g_Timer);
    assert(SimpleSpells_Ask(ASK_PUT, 0) == CAST_OK);
    PLAYER.step = Player_Stand;
    s_menu = 1; // opened before the frame ran
    Frame(0);
    assert(s_puts == 1);
    s_menu = 0;
}

int main(void) {
    // setting on: Pocket alone does nothing; with mist one item per press
    Reset(EASY_SPELLS_LEARNED);
    Frame(L), Frame(L), Frame(0);
    assert(!s_items);
    Frame(L), Frame(L | M), Frame(L | M);
    assert(s_items == 1 && !s_casts);
    Frame(M); // Pocket let go first: the held mist stays hidden
    assert(s_items == 1 && !s_casts);

    // setting off: press nothing, release one item
    Reset(EASY_SPELLS_OFF);
    Frame(L), Frame(L);
    assert(!s_items);
    Frame(0), Frame(0);
    assert(s_items == 1);
    // Pocket + mist, then release: one in total; two presses, two
    Reset(EASY_SPELLS_OFF);
    Frame(L), Frame(L | M), Frame(L), Frame(0);
    assert(s_items == 1 && !s_casts);
    Frame(L), Frame(L | M), Frame(L), Frame(L | M), Frame(0);
    assert(s_items == 3);

    // a hit, a menu and a rewind end the hold: no item on release
    Reset(EASY_SPELLS_OFF);
    Frame(L), PLAYER.step = Player_Hit, Frame(L), PLAYER.step = Player_Stand;
    Frame(L), Frame(0);
    assert(!s_items);
    Frame(L), g_Timer += 60, Frame(L), Frame(0);
    assert(!s_items);
    Frame(L), SimpleSpells_Cancel(), Frame(L), Frame(0);
    assert(!s_items);
    Frame(L), PLAYER.step = Player_Hit, Frame(L), PLAYER.step = Player_Stand;
    Frame(L | M), Frame(0);
    assert(s_items == 1 && !s_casts);

    // "learned" blocks an unlearned spell, "all" casts it and learns it
    Reset(EASY_SPELLS_LEARNED);
    Frame(L), Frame(L | PAD_R1);
    assert(!s_casts && g_Status.mp == 100 && !(g_Player.padTapped & PAD_R1));
    Reset(EASY_SPELLS_ALL);
    Frame(L), Frame(L | PAD_R1), Frame(L | PAD_R1);
    assert(s_casts == 1 && s_performed == 1 && g_Status.mp == 80);
    assert(g_Status.spellsLearnt & (1 << SPELL_HELLFIRE));
    Frame(PAD_R1), Frame(0); // no late action
    assert(s_casts == 1 && !s_items);

    // low MP: nothing happens, and the button stays hidden
    Reset(EASY_SPELLS_ALL);
    g_Status.mp = 5;
    Frame(L), Frame(L | PAD_CROSS);
    assert(!s_casts && !s_performed && g_Status.mp == 5);
    assert(!(g_Player.padPressed & PAD_CROSS));

    // a shield held before the Pocket button stays; setting off hides no jump
    Reset(EASY_SPELLS_ALL);
    Frame(PAD_CIRCLE), Frame(PAD_CIRCLE | L);
    assert((g_Player.padPressed & PAD_CIRCLE) && !s_casts);
    Reset(EASY_SPELLS_OFF);
    Frame(L), Frame(L | PAD_CROSS);
    assert(g_Player.padTapped & PAD_CROSS);

    // High Jump: the jump stays down for the glide, with no new press
    g_Settings.buttonMask[3] = T;
    Reset(EASY_SPELLS_ALL);
    Hunter(T, true);
    assert(Hunter(T | PAD_CROSS, true) == 2);
    assert((g_Player.padPressed & PAD_CROSS));
    assert(!(g_Player.padTapped & PAD_CROSS));
    assert(Hunter(T | PAD_CROSS, true) == 0);
    assert((g_Player.padPressed & PAD_CROSS));
    assert(!(g_Player.padTapped & PAD_CROSS));
    // refused: the jump stays hidden
    Reset(EASY_SPELLS_ALL);
    Hunter(T, false);
    assert(Hunter(T | PAD_CROSS, false) == 0);
    assert(!(g_Player.padPressed & PAD_CROSS));

    // wolf: the attack press comes back only where it can be Wolf Charge
    g_SpellDefs[SPELL_WOLF_CHARGE].mpUsage = 10;
    static const struct {
        int step_s, ground, mp, back;
    } wolf[] = {{1, 1, 100, 1}, {3, 1, 100, 1}, {5, 0, 100, 0},
                {6, 1, 100, 0}, {1, 0, 100, 0}, {1, 1, 5, 0}};
    for (int i = 0; i < LEN(wolf); i++) {
        Reset(EASY_SPELLS_LEARNED);
        PLAYER.step = Player_MorphWolf;
        PLAYER.step_s = wolf[i].step_s;
        g_Player.vram_flag = wolf[i].ground ? TOUCHING_GROUND : 0;
        g_Status.mp = wolf[i].mp;
        Frame(L), Frame(L | PAD_SQUARE);
        assert(s_swings == wolf[i].back && !s_items);
    }

    // the short combos that the menus show are the ones that cast
    static const u16 bit[] = {PAD_SQUARE, PAD_CIRCLE, PAD_CROSS, PAD_TRIANGLE,
                              PAD_R2, PAD_L1, PAD_R1, PAD_L2};
    for (int i = 0; i < 8; i++) { // a permuted config: mark (3i+1)%8 on action i
        g_Settings.buttonConfig[i] = (i * 3 + 1) % 8;
    }
    g_Servant = FAM_ACTIVE_SWORD;
    for (int i = 0; i < 8; i++) {
        u8 mark[2];
        SimpleSpells_Marks(i, mark);
        assert(mark[0] == g_Settings.buttonConfig[7]);
        if (i == SPELL_WOLF_CHARGE || i == SPELL_WING_SMASH) {
            assert(mark[1] == g_Settings.buttonConfig[0]);
            continue;
        }
        int a = 0; // the action that has this mark
        while (g_Settings.buttonConfig[a] != mark[1]) {
            a++;
        }
        Reset(EASY_SPELLS_ALL);
        Frame(L), Frame(L | bit[a]);
        assert(s_casts == 1 && g_Status.spellsLearnt == 1 << i);
    }
    u8 mark[2];
    g_Settings.buttonMask[3] = T;
    g_Settings.buttonConfig[3] = 3;
    assert(SimpleSpells_HunterMarks(1, mark) && mark[0] == 3 && mark[1] == 0);
    assert(SimpleSpells_HunterMarks(2, mark) && mark[1] == 2);
    g_Settings.buttonMask[3] = PAD_SQUARE;
    assert(!SimpleSpells_HunterMarks(1, mark));

    g_Servant = 0; // no sword: Sword Brothers is refused
    Taps();
    Air();
    List();
    Ground();
    Choice();
    puts("ok");
    return 0;
}
