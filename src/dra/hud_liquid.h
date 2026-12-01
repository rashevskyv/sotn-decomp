// The hearts liquid of the Switch HUD (owner, 2026-11-28/29): its colours,
// its disc and the picture of each frame. Plain C on 26x23 pixels: 5F60C.c
// (Hud_Arc) puts it on the screen, tools/hud_liquid_sim shows it in a window
// on the PC. The includer gives s32/u16/u8/u32, MIN, MAX, CLAMP, rsin and
// HUD_FLASK_W/H.
#ifndef HUD_LIQUID_H
#define HUD_LIQUID_H

// c * t %, and c + (255 - c) * t %, rounded
#define HUD_DARK(c, t) (((c) * (t) + 50) / 100)
#define HUD_LIGHT(c, t) ((c) + ((255 - (c)) * (t) + 50) / 100)
#define HUD_RGB(r, g, b) (0x8000 | (r) >> 3 | (g) >> 3 << 5 | (b) >> 3 << 10)

// the 7 liquid shades of the colour c: q = a b d e f g h
static void Hud_Liquid(u16* q, s32 r, s32 g, s32 b) {
    q[0] = HUD_RGB(r, g, b);
    q[1] = HUD_RGB(HUD_DARK(r, 55), HUD_DARK(g, 55), HUD_DARK(b, 55));
    q[2] = HUD_RGB(HUD_LIGHT(r, 75), HUD_LIGHT(g, 75), HUD_LIGHT(b, 75));
    q[3] = HUD_RGB(HUD_LIGHT(r, 40), HUD_LIGHT(g, 40), HUD_LIGHT(b, 40));
    q[4] = HUD_RGB(HUD_DARK(r, 82), HUD_DARK(g, 82), HUD_DARK(b, 82));
    q[5] = HUD_RGB(8, 8, 8);
    q[6] = HUD_RGB(HUD_DARK(r, 30), HUD_DARK(g, 30), HUD_DARK(b, 30));
}

// The disc of the hearts liquid (owner layout, HUD editor v20, 2026-11-29):
// radius 9.5 around screen (15.5, 38), 280 pixels; bit x of row y of the
// picture box. Its gleam: a 1 px arc at radius 7.1 from -82 to -8 degrees
// (0 = up, clockwise) and a dot at 8 degrees, white at 55 %.
static const u32 g_HudDisc[HUD_FLASK_H] = {
    0x0,      0x0,      0x0,      0x1000,   0x1ff00,  0x3ff80,
    0x7ffc0,  0xfffe0,  0x1ffff0, 0x1ffff0, 0x3ffff8, 0x3ffff8,
    0x3ffff8, 0x3ffff8, 0x3ffff8, 0x3ffff8, 0x1ffff0, 0x1ffff0,
    0xfffe0,  0x7ffc0,  0x3ff80,  0x1ff00,  0x1000,
};
static const u32 g_HudGleam[HUD_FLASK_H] = {
    0, 0, 0, 0, 0, 0x2000, 0xf00, 0x180, 0xc0, 0x40, 0x60, 0x20,
};
// The liquid moves (owner, 2026-11-29). Depth unit: 1 px = 512. The surface
// carries three waves, larger while the liquid sloshes (the tilt follows the
// console on a spring, Hud_LiquidFrame). A slosh runs up the wall, leaves a wet film
// on the rim that drains and drips, and throws drops from the high side.
// Bubbles rise from the bottom and pop into drops at the surface; a fast
// drop that falls back may bounce once. A shaken console (Port_PadShake)
// whips the liquid: a foam layer in the air over it (owner, 2026-11-30: not
// more liquid, thicker in an emptier disc), more bubbles and drops. The
// colour flows to a new one with swirls, a thin layer lets more light through
// (paler), new hearts make it glow. sotn.ini hud_liquid_motion = 0 stops it.
// The liquid is thick, oily (owner, 2026-11-29): it follows the tilt slowly,
// has few ripples, its film clings to the wall and drains top first, and its
// drops do not bounce.
#define HUD_WAVE_AMP 420 // about 0.8 px
#define HUD_WAVE_K 100   // phase per half pixel (4096 a turn): ~1 wave a disc
#define HUD_WAVE_SPEED 30 // phase a frame: a wave in ~2.3 s (thick)
#define HUD_WAVE2_AMP 220
#define HUD_WAVE2_K 230
#define HUD_WAVE2_SPEED (-22)
#define HUD_WAVE3_AMP 40 // few small ripples: it is thick
#define HUD_WAVE3_K 420
#define HUD_WAVE3_SPEED 70
#define HUD_SLOSH 300 // the waves grow by |tilt speed| x this / 4096, to 2x
#define HUD_BUBBLES 3      // bubbles of calm liquid
#define HUD_BUBBLES_MAX 12 // bubbles of shaken liquid
#define HUD_BUBBLE_SPEED 4 // the slowest rise in 1/16 px a frame (to +5)
#define HUD_DROPS 8
#define HUD_CLIMB 11 // the run up the wall: |tilt speed| x this ~ depth at the rim
#define HUD_WET 80 // frames the film on the rim stays after the liquid
#define HUD_DRAIN 4 // and this more a pixel lower: it drains top first
#define HUD_DROP_G 3 // drop gravity: 1/16 px a frame, each frame
// the foam layer (owner-approved sim/flask_foam.html, 2026-11-30)
#define HUD_FOAM_RATE 30 // the foam grows by this /256 of the gap a frame
#define HUD_FOAM_MAX 2304 // foam of full shaking in an empty disc, 1/256 px (9)
#define HUD_FOAM_DECAY 12 // it settles by this /256 px a frame
#define HUD_FOAM_BUBBLES 7 // of 16 foam pixels are bubbles (colour 7)
#define HUD_FOAM_POP 9     // of 16 pixels of the top foam row are popped
// the foam noise: 0..15 for a pixel, a time step and a salt
#define HUD_HASH(x, y, t, s)                                                   \
    ((u32)((x) * 73 + (y) * 151 + (t) * 37 + (s)) * 0x9E3779B1u >> 28)
#define HUD_IN_DISC(x, y)                                                      \
    ((x) >= 0 && (x) < HUD_FLASK_W && (y) >= 0 && (y) < HUD_FLASK_H &&         \
     g_HudDisc[y] >> (x) & 1)
// depth of the pixel x, y under the surface line (larger = deeper)
#define HUD_DEPTH(x, y) (((y) * 2 - 25) * 256 - tilt * ((x) * 2 - 24) + w[x])
#define HUD_FULL(x, y) ((x) >= 0 && (x) < HUD_FLASK_W && (y) >= 0 &&           \
                        (y) < HUD_FLASK_H && fill[y] >> (x) & 1)

// Paints the disc picture: n liquid pixels of 280, tilt = slope x 256, vel =
// its speed, t = the frame, sweep = the stock sub-weapon sparkle phase (1..14,
// 0 = none). Colours: 1 empty glass, 2 gleam on glass, 3 gleam on liquid, 4
// and 12 the sweep on glass, 5..11 the liquid shades of Hud_Liquid, 13 foam,
// 14 the deep liquid. foamH = the foam layer over the liquid, 1/256 px.
static void Hud_Paint(u16* img, s32 n, s32 tilt, s32 vel, s32 t, s32 sweep,
                      s32 foam, s32 mix, s32 motion, s32 foamH) {
    static u8 edge[HUD_FLASK_H][HUD_FLASK_W]; // 1..3 px from the rim, 0 deeper
    static s16 bub[HUD_BUBBLES_MAX][3];       // x, y in 1/16 px, speed
    static s16 drop[HUD_DROPS][4]; // x, y in 1/16 px, their speeds; x < 0 none
    static u8 wet[HUD_FLASK_H][HUD_FLASK_W]; // frames a rim pixel stays wet
    static u32 seed = 1;
    u8 c[HUD_FLASK_H][HUD_FLASK_W];
    u32 fill[HUD_FLASK_H];
    s32 w[HUD_FLASK_W], top[HUD_FLASK_W];
    s32 x, y, k, s, r, lo, hi, mid, thr, ox, oy, d;
#define HUD_RAND() (seed = seed * 1103515245 + 12345, (s32)(seed >> 16 & 0x7FFF))

    if (!edge[13][12]) {
        for (y = 0; y < HUD_FLASK_H; y++) {
            for (x = 0; x < HUD_FLASK_W; x++) {
                for (k = 1; HUD_IN_DISC(x, y) && k < 4; k++) {
                    if (!HUD_IN_DISC(x - k, y) || !HUD_IN_DISC(x + k, y) ||
                        !HUD_IN_DISC(x, y - k) || !HUD_IN_DISC(x, y + k)) {
                        edge[y][x] = k;
                        break;
                    }
                }
            }
        }
        edge[13][12] = 4; // the centre: marks the table made
        for (k = 0; k < HUD_DROPS; k++) {
            drop[k][0] = -1;
        }
    }
    s = 4096 + MIN((vel < 0 ? -vel : vel) * HUD_SLOSH + foam, 8192);
    for (x = 0; x < HUD_FLASK_W; x++) {
        k = x * 2 - 24;
        w[x] = n >= 280 || !motion ? 0
                        : ((rsin(t * HUD_WAVE_SPEED + k * HUD_WAVE_K) *
                                HUD_WAVE_AMP +
                            rsin(t * HUD_WAVE2_SPEED + k * HUD_WAVE2_K) *
                                HUD_WAVE2_AMP +
                            rsin(t * HUD_WAVE3_SPEED + k * HUD_WAVE3_K) *
                                HUD_WAVE3_AMP) >>
                           12) * s >>
                              12;
        if (n < 280) {
            w[x] -= vel * HUD_CLIMB * k * k * k / 324; // up the wall
        }
    }
    // the cut: the deepest n pixels are liquid (all pixels tied at the cut)
    // the depth reaches +-113898 (the climb at |k| 26, T194): no clipping
    lo = -131072;
    hi = 131072;
    while (lo < hi) {
        mid = (lo + hi + 1) >> 1;
        for (k = 0, y = 0; y < HUD_FLASK_H; y++) {
            for (x = 0; x < HUD_FLASK_W; x++) {
                k += HUD_IN_DISC(x, y) && HUD_DEPTH(x, y) >= mid;
            }
        }
        if (k >= n) {
            lo = mid;
        } else {
            hi = mid - 1;
        }
    }
    thr = n ? lo : 0x3FFFFFFF; // no liquid
    for (y = 0; y < HUD_FLASK_H; y++) {
        fill[y] = 0;
        for (x = 0; x < HUD_FLASK_W; x++) {
            if (HUD_IN_DISC(x, y) && HUD_DEPTH(x, y) >= thr) {
                fill[y] |= 1 << x;
            }
        }
    }
    // the top of the liquid in each column; HUD_FLASK_H = none
    for (x = 0; x < HUD_FLASK_W; x++) {
        for (top[x] = 0; top[x] < HUD_FLASK_H && !HUD_FULL(x, top[x]);
             top[x]++) {
        }
    }
    // the rim stays wet a while after the liquid; a dry spot may drip
    for (y = 0; y < HUD_FLASK_H; y++) {
        for (x = 0; x < HUD_FLASK_W; x++) {
            if (!motion) {
                wet[y][x] = 0;
            }
            if (!edge[y][x] || edge[y][x] > 2 || !motion) {
                continue;
            }
            if (HUD_FULL(x, y)) {
                wet[y][x] = (HUD_WET + y * HUD_DRAIN) / edge[y][x]; // 2: thin
            } else if (wet[y][x] && !--wet[y][x] && edge[y][x] == 1 &&
                       HUD_RAND() % 3 == 0) {
                for (r = 0; r < HUD_DROPS; r++) {
                    if (drop[r][0] < 0) {
                        drop[r][0] = x << 4 | 8;
                        drop[r][1] = y << 4 | 8;
                        drop[r][2] = x < 12 ? 2 : -2;
                        drop[r][3] = 2;
                        break;
                    }
                }
            }
        }
    }
    for (y = 0; y < HUD_FLASK_H; y++) {
        for (x = 0; x < HUD_FLASK_W; x++) {
            c[y][x] = 0;
            if (!HUD_IN_DISC(x, y)) {
                continue;
            }
            s = x * 2 + y * 2 - 49 - (sweep * 60 / 15 - 30); // to the sweep band
            s = sweep && s >= -2 && s <= 2 ? 2 : sweep && s >= -5 && s <= 5;
            // rows under the surface; -1 = no surface (full, or the rim)
            r = HUD_IN_DISC(x, top[x] - 1) ? y - top[x] : -1;
            if (HUD_FULL(x, y)) {
                k = 5; // the main colour
                if (r == 0) {
                    k = (x > 0 && top[x] < top[x - 1]) ||
                                (x + 1 < HUD_FLASK_W && top[x] < top[x + 1])
                            ? 13 // foam on a crest
                            : 7; // the surface line
                } else if (r == 1) {
                    k = (x * 3 + t / 4) % 7 < 4 ? 8 : 5; // a broken light band
                } else if (r == 2 && (x * 5 + t / 3) % 11 == 0) {
                    k = 8;
                } else if (x > 12 && edge[y][x] && edge[y][x] <= 2) {
                    k = edge[y][x] == 1 && y > 12 ? 11 : 6; // right: shade
                } else if (x < 12 && edge[y][x] == 1) {
                    k = 9;
                } else if (y >= 20 || (y == 19 && (x + y) % 2)) {
                    k = 14; // the deep liquid
                } else if (y >= 17 || (y == 16 && (x + y) % 2)) {
                    k = 9;
                } else if (x < 12 && edge[y][x] >= 2 && (x + 2 * y) % 5 == 0 &&
                           r > 2) {
                    k = 8; // left: light dots
                }
                if (mix > 256 && (k == 5 || k == 9 || k == 14)) { // swirls
                    d = rsin(x * 300 + y * 170 + t * 50 +
                             (rsin(y * 260 - t * 35) >> 2));
                    k = d > 4096 - mix / 4   ? 8
                        : d < mix / 4 - 4096 ? 14
                                             : k;
                }
                k = g_HudGleam[y] >> x & 1 ? 3 : s ? 9 - s : k;
            } else {
                k = g_HudGleam[y] >> x & 1 ? 2
                    : s == 2                 ? 4
                    : s                      ? 12
                    : wet[y][x] > 70         ? 5 // the oily film on the rim
                    : wet[y][x] > 25         ? 6
                    : wet[y][x]              ? 11
                                             : 1;
                // the foam layer over the surface, foamH thick (512 = 1 px);
                // some pixels of its top row are popped
                d = thr - HUD_DEPTH(x, y);
                if (n && foamH > 0 && d <= foamH * 2 &&
                    !(d > foamH * 2 - 512 &&
                      HUD_HASH(x, y, t >> 2, 7) < HUD_FOAM_POP)) {
                    k = g_HudGleam[y] >> x & 1 ? 3
                        : s                    ? 9 - s
                        : HUD_HASH(x, y, t >> 3, 0) < HUD_FOAM_BUBBLES
                            ? 7
                            : 13;
                }
            }
            c[y][x] = k;
        }
    }
    d = HUD_BUBBLES + foam * (HUD_BUBBLES_MAX - HUD_BUBBLES) / 4096;
    for (k = 0; motion && k < d; k++) {
        if (!bub[k][1]) {
            s = HUD_RAND();
            bub[k][0] = 8 + s % 9;
            bub[k][1] = (22 + s % 24) << 4; // below the disc: a delay
            bub[k][2] = HUD_BUBBLE_SPEED + s % 6;
        }
        bub[k][1] -= bub[k][2] + foam / 1024;
        y = bub[k][1] >> 4;
        if (y >= HUD_FLASK_H) {
            continue;
        }
        s = rsin(t * 70 + k * 1400);
        x = bub[k][0] + (s > 1365) - (s < -1365);
        if (y < 0 || !HUD_FULL(x, y) || HUD_DEPTH(x, y) - thr < 512) {
            bub[k][1] = 0;
            for (r = 0; HUD_FULL(x, y) && r < HUD_DROPS; r++) {
                if (drop[r][0] < 0) { // it pops: a drop jumps up
                    drop[r][0] = x << 4 | 8;
                    drop[r][1] = (top[x] - 1) << 4 | 8;
                    drop[r][2] = HUD_RAND() % 9 - 4;
                    drop[r][3] = -(10 + HUD_RAND() % 10);
                    break;
                }
            }
            continue;
        }
        c[y][x] = 7; // the highlight colour
    }
    // a slosh throws a drop from the highest point of the surface
    if ((vel < -5 || vel > 5) && !(t & 3) && n < 280) {
        for (x = 0, y = 0; y < HUD_FLASK_W; y++) {
            if (HUD_IN_DISC(y, top[y] - 1) && top[y] < top[x]) {
                x = y;
            }
        }
        for (r = 0, k = 2; k && top[x] < HUD_FLASK_H && r < HUD_DROPS; r++) {
            if (drop[r][0] < 0) { // off the wall, back to the middle
                drop[r][0] = x << 4 | 8;
                drop[r][1] = (top[x] - 1) << 4 | 8;
                drop[r][2] = (x < 12 ? 1 : -1) * (4 + HUD_RAND() % 9);
                drop[r][3] = -(14 + HUD_RAND() % 12);
                k--;
            }
        }
    }
    // shaken: drops jump from the surface
    if (motion && foam > 1500 && n < 280 && HUD_RAND() % 4 == 0) {
        x = 4 + HUD_RAND() % 18;
        for (r = 0; top[x] < HUD_FLASK_H && HUD_IN_DISC(x, top[x] - 1) &&
                    r < HUD_DROPS;
             r++) {
            if (drop[r][0] < 0) {
                drop[r][0] = x << 4 | 8;
                drop[r][1] = (top[x] - 1) << 4 | 8;
                drop[r][2] = HUD_RAND() % 9 - 4;
                drop[r][3] = -(8 + HUD_RAND() % 14);
                break;
            }
        }
    }
    for (r = 0; motion && r < HUD_DROPS; r++) {
        if (drop[r][0] < 0) {
            continue;
        }
        ox = drop[r][0] >> 4;
        oy = drop[r][1] >> 4;
        drop[r][3] += HUD_DROP_G;
        drop[r][0] += drop[r][2];
        drop[r][1] += drop[r][3];
        x = drop[r][0] >> 4;
        y = drop[r][1] >> 4;
        if (drop[r][0] < 0 || drop[r][1] < 0 || !HUD_IN_DISC(x, y)) {
            if (HUD_IN_DISC(ox, oy) && !HUD_FULL(ox, oy) &&
                wet[oy][ox] < HUD_WET / 2) {
                wet[oy][ox] = HUD_WET / 2; // on the glass: it runs down
            }
            drop[r][0] = -1;
            continue;
        }
        if (HUD_FULL(x, y) && drop[r][3] > 0) {
            drop[r][0] = -1; // back in the liquid
            continue;
        }
        if (!HUD_FULL(x, y)) {
            c[y][x] = 13;
        }
    }
#undef HUD_RAND
    for (k = 0; k < 7 * HUD_FLASK_H; k++) {
        img[k] = 0;
    }
    for (y = 0; y < HUD_FLASK_H; y++) {
        for (x = 0; x < HUD_FLASK_W; x++) {
            img[y * 7 + x / 4] |= c[y][x] << (x % 4 * 4);
        }
    }
}

#define HUD_PULL 16     // the tilt follows the console by 1/this of the gap
#define HUD_DAMP 12     // a frame, and keeps this /16 of its speed: thick
#define HUD_SHAKE 1     // foam per unit of Pad_Motion shake
#define HUD_SHAKE_VEL 8 // a tilt speed over this foams it too (x 16)
#define HUD_THIN 35     // an almost empty disc: the colour this % paler
#define HUD_GLOW 45     // new hearts: the colour this % lighter, fading
static s32 g_HudFoam;   // the shake energy, 0..4096 (the simulator shows it)

// One frame of the hearts liquid: moves it, paints img (26x23 4bpp) and pal
// (16 colours); returns the key of the colours (it changes with them). h =
// hearts (a rise glows), n = liquid pixels of 280, c = 0 normal, 1 full, 2
// red, 3 orange; pad = Port_PadTilt, shake = Port_PadShake, t = the frame,
// sweep = the sparkle phase, on = sotn.ini hud_liquid_motion. The game
// (Hud_Arc) and tools/hud_liquid_sim run it.
static u32 Hud_LiquidFrame(u16* img, u16* pal, s32 h, s32 n, s32 c, s32 pad,
                           s32 shake, s32 t, s32 sweep, s32 on) {
    // normal yellow, full green, one use or less red, two uses orange
    static const u8 rgb[4][3] = {
        {215, 198, 9}, {0, 224, 64}, {240, 32, 32}, {255, 136, 0}};
    static const u8 glass[3] = {8, 16, 40}; // the empty disc: the orb glass
    static s32 tilt, vel; // slope x 256 x 16 and its speed: a damped spring
    static s32 cur[3];    // the shown colour x 16: it flows to the new one
    static s32 glow, last = -1; // the glow of new hearts; the last hearts
    static s32 foamH;           // the foam layer, 1/256 px
    s32 x, y, d, v, col[3];

    if (on) {
        vel = vel * HUD_DAMP / 16 + (pad * 16 - tilt) / HUD_PULL;
        tilt = CLAMP(tilt + vel, -384 * 16, 384 * 16);
        v = vel < 0 ? -vel : vel;
        g_HudFoam += shake * HUD_SHAKE +
                     (v > HUD_SHAKE_VEL * 16 ? v - HUD_SHAKE_VEL * 16 : 0);
        g_HudFoam = CLAMP(g_HudFoam - (g_HudFoam + 47) / 48, 0, 4096);
        glow = h > last && last >= 0 ? HUD_GLOW : glow * 9 / 10;
        // the foam: max x energy x air; it grows to that, then settles
        y = n && n < 280 ? (HUD_FOAM_MAX * g_HudFoam >> 12) * (280 - n) / 280
                         : 0;
        if (foamH < y) {
            foamH += MAX(1, (y - foamH) * HUD_FOAM_RATE >> 8);
        } else {
            foamH = MAX(y, foamH - HUD_FOAM_DECAY);
        }
    } else {
        tilt = vel = g_HudFoam = glow = foamH = 0;
    }
    // the colour: paler in a thin layer; it flows there, not jumps
    for (d = x = 0; x < 3; x++) {
        y = HUD_LIGHT(rgb[c][x], HUD_THIN * (280 - n) / 280) * 16;
        if (!on || last < 0) {
            cur[x] = y;
        }
        cur[x] += (y - cur[x]) / 12 ? (y - cur[x]) / 12
                                    : (y > cur[x]) - (y < cur[x]);
        d += y > cur[x] ? y - cur[x] : cur[x] - y;
        col[x] = HUD_LIGHT(cur[x] >> 4, glow);
    }
    last = h;
    Hud_Paint(img, n, tilt / 16, vel / 16, on ? t : 0, sweep, g_HudFoam,
              MIN(4096, d * 2), on, foamH);
    for (x = 0; x < 16; x++) {
        pal[x] = 0;
    }
    pal[1] = HUD_RGB(glass[0], glass[1], glass[2]);
    pal[2] = HUD_RGB(HUD_LIGHT(glass[0], 55), HUD_LIGHT(glass[1], 55),
                     HUD_LIGHT(glass[2], 55));
    pal[3] = HUD_RGB(HUD_LIGHT(col[0], 55), HUD_LIGHT(col[1], 55),
                     HUD_LIGHT(col[2], 55));
    pal[4] = HUD_RGB(HUD_LIGHT(glass[0], 75), HUD_LIGHT(glass[1], 75),
                     HUD_LIGHT(glass[2], 75));
    pal[12] = HUD_RGB(HUD_LIGHT(glass[0], 40), HUD_LIGHT(glass[1], 40),
                      HUD_LIGHT(glass[2], 40));
    Hud_Liquid(&pal[5], col[0], col[1], col[2]); // 5..11
    pal[13] = HUD_RGB(HUD_LIGHT(col[0], 90), HUD_LIGHT(col[1], 90),
                      HUD_LIGHT(col[2], 90)); // foam
    pal[14] = HUD_RGB(HUD_DARK(col[0], 68), HUD_DARK(col[1], 68),
                      HUD_DARK(col[2], 68)); // the deep liquid
    return 1u << 31 | col[0] << 16 | col[1] << 8 | col[2];
}

#endif
