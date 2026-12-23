// SPDX-License-Identifier: AGPL-3.0-or-later
// Dark corridor maths. No game headers, so src/pc/wide_test.c can check it.
// Past a seam each room gets a virtual corridor of CORRIDOR_LEN px made of
// its own edge tile columns. d is px outward from the room edge (the seam is
// at d = CORRIDOR_LEN), n is px between a point and the seam, lat is px of
// the player outside the 256 px map row of the seam.
#ifndef CORRIDOR_H
#define CORRIDOR_H

#define CORRIDOR_LEN 128

typedef struct {
    short stage, plane, row; // the map column line and the map row
    unsigned char cols[2];   // edge columns repeated: left room, right room
    unsigned char sky[2][3]; // clear colour behind: left room, right room
} CorridorSeam;

static inline float Corridor_Sm(float t) {
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return t * t * (3 - 2 * t);
}

// darkness 0..1, n px from the seam
static inline float Corridor_Dark(int n) {
    return n <= 20 ? 1.0f : Corridor_Sm(1 - (n - 20) / 108.0f);
}

static inline int Corridor_Lat(int y, int by) {
    return y < by ? by - y : y > by + 255 ? y - (by + 255) : 0;
}

// px the camera may go past its normal limit on the seam side
static inline int Corridor_Open(int lat) {
    return lat ? (int)(256 * Corridor_Sm(1 - lat / 128.0f))
               : 256 + CORRIDOR_LEN;
}

// darkness (of 255) under the player
static inline int Corridor_Under(int d) {
    float k = Corridor_Dark(d < CORRIDOR_LEN ? CORRIDOR_LEN - d
                                             : d - CORRIDOR_LEN);

    return (int)(255 * (1 - (1 - k) / (1 - .6f * k)) + .5f);
}

// darkness (of 255) over everything. past: the other side of the seam, lit
// by l (Corridor_Light)
static inline int Corridor_Over(int d, int past, float l) {
    float k = Corridor_Dark(d < CORRIDOR_LEN ? CORRIDOR_LEN - d
                                             : d - CORRIDOR_LEN);
    float o = past ? 1 - (1 - .6f * k) * l : .6f * k;

    return (int)(255 * o + .5f);
}

// how much the player lights the other side: n px from the seam
static inline float Corridor_Light(int n, int lat) {
    return Corridor_Sm(1 - (n + lat) / 128.0f);
}

// the x limit of a corridor side (0 left, 1 right) of a room width px wide
static inline int Corridor_Exit(int side, int width) {
    return side ? width + CORRIDOR_LEN : -CORRIDOR_LEN;
}

// added to x on arrival, by the side of the exit
static inline int Corridor_Shift(int side) { return side ? -256 : 256; }

#ifdef PLATFORM_PSYZ
// the active seam on side of the loaded room, or NULL (4CE2C.c)
const CorridorSeam* Corridor_Seam(int side);
// the player x for the map: the player can be outside the room
int Corridor_MapX(void);
// a room change through a corridor runs now (5087C.c)
extern int g_CorridorArm;
#endif

#endif
