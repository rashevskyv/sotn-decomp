// SPDX-License-Identifier: AGPL-3.0-or-later
// PC only (MARIA_BOSS_PSP): the glue of the PSP Maria boss fight in the
// Castle Center chamber. The ini key maria_boss picks the scene when CEN
// loads: off (0) the PS1 scene, psp (1) the PSP scene with the fight
// (e_chamber_psp.c, cutscene.c, the PSP engine in e_maria_*.c).
// Parts follow sotn-ultimate's PS1 glue of the same fight
// (renanbianchi/sotn-ultimate, AGPL-3.0, mods/sotn-ultimate/src/maria_psp/
// mod_cenp.c): the graphics-lost test, the hit bookkeeping, her body's VRAM
// slot outside the fight, her own damage.
#include "cen.h"
#include <sfx.h>
#include <stdio.h>
#include <stdlib.h>

extern u32 g_CutsceneFlags;
extern unsigned char* maria_sprites[]; // gen/maria.h (e_maria_main.c)
extern int g_MariaBoss;                // the ini key maria_boss (host)
extern bool g_CenPspVisit;             // Library Card guard (DRA)

void EntityPlatform(Entity* self);       // e_chamber.c, the PS1 build
void EntityRoomDarkness(Entity* self);   // e_chamber.c, the PS1 build
void EntityPlatformPsp(Entity* self);    // e_chamber_psp.c
void EntityRoomDarknessPsp(Entity* self); // e_chamber_psp.c
void EntityMaria(Entity* self);          // e_maria.c, the PS1 Maria
void EntityMariaPsp(Entity* self);       // e_maria_psp.c, the boss
void MariaBossResetAi(void);             // e_maria_psp.c

bool g_CenPsp; // the PSP scene in this visit of CEN

// the PSP's "graphics were lost" flag (DRA BSS there): set for one frame
// after a menu or the map stopped the game timer while the frame counter
// ran; e_maria_psp.c then loads her art again
s32 D_psp_091CE570;
static s32 s_Timer, s_GameTimer;
static s32 s_LastHp;

// her body's image slot: VRAM page 16, where the dialogue keeps its
// portraits (y 256-327) and text lines (y 384-443). Outside the fight her
// frames go below them (y 444-511, 67 rows at most); in the fight at 0x101,
// where the other users of slot 8 expect it
#define BODY_Y_FIGHT 0x101
#define BODY_Y_SCENE 444

// her PSP record (dra.bin of the PSP disc, enemy 400 = ENEMY_MARIA), filled
// when CEN loads: on PC 400-429 belong to the Saturn stages, which fill them
// again when they load
static EnemyDef s_MariaDef = {
    _S("Maria"), 400, 25, ELEMENT_HIT | ELEMENT_UNK_1, 10, 0x33,
    ELEMENT_DARK, ELEMENT_HOLY, ELEMENT_STONE, 0, 46, 0,
    0, 0, 0, 0, 0, 0, 0x08000010};

// stage_cen.c: CEN loaded
void MariaBoss_StageStart(void) {
    g_CenPsp = g_MariaBoss == 1 && g_PlayableCharacter == PLAYER_ALUCARD;
    g_CenPspVisit = g_CenPsp;
    fprintf(stderr, "[mariaboss] CEN: %s scene\n", g_CenPsp ? "psp" : "ps1");
    if (!g_CenPsp) {
        return;
    }
    MariaBossResetAi();
    Voice_BossClip(0);
    s_Timer = s_GameTimer = s_LastHp = 0;
    D_psp_091CE570 = 0;
    g_api.enemyDefs[ENEMY_MARIA] = s_MariaDef;
    // the Faerie Scroll's name: uk and es (*_items.json ENEMY), as the
    // Saturn stages do with theirs
    g_api.enemyDefs[ENEMY_MARIA].name =
        LANG_ROW(5 /* T_ENEMY */, 0xFFFF, s_MariaDef.name);
    // ANIMSET_PL_MARIA's images (DRA's overlay sheet pointer)
    g_api.o.unk30 = (u8**)maria_sprites;
    g_PlayerDraw[MAR_UNK5A_BODY].rect0.y = BODY_Y_SCENE;
}

// stage_cen.c: CEN unloaded (any way out: a door, the Library card, the
// title). Slot 8 goes back to the boot value (InitRenderer) that the bosses
// of other stages (Doppleganger, Richter) expect.
void MariaBoss_StageStop(void) {
    if (g_CenPsp) {
        g_PlayerDraw[MAR_UNK5A_BODY].rect0.y = BODY_Y_FIGHT;
        fprintf(stderr, "[mariaboss] CEN unloaded\n");
    }
    g_CenPsp = false;
    g_CenPspVisit = false;
}

// a stage palette into g_Clut and the VRAM CLUT (the host's version is for
// player Maria's palettes 0x114-0x11E)
void func_psp_0892667C(s32 paletteID, u16* paletteData) {
    RECT rect;
    s32 id = paletteID & 0x3FF;
    s32 i;

    for (i = 0; i < COLORS_PER_PAL; i++) {
        ((u16*)g_Clut)[id * COLORS_PER_PAL + i] = paletteData[i];
    }
    rect.x = (g_ClutIds[id] & 0x3F) << 4;
    rect.y = g_ClutIds[id] >> 6;
    rect.w = COLORS_PER_PAL;
    rect.h = 1;
    LoadImage(&rect, (u_long*)paletteData);
}

bool MariaBossDamage(DamageParam* damage) {
    if (MARIA.hitPoints <= damage->damageTaken) {
        MARIA.hitPoints = 0;
        return true;
    }
    MARIA.hitPoints -= damage->damageTaken;
    return false;
}

// the Dragon and Cardinal crashes (FindTarget, FindTarget2): Alucard alive
// and hittable
bool IsAlucardTarget(void) {
    return PLAYER.hitboxState && !(g_Player.status & PLAYER_STATUS_DEAD);
}

s32 MariaBossSfx(s32 sfxId) {
    if (sfxId >= SFX_VO_MAR_8E6 + MAR_SFX_OFFSET &&
        sfxId <= SFX_VO_MAR_DEATH + MAR_SFX_OFFSET) {
        // her bank (sd_mar2.spk) is the player Maria's, whose slots hold
        // Alucard's bank: her shouts play as WAVs on the host's own device.
        // 0x8F6 is a Saturn-stage id with no stand-in: nothing plays then
        SaturnSfx_PlayMariaBoss(sfxId - MAR_SFX_OFFSET);
        return 0x8F6;
    }
    if (sfxId == SFX_MARIA_ANIMALS_APPEAR) {
        return SFX_WEAPON_APPEAR; // her own bank on the PSP
    }
    return sfxId;
}

static void MariaBossUpdate(Entity* self) {
    D_psp_091CE570 = s_Timer && (g_Timer - s_Timer) >
                                    (g_GameTimer - s_GameTimer) + 2;
    s_Timer = g_Timer;
    s_GameTimer = g_GameTimer;

    g_PlayerDraw[MAR_UNK5A_BODY].rect0.y =
        g_CutsceneHasControl ? BODY_Y_SCENE : BODY_Y_FIGHT;

    EntityMariaPsp(self);

    // SOTN_TEST_MARIA_HP=N: her hit points when the fight starts (a hidden
    // test of her death and the scenes after it)
    if (!s_LastHp && MARIA.hitPoints && getenv("SOTN_TEST_MARIA_HP")) {
        MARIA.hitPoints = atoi(getenv("SOTN_TEST_MARIA_HP"));
    }
    if (MARIA.hitPoints != s_LastHp) { // the log of a hidden test
        fprintf(stderr, "[mariaboss] hp %d -> %d\n", s_LastHp, MARIA.hitPoints);
        s_LastHp = MARIA.hitPoints;
    }

    // she is not the layout's entity (self): the stage's update never runs
    // its per-entity bookkeeping on her, which clears the hit that
    // HitDetection reports. Left set, her engine took the hit again each
    // time her invincibility ended (sotn-ultimate)
    MARIA.hitFlags = 0;
    MARIA.hitParams = 0;
    MARIA.flags &= ~0xF;
}

// The PSP scripts (gen, from the PSP cen.bin) in the PS1 script format. Two
// PSP-only values change: LOAD_PORTRAIT names the PSP's portrait index
// (0x80100000 Alucard, 0x80100001 Maria), here the US CEN portrait arrays
// (stage_cen.c maps them); the fight music is the JP id 0x333.
#include <cutscene.h>
#undef LOAD_PORTRAIT
#define LOAD_PORTRAIT(addr, id)                                                \
    CSOP_LOAD_PORTRAIT, script_word(((addr) & 1 ? 0x80182cc0 : 0x80181f40)), id
#undef SCRIPT_UNKNOWN_20
#define SCRIPT_UNKNOWN_20(x)                                                   \
    CSOP_SCRIPT_UNKNOWN_20, script_half((x) == 0x333 ? MU_BLOOD_RELATIONS : (x))
// the PSP scripts in each language and voice: tools/lang/maria_boss_text.py
#include "gen/maria_boss_text.h"
#define MB(lang, voice)                                                        \
    {mb_##lang##_##voice##_prefight, mb_##lang##_##voice##_postfight,          \
     mb_##lang##_##voice##_glasses, mb_##lang##_##voice##_helphim}

// The script of a scene in the language of the port, its text following the
// voice: the PSP's text with the PSP or PS1 voice, the Saturn's with the jp
u8* MariaBossScript(s32 params) {
    static u8* const scripts[PCLANG_COUNT][2][4] = {
        {MB(en, psp), MB(en, jp)},
        {MB(uk, psp), MB(uk, jp)},
        {MB(es, psp), MB(es, jp)},
    };
    s32 lang = g_Lang >= 0 && g_Lang < PCLANG_COUNT ? g_Lang : PCLANG_EN;
    return scripts[lang][Voice_BossJp()][params & 3];
}

// A PSP voice id (0x3B8..0x3D0): its PSP clip (voice.c) on the carrier id
// PSP + 2, the PS1 US id of the same line where both games have it. Each
// line needs its own id: the XA player ignores the id now playing.
s32 MariaBossVoice(s32 pspId) {
    return Voice_BossClip(pspId) ? pspId + 2 : 0;
}

void EntityPlatformPc(Entity* self) {
    static u32 lastFlags;
    static s16 lastStep;

    if (g_CenPsp) {
        // SOTN_TEST_MET_MARIA=1: a hidden test of the "help him" visit. Not
        // in MariaBoss_StageStart: a new game clears the flags after it.
        if (!self->step && getenv("SOTN_TEST_MET_MARIA")) {
            g_CastleFlags[MET_MARIA_IN_CEN] = 1;
        }
        EntityPlatformPsp(self);
        if (g_CutsceneFlags != lastFlags || self->step != lastStep) {
            fprintf(stderr,
                    "[mariaboss] scene step %d flags 0x%X glasses %d ribbon "
                    "%d met %d\n",
                    self->step, g_CutsceneFlags,
                    g_Status.equipBodyCount[ITEM_HOLY_GLASSES],
                    g_Status.equipBodyCount[ITEM_FELT_HAT],
                    g_CastleFlags[MET_MARIA_IN_CEN]);
            lastFlags = g_CutsceneFlags;
            lastStep = self->step;
        }
    } else {
        EntityPlatform(self);
    }
}

void EntityRoomDarknessPc(Entity* self) {
    if (g_CenPsp) {
        EntityRoomDarknessPsp(self);
    } else {
        EntityRoomDarkness(self);
    }
}

void EntityMariaPc(Entity* self) {
    if (g_CenPsp) {
        MariaBossUpdate(self);
    } else {
        EntityMaria(self);
    }
}
