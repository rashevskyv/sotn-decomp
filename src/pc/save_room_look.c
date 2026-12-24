// SPDX-License-Identifier: AGPL-3.0-or-later
// The save room look (save_room_look.h): when it is on, its pictures and the
// GP0 command that draws them in the ordering table.
#include <game.h>
#include <SDL3/SDL.h>
#include <psyz/gpu.h>
#include <psyz/video.h>
#include <stdio.h>
#include <string.h>
#include "castle_view.h"
#include "room_music.h"
#include "save_room_look.h"

#define PICTURE_GP0 0x12 // a NOP on the PS1 GPU

typedef struct {
    O_TAG;
    u_long code[2]; // PICTURE_GP0 | part, the pivot
} PicturePrim;

static int s_Open[2];

static int PictureGp0(const u_long* words, int n, void* user) {
    short rect[4];
    float map[4];

    SaveLook_PictureQuad((s16)words[1], (s16)(words[1] >> 16), g_WideX, rect,
                         map);
    Psyz_VideoDrawPicture(words[0] & 1, rect, map);
    return 2;
}

void SaveLook_AddPicture(void* ot_entry, int part) {
    static PicturePrim prims[2][2]; // one for each frame buffer
    PicturePrim* p = &prims[g_CurrentBuffer == &g_GpuBuffers[1]][part];
    int px0, py0;

    Psyz_GpuRegisterCommandHandler(PICTURE_GP0, PictureGp0, NULL);
    SaveLook_Pivot(g_Tilemap.scrollX.i.hi, g_Tilemap.scrollY.i.hi,
                   g_cameraOffsetX, g_cameraOffsetY, &px0, &py0);
    setlen(p, 2);
    p->code[0] = PICTURE_GP0 << 24 | part;
    p->code[1] = (u16)px0 | (u32)(u16)py0 << 16;
    addPrim((OT_TYPE*)ot_entry, p);
}

// The decoded pictures of one castle (11 MB), so that the change to a save room
// does no file work. A thread fills them in normal play. The game thread uses
// them only after Join().
static SDL_Surface* s_Pics[4][3]; // by look: front, open, shut
static int s_Castle;              // of s_Pics, 1 or 2
static int s_Warmed;              // the castle the thread was started for
static SDL_Thread* s_Thread;
static SDL_AtomicInt s_Stop; // the thread ends after its picture

static int Castle(void) {
    return g_StageId & STAGE_INVERTEDCASTLE_FLAG ? 2 : 1;
}

// Decodes a picture at its first use
static SDL_Surface* Picture(int look, int kind) {
    static const char* const kinds[] = {"front", "open", "shut"};
    SDL_Surface** s = &s_Pics[look][kind];
    char name[32];

    if (!*s) {
        snprintf(
            name, sizeof(name), "save_%d_%d_%s", s_Castle, look, kinds[kind]);
        *s = CastleView_Picture(name);
        if (*s && ((*s)->w != SAVE_PIC_W || (*s)->h != SAVE_PIC_H)) {
            SDL_DestroySurface(*s);
            *s = NULL;
        }
    }
    return *s;
}

static int Decode(void* unused) {
    (void)unused;
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
    for (int i = 0; i < 4 * 3 && !SDL_GetAtomicInt(&s_Stop); i++) {
        Picture(i / 3, i % 3);
    }
    return 0;
}

// Waits for one picture at most; Warm() starts the thread again for the rest
static void Join(void) {
    SDL_SetAtomicInt(&s_Stop, 1);
    SDL_WaitThread(s_Thread, NULL); // NULL: no thread
    SDL_SetAtomicInt(&s_Stop, 0);
    s_Thread = NULL;
    s_Warmed = 0;
}

static void SetCastle(int castle) {
    if (castle == s_Castle) {
        return;
    }
    Join();
    for (int i = 0; i < 4 * 3; i++) {
        SDL_DestroySurface(s_Pics[i / 3][i % 3]);
        s_Pics[i / 3][i % 3] = NULL;
    }
    s_Castle = castle;
}

// Starts the thread outside a save room: a load of a game begins in one, and
// there Load() decodes its own pictures
static void Warm(void) {
    const int castle = Castle();
    if (castle == s_Warmed || g_GameStep != Play_Default ||
        RoomMusic_InSaveRoom()) {
        return;
    }
    SetCastle(castle);
    s_Warmed = castle;
#ifndef __EMSCRIPTEN__ // no threads there: each picture at its first use
    s_Thread = SDL_CreateThread(Decode, "save-room", NULL);
#endif
}

// main.c PortShutdown: no thread may live longer than the game
void SaveLook_Shutdown(void) { Join(); }

// The back picture: its left half by the left side of the room, its right
// half by the right side. Uploads it and the front picture.
static bool Load(int castle, int look, const int open[2]) {
    SetCastle(castle);
    Join();
    SDL_Surface* back = Picture(look, open[0] ? 1 : 2);
    SDL_Surface* front = Picture(look, 0);
    SDL_Surface* mix = NULL; // the cached pictures stay as decoded
    bool ok = back && front;

    if (ok && open[0] != open[1]) {
        SDL_Surface* right = Picture(look, open[1] ? 1 : 2);
        mix = right ? SDL_DuplicateSurface(back) : NULL;
        ok = mix != NULL;
        for (int y = 0; ok && y < SAVE_PIC_H; y++) {
            const int half = SAVE_PIC_W / 2 * 4;
            memcpy((u8*)mix->pixels + y * mix->pitch + half,
                   (u8*)right->pixels + y * right->pitch + half, half);
        }
        back = mix;
    }
    // LoadPicture gives RGBA32 rows with no padding (896 * 4 bytes)
    ok = ok &&
         Psyz_VideoSetPicture(0, back->pixels, SAVE_PIC_W, SAVE_PIC_H) &&
         Psyz_VideoSetPicture(1, front->pixels, SAVE_PIC_W, SAVE_PIC_H);
    SDL_DestroySurface(mix);
    return ok;
}

// The pictures of this room are on the GPU. A side is shut when its tile at
// row 8 is solid.
static bool Ready(void) {
    static int loaded = -1;
    static u32 failed; // one bit a key
    int open[2], side, castle, look, key;

    if (!g_Tilemap.tileDef || !g_Tilemap.fg) {
        return false;
    }
    for (side = 0; side < 2; side++) {
        u16 tile = g_Tilemap.fg[8 * 16 + side * 15];
        open[side] = g_Tilemap.tileDef->collision[tile] == 0;
        s_Open[side] = open[side];
    }
    castle = Castle();
    look = (g_Tilemap.left + 3 * g_Tilemap.top) % 4;
    key = (castle - 1) << 4 | look << 2 | open[0] << 1 | open[1];
    if (key == loaded) {
        return true;
    }
    if (failed >> key & 1) {
        return false;
    }
    loaded = -1; // a failed load can leave the slots half new
    if (!Load(castle, look, open)) {
        failed |= 1u << key;
        fprintf(stderr, "[save room] pictures save_%d_%d not loaded\n", castle,
                look);
        return false;
    }
    loaded = key;
    return true;
}

// It stays on behind the map and the pause: only the normal play step moves the
// bars and the clip, so a look that goes off there shows a jump. The title and
// the file select keep the old room in g_Tilemap, but show none. The frame of
// the hero's death is already Game_GameOver, and the melt keeps its picture.
bool SaveLook_On(void) {
    const bool play =
        g_GameState == Game_Play ||
        (g_GameState == Game_GameOver && g_GameStep == Gameover_Init);
    if (!g_SaveRoomLook || g_WideX <= 0 || !play) {
        return false;
    }
    Warm();
    return g_WideY <= 44 &&
           (D_8003C708.flags & LAYOUT_RECT_PARAMS_UNKNOWN_20) &&
           RoomMusic_InSaveRoom() && g_Tilemap.hSize == 1 &&
           g_Tilemap.vSize == 1 && !g_PcStageLayerRenderer &&
           !(g_StageId == STAGE_NO4 && g_Tilemap.left == 45 &&
             g_Tilemap.top == 33) &&
           Ready();
}

int SaveLook_SideOpen(int side) { return s_Open[side]; }

void SaveLook_Shift(int* dx, int* dy) {
    *dx = *dy = 0;
    if (SaveLook_On()) {
        SaveLook_HeroShift(PLAYER.posX.i.hi, PLAYER.posY.i.hi,
                           g_Tilemap.scrollX.i.hi, g_Tilemap.scrollY.i.hi, dx,
                           dy);
    }
}

int SaveLook_CrystalY(void) {
    if (!SaveLook_On()) {
        return 0;
    }
    return g_StageId & STAGE_INVERTEDCASTLE_FLAG ? 16 : 11;
}
