// The Saturn room art has dither painted into its cells (the two-green grass
// edge and the dot fade into the dirt of the Underground Garden). With the
// Dithering setting off, SaturnDedither smooths those dots in the loaded cells.
#ifndef SOTN_SATURN_DEDITHER_H
#define SOTN_SATURN_DEDITHER_H
#include <stdlib.h>

#define DEDITHER_PAGE_CHARS (31 * 31) // 8x8 cells in a 256x256 4bpp page
#define DEDITHER_PAGE_BYTES (256 * 256 / 2)
// tuning: of the 25 pixels around, how many must be 1-px peaks or dips both
// across and down; and how far a channel (0..31) may be to be mixed in
#define DEDITHER_MIN_DOTS 10
#define DEDITHER_MAX_STEP 15
// the sparse tail of the dirt fade: fewer dots do, if all 25 pixels are the
// near black browns and greens (red and blue 0..4, green 0..8 of 31)
#define DEDITHER_DIM_DOTS 4

typedef struct {
    const unsigned short* map; // palette << 12 | cell
    int width, height;         // in cells
    const unsigned short* palettes;
    int paletteCount;
    unsigned char* chars; // 4bpp cells; layers may share one buffer
    int pages;
} DeditherLayer;

static int DeditherLuma(int c) {
    return 2 * (c & 31) + 5 * (c >> 5 & 31) + (c >> 10 & 31);
}

static int DeditherNear(int a, int b) {
    return abs((a & 31) - (b & 31)) <= DEDITHER_MAX_STEP &&
           abs((a >> 5 & 31) - (b >> 5 & 31)) <= DEDITHER_MAX_STEP &&
           abs((a >> 10 & 31) - (b >> 10 & 31)) <= DEDITHER_MAX_STEP;
}

// is c a one pixel peak or dip between a and b (0: nothing there)
static int DeditherDot(int c, int a, int b) {
    int l = DeditherLuma(c);
    int da = a ? l - DeditherLuma(a) : 0;
    int db = b ? l - DeditherLuma(b) : 0;
    return a && b ? (da > 0 && db > 0) || (da < 0 && db < 0) : (da | db) != 0;
}

static int DeditherByte(int cell, int x, int y) {
    int i = cell % DEDITHER_PAGE_CHARS;
    return cell / DEDITHER_PAGE_CHARS * DEDITHER_PAGE_BYTES +
           (i / 31 * 8 + y) * 128 + i % 31 * 4 + x / 2;
}

typedef struct {
    int r, g, b, n, hit;
} DeditherSum;

// a pixel's three counts in one word: dot across, dot down, not near black
static int DeditherCounts(int flags) {
    return (flags & 1) | (flags & 2) << 7 | (flags & 4) << 14;
}

// adds every place a layer shows a cell pixel into that pixel's sum
static void DeditherAddLayer(const DeditherLayer* l, int layer,
                             DeditherSum* sums, unsigned char* cellPalette) {
    static const int weight[5] = {1, 4, 6, 4, 1};
    int w = l->width * 8;
    int h = l->height * 8;
    unsigned short* image = calloc((size_t)w * h, sizeof(*image));
    unsigned char* dots = calloc((size_t)w * h, 1);
    int* column = calloc((size_t)w, sizeof(*column)); // 5 rows of counts
    int x, y, i, j;

    if (!image || !dots || !column) {
        goto done;
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            int e = l->map[y / 8 * l->width + x / 8];
            int cell = e & 0xFFF;
            int pal = e >> 12;
            int v;
            if (pal >= l->paletteCount ||
                cell >= l->pages * DEDITHER_PAGE_CHARS) {
                continue;
            }
            v = l->chars[DeditherByte(cell, x & 7, y & 7)] >> (x & 1) * 4 & 15;
            if (v) {
                image[y * w + x] = l->palettes[pal * 16 + v];
            }
        }
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            int c = image[y * w + x];
            if (!c) {
                continue;
            }
            dots[y * w + x] =
                DeditherDot(c, x ? image[y * w + x - 1] : 0,
                            x + 1 < w ? image[y * w + x + 1] : 0) |
                DeditherDot(c, y ? image[(y - 1) * w + x] : 0,
                            y + 1 < h ? image[(y + 1) * w + x] : 0)
                    << 1 |
                ((c & 31) > 4 || (c >> 5 & 31) > 8 || (c >> 10 & 31) > 4) << 2;
        }
    }
    for (y = -2; y < h; y++) {
        for (x = 0; x < w; x++) {
            if (y + 2 < h) {
                column[x] += DeditherCounts(dots[(y + 2) * w + x]);
            }
            if (y - 3 >= 0) {
                column[x] -= DeditherCounts(dots[(y - 3) * w + x]);
            }
        }
        for (x = 0; y >= 0 && x < w; x++) {
            int c = image[y * w + x];
            int e, cell, pal, counts = 0, across, down;
            int r = 0, g = 0, b = 0, total = 0, least;
            DeditherSum* sum;
            if (!c) {
                continue;
            }
            e = l->map[y / 8 * l->width + x / 8];
            cell = e & 0xFFF;
            pal = e >> 12;
            if (cellPalette[cell] &&
                cellPalette[cell] != layer * 16 + pal + 1) {
                cellPalette[cell] = 0xFF; // two palettes: leave the cell
            } else {
                cellPalette[cell] = layer * 16 + pal + 1;
            }
            for (i = x > 2 ? x - 2 : 0; i <= x + 2 && i < w; i++) {
                counts += column[i];
            }
            across = counts & 0xFF;
            down = counts >> 8 & 0xFF;
            sum = &sums[cell * 64 + (y & 7) * 8 + (x & 7)];
            least = counts >> 16 ? DEDITHER_MIN_DOTS : DEDITHER_DIM_DOTS;
            if (across >= least && down >= least) {
                for (j = -2; j <= 2; j++) {
                    for (i = -2; i <= 2; i++) {
                        int q, k;
                        if (y + j < 0 || y + j >= h || x + i < 0 ||
                            x + i >= w) {
                            continue;
                        }
                        q = image[(y + j) * w + x + i];
                        if (!q || !DeditherNear(c, q)) {
                            continue;
                        }
                        k = weight[i + 2] * weight[j + 2];
                        r += k * (q & 31);
                        g += k * (q >> 5 & 31);
                        b += k * (q >> 10 & 31);
                        total += k;
                    }
                }
                sum->hit++;
            } else {
                r = c & 31;
                g = c >> 5 & 31;
                b = c >> 10 & 31;
                total = 1;
            }
            // 5 bits with 3 more of fraction
            sum->r += r * 8 / total;
            sum->g += g * 8 / total;
            sum->b += b * 8 / total;
            sum->n++;
        }
    }
done:
    free(image);
    free(dots);
    free(column);
}

// Rewrites the cells in place, each pixel to the nearest colour of the cell's
// own palette. Index 0 (transparent) is never read as a colour nor written.
static void SaturnDedither(const DeditherLayer* layers, int count) {
    int first, n, cell, px, k;

    for (first = 0; first < count; first++) {
        const DeditherLayer* base = &layers[first];
        int cells = base->pages * DEDITHER_PAGE_CHARS;
        DeditherSum* sums;
        unsigned char cellPalette[0x1000] = {0};

        for (n = 0; n < first && layers[n].chars != base->chars; n++) {
        }
        if (n < first || cells <= 0 || cells > 0x1000) {
            continue; // done with an earlier layer
        }
        sums = calloc((size_t)cells * 64, sizeof(*sums));
        if (!sums) {
            continue;
        }
        for (n = first; n < count; n++) {
            if (layers[n].chars == base->chars) {
                DeditherAddLayer(&layers[n], n, sums, cellPalette);
            }
        }
        for (cell = 0; cell < cells; cell++) {
            const unsigned short* palette;
            int id = cellPalette[cell];
            if (!id || id == 0xFF) {
                continue;
            }
            palette = &layers[(id - 1) / 16].palettes[(id - 1) % 16 * 16];
            for (px = 0; px < 64; px++) {
                const DeditherSum* s = &sums[cell * 64 + px];
                unsigned char* at;
                int shift, best = 0, bestError = 1 << 30;
                if (!s->hit) {
                    continue;
                }
                for (k = 1; k < 16; k++) {
                    int q = palette[k];
                    int dr = (q & 31) * 8 - s->r / s->n;
                    int dg = (q >> 5 & 31) * 8 - s->g / s->n;
                    int db = (q >> 10 & 31) * 8 - s->b / s->n;
                    int error = 2 * dr * dr + 4 * dg * dg + db * db;
                    if (q && error < bestError) {
                        best = k;
                        bestError = error;
                    }
                }
                at = &base->chars[DeditherByte(cell, px & 7, px >> 3)];
                shift = (px & 1) * 4;
                if (best) {
                    *at = (*at & ~(15 << shift)) | best << shift;
                }
            }
        }
        free(sums);
    }
}
#endif
