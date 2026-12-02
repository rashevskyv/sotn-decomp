// SPDX-License-Identifier: AGPL-3.0-or-later
#include "wide_decide.h"
#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

// Frozen e1a1c50b0 rules. Keep these separate from the production helpers.
enum {
    DISP_STAGE_W = 256,
    DISP_STAGE_H = 240,
    DISP_MENU_W = 384,
    DISP_MENU_H = 240,
    DISP_TITLE_W = 512,
    DISP_TITLE_H = 240,
    CLIP_TOP = 0x14,
    CLIP_BOTTOM = 0x14 + 0xCF,
    WIDE_VIEW_MAX = 960,
};

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

enum {
    ASPECT_AUTO,
    ASPECT_4_3,
    ASPECT_16_10,
    ASPECT_16_9,
    ASPECT_21_9,
    ASPECT_239_100,
    ASPECT_32_9,
    ASPECT_COUNT
};
static const int aspect_wh[ASPECT_COUNT][2] = {
    {0, 0}, {4, 3}, {16, 10}, {16, 9}, {21, 9}, {239, 100}, {32, 9},
};

static WideSize OldDisplaySize(const WideInput* in) {
    WideSize d = in->display;
    int w = aspect_wh[in->aspect][0], h = aspect_wh[in->aspect][1];
    if (!w || d.w <= 0 || d.h <= 0 ||
        llabs((long long)d.w * h - (long long)d.h * w) * 100 <=
            (long long)d.h * w) {
        return d;
    }
    if ((long long)d.w * h > (long long)d.h * w) {
        d.w = (int)((long long)d.h * w / h) & ~1;
    } else {
        d.h = (int)((long long)d.w * h / w) & ~1;
    }
    return d;
}

static WideSize OldStageRect(WideSize d, bool on_switch) {
    if (on_switch) {
        if (d.w * 9 > d.h * 16) {
            d.w = d.h * 16 / 9;
        } else {
            d.h = d.w * 9 / 16;
        }
    }
    return d;
}

static void OldScaleRange(WideSize d, int* lo, int* hi) {
    *hi = MIN(d.w / 256, d.h / (CLIP_BOTTOM - CLIP_TOP));
    *hi = MAX(*hi, 1);
    *lo = (d.w + WIDE_VIEW_MAX - 1) / WIDE_VIEW_MAX;
    *lo = MIN(*lo, *hi);
}

static int OldClamp(int v, int lo, int hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

static int OldViewW(int w, int k) { return MIN(w / k, WIDE_VIEW_MAX) & ~1; }

static void OldUpdateX(int* wide_x, unsigned int* gen, int next_x) {
    if (*wide_x != next_x) {
        *wide_x = next_x;
        ++*gen;
    }
}

typedef struct {
    int w, visible;
    bool tv, play, prologue, wide;
} Old43Rule;

static const Old43Rule* OldRule43(int w, int h, const WideInput* in) {
    static const Old43Rule rule43[] = {
        {DISP_TITLE_W, 320, false, false, false, false},
        {DISP_TITLE_W, DISP_TITLE_W, false, false, true, false},
        {DISP_MENU_W, DISP_MENU_W, true, false, false, true},
        {DISP_MENU_W, 320, false, true, false, false},
    };
    if (h != DISP_STAGE_H) {
        return NULL;
    }
    for (size_t i = 0; i < sizeof(rule43) / sizeof(rule43[0]); i++) {
        if (w == rule43[i].w &&
            (in->state == WIDE_FRAME_PLAY) == rule43[i].play &&
            (in->state == WIDE_FRAME_PROLOGUE_END) == rule43[i].prologue) {
            if (in->aspect == ASPECT_4_3 || rule43[i].wide) {
                return &rule43[i];
            }
            return NULL;
        }
    }
    return NULL;
}

// The old Wide_OnFrame body with global reads replaced by input fields and
// writes/video calls recorded in the result.
static WideDecision OldWideOnFrame(const WideInput* in) {
    WideDecision out = {
        .stage_clip = in->stage_clip,
        .wide_x = in->wide_x,
        .wide_gen = in->wide_gen,
    };
    WideSize d, req;
    int fbw, fbh, k, s, lo, hi, rows, keep, mfill, prologue = 0, tv = 0;
    bool ending, pause;
    const Old43Rule* rule;
    // 4:3: the PS1 view. No wide columns (g_WideX 0), the stock camera
    // at the largest integer scale that fits.
    bool four3 = in->aspect == ASPECT_4_3;

    if (!in->scale) {
        return out;
    }
    d = OldDisplaySize(in);
    fbw = in->frame.w;
    fbh = in->frame.h;
    if (fbw <= 0 || fbh <= 0) {
        fbw = DISP_STAGE_W;
        fbh = DISP_STAGE_H;
    }
    rule = OldRule43(fbw, fbh, in);
    pause = rule && rule->play;
    ending = !four3 && in->state == WIDE_FRAME_ENDING && fbw == DISP_STAGE_W &&
             fbh == DISP_STAGE_H;
    // a stage frame: the clip of Wide_BandClip (the art rows of the room) or
    // the PS1 clip. Only the rows 20..226 must fit, so docked shows the stage
    // at scale 5 (384x216): the canvas shows the rows 16..231 and cuts the
    // rest. Game over opens the clip when the melt starts (Gameover_5,
    // game_handlers.c), and the loading screen is a full 240-row picture:
    // all rows fit then.
    rows =
        (out.stage_clip > 0 ||
         (in->clip_y >= CLIP_TOP && in->clip_y + in->clip_h <= CLIP_BOTTOM)) &&
        (in->state == WIDE_FRAME_PLAY ||
         in->state == WIDE_FRAME_GAME_OVER_STAGE);
    // a pause (port menu, level up, status, menu fades, door, death) runs no
    // stage camera, so the clip of the last frame stays: it must not count
    // down to the PS1 clip. The map is the exception: its picture covers the
    // rows 1..255, so all 240 rows must fit there
    if (out.stage_clip > 0 && !(in->state == WIDE_FRAME_PLAY && !in->map)) {
        out.stage_clip--;
    }
    if (d.w <= 0 || d.h <= 0 ||
        (d.w == in->last_layout.display.w && d.h == in->last_layout.display.h &&
         fbw == in->last_layout.frame.w && fbh == in->last_layout.frame.h &&
         rows == in->last_layout.rows &&
         in->menu_fill == in->last_layout.menu_fill &&
         in->relic_page == in->last_layout.relic_page &&
         ending == in->last_layout.ending && pause == in->last_layout.pause)) {
        out.clear_bars = ending;
        return out;
    }
    out.update_layout = true;
    out.layout.ending = ending;
    out.layout.pause = pause;
    out.layout.relic_page = in->relic_page;
    out.layout.display = d;
    out.layout.frame.w = fbw;
    out.layout.frame.h = fbh;
    out.layout.rows = rows;
    out.layout.menu_fill = in->menu_fill;

    req = four3 ? d : OldStageRect(d, in->limit_stage_to_16x9);
    OldScaleRange(req, &lo, &hi);
    k = four3 ? MAX(MIN(d.w / DISP_STAGE_W, d.h / DISP_STAGE_H), 1)
              : OldClamp(in->scale, lo, hi);
    keep = !four3 && rows && fbw == DISP_STAGE_W && fbh == DISP_STAGE_H;
    // pause, status and equip menus: only rows 20..226 hold the picture, so
    // they fill a wide screen at one scale (menu_fill_screen)
    mfill = !four3 && in->menu_fill && fbw == DISP_MENU_W && fbh == DISP_MENU_H;
    if (!keep) {
        k = MIN(k, MAX(req.h / DISP_STAGE_H, 1)); // all 240 rows must fit
        if (fbw == DISP_STAGE_W && fbh == DISP_STAGE_H &&
            (four3 ||
             (in->state != WIDE_FRAME_GAME_OVER_STAGE &&
              in->state != WIDE_FRAME_GAME_OVER))) { // game over fills 16:9
            // black bars above and below, not the VRAM rows past the frame
            req.h = MIN(req.h, DISP_STAGE_H * k);
        }
    }
    // The ending art has no extra columns beside the stage frame.
    req.w = MIN(req.w, ((four3 || ending) ? DISP_STAGE_W : WIDE_VIEW_MAX) * k);
    OldUpdateX(&out.wide_x, &out.wide_gen,
               four3 || ending ? 0 : (OldViewW(req.w, k) - DISP_STAGE_W) / 2);
    out.width_changed = out.wide_x != in->wide_x;
    out.keep = keep;
    out.keep_rows = keep || mfill;

    if (fbw == DISP_STAGE_W && fbh == DISP_STAGE_H) {
        s = k;
    } else {
        // title, menus, movies: the PS1 frame at the largest integer scale
        // that fits, nothing around it
        // the relic page of the pause menu is 416 wide (menu.c RELIC_WIN_W)
        s = MAX(MIN(d.w / (in->relic_page && fbw == DISP_MENU_W &&
                                   fbh == DISP_MENU_H
                               ? 416
                               : fbw),
                    d.h / fbh),
                1);
        req.w = fbw * s;
        req.h = fbh * s;
        if (fbw == DISP_TITLE_W && fbh == DISP_TITLE_H) {
            // title: the canvas is the whole display at that scale; the
            // title code (src/st/sel/title.c) stretches its background
            req = d;
            if (in->state == WIDE_FRAME_PROLOGUE_END) {
                // the prologue scroll (src/st/st0/prologue_scroll.c): the
                // 512 frame in the PS1 4:3 shape; the canvas is the whole
                // display, the scroll code fills the sides (HD side pieces)
                prologue = 1;
                s = MAX(MIN(d.w / 320, d.h / 240), 1);
            }
        }
        if (fbw == DISP_MENU_W && fbh == DISP_MENU_H) {
            // pause menu: the 384 frame stays centred with black margins;
            // the whole display is the canvas, so the uk relic window may
            // reach past the frame (RELIC_WIN_X in src/dra/menu.c)
            req = d;
            if (mfill) {
                // the relic page is 416 wide (menu.c RELIC_WIN_W): all of it
                // must fit, so that page takes the width of 416
                s = MAX(MIN(d.w / (in->relic_page ? 416 : fbw),
                            d.h / (CLIP_BOTTOM - CLIP_TOP)),
                        1);
            }
        }
        if (rule && rule->wide && !four3) {
            // 16:9 and other wide shapes: the labels keep the 4:3 scale and
            // place of this window height (same as the 4:3 picture); the
            // canvas is the whole display, so the backdrop wings widen it
            WideSize d43 = {MIN(d.w, d.h * 4 / 3) & ~1, d.h};
            s = k = MAX(MIN(d43.w / DISP_STAGE_W, d43.h / DISP_STAGE_H), 1);
            req = d;
            tv = rule->tv;
        } else if (rule) {
            s = k;
            req = (WideSize){320 * s, DISP_STAGE_H * s};
            tv = rule->tv;
        }
    }
    out.canvas_zoom = 0;
    if (fbw != DISP_STAGE_W || fbh != DISP_STAGE_H) {
        // the prologue and tv frames show 4:3, so a frame pixel is
        // fbh*4/3 / fbw wide
        int cw = prologue || tv ? req.w * fbw * 3 / (s * fbh * 4) : req.w / s;
        int mx = (cw - fbw) / 2, my = (req.h / s - fbh) / 2;
        out.canvas[0] = -mx;
        out.canvas[1] = -my;
        out.canvas[2] = fbw + mx;
        out.canvas[3] = fbh + my;
        out.canvas_zoom = MAX((k + s / 2) / s, 1);
    }
    out.linear_present = prologue || tv;
    if (tv || in->last_tv) {
        out.set_internal_resolution = true;
        out.internal_resolution = tv ? MIN(s, in->max_internal_resolution)
                                     : in->normal_internal_resolution;
    }
    out.tv = tv;
    out.scale = s;
    out.target = req;
    out.request_room_rebuild =
        in->committed_aspect >= 0 && in->committed_aspect != in->aspect;
    out.committed_aspect = in->aspect;
    if (fbw == DISP_STAGE_W && fbh == DISP_STAGE_H) {
        out.clear_bars = true;
    }
    return out;
}

static WideDecision Check(const WideInput* in, const char* name, int index) {
    WideDecision old = OldWideOnFrame(in);
    WideDecision next = Wide_Decide(in);
    WideLayout layout = old.update_layout ? old.layout : in->last_layout;

    // In a wide 256x240 frame with no preserved rows, either Game Over
    // phase uses the full target height. Compare to the old calculation
    // with a cold cache if this rule changed under an otherwise valid key.
    bool full_height =
        in->aspect != ASPECT_4_3 && layout.frame.w == DISP_STAGE_W &&
        layout.frame.h == DISP_STAGE_H && !layout.rows &&
        (in->state == WIDE_FRAME_GAME_OVER_STAGE ||
         in->state == WIDE_FRAME_GAME_OVER);
    if (in->scale && !old.update_layout &&
        full_height != in->last_layout.game_over_full_height) {
        WideInput cold = *in;
        cold.last_layout.display = (WideSize){0, 0};
        old = OldWideOnFrame(&cold);
    }
    if (old.update_layout) {
        old.layout.game_over_full_height = full_height;

        // An active wide view whose scaled canvas has fewer than 256
        // columns has no extra columns. Only the margin and its generation
        // may differ from the frozen calculation.
        if (old.wide_x < 0) {
            old.wide_x = 0;
            old.width_changed = in->wide_x != 0;
            old.wide_gen = in->wide_gen + old.width_changed;
        }
    }

#define SAME(field)                                                            \
    do {                                                                       \
        if (old.field != next.field) {                                         \
            fprintf(stderr, "%s case %d: %s is %lld, expected %lld\n", name,   \
                    index, #field, (long long)next.field,                      \
                    (long long)old.field);                                     \
            exit(1);                                                           \
        }                                                                      \
    } while (0)
    SAME(stage_clip);
    SAME(clear_bars);
    SAME(update_layout);
    SAME(layout.display.w);
    SAME(layout.display.h);
    SAME(layout.frame.w);
    SAME(layout.frame.h);
    SAME(layout.rows);
    SAME(layout.menu_fill);
    SAME(layout.relic_page);
    SAME(layout.ending);
    SAME(layout.pause);
    SAME(layout.game_over_full_height);
    SAME(wide_x);
    SAME(wide_gen);
    SAME(width_changed);
    SAME(keep);
    SAME(keep_rows);
    SAME(scale);
    SAME(target.w);
    SAME(target.h);
    SAME(canvas_zoom);
    for (int i = 0; i < 4; i++) {
        SAME(canvas[i]);
    }
    SAME(tv);
    SAME(linear_present);
    SAME(set_internal_resolution);
    SAME(internal_resolution);
    SAME(committed_aspect);
    SAME(request_room_rebuild);
#undef SAME
    return next;
}

static void SetAspect(WideInput* in, int aspect) {
    in->aspect = aspect;
    in->aspect_w = aspect_wh[aspect][0];
    in->aspect_h = aspect_wh[aspect][1];
    in->four3 = aspect == ASPECT_4_3;
}

static WideInput StageInput(int aspect) {
    WideInput in = {
        .display = {1920, 1080},
        .frame = {256, 240},
        .scale = 5,
        .state = WIDE_FRAME_PLAY,
        .clip_y = 20,
        .clip_h = 207,
        .normal_internal_resolution = 2,
        .max_internal_resolution = 8,
        .committed_aspect = -1,
    };
    SetAspect(&in, aspect);
    return in;
}

static void Advance(WideInput* in, WideDecision out) {
    in->stage_clip = out.stage_clip;
    if (out.update_layout) {
        in->last_layout = out.layout;
        in->wide_x = out.wide_x;
        in->wide_gen = out.wide_gen;
        in->last_tv = out.tv;
        in->committed_aspect = out.committed_aspect;
    }
}

static void HandWrittenCases(void) {
    WideInput in = StageInput(ASPECT_4_3);
    WideDecision out = Check(&in, "4:3", 0);
    assert(out.update_layout && out.wide_x == 0 && !out.width_changed &&
           !out.keep_rows && out.scale == 4 && out.target.w == 1024 &&
           out.target.h == 960);

    in = StageInput(ASPECT_16_9);
    out = Check(&in, "16:9", 0);
    assert(out.update_layout && out.wide_x == 64 && out.keep_rows &&
           out.scale == 5 && out.target.w == 1920 && out.target.h == 1080);

    // Saturn room with top and bottom bands: only the art clip reaches
    // Wide_OnFrame. The one-screen boss arena uses the stock stage clip.
    in.clip_y = 32;
    in.clip_h = 192;
    out = Check(&in, "Saturn room with bands", 0);
    assert(out.stage_clip == 0 && out.keep_rows && out.wide_x == 64);
    in = StageInput(ASPECT_16_9);
    in.display = (WideSize){1280, 720};
    out = Check(&in, "boss arena with PS1 bars", 0);
    assert(out.keep_rows && out.clear_bars && out.canvas_zoom == 0 &&
           out.scale == 3 && out.wide_x == 85);

    // A door frame can hold the previous room clip. When the next room
    // starts loading, the old clip ages and the full 240 rows have to fit.
    in = StageInput(ASPECT_16_9);
    in.stage_clip = 3;
    in.clip_y = 0;
    in.clip_h = 240;
    in.wide_gen = 40;
    out = Check(&in, "room transition", 0);
    assert(out.stage_clip == 3 && out.keep_rows && out.wide_gen == 41);
    Advance(&in, out);
    out = Check(&in, "room transition", 1);
    assert(!out.update_layout && !out.width_changed && out.wide_gen == 41);
    Advance(&in, out);
    in.state = WIDE_FRAME_OTHER;
    out = Check(&in, "room transition", 2);
    assert(out.stage_clip == 2 && !out.keep_rows && out.target.h == 960 &&
           out.wide_x == 112 && out.wide_gen == 42);
    Advance(&in, out);
    out = Check(&in, "room transition", 3);
    assert(out.stage_clip == 1 && !out.update_layout && out.wide_gen == 42);

    in = StageInput(ASPECT_16_9);
    in.wide_x = 64;
    in.wide_gen = UINT_MAX;
    out = Check(&in, "unchanged g_WideGen after layout update", 0);
    assert(out.update_layout && !out.width_changed && out.wide_gen == UINT_MAX);
    Advance(&in, out);
    SetAspect(&in, ASPECT_4_3);
    out = Check(&in, "g_WideGen wrap after width change", 0);
    assert(out.wide_x == 0 && out.width_changed && out.wide_gen == 0 &&
           out.request_room_rebuild);

    in = StageInput(ASPECT_16_9);
    in.state = WIDE_FRAME_ENDING;
    out = Check(&in, "ending bars", 0);
    assert(out.update_layout && out.clear_bars && out.wide_x == 0);
    Advance(&in, out);
    out = Check(&in, "ending bars", 1);
    assert(!out.update_layout && out.clear_bars);
}

static void WideRegressionCases(void) {
    WideInput in = StageInput(ASPECT_AUTO);
    in.display = (WideSize){200, 150};
    assert(OldWideOnFrame(&in).wide_x == -28);
    WideDecision out = Check(&in, "display narrower than the stage", 0);
    assert(out.scale == 1 && out.wide_x == 0 && !out.width_changed);

    in = StageInput(ASPECT_16_9);
    in.clip_y = 0;
    in.clip_h = 240;
    out = Check(&in, "cached game over transition", 0);
    assert(out.update_layout && out.target.h == 960);
    Advance(&in, out);
    in.state = WIDE_FRAME_GAME_OVER;
    assert(!OldWideOnFrame(&in).update_layout);
    out = Check(&in, "cached game over transition", 1);
    assert(out.update_layout && out.target.h == 1080);
    Advance(&in, out);
    out = Check(&in, "cached game over transition", 2);
    assert(!out.update_layout);
    in.state = WIDE_FRAME_GAME_OVER_STAGE;
    out = Check(&in, "cached game over transition", 3);
    assert(!out.update_layout);
    in.state = WIDE_FRAME_PLAY;
    out = Check(&in, "cached game over transition", 4);
    assert(out.update_layout && out.target.h == 960);
}

static uint32_t Random(void) {
    static uint32_t state = 0xC133;
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static void RandomFrame(WideInput* in) {
    static const WideSize frames[] = {
        {256, 240}, {384, 240}, {512, 240}, {320, 224}, {384, 256}, {0, 0},
    };
    static const WideFrameState states[] = {
        WIDE_FRAME_PLAY,      WIDE_FRAME_PLAY,
        WIDE_FRAME_OTHER,     WIDE_FRAME_GAME_OVER_STAGE,
        WIDE_FRAME_GAME_OVER, WIDE_FRAME_PROLOGUE_END,
        WIDE_FRAME_ENDING,
    };
    static const int clips[][2] = {
        {20, 207}, {0, 240}, {32, 192}, {0, 227}, {20, 220}, {19, 207}};
    int clip = Random() % (sizeof(clips) / sizeof(clips[0]));
    in->frame = frames[Random() % (sizeof(frames) / sizeof(frames[0]))];
    in->state = states[Random() % (sizeof(states) / sizeof(states[0]))];
    in->clip_y = clips[clip][0];
    in->clip_h = clips[clip][1];
    in->stage_clip = Random() % 4;
    in->map = Random() % 2;
    in->relic_page = Random() % 2;
}

static int GeneratedCases(void) {
    static const int scales[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 99};
    static const WideSize displays[] = {
        {1280, 720},  {1920, 1080}, {960, 720},   {1280, 800},
        {3440, 1440}, {3840, 2160}, {5120, 1440}, {256, 240},
        {1, 1},       {0, 1080},    {1920, -1},
    };
    int count = 0;
    for (int aspect = 0; aspect < ASPECT_COUNT; aspect++) {
        for (int switch_mode = 0; switch_mode < 2; switch_mode++) {
            for (size_t s = 0; s < sizeof(scales) / sizeof(scales[0]); s++) {
                for (int menu_fill = 0; menu_fill < 2; menu_fill++) {
                    for (int trial = 0; trial < 24; trial++) {
                        WideInput in = StageInput(aspect);
                        in.scale = scales[s];
                        in.menu_fill = menu_fill;
                        in.limit_stage_to_16x9 = switch_mode;
                        in.display = displays[trial % (sizeof(displays) /
                                                       sizeof(displays[0]))];
                        if (trial >= 22) {
                            in.display.w = 160 + Random() % 6000;
                            in.display.h = 120 + Random() % 3000;
                        }
                        in.wide_x = (int)(Random() % 481) - 128;
                        in.wide_gen = Random();
                        in.last_tv = Random() % 2;
                        in.normal_internal_resolution = Random() % 9;
                        in.committed_aspect = (int)(Random() % 8) - 1;
                        RandomFrame(&in);
                        for (int frame = 0; frame < 5; frame++) {
                            if (frame == 2) {
                                RandomFrame(&in);
                            }
                            if (frame == 4) {
                                SetAspect(&in, Random() % ASPECT_COUNT);
                                in.last_layout.display = (WideSize){0, 0};
                            }
                            Advance(&in, Check(&in, "generated", count++));
                        }
                    }
                }
            }
        }
    }
    return count;
}

int main(void) {
    HandWrittenCases();
    WideRegressionCases();
    printf("%d generated cases and hand-written cases\n", GeneratedCases());
    return 0;
}
