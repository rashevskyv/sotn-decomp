// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef WIDE_DECIDE_H
#define WIDE_DECIDE_H

#include <stdbool.h>

enum {
    WIDE_STAGE_W = 256,
    WIDE_STAGE_H = 240,
    WIDE_MENU_W = 384,
    WIDE_TITLE_W = 512,
};

typedef struct {
    int w, h;
} WideSize;

typedef enum {
    WIDE_FRAME_OTHER,
    WIDE_FRAME_PLAY,
    WIDE_FRAME_GAME_OVER_STAGE,
    WIDE_FRAME_GAME_OVER,
    WIDE_FRAME_PROLOGUE_END,
    WIDE_FRAME_ENDING,
} WideFrameState;

typedef struct {
    int w, visible;
    bool tv, play, prologue;
    bool wide; // also shown in wide shapes, with a widened canvas
} Wide43Rule;

typedef struct {
    WideSize display, frame;
    bool rows;
    int menu_fill, relic_page;
    bool ending, pause;
    bool game_over_full_height;
} WideLayout;

typedef struct {
    WideSize display, frame;
    int aspect, aspect_w, aspect_h;
    bool four3, limit_stage_to_16x9;
    int scale, menu_fill, relic_page;
    WideFrameState state;
    bool map;
    int clip_y, clip_h, stage_clip;
    WideLayout last_layout;
    int wide_x;
    unsigned int wide_gen;
    bool last_tv;
    int normal_internal_resolution, max_internal_resolution;
    int committed_aspect;
} WideInput;

typedef struct {
    int stage_clip;
    bool clear_bars;
    bool update_layout;
    // The executor applies the fields below only when update_layout is set.
    WideLayout layout;
    int wide_x;
    unsigned int wide_gen;
    bool width_changed;
    bool keep, keep_rows;
    int scale;
    WideSize target;
    int canvas[4],
        canvas_zoom; // replace the canvas bounds only at nonzero zoom
    bool tv, linear_present, set_internal_resolution;
    int internal_resolution;
    int committed_aspect;
    bool request_room_rebuild;
} WideDecision;

WideSize Wide_DisplaySize(WideSize d, int w, int h);
WideSize Wide_StageRect(WideSize d, bool limit_to_16x9);
const Wide43Rule* Wide_Rule43(WideSize frame, WideFrameState state, bool four3);
WideDecision Wide_Decide(const WideInput* in);

#endif
