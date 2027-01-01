// SPDX-License-Identifier: AGPL-3.0-or-later
// Cheats for tests. The port menu (L3+R3, CHEATS) switches them; sotn.ini
// keeps them (cheat_* = 0|1). They act only in play, outside menus and
// loads. The item cheat writes the inventory, so a later save keeps it.
#include <game.h>
#include "ini_keys.h"
#include <sfx.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pc.h"
#ifndef __SWITCH__ // the developer castle map: the console build has no landing
#include "castle_map.h"
#endif
#include "ric_saturn.h"
#include "room_music.h"
#include "room_stitch.h"
#include "wide.h"
#ifdef USE_SATURN_MARIA
#include "saturn_maria_pc.h"
#endif

extern RelicDesc g_RelicDefs[30]; // src/dra/dra.h
extern Equipment g_EquipDefs[];   // src/dra/dra.h
void CheckCollision(s32 x, s32 y, Collider* res, s32 unk); // src/dra/dra.h
bool func_80133950(void); // src/dra/dra.h: no XA pause pending
extern s16 g_PlayingXaBgmId;    // src/dra/dra_bss.h
extern s32 D_8013B61C;          // an XA fade-out is pending

struct Cheats g_Cheat = {
    .refill = INI_DEFAULT_cheat_refill,
    .invincible = INI_DEFAULT_cheat_invincible,
    .walls = INI_DEFAULT_cheat_walls,
    .items = INI_DEFAULT_cheat_items,
    .skipPrologue = INI_DEFAULT_cheat_skip_prologue,
    .character = CHEAT_CHAR_GAME,
    .map = INI_DEFAULT_cheat_map,
    .maxLevel = INI_DEFAULT_cheat_max_level,
    .hp = INI_DEFAULT_cheat_hp,
    .mp = INI_DEFAULT_cheat_mp,
    .hearts = INI_DEFAULT_cheat_hearts,
    .stats = INI_DEFAULT_cheat_stats,
    .stat = {[STAT_STR] = INI_DEFAULT_cheat_str,
             [STAT_CON] = INI_DEFAULT_cheat_con,
             [STAT_INT] = INI_DEFAULT_cheat_int,
             [STAT_LCK] = INI_DEFAULT_cheat_luck},
    .alucardLevel = INI_DEFAULT_cheat_alucard_level,
    .familiarLevel = INI_DEFAULT_cheat_familiar_level,
};
const int g_CheatMult[4] = {1, 2, 5, 10};
int g_EditorOn = INI_DEFAULT_editor;
int g_FtpOn = INI_DEFAULT_ftp_server; // ftp_server.c
int g_FtpPort = INI_DEFAULT_ftp_port;
int g_CheatSaveChar = -1;
static int s_CheatUsed; // on the game in memory (Cheat_Used)

static int CheatOn(void) {
    return g_Cheat.refill || g_Cheat.invincible || g_Cheat.walls ||
           g_Cheat.items || g_Cheat.map || g_Cheat.maxLevel || g_Cheat.hp ||
           g_Cheat.mp || g_Cheat.hearts || CHEAT_STAT(STAT_STR) ||
           CHEAT_STAT(STAT_CON) || CHEAT_STAT(STAT_INT) ||
           CHEAT_STAT(STAT_LCK) || g_Cheat.alucardLevel ||
           g_Cheat.familiarLevel || g_Cheat.goldMult || g_Cheat.expMult ||
           g_Cheat.familiarExpMult;
}

int Cheat_Used(void) { return s_CheatUsed || CheatOn(); }
void Cheat_MarkUsed(void) { s_CheatUsed = 1; }
// 1: a warp waits for its arrival check, 2: the first player update ran
static int s_WarpArriving;
// the warp that arrives lands on a standing spot (Cheat_WarpStand)
static int s_WarpStand;
// the hover of a warp into a wall: 0 off, 1 free spot, 2 in a wall
static int s_Hover;
static int s_MusicRestart;
static s32 s_RoomReloadFacing = -1;
// that reload loads the stage again too (room_stitch changed in the menu);
// the map pixel of the player then (Cheat_StageReloadArrive)
static bool s_ReloadStage;
static s32 s_ReloadX, s_ReloadY;
static bool ReloadRoom(bool stage);
static void RematchWatch(void);
static void MaxAlucard(void);
static void MaxFamiliars(void);
const char* Cheat_ApplyCharacter(void);
// the boss list rematch (Cheat_WarpBoss)
static struct {
    int boss, arrived, room, record;
    u8 old[2], seen;
} s_Rematch = {-1};

static int Solid(int x, int y) {
    Collider c;
    CheckCollision(x, y, &c, 0);
    return c.effects & EFFECT_SOLID;
}

// A teleport puts the player at a cell centre, which can be inside a wall.
// The body at screen pixel (x, y): head, centre and legs, 6 px to each side.
// The wall sensors of every hero are 7 px out: they push the last pixel out.
// 6, not 7: a 16 px shaft keeps 4 free spots, the 3 px hover step hits one.
static int InWall(int x, int y) {
    int dx;
    for (dx = -6; dx <= 6; dx += 6) {
        if (Solid(x + dx, y - 16) || Solid(x + dx, y) ||
            Solid(x + dx, y + 16)) {
            return 1;
        }
    }
    return 0;
}

// Keeps room pixel (x, y) inside the camera rect of the room, inside each
// exit test of func_800F0CD8 (the bottom one is 28 px up on the ground):
// no door starts. True: the spot was inside already.
static int KeepInRoom(int* x, int* y) {
    int cx = CLAMP(*x, g_Tilemap.x + 8, g_Tilemap.width - 8);
    int cy = CLAMP(*y, g_Tilemap.y + 24, g_Tilemap.height - 32);
    int inside = cx == *x && cy == *y;

    *x = cx;
    *y = cy;
    return inside;
}

// A scene takes control while the player is in a wall: it runs the player
// update and can walk him, and a warp is refused while it runs. Move him to
// the nearest spot out of the walls (rings of 8 px, up first, a screen far).
static void LeaveWall(void) {
    int x = PLAYER.posX.i.hi + g_Tilemap.scrollX.i.hi;
    int y = PLAYER.posY.i.hi + g_Tilemap.scrollY.i.hi;
    int r, dx, dy, px, py;

    for (r = 0; r <= 256; r += 8) {
        for (dy = -r; dy <= r; dy += 8) {
            for (dx = -r; dx <= r; dx += 8) {
                px = x + dx;
                py = y + dy;
                if ((abs(dx) == r || abs(dy) == r) && KeepInRoom(&px, &py) &&
                    !InWall(px - g_Tilemap.scrollX.i.hi,
                            py - g_Tilemap.scrollY.i.hi)) {
                    PLAYER.posX.i.hi = px - g_Tilemap.scrollX.i.hi;
                    PLAYER.posY.i.hi = py - g_Tilemap.scrollY.i.hi;
                    fprintf(stderr, "[cheat] scene in a wall: moved to %d,%d\n",
                            px, py);
                    return;
                }
            }
        }
    }
}

// The developer castle map (docs/CASTLEMAP.md): the warp just started puts
// the player on the nearest floor of the room, not in a hover. Room pixels.
void Cheat_WarpStand(void) { s_WarpStand = 1; }
#ifndef __SWITCH__
_Static_assert(CM_FX_SOLID == EFFECT_SOLID && CM_FX_WATER == EFFECT_WATER &&
                   CM_FX_HURT == EFFECT_HURT,
               "castle_map.h effect bits");
// the effect bits of room pixel (x, y)
static int StandFx(void* ctx, int x, int y) {
    Collider c;
    (void)ctx;
    CheckCollision(
        x - g_Tilemap.scrollX.i.hi, y - g_Tilemap.scrollY.i.hi, &c, 0);
    return c.effects;
}
static int StandInside(void* ctx, int x, int y) {
    (void)ctx;
    return KeepInRoom(&x, &y);
}
#endif

#define HOVER_SPEED 3

// RunMainEngine, once a frame at the player update (after it took the
// position the camera counts from). True: the player hangs
// where a warp put him inside a wall, so skip the player update (no gravity,
// no actions). No hitbox: no damage and no pickups. The stick moves him
// inside the room, jump lands him when the body is out of the walls.
bool Cheat_WarpHover(void) {
    static int ax, ay; // the arrival spot, room pixels
    static u8 blend, hitbox;
    static u16 z;
    int px, py;
    u32 pad;

    if (s_WarpArriving == 1 && !g_WarpTarget.active) {
        // one normal update first: it gives the hero a sprite
        ax = PLAYER.posX.i.hi + g_Tilemap.scrollX.i.hi;
        ay = PLAYER.posY.i.hi + g_Tilemap.scrollY.i.hi;
        s_WarpArriving = 2;
        return false;
    }
    if (s_WarpArriving == 2) {
        s_WarpArriving = 0;
        px = ax - g_Tilemap.scrollX.i.hi;
        py = ay - g_Tilemap.scrollY.i.hi;
        if (g_CutsceneHasControl) {
            // a scene runs the player update: no hover, but out of the wall
            if (InWall(PLAYER.posX.i.hi, PLAYER.posY.i.hi)) {
                LeaveWall();
            }
#ifndef __SWITCH__
        } else if (s_WarpStand &&
                   CastleMap_FindSpot(
                       CastleMap_StandOk,
                       &(CmStand){StandFx, StandInside, NULL}, ax, ay, 8, 256,
                       &px, &py)) {
            // the nearest floor within a screen that is no spikes and no
            // water; none found: the hover below
            fprintf(stderr, "[cheat] warp arrival: stand at %d,%d\n", px, py);
            PLAYER.posX.i.hi = px - g_Tilemap.scrollX.i.hi;
            PLAYER.posY.i.hi = py - g_Tilemap.scrollY.i.hi;
#endif
        } else if (InWall(px, py)) {
            PLAYER.posX.i.hi = px;
            PLAYER.posY.i.hi = py;
            blend = PLAYER.blendMode;
            hitbox = PLAYER.hitboxState;
            z = PLAYER.zPriority;
            s_Hover = 2;
            fprintf(stderr, "[cheat] warp arrival: in a wall, hover\n");
        }
        s_WarpStand = 0;
    }
    if (!s_Hover) {
        return false;
    }
    pad = PortMenu_IsOpen() ? 0 : g_pads[0].pressed;
    px = PLAYER.posX.i.hi + g_Tilemap.scrollX.i.hi;
    py = PLAYER.posY.i.hi + g_Tilemap.scrollY.i.hi;
    px += pad & PAD_LEFT ? -HOVER_SPEED : pad & PAD_RIGHT ? HOVER_SPEED : 0;
    py += pad & PAD_UP ? -HOVER_SPEED : pad & PAD_DOWN ? HOVER_SPEED : 0;
    KeepInRoom(&px, &py);
    PLAYER.posX.i.hi = px - g_Tilemap.scrollX.i.hi;
    PLAYER.posY.i.hi = py - g_Tilemap.scrollY.i.hi;
    PLAYER.velocityX = PLAYER.velocityY = 0;
    // the walk-in lock of the arrival only runs down in the player update;
    // frozen, it would refuse APPLY NOW
    g_Player.demo_timer = 0;
    PLAYER.hitFlags = 0;
    PLAYER.hitPoints = 0;
    s_Hover = InWall(PLAYER.posX.i.hi, PLAYER.posY.i.hi) ? 2 : 1;
    // buttonMask[2]: the pad button of jump (D_800ACE00[2] = PAD_CROSS)
    if ((s_Hover == 1 && !PortMenu_IsOpen() &&
         (g_pads[0].tapped & g_Settings.buttonMask[2])) ||
        g_CutsceneHasControl) { // a scene needs the player update
        if (s_Hover == 2) {
            LeaveWall();
        }
        s_Hover = 0;
        PLAYER.blendMode = blend;
        PLAYER.hitboxState = hitbox;
        PLAYER.zPriority = z;
        // jump is held for the next update: this press is no jump
        g_Player.padPressed = PAD_CROSS;
        fprintf(stderr, "[cheat] warp hover: end at %d,%d\n", px, py);
        return false;
    }
    PLAYER.blendMode = BLEND_TRANSP;
    PLAYER.zPriority = 0x1C0; // in front of the wall that holds him
    PLAYER.hitboxState = 0;
    g_Player.padPressed = g_Player.padTapped = 0;
    return true;
}

int Cheat_Hovering(void) { return s_Hover; }

// Engine_Init: a reload at the same pixel (APPLY NOW, the wide view rebuild)
// while hovering checks the wall again.
void Cheat_HoverReload(void) {
    if (s_Hover) {
        s_Hover = 0;
        s_WarpArriving = 1;
    }
}

static int Cheat_Character(void) {
    switch (g_Cheat.character) {
    case CHEAT_CHAR_ALUCARD:
        return PLAYER_ALUCARD;
    case CHEAT_CHAR_RICHTER:
    case CHEAT_CHAR_RICHTER_SATURN:
        return PLAYER_RICHTER;
#ifdef USE_PLAYER_MARIA
    case CHEAT_CHAR_MARIA_PSP:
        return PLAYER_MARIA;
#endif
#ifdef USE_SATURN_MARIA
    case CHEAT_CHAR_MARIA_SATURN:
        return PLAYER_MARIA_SATURN;
#endif
    }
    return g_CheatSaveChar;
}

// which of the two Richters the choice means; "Game" is the save's own
static int WantCoat(void) {
    if (g_Cheat.character == CHEAT_CHAR_GAME) {
        return g_RicSaturnSave && RicSaturnHere();
    }
    return g_Cheat.character == CHEAT_CHAR_RICHTER_SATURN;
}

static int CharacterBuilt(int v) {
    if (v == CHEAT_CHAR_RICHTER_SATURN) {
        return RicSaturnHere(); // needs the player's Saturn disc
    }
#ifdef USE_PLAYER_MARIA
    if (v == CHEAT_CHAR_MARIA_PSP) {
        return 1;
    }
#endif
#ifdef USE_SATURN_MARIA
    if (v == CHEAT_CHAR_MARIA_SATURN) {
        return 1;
    }
#endif
    return v >= CHEAT_CHAR_GAME && v <= CHEAT_CHAR_RICHTER;
}

int Cheat_CharacterNext(int v, int dir) {
    if (!dir) {
        return CharacterBuilt(v) ? v : CHEAT_CHAR_GAME;
    }
    do {
        v = (v + dir + CHEAT_CHAR_N) % CHEAT_CHAR_N;
    } while (!CharacterBuilt(v));
    return v;
}

int Cheat_TakeMusicRestart(void) {
    int r = s_MusicRestart;
    s_MusicRestart = 0;
    return r;
}

static void FillInventory(void) {
    s32 i;
    // the game's own demo inventory (InitStatsAndGear, 5F60C.c), but a relic
    // that is already found keeps its on/off state
    for (i = 0; i < LEN(g_Status.relics); i++) {
        if (!(g_Status.relics[i] & RELIC_FLAG_FOUND)) {
            g_Status.relics[i] = RELIC_FLAG_FOUND;
            if (g_RelicDefs[i].unk0C == 0) {
                g_Status.relics[i] |= RELIC_FLAG_ACTIVE;
            }
        }
    }
    for (i = 0; i < NUM_HAND_ORDER; i++) { // the PS1's and the Saturn's
        u8 id = g_Status.equipHandOrder[i];
        // without the Saturn's stages these four are clones of a PS1 item
        if (IS_SATURN_HAND_ITEM(id) && !Saturn_Installed()) {
            continue;
        }
        if (g_Status.equipHandCount[id] < 50) {
            g_Status.equipHandCount[id] = 50;
        }
    }
    for (i = 0; i < 90; i++) {
        if (g_Status.equipBodyCount[i] < 1) {
            g_Status.equipBodyCount[i] = 1;
        }
    }
    fprintf(stderr, "[cheat] inventory filled\n");
}

// 100% MAP: the explored bits of every cell the game's map (F_MAP.BIN, at
// CASTLE_MAP_PTR) draws, in both castles, as walking there would set them
// (func_800F2014, 5087C.c). The inverted half holds the cell turned by 180
// degrees. g_RoomCount counts each new bit: 945 cells a castle, 1890 in all
// (the status page shows 200.6 %). A save keeps the map.
void func_800F2120(void); // 5087C.c: redraw the map of this castle
static void RevealMap(void) {
    const u8* bp = (const u8*)CASTLE_MAP_PTR;
    int x, y, half, cx, cy, bit, idx, n = 0;
    u8 t;
    for (y = 0; y < 64; y++) {
        for (x = 0; x < 64; x++) {
            // the centre texel (2, 2) of the cell's 4x4 texels
            t = bp[(y * 4 + 2) * WIDTH_OF_MAP_ROW_IN_BYTES + x * 2 + 1] & 15;
            for (half = 0; t && half < 2; half++) {
                cx = half ? 63 - x : x;
                cy = half ? 63 - y : y;
                bit = 1 << ((3 - (cx & 3)) * 2);
                idx = (cx >> 2) + cy * 16 + half * 0x400;
                if (!(g_CastleMap[idx] & bit)) {
                    g_CastleMap[idx] |= bit;
                    g_RoomCount++;
                    n++;
                }
            }
        }
    }
    if (n) {
        func_800F2120();
    }
    fprintf(stderr, "[cheat] map: %d cells revealed, %d rooms\n", n,
            (int)g_RoomCount);
}

// Called on every vsync.
void Cheat_OnFrame(void) {
    static int filled; // once per load of a save or a new game
    static int mapped; // the same for 100% MAP
    static int levelled, levelledFam; // and the level 99 cheats
    static int lastItems, lastMap, lastLevel, lastFamLevel;
    const int wantLevel = g_Cheat.maxLevel || g_Cheat.alucardLevel;
    const int wantFamLevel = g_Cheat.maxLevel || g_Cheat.familiarLevel;
    // a cheat in the open L3+R3 menu is only a choice: it acts, and marks the
    // save, after the menu closes
    const bool menu = PortMenu_IsOpen();
    // room_stitch changed in the menu: once, in play after the menu closes.
    // 2 (the scan, a test) is ini-only: the menu row cycles through it, but
    // it never reloads the stage; it waits for the next stage load
    static int stitchAsk;
    const bool stitchReload = Wide_StitchReload(
        &stitchAsk, menu,
        g_GameState == Game_Play && g_GameStep == Play_Default &&
            g_GameEngineStep == Engine_Normal,
        g_RoomStitch == 2 ? g_RoomStitchUsed : g_RoomStitch, g_RoomStitchUsed);

    // latch an off seen in the open menu: on again fills again after the close
    lastItems &= !!g_Cheat.items;
    lastMap &= !!g_Cheat.map;
    lastLevel &= wantLevel;
    lastFamLevel &= wantFamLevel;
    if (!menu && !!g_Cheat.items != lastItems) { // ON and SESSION are both on
        lastItems = !!g_Cheat.items;
        filled = 0; // switched on again in the menu: fill again
    }
    if (!menu && !!g_Cheat.map != lastMap) {
        lastMap = !!g_Cheat.map;
        mapped = 0;
    }
    if (!menu && wantLevel != lastLevel) {
        lastLevel = wantLevel;
        levelled = 0;
    }
    if (!menu && wantFamLevel != lastFamLevel) {
        lastFamLevel = wantFamLevel;
        levelledFam = 0;
    }

    if (g_GameState != Game_Play) {
        filled = mapped = levelled = levelledFam = 0;
        // a reload marker left by a cancelled reload must not skip a real load
        s_RoomReloadFacing = -1;
        s_ReloadStage = false;
        if (g_GameState != Game_NowLoading) {
            // game over or title: the next load brings its own record and
            // flags, a restore would write the old save's into it
            s_Rematch.boss = -1;
            s_Hover = s_WarpArriving = s_WarpStand = 0;
        }
        return;
    }
    if (g_GameStep != Play_Default || g_GameEngineStep != Engine_Normal) {
        return;
    }
    RematchWatch();
    // both pending: the stage reload wins, it rebuilds the room too (the
    // stitch flag is consumed by Wide_StitchReload, a rebuild first lost it)
    if (stitchReload && ReloadRoom(true)) {
        return;
    }
    if (Wide_RoomRebuildPending() && Cheat_ReloadLastRoom()) {
        return;
    }
    {
        // MUSIC changed in the menu: stop the track, then play it again
        static int musicStop;
        // a silent save room (after a load) stays silent; boss rooms set
        // stopMusicFlag too, with their track playing
        // only a track that plays now: one that a script faded or paused
        // must stay silent, or its wait for silence never ends (a loop)
        if (Music_TakeSwitch() && currentMusicId != 0 &&
            g_PlayingXaBgmId == currentMusicId - 0x300 && !D_8013B61C &&
            func_80133950()) {
            fprintf(stderr, "[music] switch: track %X again\n",
                    (int)currentMusicId);
            PlaySfx(0xA); // SET_STOP_MUSIC
            musicStop = 1;
        } else if (musicStop && !func_80131F68()) { // the fade-out is over
            musicStop = 0;
            PlaySfx(currentMusicId);
        }
    }
    {
        // tests: SOTN_TEST_EXP=N sets the experience once, 300 frames into
        // play (the editor /gain call, which the Windows build lacks)
        static int expWait, expDone, bossWait, dieWait, knockWait, warpWait;
        static int charWait, killWait;
        const char* e;
        // SOTN_TEST_CHAR=N changes the hero 200 play frames in, through the
        // same full reload as the port menu. It makes hidden tests stable.
        e = getenv("SOTN_TEST_CHAR");
        if (e && ++charWait == 200) {
            int want = atoi(e);
            if (want >= 0 && want < CHEAT_CHAR_N) {
                g_Cheat.character = want;
                fprintf(stderr, "[test] character: %s\n",
                        Cheat_ApplyCharacter() ?: "ok");
            }
        }
        e = getenv("SOTN_TEST_EXP");
        if (e && !expDone && ++expWait == 300) {
            expDone = 1;
            g_Status.exp = atoi(e);
        }
        // SOTN_TEST_DIE=N: the hit points drop to 0 at play frame N (the
        // game over screen, in a hidden test)
        e = getenv("SOTN_TEST_DIE");
        if (e && ++dieWait == atoi(e)) {
#ifdef USE_SATURN_MARIA
            if (g_PlayableCharacter == PLAYER_MARIA_SATURN) {
                SatMariaHitTest(1000, 1);
            } else
#endif
            {
                g_Status.hp = 0;
            }
            g_GameEngineStep = Engine_10;
            g_MenuStep = 0;
        }
        // SOTN_TEST_KNOCK=N: a hit every N play frames, facing right (thrown
        // left; a test of the room edge)
        e = getenv("SOTN_TEST_KNOCK");
        if (e && ++knockWait > 800 && knockWait % atoi(e) == 0) {
#ifdef USE_SATURN_MARIA
            if (g_PlayableCharacter == PLAYER_MARIA_SATURN) {
                SatMariaHitTest(12, 0);
            } else
#endif
            {
                PLAYER.facingLeft = 0;
                g_Player.unk18 = 0;
                SetPlayerStep(Player_Hit);
            }
        }
        // SOTN_TEST_REALHIT=1: log the first real enemy HP drop after 400
        // play frames. Used by hidden NP3 damage evidence.
        {
            static int realHitWait, realHitLogged;
            static s32 realHitLastHp = -1;
            e = getenv("SOTN_TEST_REALHIT");
            if (e && atoi(e) && !realHitLogged) {
                if (realHitLastHp < 0 || ++realHitWait < 400) {
                    realHitLastHp = g_Status.hp;
                } else if (g_Status.hp < realHitLastHp) {
                    fprintf(stderr, "[test] realhit: hp %d -> %d (%d)\n",
                            (int)realHitLastHp, (int)g_Status.hp,
                            (int)(realHitLastHp - g_Status.hp));
                    realHitLogged = 1;
                } else {
                    realHitLastHp = g_Status.hp;
                }
            }
        }
        // SOTN_TEST_WARP=stage:room:cx:cy: the teleport of the editor, 400
        // play frames in
        e = getenv("SOTN_TEST_WARP");
        if (e && ++warpWait == 400) {
            int st, rm, cx, cy;
            if (sscanf(e, "%d:%d:%d:%d", &st, &rm, &cx, &cy) == 4) {
                fprintf(stderr, "[test] warp: %s\n",
                        Cheat_Warp(st, rm, cx, cy) ?: "ok");
            }
        }
        // SOTN_TEST_BOSS=N: the boss list entry N, as the map menu does it
        e = getenv("SOTN_TEST_BOSS");
        if (e && ++bossWait == 400) {
            // SOTN_TEST_HEAD=N: head item N first (0x22: the Spectacles,
            // the good path after the Richter fight)
            if (getenv("SOTN_TEST_HEAD") && *getenv("SOTN_TEST_HEAD")) {
                g_Status.equipment[HEAD_SLOT] = atoi(getenv("SOTN_TEST_HEAD"));
            }
            // SOTN_TEST_SEEN=N: these "scene seen" bits of the settings
            // (the stock Start skip of a scene seen before)
            if (getenv("SOTN_TEST_SEEN") && *getenv("SOTN_TEST_SEEN")) {
                g_Settings.D_8003CB04 |= strtoul(getenv("SOTN_TEST_SEEN"), NULL, 0);
            }
            fprintf(stderr, "[test] boss %d: %s\n", atoi(e),
                    Cheat_WarpBoss(atoi(e)) ?: "ok");
        }
        // SOTN_TEST_KILL=N: at play frame N, the boss of SOTN_TEST_BOSS dies
        // as from a hit (its death and the dialogue after it, in a hidden test)
        e = getenv("SOTN_TEST_KILL");
        // SOTN_TEST_HP=H: at frame N the boss gets H hit points (BO6: Richter's
        // phase two and its dialogue), and dies 1500 frames later
        const char* hp = getenv("SOTN_TEST_HP");
        const bool lowHp = hp && *hp;
        if (e && getenv("SOTN_TEST_BOSS") &&
            (++killWait == atoi(e) ||
             (lowHp && killWait == atoi(e) + 1500))) {
            int k, enemy = g_CheatBosses[atoi(getenv("SOTN_TEST_BOSS"))].enemy[0];
            // SOTN_TEST_KILLID=N: this enemy instead (0x147: the Shaft orb
            // over Richter, the good path)
            if (getenv("SOTN_TEST_KILLID") && *getenv("SOTN_TEST_KILLID")) {
                enemy = strtol(getenv("SOTN_TEST_KILLID"), NULL, 0);
            }
            for (k = 0; k < TOTAL_ENTITY_COUNT; k++) {
                if (g_Entities[k].entityId && g_Entities[k].enemyId == enemy) {
                    fprintf(stderr, "[test] kill: enemy %03X in slot %d\n",
                            enemy, k);
                    if (lowHp && killWait == atoi(e)) {
                        g_Entities[k].hitPoints = atoi(hp);
                        break;
                    }
                    g_Entities[k].hitPoints = 0;
                    g_Entities[k].flags |= FLAG_DEAD;
                    break;
                }
            }
        }
    }
    if (menu) {
        return;
    }
    if (CheatOn()) {
        s_CheatUsed = 1;
    }
    // not in the prologue: Alucard's game starts with new stats after it
    if (wantLevel && !levelled && g_StageId != STAGE_ST0 &&
        !g_Player.demo_timer) {
        levelled = 1;
        MaxAlucard();
    }
    if (wantFamLevel && !levelledFam && g_StageId != STAGE_ST0 &&
        !g_Player.demo_timer) {
        levelledFam = 1;
        MaxFamiliars();
    }
    if (g_Cheat.map && !mapped && g_StageId != STAGE_ST0) {
        mapped = 1;
        RevealMap();
    }
    if (g_Cheat.refill || g_Cheat.hp) {
        g_Status.hp = g_Status.hpMax;
    }
    if (g_Cheat.refill || g_Cheat.mp) {
        g_Status.mp = g_Status.mpMax;
    }
    if (g_Cheat.refill || g_Cheat.hearts) {
        g_Status.hearts = g_Status.heartsMax;
    }
    // the player update skips a hit while this timer runs; Richter and Maria
    // have their PL_T_INVINCIBLE at the same index 14 (ric_shared.h,
    // maria_common.h)
    if (g_Cheat.invincible &&
        g_Player.timers[ALU_T_INVINCIBLE_CONSUMABLES] < 4) {
        g_Player.timers[ALU_T_INVINCIBLE_CONSUMABLES] = 4;
    }
    // A 999 stat switched, or a load brought the real total: compute the
    // stats, the attack and the defense again (no real total reaches 999)
    for (int i = 0; i < 4; i++) {
        if ((g_Status.statsTotal[i] == 999) != !!CHEAT_STAT(i)) {
            void make_all(void); // menu.c
            make_all();
            break;
        }
    }
    if (g_PlayableCharacter != PLAYER_ALUCARD) {
        if (g_Cheat.items && !filled) {
            filled = 1;
            FillInventory(); // kept for the owner of the save
            if (!g_Status.subWeapon) { // as InitStatsAndGear; Maria has 4
                g_Status.subWeapon =
                    (rand() % (g_PlayableCharacter == PLAYER_MARIA ? 4 : 9)) + 1;
            }
        }
        return; // no mist form: MIST WALLS does nothing
    }
    if (g_Cheat.walls) {
        // mist needs Form of Mist; Power of Mist makes it last 100000
        // frames; full MP: no drain
        g_Status.relics[RELIC_FORM_OF_MIST] |=
            RELIC_FLAG_FOUND | RELIC_FLAG_ACTIVE;
        g_Status.relics[RELIC_POWER_OF_MIST] |=
            RELIC_FLAG_FOUND | RELIC_FLAG_ACTIVE;
        if (g_Player.status & PLAYER_STATUS_MIST_FORM) { // spells still cost MP
            g_Status.mp = g_Status.mpMax;
        }
    }
    if (g_Cheat.items && !filled) {
        filled = 1;
        FillInventory();
    }
}

// A new game sets ST0 for Alucard (select.c); with the cheat the stage load
// after the intro video takes NO3, as the end of the prologue does
// (prologue_scroll.c).
void Cheat_SkipPrologue(void) {
    if (g_Cheat.skipPrologue && g_StageId == STAGE_ST0 &&
        g_DemoMode == Demo_None && g_PlayableCharacter == PLAYER_ALUCARD) {
        g_StageId = STAGE_NO3;
        fprintf(stderr, "[cheat] prologue skipped: NO3\n");
    }
}

// Teleport. The door path of the game does the load (5087C.c); this file
// gives it the stage, the room and the player position.
struct WarpTarget g_WarpTarget;
s32 g_WarpWhite;

const char* Castle_StageName(int stage) {
    int i;
    for (i = 0; i < g_CastleStageCount; i++) {
        if (g_CastleStages[i].id == stage) {
            return g_CastleStages[i].name;
        }
    }
    return "?";
}

const char* Castle_ZoneName(int stage) {
    static const struct {
        u8 id;
        const char* name;
    } zones[] = {
        {STAGE_NO0, "Marble Gallery"},
        {STAGE_NO1, "Outer Wall"},
        {STAGE_LIB, "Long Library"},
        {STAGE_CAT, "Catacombs"},
        {STAGE_NO2, "Olrox's Quarters"},
        {STAGE_CHI, "Abandoned Mine"},
        {STAGE_DAI, "Royal Chapel"},
        {STAGE_NP3, "Castle Entrance"},
        {STAGE_CEN, "Center Cube"},
        {STAGE_NO4, "Underground Caverns"},
        {STAGE_ARE, "Colosseum"},
        {STAGE_TOP, "Castle Keep"},
        {STAGE_NZ0, "Alchemy Laboratory"},
        {STAGE_NZ1, "Clock Tower"},
        {STAGE_WRP, "Warp Room"},
        {STAGE_NO3, "Castle Entrance"},
        {STAGE_NO0 | STAGE_INVERTEDCASTLE_FLAG, "Black Marble Gallery"},
        {STAGE_NO1 | STAGE_INVERTEDCASTLE_FLAG, "Reverse Outer Wall"},
        {STAGE_LIB | STAGE_INVERTEDCASTLE_FLAG, "Forbidden Library"},
        {STAGE_CAT | STAGE_INVERTEDCASTLE_FLAG, "Floating Catacombs"},
        {STAGE_NO2 | STAGE_INVERTEDCASTLE_FLAG, "Death Wing's Lair"},
        {STAGE_CHI | STAGE_INVERTEDCASTLE_FLAG, "Cave"},
        {STAGE_DAI | STAGE_INVERTEDCASTLE_FLAG, "Anti-Chapel"},
        {STAGE_NP3 | STAGE_INVERTEDCASTLE_FLAG, "Reverse Entrance"},
        {STAGE_CEN | STAGE_INVERTEDCASTLE_FLAG, "Reverse Center Cube"},
        {STAGE_NO4 | STAGE_INVERTEDCASTLE_FLAG, "Reverse Caverns"},
        {STAGE_ARE | STAGE_INVERTEDCASTLE_FLAG, "Reverse Colosseum"},
        {STAGE_TOP | STAGE_INVERTEDCASTLE_FLAG, "Reverse Castle Keep"},
        {STAGE_NZ0 | STAGE_INVERTEDCASTLE_FLAG, "Necromancy Laboratory"},
        {STAGE_NZ1 | STAGE_INVERTEDCASTLE_FLAG, "Reverse Clock Tower"},
        {STAGE_WRP | STAGE_INVERTEDCASTLE_FLAG, "Reverse Warp Room"},
        {STAGE_ID_SATURN_15, "Underground Garden"},
        {STAGE_ID_SATURN_16, "Cursed Prison"},
        {STAGE_ID_SATURN_WARP, "Warp Room"},
        {STAGE_ID_REVERSE_SATURN_15, "Hell Garden"},
        {STAGE_ID_REVERSE_SATURN_16, "Soul Prison"},
    };
    int i;
    for (i = 0; i < LEN(zones); i++) {
        if (zones[i].id == stage) {
            return zones[i].name;
        }
    }
    return "";
}

extern s32 g_WarpMapCursor[3]; // port_menu.c: 1 while a portal warp map shows

// Why a warp cannot start now, as a line for the player (the port menu has
// the uk words, port_menu.c WhyWord), or NULL. The castle map screen (SELECT)
// does not refuse: StartWarp closes it first. The warp map of a portal does
// (its own pick code owns the screen), and so does the pause menu.
const char* Cheat_WarpRefusal(void) {
    if (g_GameState != Game_Play) {
        return "start or load a game first";
    }
    if (g_GameStep != Play_Default || D_8003C730 != 0 || g_WarpTarget.active) {
        return "the game is busy";
    }
    if (g_GameEngineStep == Engine_Map && g_WarpMapCursor[0]) {
        return "close the map first";
    }
    if (g_GameEngineStep == Engine_Menu || g_GameEngineStep == Engine_0x70) {
        return "close the pause menu first";
    }
    if (g_GameEngineStep != Engine_Normal && g_GameEngineStep != Engine_Map) {
        return "the game is busy";
    }
    if (g_DemoMode != Demo_None || g_CutsceneHasControl) {
        return "the game is busy";
    }
    if (g_Player.status & PLAYER_STATUS_DEAD) {
        return "you are dead";
    }
    if (g_StageId == STAGE_ST0) {
        return "not in the prologue";
    }
    return NULL;
}

static const struct CastleRoom* FindRoom(int stage, int room) {
    int i;
    for (i = 0; i < g_CastleRoomCount; i++) {
        if (g_CastleRooms[i].stage == stage && g_CastleRooms[i].room == room) {
            return &g_CastleRooms[i];
        }
    }
    return NULL;
}

// check 0: a boss door spot, the player arrives on foot as it is
static void StartWarp(int stage, int room, int cx, int cy, int check) {
    if (g_GameEngineStep == Engine_Map) { // the castle map screen: close it
        g_api.SetFadeMode(FADE_HIDE_MAP);
        D_800974A4 = 0;
        g_PauseAllowed = true;
        g_Player.padPressed |= PAD_SHAPES | PAD_SHOULDERS;
        g_GameEngineStep = Engine_Normal;
    }
    g_WarpTarget = (struct WarpTarget){1, stage, room, cx, cy};
    // ON FOR THIS SESSION: sotn.ini keeps it off
    if (!g_Cheat.items) {
        g_Cheat.items = 2;
    }
    s_CheatUsed = 1;
    s_Hover = 0;
    s_WarpArriving = check;
    s_WarpStand = 0;
    D_80097C98 = 0;
    D_8006C374 = 0; // 0x2C would force STAGE_TOP in Engine_Init
    g_GameStep = Play_PrepareNextStage;
    fprintf(stderr, "[cheat] warp %s room %d cell %d,%d: start\n",
            Castle_StageName(stage), room, cx, cy);
}

// Only in Game_Play: the same load as a menu close (src/dra/menu.c)
bool Cheat_Equip(int hand, int item) {
    bool LoadWeaponPrg(s32 equipIndex);
    void InitWeapon(s32 itemSlot);
    void CheckWeaponCombo(void);
    void make_all(void);
    extern Equipment g_EquipDefs[];
    u32* held = g_Status.equipment;

    // the menu's two-hand rule: a two-handed item takes both hands, and taking
    // it off empties the other hand
    if (g_EquipDefs[held[hand]].itemCategory == ITEM_TWOHAND) {
        held[1 - hand] = 0;
    }
    if (g_EquipDefs[item].itemCategory == ITEM_TWOHAND) {
        held[1 - hand] = item;
    }
    held[hand] = item;
    const bool ok = LoadWeaponPrg(0) && LoadWeaponPrg(1);
    InitWeapon(0);
    InitWeapon(1);
    CheckWeaponCombo(); // shield rod + shield, two Heaven Swords
    make_all();         // attack and defense
    return ok;
}

const char* Cheat_Warp(int stage, int room, int cx, int cy) {
    const struct CastleRoom* r = FindRoom(stage, room);
    const char* why = Cheat_WarpRefusal();

    if (!why && SaturnStageMissing(stage)) {
        why = "that stage is not installed";
    }
    if (!why && !r) {
        why = "pick another room";
    }
    if (!why && (cx < r->left || cx > r->right || cy < r->top || cy > r->bottom)) {
        why = "pick another room";
    }
    if (why) {
        fprintf(stderr, "[cheat] warp %s room %d cell %d,%d: refused, %s\n",
                Castle_StageName(stage), room, cx, cy, why);
        return why;
    }
    StartWarp(stage, room, cx, cy, 1);
    return NULL;
}

// The start of a stage (the port menu's list): its first room in the game's
// room list, at the bottom left cell. In a wall there, the player hovers
// (Cheat_WarpHover). Stages whose
// first room is no start name their room here: DAI 1 is the spike
// corridor (DAI 11: the chapel stairs), NZ1 0 the Karasuman room and RNZ1 0
// the Darkwing Bat room (room 11: next to the Outer Wall).
const char* Cheat_WarpStart(int stage) {
    static const u8 start[][2] = {
        {STAGE_DAI, 11}, {STAGE_NZ1, 11}, {STAGE_RNZ1, 11}};
    int i, want = -1;
    if (SaturnStageMissing(stage)) {
        return "that stage is not installed";
    }
    for (i = 0; i < LEN(start); i++) {
        if (stage == start[i][0]) {
            want = start[i][1];
        }
    }
    for (i = 0; i < g_CastleRoomCount; i++) {
        const struct CastleRoom* r = &g_CastleRooms[i];
        if (r->stage == stage && (want < 0 || r->room == want)) {
            return Cheat_Warp(stage, r->room, r->left, r->bottom);
        }
    }
    return "pick another room";
}

// The boss list of the port menu. stage, room, px, py: where the game's
// boss door puts the player (the D_800A245C row that g_RoomBossTeleports
// names, 5087C.c), or a spot inside the fight trigger of a boss in a castle
// stage; Scylla: BO3 room 0, past the Wyrm of room 1. Doppleganger10,
// Lesser Demon, Minotaurus and Olrox come when the player walks in.
// The player arrives on foot (no hover, no refill: a real fight).
// host, host_room: its castle room on the map (0xFF: none, DRE).
// event and flags: what the boss checks to stay away once beaten.
#define NO_EVENT 0xFF
#define BOSS(e0, e1, e2, st, rm, x, y, h, hr, ev, f0, f1, b)                   \
    { {e0, e1, e2}, st, rm, x, y, h, hr, ev, b, {f0, f1} }
const struct CheatBoss g_CheatBosses[] = {
    BOSS(0x0F3, 0x0FE, 0, STAGE_NZ0, 16, 672, 384, STAGE_NZ0, 16,
         TIMEATTACK_EVENT_SLOGRA_GAIBON_DEFEAT, 0, 0, 20),
    BOSS(0x0FD, 0, 0, STAGE_BO4, 0, 16, 132, STAGE_NO1, 11, NO_EVENT, 0, 0, 33),
    BOSS(0x017, 0, 0, STAGE_LIB, 0, 512, 640, STAGE_LIB, 0,
         TIMEATTACK_EVENT_LESSER_DEMON_DEFEAT, 0, 0, 79),
    BOSS(0x0CB, 0x0CE, 0, STAGE_BO2, 0, 16, 132, STAGE_ARE, 5, NO_EVENT, 0, 0,
         73),
    BOSS(0x118, 0, 0, STAGE_NZ1, 0, 128, 160, STAGE_NZ1, 0,
         TIMEATTACK_EVENT_KARASUMAN_DEFEAT, 0, 0, 86),
    BOSS(
        0x032, 0, 0, STAGE_BO0, 0, 496, 132, STAGE_NO2, 12, NO_EVENT, 0, 0, 91),
    BOSS(0x127, 0, 0, STAGE_BO1, 0, 496, 132, STAGE_CAT, 3, NO_EVENT, 0, 0, 97),
    BOSS(0x12C, 0, 0, STAGE_BO5, 0, 16, 132, STAGE_DAI, 4, NO_EVENT, 0, 0, 65),
    BOSS(0x11F, 0, 0, STAGE_BO3, 0, 24, 132, STAGE_NO4, 28,
         TIMEATTACK_EVENT_SCYLLA_DEFEAT, SCYLLA_DEFEATED, SCYLLA_WYRM_DEFEATED,
         58),
    BOSS(0x156, 0, 0, STAGE_DRE, 0, 16, 180, 0xFF, 0, NO_EVENT, 0, 0, 92),
    BOSS(0x16B, 0, 0, STAGE_BO7, 0, 16, 132, STAGE_CHI, 2, NO_EVENT, 0, 0, 89),
    BOSS(0x133, 0, 0, STAGE_BO6, 0, 240, 179, STAGE_TOP, 2, NO_EVENT,
         SHAFT_ORB_DEFEATED, 0, 139),
    BOSS(0x148, 0x14E, 0x151, STAGE_RBO0, 0, 496, 132, STAGE_RARE, 5, NO_EVENT,
         0, 0, 132),
    BOSS(0x144, 0, 0, STAGE_RBO1, 0, 1008, 388, STAGE_RNZ0, 16, NO_EVENT, 0, 0,
         135),
    BOSS(0x164, 0, 0, STAGE_RBO2, 0, 16, 132, STAGE_RCHI, 2, NO_EVENT, 0, 0,
         143),
    BOSS(0x16E, 0, 0, STAGE_RBO3, 0, 16, 132, STAGE_RDAI, 4, NO_EVENT, 0, 0,
         129),
    BOSS(0x172, 0, 0, STAGE_RBO4, 0, 16, 132, STAGE_RNO1, 11, NO_EVENT, 0, 0,
         130),
    BOSS(0x174, 0, 0, STAGE_RBO5, 0, 16, 132, STAGE_RNO4, 28, NO_EVENT, 0, 0,
         128),
    BOSS(0x10B, 0, 0, STAGE_RBO7, 0, 496, 132, STAGE_RNO2, 12, NO_EVENT, 0, 0,
         126),
    BOSS(0x0C6, 0, 0, STAGE_RBO8, 0, 496, 132, STAGE_RCAT, 3, NO_EVENT, 0, 0,
         141),
    BOSS(0x111, 0, 0, STAGE_RNZ1, 0, 128, 160, STAGE_RNZ1, 0,
         TIMEATTACK_EVENT_DARKWING_BAT_DEFEAT, 0, 0, 109),
    BOSS(0x15F, 0, 0, STAGE_RCEN, 1, 384, 440, STAGE_RCEN, 1, NO_EVENT, 0, 0,
         144),
    BOSS(0x17B, 0, 0, STAGE_RBO6, 2, 128, 77, STAGE_RCEN, 1, NO_EVENT, 0, 0,
         145),
#ifdef ENABLE_SATURN_STAGES
    // Saturn only: Skeleton Leader (TekiInit 0x194), the controller of the
    // fight is the room's layout entity 1, g_CastleFlags[0x167] bit 7 keeps
    // him dead (src/st/stage15/e_mod_boss.h); no bestiary picture (255)
    BOSS(0x194, 0, 0, STAGE_ID_SATURN_15, 2, 40, 176, STAGE_ID_SATURN_15, 2,
         NO_EVENT, 0x167, 0, 255),
#endif
#ifdef USE_MARIA_BOSS_PSP
    // the PSP Maria fight (maria_boss = psp): left of the chamber lift, as
    // the spawn point cen-maria-boss; walking onto the lift starts the scene.
    // The chamber plays it while both flags are 0 (e_chamber.c step 0); a
    // non-Alucard hero gets no scene
    BOSS(ENEMY_MARIA, 0, 0, STAGE_CEN, 1, 300, 560, STAGE_CEN, 1, NO_EVENT,
         MET_MARIA_IN_CEN, INVERTED_CASTLE_UNLOCKED, 255),
#endif
};
const int g_CheatBossCount = LEN(g_CheatBosses);

// A rematch: the record and the flags of a beaten boss are 0 while the
// player stays in its stage (a boss in a castle stage: its room), so the
// boss comes back; then they get their old values, also after a new win.
// A save made in that time gets the old values too (Cheat_RematchSave).

// the old record and flags of the rematch into records and flags
static void RematchPut(s32* records, u8* flags) {
    const struct CheatBoss* b = &g_CheatBosses[s_Rematch.boss];
    int k;
    if (b->event != NO_EVENT && s_Rematch.record) {
        records[b->event] = s_Rematch.record;
    }
    for (k = 0; k < 2; k++) {
        if (b->flag[k] && s_Rematch.old[k]) {
            flags[b->flag[k]] = s_Rematch.old[k];
        }
    }
    if (b->stage == STAGE_RCEN) {
        flags[SHAFT_FIGHT_CS_UNK1] = s_Rematch.seen;
    }
}

void Cheat_RematchSave(s32* records, u8* flags) {
    if (s_Rematch.boss >= 0) {
        RematchPut(records, flags);
        fprintf(stderr, "[cheat] boss %d: the save keeps record %d\n",
                s_Rematch.boss, s_Rematch.record);
    }
}

static void RematchEnd(void) {
    if (s_Rematch.boss < 0) {
        return;
    }
    RematchPut(g_Settings.timeAttackRecords, g_CastleFlags);
    fprintf(stderr, "[cheat] boss %d: record %d and flags back\n",
            s_Rematch.boss, s_Rematch.record);
    s_Rematch.boss = -1;
}

// Once a frame in play: the end of a rematch, and one log line when the
// boss entity is there (the boss list test).
static void RematchWatch(void) {
    const struct CheatBoss* b;
    int i;
    if (s_Rematch.boss < 0 || g_WarpTarget.active) {
        return;
    }
    b = &g_CheatBosses[s_Rematch.boss];
    if (!s_Rematch.arrived) {
        s_Rematch.arrived = g_StageId == b->stage;
        s_Rematch.room = g_LastRoom.room;
        if (s_Rematch.arrived && b->stage == STAGE_RCEN) {
            // The boss warp skips the intro that fades out the room music.
            PlaySfx(SET_STOP_MUSIC);
        }
        return;
    }
    if (g_StageId != b->stage ||
        (b->stage == b->host && g_LastRoom.room != s_Rematch.room)) {
        RematchEnd();
        return;
    }
    if (s_Rematch.arrived > 1200) {
        return;
    }
    for (i = 0; i < TOTAL_ENTITY_COUNT; i++) {
        if (g_Entities[i].entityId && g_Entities[i].enemyId == b->enemy[0] &&
            g_Entities[i].hitPoints > 0) {
            fprintf(stderr,
                    "[cheat] boss %d: enemy %03X in slot %d, hp %d, %d frames "
                    "after the arrival\n",
                    s_Rematch.boss, b->enemy[0], i, g_Entities[i].hitPoints,
                    s_Rematch.arrived);
            s_Rematch.arrived = 1201;
            return;
        }
    }
    if (++s_Rematch.arrived > 1200) {
        fprintf(stderr, "[cheat] boss %d: enemy %03X not seen in 20 s\n",
                s_Rematch.boss, b->enemy[0]);
    }
}

const char* Cheat_WarpBoss(int i) {
    const struct CheatBoss* b = &g_CheatBosses[i];
    const char* why = Cheat_WarpRefusal();
    int k;
    if (!why && SaturnStageMissing(b->stage)) {
        why = "that stage is not installed";
    }
    if (why) {
        fprintf(stderr, "[cheat] boss %d: refused, %s\n", i, why);
        return why;
    }
    RematchEnd();
    if (getenv("SOTN_TEST_BEATEN")) { // a test: as on a finished save
        if (b->event != NO_EVENT) {
            g_Settings.timeAttackRecords[b->event] = 1;
        }
        for (k = 0; k < 2; k++) {
            g_CastleFlags[b->flag[k]] |= b->flag[k] ? 1 : 0;
        }
    }
    s_Rematch.boss = i;
    s_Rematch.arrived = 0;
    s_Rematch.record = 0;
    if (b->event != NO_EVENT) {
        s_Rematch.record = g_Settings.timeAttackRecords[b->event];
        g_Settings.timeAttackRecords[b->event] = 0;
    }
    for (k = 0; k < 2; k++) {
        s_Rematch.old[k] = b->flag[k] ? g_CastleFlags[b->flag[k]] : 0;
        if (b->flag[k]) {
            g_CastleFlags[b->flag[k]] = 0;
        }
    }
    fprintf(stderr, "[cheat] boss %d: record %d, flags %d %d cleared\n", i,
            s_Rematch.record, s_Rematch.old[0], s_Rematch.old[1]);
    s_Rematch.seen = g_CastleFlags[SHAFT_FIGHT_CS_UNK1];
    if (b->stage == STAGE_RCEN) {
        // the warp lands next to Shaft in his chamber, where the talk scene
        // (spawned below it) does not start: as after the talk, Shaft then
        // starts the fight when the player is near (e_shaft.c)
        g_CastleFlags[SHAFT_FIGHT_CS_UNK1] = 1;
    }
    StartWarp(b->stage, b->room, -1, -1, 0);
    g_WarpTarget.exact = 1;
    g_WarpTarget.px = b->px;
    g_WarpTarget.py = b->py;
    return NULL;
}

// LEVEL 99. Alucard gets the exp of level 99; the game's own level up
// (CheckAndDoLevelUp, 5D5BC.c) then raises the level one step at a time
// with its HP, MP and hearts gains.
static void MaxAlucard(void) {
    extern s32 g_ExpNext[];
    if (g_Status.exp < g_ExpNext[99]) {
        g_Status.exp = g_ExpNext[99];
    }
    // Level up here, silently. If the player loop does it, it spawns the
    // LEVEL UP effect, which drew broken textures (owner, 2026-11-26).
    {
        extern u32 CheckAndDoLevelUp(void);
        CheckAndDoLevelUp();
    }
    fprintf(stderr, "[cheat] max level\n");
}

// A familiar has only level and exp: no stats and no gains. The level is
// exp / 100 + 1, and 9899 is the exp cap (5D5BC.c).
static void MaxFamiliars(void) {
    for (int i = 0; i < NUM_FAMILIARS; i++) {
        g_Status.statsFamiliars[i].exp = 9899;
        g_Status.statsFamiliars[i].level = 99;
    }
    fprintf(stderr, "[cheat] familiars max level\n");
}

// The same status fields hold different gear and subweapons for each hero.
typedef struct {
    u32 hands[2];
    u32 worn[5];
    u32 subWeapon;
    u32 secondary; // PSP Maria's second animal or Alucard's Muramasa counter
} CharacterGear;

static CharacterGear s_Gear[PLAYER_MARIA_SATURN + 1];

void Cheat_ResetCharacter(void) {
    const CharacterGear empty = {
        .hands = {ITEM_EMPTY_HAND, ITEM_EMPTY_HAND},
        .worn = {ITEM_EMPTY_HEAD, ITEM_NO_ARMOR, ITEM_NO_CAPE,
                 ITEM_NO_ACCESSORY, ITEM_NO_ACCESSORY},
    };
    for (int i = 0; i < LEN(s_Gear); i++) {
        s_Gear[i] = empty;
    }
    g_Cheat.character = CHEAT_CHAR_GAME;
    g_RicSaturn = g_RicSaturnSave = 0; // the select screen and a load set them
    g_CheatSaveChar = g_PlayableCharacter;
    s_CheatUsed = 0; // a new game or a loaded save
}

static void LoadGear(PlayerStatus* status, const CharacterGear* gear) {
    memcpy(status->equipment, gear->hands, sizeof(gear->hands));
    memcpy(status->wornEquipment, gear->worn, sizeof(gear->worn));
    status->subWeapon = gear->subWeapon;
    status->D_80097C40 = gear->secondary;
}

static void StoreGear(CharacterGear* gear, const PlayerStatus* status) {
    memcpy(gear->hands, status->equipment, sizeof(gear->hands));
    memcpy(gear->worn, status->wornEquipment, sizeof(gear->worn));
    gear->subWeapon = status->subWeapon;
    gear->secondary = status->D_80097C40;
}

static void ReturnItem(u8* count, u32 id) {
    if (count[id] < 99) {
        count[id]++;
    }
}

// a guest hero's equipped items go back to the save's inventory
static void ReturnGear(PlayerStatus* status, const CharacterGear* gear) {
    for (int i = 0; i < 2; i++) {
        u32 id = gear->hands[i];
        // a two-handed weapon fills both hands but is one item
        if (id && id < LEN(status->equipHandCount) &&
            !(i == 1 && g_EquipDefs[id].itemCategory == ITEM_TWOHAND)) {
            ReturnItem(status->equipHandCount, id);
        }
    }
    for (int i = 0; i < 5; i++) {
        u32 id = gear->worn[i];
        if (id != ITEM_NO_ARMOR && id != ITEM_EMPTY_HEAD &&
            id != ITEM_NO_CAPE && id != ITEM_NO_ACCESSORY &&
            id < LEN(status->equipBodyCount)) {
            ReturnItem(status->equipBodyCount, id);
        }
    }
}

// A save writes the owner's gear; every other hero's equipped items go
// back to its inventory, so none is lost and none is doubled.
void Cheat_SaveGear(PlayerStatus* status) {
    int owner = g_CheatSaveChar, live = g_PlayableCharacter;
    CharacterGear now;

    // A 999 stat stays out of the save, also just after Off (no real total is
    // 999). The factors are those of UpdateEquipStatBonuses (menu.c).
    static const int equipFactor[4] = {
        [STAT_STR] = 1, [STAT_CON] = 8, [STAT_INT] = 4, [STAT_LCK] = 1};
    for (int i = 0; i < 4; i++) {
        if (status->statsTotal[i] == 999) {
            s32 v = status->statsBase[i] + status->statsEquip[i] * equipFactor[i];
            status->statsTotal[i] = v > 0 ? v : 0;
        }
    }
    if ((unsigned)owner >= LEN(s_Gear) || (unsigned)live >= LEN(s_Gear)) {
        return;
    }
    StoreGear(&now, status);
    for (int i = 0; i < LEN(s_Gear); i++) {
        if (i != owner) {
            ReturnGear(status, i == live ? &now : &s_Gear[i]);
        }
    }
    if (owner != live) {
        LoadGear(status, &s_Gear[owner]);
    }
}

// APPLY NOW's gear swap: each hero keeps its own gear in memory
void Cheat_SwapGear(int want) {
    StoreGear(&s_Gear[g_PlayableCharacter], &g_Status);
    LoadGear(&g_Status, &s_Gear[want]);
    g_PlayableCharacter = want;
}

// APPLY NOW. The full player reload of the demo end (5087C.c,
// D_80097C98 0x08000000): NowLoading loads the player file, the HUD art,
// the stage and (Alucard only) the weapons and the familiar. D_8003C730 = 3
// keeps the stats, the inventory and the castle flags. The warp target
// keeps the room and the pixel; Engine_Init restarts the music (3 does
// not). A save still names its owner (g_CheatSaveChar, save_mgr.h).
const char* Cheat_ApplyCharacter(void) {
    const char* why = Cheat_WarpRefusal();
    int want, coat, px, py;

    want = Cheat_Character();
    if (want < 0) {
        want = g_PlayableCharacter;
    }
    coat = WantCoat();
    if (!why && coat && !RicSaturnHere()) {
        why = "RICHTER2 files missing";
    }
#ifdef USE_SATURN_MARIA
    if (!why && want == PLAYER_MARIA_SATURN && !SaturnMariaPrgHere()) {
        why = "MARIA.PRG missing";
    }
#endif
    if (!why && ((unsigned)want >= LEN(s_Gear) ||
                 (unsigned)g_PlayableCharacter >= LEN(s_Gear))) {
        why = "unsupported character";
    }
    if (!why && g_GameEngineStep == Engine_Map) {
        why = "close the map first"; // only a warp closes it itself
    }
    if (!why && (!g_PauseAllowed || g_Player.demo_timer)) {
        why = "the game is busy";
    }
    if (!why && want == g_PlayableCharacter &&
        (want != PLAYER_RICHTER || coat == g_RicSaturn)) {
        why = "already playing this hero";
    }
    if (!why && (!g_LastRoom.active || g_LastRoom.stage != g_StageId)) {
        why = "enter a room first";
    }
    if (why) {
        fprintf(stderr, "[cheat] apply character %d: refused, %s\n", want, why);
        return why;
    }
    px = PLAYER.posX.i.hi + g_Tilemap.scrollX.i.hi;
    py = PLAYER.posY.i.hi + g_Tilemap.scrollY.i.hi;
    g_WarpTarget = (struct WarpTarget){
        1, g_StageId, g_LastRoom.room, g_Tilemap.left + (px >> 8),
        g_Tilemap.top + (py >> 8), 1, px, py};
    fprintf(stderr,
            "[cheat] apply character %d -> %d: stage %02X room %d pos %d,%d\n",
            g_PlayableCharacter, want, g_StageId, g_LastRoom.room, px, py);
    if (g_CheatSaveChar < 0) {
        int choice = g_Cheat.character;
        Cheat_ResetCharacter();
        g_Cheat.character = choice;
    }
    if (want == PLAYER_RICHTER) {
        g_RicSaturn = coat;
    }
    // Richter's own save changing only its look keeps it: not a cheat
    if (want == g_PlayableCharacter && want == g_CheatSaveChar) {
        g_RicSaturnSave = coat;
    } else {
        s_CheatUsed = 1;
    }
    Cheat_SwapGear(want);
    s_MusicRestart = 1;
    RoomMusic_BeforeReload();
    D_8003C730 = 3;
    D_80097C98 = 0x08000000;
    g_GameStep = Play_PrepareNextStage;
    return NULL;
}

static int RoomHasCell(const RoomHeader* r, int cx, int cy) {
    return r->load.tilesetId != 0xFF && cx >= r->left && cx <= r->right &&
           cy >= r->top && cy <= r->bottom;
}

// A boss overlay or Dracula's arena: they can hold a one-time reward after a
// win (the room reload and the developer castle map refuse there).
bool Cheat_InBossStage(void) {
    return (g_StageId >= STAGE_BO7 && g_StageId <= STAGE_BO0) ||
           (g_StageId >= STAGE_RBO8 && g_StageId <= STAGE_RBO0) ||
           g_StageId == STAGE_DRE;
}

static bool RoomReloadBlockedByBoss(void) {
    int i;

    if (Cheat_InBossStage()) {
        return true;
    }
    for (i = 0; i < g_CheatBossCount; i++) {
        const struct CheatBoss* boss = &g_CheatBosses[i];
        if (boss->stage == g_StageId && boss->room == g_LastRoom.room) {
            return true;
        }
    }
    return false;
}

// The room again, the player at the same spot with the same facing. No
// save, the status stays. stage: the whole stage loads again, as at a door
// between stages, and takes sotn.ini room_stitch (the room table, the music
// from its start); else only the room (the overlay stays loaded).
extern s32 g_SlideSide; // 4CE2C.c: -1 none, else a room slide runs
static bool ReloadRoom(bool stage) {
    int px, py;

    if (Cheat_WarpRefusal() || g_SlideSide != -1 || g_GameEngineStep != Engine_Normal ||
        PortMenu_IsOpen() || !g_PauseAllowed || g_IsMoviePlaying ||
        g_IsUsingCd || D_80097C98 || stopMusicFlag || RoomMusic_InSaveRoom() ||
        (g_Player.grabState >= GRAB_START &&
         g_Player.grabState <= GRAB_RELEASE) ||
        // the reload re-inits g_Player: refuse while stone, poison or curse
        // would be cleared by it
        (g_Player.status &
         (PLAYER_STATUS_TRANSFORM | PLAYER_STATUS_STONE |
          PLAYER_STATUS_POISON | PLAYER_STATUS_CURSE)) ||
        !g_LastRoom.active || g_LastRoom.stage != g_StageId ||
        RoomReloadBlockedByBoss()) {
        return false;
    }
    px = PLAYER.posX.i.hi + g_Tilemap.scrollX.i.hi;
    py = PLAYER.posY.i.hi + g_Tilemap.scrollY.i.hi;
    if (px < 0 || py < 0 || px >= g_Tilemap.hSize * 256 ||
        py >= g_Tilemap.vSize * 256) {
        return false;
    }
    g_WarpTarget = g_LastRoom;
    if (stage) {
        // room_stitch moves a room origin, and gives one room for two or two
        // for one: the warp finds the room by the map cell of the player,
        // Cheat_StageReloadArrive puts him at his map pixel
        g_WarpTarget.cx = g_Tilemap.left + (px >> 8);
        g_WarpTarget.cy = g_Tilemap.top + (py >> 8);
        if (g_Player.demo_timer ||
            !RoomHasCell(&g_api.o.rooms[g_LastRoom.room], g_WarpTarget.cx,
                         g_WarpTarget.cy)) {
            g_WarpTarget.active = 0;
            return false; // a scripted move, or a layer off its room cells
        }
        s_ReloadX = g_Tilemap.left * 256 + px;
        s_ReloadY = g_Tilemap.top * 256 + py;
        D_8006C374 = 0; // as StartWarp
        fprintf(stderr,
                "[stitch] room_stitch %d -> %d: stage %02X again, room %d "
                "map px %d,%d\n",
                g_RoomStitchUsed, g_RoomStitch, g_StageId, g_LastRoom.room,
                s_ReloadX, s_ReloadY);
    } else {
        g_WarpTarget.exact = 1;
        g_WarpTarget.px = px;
        g_WarpTarget.py = py;
    }
    s_ReloadStage = stage;
    s_RoomReloadFacing = PLAYER.facingLeft;
    g_GameStep = Play_PrepareNextStage;
    return true;
}

bool Cheat_ReloadLastRoom(void) { return ReloadRoom(false); }
// the same with a stage load: the room table of sotn.ini room_stitch again
// (room_stitch 2 never reloads the stage, as Cheat_OnFrame: refused)
bool Cheat_ReloadLastStage(void) { return g_RoomStitch != 2 && ReloadRoom(true); }

// the room reload that keeps the stage overlay (game_handlers.c, 5087C.c)
bool Cheat_RoomReloadActive(void) {
    return s_RoomReloadFacing >= 0 && !s_ReloadStage;
}

// the reload with a stage load (5087C.c: the facing)
bool Cheat_StageReloadActive(void) {
    return s_RoomReloadFacing >= 0 && s_ReloadStage;
}

// Engine_Init of that stage load, after LoadRoomLayer: the player at the
// map pixel he left, if the loaded room holds it (else the middle of his
// map cell, as Cheat_WarpRoom put him)
void Cheat_StageReloadArrive(void) {
    s32 x = s_ReloadX - g_Tilemap.left * 256;
    s32 y = s_ReloadY - g_Tilemap.top * 256;

    if (Cheat_StageReloadActive() && x >= 0 && y >= 0 &&
        x < g_Tilemap.hSize * 256 && y < g_Tilemap.vSize * 256) {
        PLAYER.posX.i.hi = x;
        PLAYER.posY.i.hi = y;
    }
}

s32 Cheat_TakeRoomReloadFacing(void) {
    s32 facing = s_RoomReloadFacing;
    s_RoomReloadFacing = -1;
    s_ReloadStage = false;
    return facing;
}

RoomHeader* Cheat_WarpRoom(void) {
    RoomHeader* rooms = g_api.o.rooms;
    RoomHeader* room = NULL;
    int i, n, cx = g_WarpTarget.cx, cy = g_WarpTarget.cy;

    g_WarpTarget.active = 0;
    for (n = 0; rooms[n].left != 0x40; n++) {
    }
    // the table index is a hint: check it against the loaded stage; with no
    // cell (the boss list) the exact pixel names the cell
    if (cx < 0 && g_WarpTarget.room < n &&
        rooms[g_WarpTarget.room].load.tilesetId != 0xFF) {
        room = &rooms[g_WarpTarget.room];
        cx = room->left + (g_WarpTarget.px >> 8);
        cy = room->top + (g_WarpTarget.py >> 8);
    } else if (g_WarpTarget.room < n &&
               RoomHasCell(&rooms[g_WarpTarget.room], cx, cy)) {
        room = &rooms[g_WarpTarget.room];
    }
    for (i = 0; !room && i < n; i++) {
        if (RoomHasCell(&rooms[i], cx, cy)) {
            room = &rooms[i];
        }
    }
    if (!room) {
        room = &rooms[0];
        cx = room->left;
        cy = room->top;
    }
    if (g_WarpTarget.exact && room == &rooms[g_WarpTarget.room]) {
        PLAYER.posX.i.hi = g_WarpTarget.px; // APPLY NOW: the same spot
        PLAYER.posY.i.hi = g_WarpTarget.py;
    } else {
        PLAYER.posX.i.hi = (cx - room->left) * 256 + 128;
        PLAYER.posY.i.hi = (cy - room->top) * 256 + 128;
    }
    g_WarpTarget.exact = 0;
    D_8006C374 = 0; // a full reload sets it; 0x2C would force STAGE_TOP
    fprintf(stderr, "[cheat] warp arrival: stage %02X room %d cell %d,%d\n",
            g_StageId, (int)(room - rooms), cx, cy);
    return room;
}
