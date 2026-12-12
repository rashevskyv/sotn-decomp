// SPDX-License-Identifier: AGPL-3.0-or-later
// PC: the Music Hall, SOUND TEST of the title menu: a picture, the name of the
// screen, a player and Exit. Included by title_menu.h, whose font and quads it
// uses. The sound is src/pc/music_hall.c.
//
// Art: tools/music_hall_gfx.py makes music_hall_gfx.h in the build dir from
// disks/titlemenu/ and disks/saturn/ (never in git). The atlas stands for a
// second key rect in VRAM; what was there comes back when the screen closes.
#include "music_hall_gfx.h"
#include "../../pc/music_hall.h"
#include "music_hall_layout.h"

#define MH_VRAM_X 832
#define MH_VRAM_Y 256
#define MH_VRAM_W 64 // 256 texels of 4 bpp
#define MH_VRAM_H 256
#define MH_PX (960.0f / 900) // units of title_menu.h in one of this screen

enum {
    MH_PREVIOUS,
    MH_STOP,
    MH_PLAY,
    MH_NEXT,
    MH_REPEAT,
    MH_EXIT,
    MH_BUTTONS,
};

static bool s_MhOpen, s_MhPaused, s_MhRepeat, s_MhFailed;
static s32 s_MhButton, s_MhTrack;
static float s_MhWidth;                  // of the screen, 900 rows high
static float s_MhBgX, s_MhBgY, s_MhBgK; // the picture on it
static u16 s_MhKey[MH_VRAM_W * MH_VRAM_H];
static u16 s_MhUnder[MH_VRAM_W * MH_VRAM_H]; // what the key rect covers

static bool MhUpload(void) {
    static bool added;
    RECT rect = {MH_VRAM_X, MH_VRAM_Y, MH_VRAM_W, MH_VRAM_H};
    int w, h, i;

    StoreImage(&rect, (u_long*)s_MhUnder);
    DrawSync(0);
    for (i = 0; i < LEN(s_MhKey); i++) {
        s_MhKey[i] = (u16)(i * 29 + 0x4D48);
    }
    if (!added) {
        char name[64];
        const u8* p = (const u8*)s_MhKey;
        u32 hash = 0x811C9DC5; // FNV-1a, as psyz hashes a rect
        u8* png = malloc(sizeof(g_MhPng)); // psyz keeps it for the run
        PsyzHdMemFile file;

        if (!png) {
            return false;
        }
        memcpy(png, g_MhPng, sizeof(g_MhPng));
        for (i = 0; i < (int)sizeof(s_MhKey); i++) {
            hash = (hash ^ p[i]) * 0x01000193;
        }
        snprintf(name, sizeof(name), "musichall__%d_%d_%dx%d_4_%08x.png",
                 MH_VRAM_X, MH_VRAM_Y, MH_VRAM_W, MH_VRAM_H, hash);
        file.name = name;
        file.data = png;
        file.size = sizeof(g_MhPng);
        Psyz_HdTexAddMem("musichall", &file, 1);
        added = true;
    }
    LoadImage(&rect, (u_long*)s_MhKey);
    DrawSync(0);
    if (Psyz_HdTexSize(
            MH_VRAM_X, MH_VRAM_Y, MH_VRAM_W, MH_VRAM_H, 4, &w, &h)) {
        return true;
    }
    LoadImage(&rect, (u_long*)s_MhUnder);
    DrawSync(0);
    return false;
}

// Every way out comes here: the title music returns and so does the VRAM.
static void MhClose(void) {
    static u16 now[MH_VRAM_W * MH_VRAM_H];
    RECT rect = {MH_VRAM_X, MH_VRAM_Y, MH_VRAM_W, MH_VRAM_H};

    if (!s_MhOpen) {
        return;
    }
    s_MhOpen = false;
    MusicHall_Stop();
    // after a reset the rect may hold new graphics already: leave those
    StoreImage(&rect, (u_long*)now);
    DrawSync(0);
    if (!memcmp(now, s_MhKey, sizeof(now))) {
        LoadImage(&rect, (u_long*)s_MhUnder);
        DrawSync(0);
    }
}

static bool MhOpen(void) {
    const int n = MusicHall_TrackCount();
    const int last = s_MhTrack ? s_MhTrack : 1;
    int i;

    if (!MhUpload()) {
        return false;
    }
    s_MhOpen = true;
    s_MhPaused = false;
    s_MhButton = MH_PLAY;
    // the track of the last visit, else the next one that can play
    for (i = 0; i < n && !MusicHall_GetSource(MhWrap(last, i, n)); i++) {
    }
    s_MhFailed = i == n;
    s_MhTrack = MhWrap(last, i, n);
    MusicHall_SetRepeat(s_MhRepeat);
    return true;
}

// the previous or next track that plays, also from a stopped player
// (MusicHall_Next then starts from the end of the list, not from this track)
static void MhSkip(int direction) {
    const int n = MusicHall_TrackCount();
    int i;

    for (i = 1; i <= n; i++) {
        const int number = MhWrap(s_MhTrack, i * direction, n);

        if (MusicHall_GetSource(number) && MusicHall_Play(number)) {
            s_MhTrack = number;
            s_MhPaused = s_MhFailed = false;
            return;
        }
    }
    s_MhFailed = true;
}

static void MhPress(void) {
    switch (s_MhButton) {
    case MH_PREVIOUS:
        MhSkip(-1);
        break;
    case MH_NEXT:
        MhSkip(1);
        break;
    case MH_STOP:
        MusicHall_StopTrack();
        s_MhPaused = s_MhFailed = false;
        break;
    case MH_PLAY:
        if (MusicHall_Current()) {
            s_MhPaused = !s_MhPaused;
            MusicHall_Pause(s_MhPaused);
        } else { // stopped, or the track has ended
            s_MhFailed = !MusicHall_Play(s_MhTrack);
            s_MhPaused = false;
        }
        break;
    case MH_REPEAT:
        s_MhRepeat = !s_MhRepeat;
        MusicHall_SetRepeat(s_MhRepeat);
        break;
    }
}

// Once a frame. false: the screen has closed.
static bool MhInput(u16 step, bool confirm, bool back) {
    if (back || (confirm && s_MhButton == MH_EXIT)) {
        MhClose();
        g_api.PlaySfx(SFX_UI_MP_FULL);
        return false;
    }
    if (step & (PAD_L1 | PAD_L2 | PAD_R1 | PAD_R2)) { // L, ZL: back; R, ZR: on
        MhSkip(step & (PAD_L1 | PAD_L2) ? -1 : 1);
        g_api.PlaySfx(SFX_UI_MOVE);
    } else if (step & (PAD_LEFT | PAD_RIGHT)) {
        s_MhButton =
            (s_MhButton + (step & PAD_LEFT ? MH_BUTTONS - 1 : 1)) % MH_BUTTONS;
        g_api.PlaySfx(SFX_UI_MOVE);
    } else if (confirm) {
        MhPress();
        g_api.PlaySfx(SFX_UI_MOVE);
    }
    MusicHall_Update();
    return true;
}

// TmQuad in this screen's units, with this screen's atlas
static void MhQuad(float x, float y, float w, float h, s32 u, s32 v, s32 tw,
                   s32 th, u32 rgb) {
    const s32 n = g_GpuUsage.gt4;

    TmQuad((x - s_MhWidth / 2) * MH_PX, y * MH_PX, w * MH_PX, h * MH_PX, u, v,
           tw, th, rgb);
    if (g_GpuUsage.gt4 != n) {
        POLY_GT4* poly = &g_CurrentBuffer->polyGT4[n];

        poly->tpage = getTPage(0, 0, MH_VRAM_X, MH_VRAM_Y);
        poly->clut = getClut(MH_VRAM_X, MH_VRAM_Y);
    }
}

// serif: the game's serif font (the mock's status line), else the gothic one
static float MhTextWidth(const char* str, float cap, bool serif) {
    return TmRun(str, 0, 0, cap * MH_PX, 1, 0, false, serif) / MH_PX;
}

// text with its shadow; a line wider than max gets smaller, both ways (the
// serif font has whole-pixel sizes: what is still too wide is squeezed)
static void MhText(const char* str, float x, float cy, float cap, int align,
                   float max, u32 rgb, bool serif) {
    const float w = MhTextWidth(str, cap, serif);
    const float at = (x - s_MhWidth / 2) * MH_PX;

    if (w > max) {
        cap *= max / w;
    }
    // added first, so it is over its shadow
    TmText(str, at, cy * MH_PX, cap * MH_PX, align, max * MH_PX, rgb, serif);
    TmText(str, at + 3 * MH_PX, (cy + 3) * MH_PX, cap * MH_PX, align,
           max * MH_PX, 0, serif);
}

// the box of an item: centred on its anchor, whole units, inside the screen
static void MhPut(
    const MhPlace* at, float w, float h, float* x, float* y) {
    *x = floorf(MAX(0, MIN(s_MhWidth - w, at->x * s_MhWidth - w / 2)) + 0.5f);
    *y = floorf(MAX(0, MIN(900 - h, at->y * 900 - h / 2)) + 0.5f);
}

static s32 MhClamp(float v, s32 lo, s32 hi) {
    return MAX(lo, MIN(hi, (s32)floorf(v + 0.5f)));
}

// the dark blurred plate: the same place of the blurred picture, darker
static void MhBacking(float x, float y, float w, float h) {
    const float ku = MH_BLUR_W / (2000 * s_MhBgK);
    const float kv = MH_BLUR_H / (1500 * s_MhBgK);
    const s32 u0 = MhClamp((x - s_MhBgX) * ku, 0, MH_BLUR_W - 1);
    const s32 v0 = MhClamp((y - s_MhBgY) * kv, 0, MH_BLUR_H - 1);
    const s32 u1 = MhClamp((x + w - s_MhBgX) * ku, u0 + 1, MH_BLUR_W);
    const s32 v1 = MhClamp((y + h - s_MhBgY) * kv, v0 + 1, MH_BLUR_H);

    // 15% for the screen and 10% more
    MhQuad(x, y, w, h, MH_BLUR_U + u0, MH_BLUR_V + v0, u1 - u0, v1 - v0,
           0x626262);
}

static void MhDrawTitle(const MhPlace* at) {
    const char* title = TmWord("Music Hall", UK_SOUND, ES_SOUND);
    const float s = at->s, cap = 66 * s;
    const float w = MhTextWidth(title, cap, false) + 56 * s, h = 100 * s;
    float x, y;

    MhPut(at, w, h, &x, &y);
    // no backing here (owner): white text and its shadow only
    MhText(title, x + w / 2, y + h / 2, cap, 0, w, TM_WHITE, false);
}

// Hraie, Pauza, Zupyneno, Nedostupno, Povtor, Vykhid
#define UK_PLAYING "\u0413\u0440\u0430\u0454"
#define UK_PAUSED "\u041F\u0430\u0443\u0437\u0430"
#define UK_STOPPED "\u0417\u0443\u043F\u0438\u043D\u0435\u043D\u043E"
#define UK_NONE "\u041D\u0435\u0434\u043E\u0441\u0442\u0443\u043F\u043D\u043E"
#define UK_REPEAT "\u041F\u043E\u0432\u0442\u043E\u0440"
#define UK_EXIT "\u0412\u0438\u0445\u0456\u0434"

static void MhDrawPlayer(const MhPlace* at) {
    const bool on = MusicHall_Current() != 0;
    const bool playing = on && !s_MhPaused;
    const s32 icons[][2] = {
        {MH_PREV_U, MH_PREV_V},
        {MH_STOP_U, MH_STOP_V},
        {playing ? MH_PAUSE_U : MH_PLAY_U, playing ? MH_PAUSE_V : MH_PLAY_V},
        {MH_NEXT_U, MH_NEXT_V},
        {MH_REPEAT_U, MH_REPEAT_V},
    };
    const float s = at->s, pw = 980 * s, ph = 300 * s, k = 0.6f * s;
    const s32 e = 11; // texels of a corner of the panel: 88 pixels
    const float d = e * 8 * k;
    const s32 su[] = {0, e, MH_PANEL_W - e, MH_PANEL_W};
    const s32 sv[] = {0, e, MH_PANEL_H - e, MH_PANEL_H};
    const MusicHallTrack* track = MusicHall_GetTrack(s_MhTrack);
    const char* status =
        s_MhFailed    ? TmWord("Unavailable", UK_NONE, "No disponible")
        : !on         ? TmWord("Stopped", UK_STOPPED, "Detenido")
        : s_MhPaused  ? TmWord("Paused", UK_PAUSED, "En pausa")
                      : TmWord("Playing", UK_PLAYING, "Suena");
    const int seconds = (int)MusicHall_Elapsed();
    char line[96];
    float x, y;
    int i, j;

    MhPut(at, pw, ph, &x, &y);
    {
        const float dx[] = {x, x + d, x + pw - d, x + pw};
        const float dy[] = {y, y + d, y + ph - d, y + ph};

        if (track) {
            const char* name =
                track->ukrainian
                    ? TmWord(track->english, track->ukrainian, track->spanish)
                    : track->english;
            MhText(name, x + pw / 2, y + ph * 0.24f, 59.4f * s, 0, pw - 130 * s,
                   TM_WHITE, g_Lang == PCLANG_UK && track->ukrainian);
        }
        // the status line in the serif font, as in the mock
        snprintf(line, sizeof(line), "%s  %02d  %02d:%02d", status, s_MhTrack,
                 seconds / 60, seconds % 60);
        MhText(line, x + 64 * s, y + ph * 0.49f, 32 * s, -1, pw * 0.55f,
               TM_WHITE, true);
        if (s_MhRepeat) {
            MhText(TmWord("Repeat", UK_REPEAT, "Repetir"), x + pw - 64 * s,
                   y + ph * 0.49f, 32 * s, 1, pw * 0.3f, TM_WHITE, true);
        }
        // front to back: icons, their shadows, the frame of the selected one
        for (i = 0; i < LEN(icons); i++) {
            const float cx = x + pw / 2 + (i - 2) * pw * 0.13f;
            const float cy = y + ph * 0.745f, size = MH_ICON * k;
            const s32 t = MH_ICON / 8;

            MhQuad(cx - size / 2, cy - size / 2, size, size, icons[i][0],
                   icons[i][1], t, t,
                   i == MH_REPEAT && s_MhRepeat ? TM_GOLD : TM_WHITE);
            MhQuad(cx - size / 2 + 3, cy - size / 2 + 3, size, size,
                   icons[i][0], icons[i][1], t, t, 0);
            if (i == s_MhButton) {
                MhQuad(cx - 84 * k, cy - 84 * k, 168 * k, 168 * k, MH_BUTTON_U,
                       MH_BUTTON_V, MH_BUTTON_W, MH_BUTTON_H, TM_WHITE);
            }
        }
        // the panel in nine pieces: the corners keep their shape
        for (j = 0; j < 3; j++) {
            for (i = 0; i < 3; i++) {
                MhQuad(dx[i], dy[j], dx[i + 1] - dx[i], dy[j + 1] - dy[j],
                       MH_PANEL_U + su[i], MH_PANEL_V + sv[j],
                       su[i + 1] - su[i], sv[j + 1] - sv[j], TM_WHITE);
            }
        }
    }
    MhBacking(x + 14 * s, y + 14 * s, pw - 28 * s, ph - 28 * s);
}

static void MhDrawExit(const MhPlace* at) {
    const char* label = TmWord("Exit", UK_EXIT, "Salir");
    const bool selected = s_MhButton == MH_EXIT;
    const float s = at->s, es = 0.55f * s, cap = 50.6f * s;
    const float w = MAX(264 * es, MhTextWidth(label, cap, false) + 72 * es + 28 * s);
    const float h = 192 * es, bar = (w - 232 * es) / 2;
    // corners and the middle ornament keep their shape, the bars stretch
    const s32 cut[] = {0, 5, 7, 26, 28, MH_EXIT_W};
    const float part[] = {40 * es, bar, 152 * es, bar, 40 * es};
    float x, y, left;
    int i;

    MhPut(at, w, h, &x, &y);
    MhText(label, x + w / 2, y + h / 2, cap, 0, w,
           selected ? TM_GOLD : TM_WHITE, false);
    for (i = 0, left = x; i < LEN(part); left += part[i], i++) {
        MhQuad(left, y, part[i], h, MH_EXIT_U + cut[i], MH_EXIT_V,
               cut[i + 1] - cut[i], MH_EXIT_H,
               selected ? 0xC0C0C0 : TM_WHITE);
    }
    MhBacking(x + 30 * es, y + 42 * es, w - 60 * es, 108 * es);
}

// the picture, 15% darker, in tiles: one quad would be too large for the GPU
static void MhDrawPicture(void) {
    const float tile = 250 * s_MhBgK; // 8 x 6 tiles of 31 texels
    int i, j;

    for (j = 0; j < 6; j++) {
        for (i = 0; i < 8; i++) {
            const float x = s_MhBgX + i * tile, y = s_MhBgY + j * tile;

            if (x < s_MhWidth && x + tile > 0 && y < 900 && y + tile > 0) {
                MhQuad(x, y, tile, tile, MH_BG_U + i * (MH_BG_W / 8),
                       MH_BG_V + j * (MH_BG_H / 6), MH_BG_W / 8, MH_BG_H / 6,
                       0x6D6D6D);
            }
        }
    }
    // under it, for a screen the picture does not fill: soft dark sides
    MhQuad(0, 0, s_MhWidth, 900, MH_BLUR_U, MH_BLUR_V, MH_BLUR_W, MH_BLUR_H,
           0x292929);
}

// After TmLayout. In one OT slot the primitive added first is drawn on top.
static void MhDraw(void) {
    const PsyzRect shown = Psyz_VideoGetPresentArea();
    const float w = shown.ex - shown.sx, h = shown.ey - shown.sy;
    const float ratio = w > 0 && h > 0 ? w / h : 4.0f / 3;
    const MhAnchor* anchor = MhNearest(ratio);

    s_MhWidth = 900 * ratio;
    MhBackground(ratio, &s_MhBgX, &s_MhBgY, &s_MhBgK);
    if (MusicHall_Current()) {
        s_MhTrack = MusicHall_Current();
    }
    MhDrawTitle(&anchor->title);
    MhDrawPlayer(&anchor->player);
    MhDrawExit(&anchor->exit);
    MhDrawPicture();
}
