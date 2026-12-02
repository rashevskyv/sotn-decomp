// SPDX-License-Identifier: AGPL-3.0-or-later
#include "wide_decide.h"
#include "wide.h"
#include <stdlib.h>

static int Min(int a, int b) { return a < b ? a : b; }
static int Max(int a, int b) { return a > b ? a : b; }

WideSize Wide_DisplaySize(WideSize d, int w, int h) {
    // Within 1% of the window shape, keep the whole window. A row less
    // would drop a 240-row picture to a smaller scale.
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

WideSize Wide_StageRect(WideSize d, bool limit_to_16x9) {
    if (limit_to_16x9) {
        if (d.w * 9 > d.h * 16) {
            d.w = d.h * 16 / 9;
        } else {
            d.h = d.w * 9 / 16;
        }
    }
    return d;
}

const Wide43Rule* Wide_Rule43(
    WideSize frame, WideFrameState state, bool four3) {
    // The 4:3 display rules for non-stage frames. A TV frame fits all its
    // columns into the 4:3 picture with non-square pixels and sharp bilinear.
    static const Wide43Rule rule43[] = {
        {WIDE_TITLE_W, 320, false, false, false, false},         // title
        {WIDE_TITLE_W, WIDE_TITLE_W, false, false, true, false}, // prologue
        {WIDE_MENU_W, WIDE_MENU_W, true, false, false, true},    // select menus
        {WIDE_MENU_W, 320, false, true, false, false}, // compact pause
    };

    if (frame.h != WIDE_STAGE_H) {
        return NULL;
    }
    for (size_t i = 0; i < sizeof(rule43) / sizeof(rule43[0]); i++) {
        if (frame.w == rule43[i].w &&
            (state == WIDE_FRAME_PLAY) == rule43[i].play &&
            (state == WIDE_FRAME_PROLOGUE_END) == rule43[i].prologue) {
            return four3 || rule43[i].wide ? &rule43[i] : NULL;
        }
    }
    return NULL;
}

WideDecision Wide_Decide(const WideInput* in) {
    WideDecision out = {
        .stage_clip = in->stage_clip,
        .wide_x = in->wide_x,
        .wide_gen = in->wide_gen,
    };
    if (!in->scale) {
        return out;
    }

    WideSize d = Wide_DisplaySize(in->display, in->aspect_w, in->aspect_h);
    WideSize frame = in->frame;
    if (frame.w <= 0 || frame.h <= 0) {
        frame = (WideSize){WIDE_STAGE_W, WIDE_STAGE_H};
    }
    int fbw = frame.w, fbh = frame.h;
    bool four3 = in->four3;
    bool stage_frame = fbw == WIDE_STAGE_W && fbh == WIDE_STAGE_H;
    const Wide43Rule* rule = Wide_Rule43(frame, in->state, four3);
    bool pause = rule && rule->play;
    bool ending = !four3 && in->state == WIDE_FRAME_ENDING && stage_frame;

    // The stage clip lets docked 16:9 reach scale 5 (384x216). The full
    // frame must fit when loading or when the game over melt opens the clip.
    bool rows =
        (in->stage_clip > 0 || (in->clip_y >= WIDE_CLIP_TOP &&
                                in->clip_y + in->clip_h <= WIDE_CLIP_BOTTOM)) &&
        (in->state == WIDE_FRAME_PLAY ||
         in->state == WIDE_FRAME_GAME_OVER_STAGE);
    bool game_over_full_height =
        !four3 && stage_frame && !rows &&
        (in->state == WIDE_FRAME_GAME_OVER ||
         in->state == WIDE_FRAME_GAME_OVER_STAGE);
    // Preserve the camera clip through pauses and doors. The map needs all
    // 240 rows, so allow the clip to expire there.
    if (out.stage_clip > 0 && !(in->state == WIDE_FRAME_PLAY && !in->map)) {
        out.stage_clip--;
    }

    const WideLayout* last = &in->last_layout;
    if (d.w <= 0 || d.h <= 0 ||
        (d.w == last->display.w && d.h == last->display.h &&
         fbw == last->frame.w && fbh == last->frame.h && rows == last->rows &&
         in->menu_fill == last->menu_fill &&
         in->relic_page == last->relic_page && ending == last->ending &&
         pause == last->pause &&
         game_over_full_height == last->game_over_full_height)) {
        out.clear_bars = ending;
        return out;
    }
    out.update_layout = true;
    out.layout = (WideLayout){
        .display = d,
        .frame = frame,
        .rows = rows,
        .menu_fill = in->menu_fill,
        .relic_page = in->relic_page,
        .ending = ending,
        .pause = pause,
        .game_over_full_height = game_over_full_height,
    };

    WideSize req = four3 ? d : Wide_StageRect(d, in->limit_stage_to_16x9);
    int lo, hi, s;
    Wide_ScaleRange(req.w, req.h, WIDE_CLIP_BOTTOM - WIDE_CLIP_TOP, &lo, &hi);
    int k = four3 ? Max(Min(d.w / WIDE_STAGE_W, d.h / WIDE_STAGE_H), 1)
                  : Min(Max(in->scale, lo), hi);
    bool keep = !four3 && rows && stage_frame;
    bool menu_frame = fbw == WIDE_MENU_W && fbh == WIDE_STAGE_H;
    bool mfill = !four3 && in->menu_fill && menu_frame;
    if (!keep) {
        k = Min(k, Max(req.h / WIDE_STAGE_H, 1));
        if (stage_frame && !game_over_full_height) {
            // Black bars above and below, not the VRAM rows past the frame.
            req.h = Min(req.h, WIDE_STAGE_H * k);
        }
    }
    // Ending art has no extra columns. Compute the margin before the
    // non-stage rules replace the target size and scale.
    req.w = Min(req.w, ((four3 || ending) ? WIDE_STAGE_W : WIDE_VIEW_MAX) * k);
    int next_x =
        four3 || ending
            ? 0
            : Max((Wide_ViewW(req.w, k) - WIDE_STAGE_W) / 2, 0);
    out.width_changed = next_x != in->wide_x;
    Wide_UpdateX(&out.wide_x, &out.wide_gen, next_x);
    out.keep = keep;
    out.keep_rows = keep || mfill;

    bool prologue = false, tv = false;
    if (stage_frame) {
        s = k;
    } else {
        // The relic page of the pause menu is 416 columns (RELIC_WIN_W).
        s = Max(
            Min(d.w / (in->relic_page && menu_frame ? 416 : fbw), d.h / fbh),
            1);
        req = (WideSize){fbw * s, fbh * s};
        if (fbw == WIDE_TITLE_W && fbh == WIDE_STAGE_H) {
            req = d; // title.c stretches the background to the whole canvas
            if (in->state == WIDE_FRAME_PROLOGUE_END) {
                prologue = true;
                s = Max(Min(d.w / 320, d.h / 240), 1);
            }
        }
        if (menu_frame) {
            req = d; // the relic window can reach past the centred frame
            if (mfill) {
                s = Max(Min(d.w / (in->relic_page ? 416 : fbw),
                            d.h / (WIDE_CLIP_BOTTOM - WIDE_CLIP_TOP)),
                        1);
            }
        }
        if (rule && rule->wide && !four3) {
            // Keep the 4:3 scale and let the backdrop fill the whole display.
            WideSize d43 = {Min(d.w, d.h * 4 / 3) & ~1, d.h};
            s = k = Max(Min(d43.w / WIDE_STAGE_W, d43.h / WIDE_STAGE_H), 1);
            req = d;
            tv = rule->tv;
        } else if (rule) {
            s = k;
            req = (WideSize){320 * s, WIDE_STAGE_H * s};
            tv = rule->tv;
        }

        // A pixel in the prologue or a TV frame is fbh*4/3 / fbw wide.
        int cw = prologue || tv ? req.w * fbw * 3 / (s * fbh * 4) : req.w / s;
        int mx = (cw - fbw) / 2, my = (req.h / s - fbh) / 2;
        out.canvas[0] = -mx;
        out.canvas[1] = -my;
        out.canvas[2] = fbw + mx;
        out.canvas[3] = fbh + my;
        out.canvas_zoom = Max((k + s / 2) / s, 1);
    }
    out.tv = tv;
    out.linear_present = prologue || tv;
    out.set_internal_resolution = tv || in->last_tv;
    if (out.set_internal_resolution) {
        out.internal_resolution = tv ? Min(s, in->max_internal_resolution)
                                     : in->normal_internal_resolution;
    }
    out.scale = s;
    out.target = req;
    out.committed_aspect = in->aspect;
    out.request_room_rebuild =
        in->committed_aspect >= 0 && in->committed_aspect != in->aspect;
    out.clear_bars = stage_frame;
    return out;
}
