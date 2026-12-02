// SPDX-License-Identifier: AGPL-3.0-or-later
// Pure maths for the SFX debug panel (no SDL, psyz or game includes).
#ifndef SFX_PANEL_H
#define SFX_PANEL_H

enum { SFX_SRC_NONE, SFX_SRC_AUTO, SFX_SRC_CALL, SFX_SRC_HANDPAN };
enum {
    SFX_MARKS = 8,
    SFX_MARK_LIFE = 24,
    SFX_LEVEL_FULL = 127,
    SFX_HOLD_FRAMES = 30
};

typedef struct {
    short x;
    unsigned short id; // 0 = free slot
    unsigned char kind, age;
} SfxMark;

typedef struct {
    SfxMark m[SFX_MARKS];
    unsigned next;
} SfxMarks;

typedef struct {
    int both;
    int tip;
    int tip_left;
} SfxOverlay;

static inline int SfxPanel_Decay(int v) { return v - (v + 7) / 8; }

static inline int SfxPanel_Px(int level, int width) {
    if (level < 0) {
        level = 0;
    }
    if (level > SFX_LEVEL_FULL) {
        level = SFX_LEVEL_FULL;
    }
    return (level * width + SFX_LEVEL_FULL - 1) / SFX_LEVEL_FULL;
}

static inline SfxOverlay SfxPanel_Overlay(int l, int r, int width) {
    const int pl = SfxPanel_Px(l, width), pr = SfxPanel_Px(r, width);
    SfxOverlay o;
    o.both = pl < pr ? pl : pr;
    o.tip = pl > pr ? pl - pr : pr - pl;
    o.tip_left = pl > pr;
    return o;
}

static inline int SfxPanel_Balance(int l, int r) {
    return l + r == 0 ? 0 : (l - r) * 100 / (l + r);
}

static inline int SfxPanel_PanX(int pan, int wideX) {
    if (pan < -8) {
        pan = -8;
    }
    if (pan > 8) {
        pan = 8;
    }
    return 128 + pan * (128 + wideX) / 8;
}

static inline int SfxPanel_ClampX(int x, int x0, int x1, int* off) {
    *off = 0;
    if (x < x0) {
        x = x0;
        *off = 1;
    }
    if (x > x1 - 1) {
        x = x1 - 1;
        *off = 1;
    }
    return x;
}

static inline void SfxMarks_Add(SfxMarks* s, unsigned id, int kind, int x) {
    if (!id) {
        return; // id 0 = free slot, and "nothing plays"
    }
    for (int i = 0; i < SFX_MARKS; i++) {
        SfxMark* m = &s->m[i];
        if (m->id == id && m->kind == kind && m->age == 0) {
            m->x = (short)x;
            return;
        }
    }
    SfxMark* m = &s->m[s->next++ % SFX_MARKS];
    m->x = (short)x;
    m->id = (unsigned short)id;
    m->kind = (unsigned char)kind;
    m->age = 0;
}

static inline void SfxMarks_Age(SfxMarks* s) {
    for (int i = 0; i < SFX_MARKS; i++) {
        SfxMark* m = &s->m[i];
        if (m->id && ++m->age >= SFX_MARK_LIFE) {
            m->id = 0;
        }
    }
}

#endif
