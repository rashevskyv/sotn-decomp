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

static SDL_Surface* Picture(int castle, int look, const char* kind) {
    char name[32];
    SDL_Surface* s;

    snprintf(name, sizeof(name), "save_%d_%d_%s", castle, look, kind);
    s = CastleView_Picture(name);
    if (s && (s->w != SAVE_PIC_W || s->h != SAVE_PIC_H)) {
        SDL_DestroySurface(s);
        s = NULL;
    }
    return s;
}

// The back picture: its left half by the left side of the room, its right
// half by the right side. Uploads it and the front picture.
static bool Load(int castle, int look, const int open[2]) {
    SDL_Surface* back = Picture(castle, look, open[0] ? "open" : "shut");
    SDL_Surface* front = Picture(castle, look, "front");
    bool ok = back && front;

    if (ok && open[0] != open[1]) {
        SDL_Surface* right = Picture(castle, look, open[1] ? "open" : "shut");
        ok = right != NULL;
        for (int y = 0; ok && y < SAVE_PIC_H; y++) {
            const int half = SAVE_PIC_W / 2 * 4;
            memcpy((u8*)back->pixels + y * back->pitch + half,
                   (u8*)right->pixels + y * right->pitch + half, half);
        }
        SDL_DestroySurface(right);
    }
    // LoadPicture gives RGBA32 rows with no padding (896 * 4 bytes)
    ok = ok &&
         Psyz_VideoSetPicture(0, back->pixels, SAVE_PIC_W, SAVE_PIC_H) &&
         Psyz_VideoSetPicture(1, front->pixels, SAVE_PIC_W, SAVE_PIC_H);
    SDL_DestroySurface(back);
    SDL_DestroySurface(front);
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
    castle = g_StageId & STAGE_INVERTEDCASTLE_FLAG ? 2 : 1;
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
// bars and the clip, so a look that goes off there shows a jump.
bool SaveLook_On(void) {
    return g_SaveRoomLook && g_WideX > 0 && g_WideY <= 44 &&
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
