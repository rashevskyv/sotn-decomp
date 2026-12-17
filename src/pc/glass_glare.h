// SPDX-License-Identifier: AGPL-3.0-or-later
// Marble Gallery clock glass glare (NO0 and RNO0, PC port only).
//
// Each clock has translucent glass panes: the clock face (frames 34-36) and
// the tall door below it (frames 37-40), all EntityBackgroundBlock sprites.
// The glare is one pattern of soft slanted bands, fixed to the SCREEN: the
// clocks slide under it as the camera moves. RenderEntities draws, after
// each glass sprite part, copies of that part cut along the bands, additive,
// with vertex colours from the band profile. The copies use the pane's own
// texture, so the glare shows only on glass pixels, in the exact pane shape.
// The pattern repeats every GLARE_PERIOD px, so it has no seam anywhere.
//
// The grey shading baked in the pane pixels is not removed: it stays and
// moves with the clock. Only the glare added here is screen-fixed.
#ifndef GLASS_GLARE_H
#define GLASS_GLARE_H

// ---- Look: tune here ------------------------------------------------------
// Pattern period along screen x, in game pixels.
#define GLARE_PERIOD 96.0f
// Slant: x shift of a band per 1 px down. Positive leans like '/'.
// Keep it 1, -1 or 0 and keep PERIOD and the band numbers whole: then every
// cut falls on a whole pixel and the glare is exactly screen-fixed. Other
// values work, but band edges can wobble by up to 1/2 px as a clock scrolls.
#define GLARE_SLANT 1.0f
// Glare colour (0-255 each), scaled by the band peak.
#define GLARE_R 255
#define GLARE_G 248
#define GLARE_B 232
// Bands in one period: centre (0..GLARE_PERIOD), half width, peak light
// added at the centre (0-255). Soft edges: light falls to 0 at centre +-
// half width. Bands must not overlap and must stay inside one period.
#define GLARE_BANDS                                                            \
    {20.0f, 11.0f, 44.0f}, { 44.0f, 3.0f, 30.0f }
// Mean brightness of the pane pixels (CLUT 81 grey), so the face and the
// door get the same glare: face pixels are index 3-4, door pixels 7-8.
#define GLARE_TEXEL_FACE 144
#define GLARE_TEXEL_DOOR 80
// ---------------------------------------------------------------------------

// Stage side: EntityBackgroundBlock stores GlassGlareMark(params) in unk78.
// 24-bit tag + pane brightness. DestroyEntity clears it.
#define GLARE_TAG 0x474C4100      // "GLA"
#define GLARE_FACE_PARAMS 0x030E0 // 5, 6, 7, 12, 13: clock face glass
#define GLARE_DOOR_PARAMS 0x4CF00 // 8-11, 14, 15, 18: door glass

static inline s32 GlassGlareMark(u16 params) {
    if (params < 19 && ((GLARE_FACE_PARAMS >> params) & 1)) {
        return GLARE_TAG | GLARE_TEXEL_FACE;
    }
    if (params < 19 && ((GLARE_DOOR_PARAMS >> params) & 1)) {
        return GLARE_TAG | GLARE_TEXEL_DOOR;
    }
    return 0;
}

#define GLASS_GLARE_IS(e) (((e)->unk78 & ~0xFF) == GLARE_TAG)

#ifdef GLASS_GLARE_DRAW
// RenderEntities side.
#include <math.h>

typedef struct {
    float x, y;
} GlareV;

static const struct {
    float centre, half, peak;
} c_GlareBands[] = {GLARE_BANDS};

#define GLARE_T(v) ((v).x + (v).y * GLARE_SLANT)

// Point on edge a-b where GLARE_T == c. The pane edges are axis aligned and
// the band edges are parallel, so the cut is always on an x or y edge: work
// it out from that edge alone, so two pieces that share a cut get the very
// same point.
static GlareV GlareCut(GlareV a, GlareV b, float c) {
    GlareV p;
    if (a.y == b.y) {
        p.y = a.y;
        p.x = c - a.y * GLARE_SLANT;
    } else if (a.x == b.x && GLARE_SLANT != 0.0f) {
        p.x = a.x;
        p.y = (c - a.x) / GLARE_SLANT;
    } else {
        float k = (c - GLARE_T(a)) / (GLARE_T(b) - GLARE_T(a));
        p.x = a.x + (b.x - a.x) * k;
        p.y = a.y + (b.y - a.y) * k;
    }
    return p;
}

// Keeps the part of polygon in[n] with side * (T - c) >= 0.
static int GlareClip(
    const GlareV* in, int n, GlareV* out, float c, float side) {
    int i, m = 0;
    for (i = 0; i < n; i++) {
        GlareV a = in[i];
        GlareV b = in[(i + 1) % n];
        float da = side * (GLARE_T(a) - c);
        float db = side * (GLARE_T(b) - c);
        if (da >= 0.0f) {
            out[m++] = a;
        }
        if ((da < 0.0f) != (db < 0.0f)) {
            out[m++] = GlareCut(a, b, c);
        }
    }
    return m;
}

// Draws the glare on one glass sprite part. src is the finished part
// (screen coordinates), ot its order table slot. Call it before the part is
// added to ot: the slot draws the last added first, so the glare comes after
// the glass.
static void GlassGlareDraw(
    const POLY_GT4* src, s32 mark, OT_TYPE* ot, POLY_GT4** out) {
    GlareV rect[4], tmp[8], pc[8];
    float x0 = src->x0, x1 = src->x1, y0 = src->y0, y1 = src->y2;
    float tMin, tMax, gain, light, lo, mid, hi, t, k;
    s32 texel = mark & 0xFF;
    s32 n, b, h, i, j, m, c;
    POLY_GT4* p;
    s16 vx[8], vy[8];
    u8 vr[8], vg[8], vb[8];

    // only plain sprite parts: no scale, no rotation
    if (src->x0 != src->x2 || src->x1 != src->x3 || src->y0 != src->y1 ||
        src->y2 != src->y3 || x1 <= x0 || y1 <= y0 || !texel) {
        return;
    }
    rect[0].x = x0, rect[0].y = y0;
    rect[1].x = x1, rect[1].y = y0;
    rect[2].x = x1, rect[2].y = y1;
    rect[3].x = x0, rect[3].y = y1;
    tMin = tMax = GLARE_T(rect[0]);
    for (i = 1; i < 4; i++) {
        t = GLARE_T(rect[i]);
        tMin = t < tMin ? t : tMin;
        tMax = t > tMax ? t : tMax;
    }
    // light added = texel * colour / 128: colour = light * 128 / texel
    gain = 128.0f / (float)texel / 255.0f;

    for (n = (s32)floorf(tMin / GLARE_PERIOD) - 1; n * GLARE_PERIOD <= tMax;
         n++) {
        for (b = 0; b < LEN(c_GlareBands); b++) {
            mid = n * GLARE_PERIOD + c_GlareBands[b].centre;
            for (h = 0; h < 2; h++) {
                // h 0: rising half [lo, mid], h 1: falling half [mid, hi]
                lo = h ? mid : mid - c_GlareBands[b].half;
                hi = h ? mid + c_GlareBands[b].half : mid;
                if (hi <= tMin || lo >= tMax) {
                    continue;
                }
                m = GlareClip(rect, 4, tmp, lo, 1.0f);
                m = GlareClip(tmp, m, pc, hi, -1.0f);
                if (m < 3) {
                    continue;
                }
                for (i = 0; i < m; i++) {
                    t = GLARE_T(pc[i]);
                    k = (t - lo) / (hi - lo);
                    k = k < 0.0f ? 0.0f : k > 1.0f ? 1.0f : k;
                    if (h) {
                        k = 1.0f - k;
                    }
                    light = k * c_GlareBands[b].peak * gain;
                    c = (s32)(GLARE_R * light + 0.5f);
                    vr[i] = c > 255 ? 255 : c;
                    c = (s32)(GLARE_G * light + 0.5f);
                    vg[i] = c > 255 ? 255 : c;
                    c = (s32)(GLARE_B * light + 0.5f);
                    vb[i] = c > 255 ? 255 : c;
                    vx[i] = (s16)floorf(pc[i].x + 0.5f);
                    vy[i] = (s16)floorf(pc[i].y + 0.5f);
                }
                // convex polygon -> quads (p0, pi, pi+1, pi+2), the last one
                // may be a triangle; GT4 order is v0 v1 v3 v2
                for (i = 1; i + 1 < m; i += 2) {
                    s32 idx[4];
                    if (g_GpuUsage.gt4 + 1 >= MAX_POLY_GT4_COUNT) {
                        return;
                    }
                    idx[0] = 0;
                    idx[1] = i;
                    idx[2] = i + 2 < m ? i + 2 : i + 1;
                    idx[3] = i + 1;
                    p = *out;
                    *p = *src;
                    for (j = 0; j < 4; j++) {
                        s32 v = idx[j];
                        s16 px = vx[v], py = vy[v];
                        // same texel mapping as the whole part
                        s32 u =
                            src->u0 + ((s32)src->u1 - (s32)src->u0) *
                                          (px - src->x0) / (src->x1 - src->x0);
                        s32 vv =
                            src->v0 + ((s32)src->v2 - (s32)src->v0) *
                                          (py - src->y0) / (src->y2 - src->y0);
                        switch (j) {
                        case 0:
                            setXY0(p, px, py);
                            setUV0(p, u, vv);
                            setRGB0(p, vr[v], vg[v], vb[v]);
                            break;
                        case 1:
                            setXY1(p, px, py);
                            setUV1(p, u, vv);
                            setRGB1(p, vr[v], vg[v], vb[v]);
                            break;
                        case 2:
                            setXY2(p, px, py);
                            setUV2(p, u, vv);
                            setRGB2(p, vr[v], vg[v], vb[v]);
                            break;
                        default:
                            setXY3(p, px, py);
                            setUV3(p, u, vv);
                            setRGB3(p, vr[v], vg[v], vb[v]);
                            break;
                        }
                    }
                    // additive (abr 1), colours modulate the texture
                    p->tpage = (p->tpage & ~0x60) | 0x20;
                    setSemiTrans(p, true);
                    setShadeTex(p, false);
                    addPrim(ot, p);
                    *out = p + 1;
                    g_GpuUsage.gt4++;
                }
            }
        }
    }
}
#endif // GLASS_GLARE_DRAW
#endif // GLASS_GLARE_H
