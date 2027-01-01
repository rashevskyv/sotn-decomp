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
bool IsRelicActive(RelicIds id) { return true; }
#define PERFORM(name)                                                          \
    void name(void) { s_performed++; }
PERFORM(PerformHellfire)
PERFORM(PerformDarkMetamorphosis)
PERFORM(PerformSoulSteal)
PERFORM(PerformSummonSpirit)
PERFORM(PerformTetraSpirit)
PERFORM(PerformSwordBrothers)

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
    memset(&g_Simple, 0, sizeof(g_Simple));
    PLAYER.step = Player_Stand;
    PLAYER.hitParams = 0;
    PLAYER.step_s = 0;
    g_Player.vram_flag = 0;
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

int main(void) {
    // setting on: Pocket alone does nothing; with attack one item per press
    Reset(EASY_SPELLS_LEARNED);
    Frame(L), Frame(L), Frame(0);
    assert(!s_items);
    Frame(L), Frame(L | PAD_SQUARE), Frame(L | PAD_SQUARE);
    assert(s_items == 1 && !s_swings);
    Frame(PAD_SQUARE); // Pocket let go first: the held attack does not swing
    assert(s_items == 1 && !s_swings);

    // setting off: press nothing, release one item
    Reset(EASY_SPELLS_OFF);
    Frame(L), Frame(L);
    assert(!s_items);
    Frame(0), Frame(0);
    assert(s_items == 1);
    // Pocket + attack, then release: one in total; two presses, two
    Reset(EASY_SPELLS_OFF);
    Frame(L), Frame(L | PAD_SQUARE), Frame(L), Frame(0);
    assert(s_items == 1 && !s_swings);
    Frame(L), Frame(L | PAD_SQUARE), Frame(L), Frame(L | PAD_SQUARE), Frame(0);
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
    Frame(L | PAD_SQUARE), Frame(0);
    assert(s_items == 1 && !s_swings);

    // "learned" blocks an unlearned spell, "all" casts it and learns it
    Reset(EASY_SPELLS_LEARNED);
    Frame(L), Frame(L | PAD_R2);
    assert(!s_casts && g_Status.mp == 100 && !(g_Player.padTapped & PAD_R2));
    Reset(EASY_SPELLS_ALL);
    Frame(L), Frame(L | PAD_R2), Frame(L | PAD_R2);
    assert(s_casts == 1 && s_performed == 1 && g_Status.mp == 80);
    assert(g_Status.spellsLearnt & (1 << SPELL_HELLFIRE));
    Frame(PAD_R2), Frame(0); // no late action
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

    puts("ok");
    return 0;
}
