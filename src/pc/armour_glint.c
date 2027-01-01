// The artist's glints on armour, moved to the side of the light (armour_glint.h). A piece is cut into plates, one
// material each. In every plate the dots lighter than its middle tone are the glints: each spot is lifted as it is and
// moved the way the light has moved, never against it, and mirrored when it crosses to the other side. The ground
// under it is filled from round it. Runs once per piece and turn; the caller keeps the result.
#include <math.h>
#include <string.h>

#include "armour_glint.h"

#define SIDE ARMOUR_GLINT_SIDE
#define CELLS (SIDE * SIDE)
#define PI 3.14159265358979323846

static const double PAINTED_X = -.64, PAINTED_Y = -.77; // where the artist's light comes from, y down: up left
static const double FAR_SIDE = .6; // opposite the artist's light a glint goes at least this far past the middle
static const double WHOLE = .8;    // the share of a glint that must find free dots of its plate where it goes
#define LEAST_PLATE 6

enum { EMPTY, STEEL, GREY, RED, GOLD, CLOTH, DARK, PLUME, WHITE, SHADE };

// palette number -> material, for the armour's palette and the shield's. SHADE: near black, a painted shadow or a
// seam. WHITE: a glint of whatever lies round it.
static const uint8_t MATERIAL[2][16] = {
    {EMPTY, STEEL, STEEL, STEEL, STEEL, SHADE, SHADE, RED, RED, RED, RED, RED, RED, RED, WHITE, SHADE},
    {EMPTY, WHITE, GREY, GREY, STEEL, STEEL, SHADE, RED, RED, RED, RED, RED, SHADE, GREY, GREY, SHADE},
};

// one job at a time: the game draws on one thread
static uint8_t s_Mat[CELLS], s_Mask[CELLS], s_Left[CELLS], s_Free[CELLS], s_Base[CELLS];
static int s_Label[CELLS], s_Stack[CELLS], s_Start[CELLS + 2], s_List[CELLS];

static const int STEP_Y[8] = {-1, 1, 0, 0, -1, -1, 1, 1}; // the first four are the straight neighbours
static const int STEP_X[8] = {0, 0, -1, 1, -1, 1, -1, 1};

static int Near(int c, int k, int w, int h) {
    int y = c / w + STEP_Y[k], x = c % w + STEP_X[k];
    return y < 0 || y >= h || x < 0 || x >= w ? -1 : y * w + x;
}

// numbers the connected parts of mask 1.. by their first dot; s_List[s_Start[k]..s_Start[k+1]) are the dots of part
// k, row by row. Returns how many parts there are.
static int Components(const uint8_t* mask, int w, int h, int steps) {
    int n = 0, cells = w * h;
    memset(s_Label, 0, cells * sizeof(s_Label[0]));
    for (int first = 0; first < cells; first++) {
        int top = 0;
        if (!mask[first] || s_Label[first]) {
            continue;
        }
        s_Label[first] = ++n;
        s_Stack[top++] = first;
        while (top) {
            int c = s_Stack[--top];
            for (int k = 0; k < steps; k++) {
                int o = Near(c, k, w, h);
                if (o >= 0 && mask[o] && !s_Label[o]) {
                    s_Label[o] = n;
                    s_Stack[top++] = o;
                }
            }
        }
    }
    memset(s_Start, 0, (n + 2) * sizeof(s_Start[0]));
    for (int c = 0; c < cells; c++) {
        if (s_Label[c]) {
            s_Start[s_Label[c] + 1]++;
        }
    }
    for (int k = 2; k <= n + 1; k++) {
        s_Start[k] += s_Start[k - 1];
    }
    for (int c = 0; c < cells; c++) {
        if (s_Label[c]) {
            s_List[s_Start[s_Label[c]]++] = c;
        }
    }
    for (int k = n + 1; k > 0; k--) { // the fill moved each start on to the next one
        s_Start[k] = s_Start[k - 1];
    }
    return n;
}

// gives each WHITE or SHADE dot of todo the commonest real material round it
static void TakeNeighbour(const uint8_t* todo, int w, int h) {
    static const uint8_t real[5] = {STEEL, GREY, RED, GOLD, PLUME};
    static uint8_t next[CELLS];
    for (int pass = 0; pass < 4; pass++) {
        memcpy(next, s_Mat, w * h);
        for (int c = 0; c < w * h; c++) {
            int count[5] = {0}, best = 0;
            if (!todo[c] || (s_Mat[c] != WHITE && s_Mat[c] != SHADE)) {
                continue;
            }
            for (int k = 0; k < 8; k++) {
                int o = Near(c, k, w, h);
                for (int m = 0; o >= 0 && m < 5; m++) {
                    count[m] += s_Mat[o] == real[m];
                }
            }
            for (int m = 1; m < 5; m++) {
                if (count[m] > count[best]) {
                    best = m;
                }
            }
            if (count[best]) {
                next[c] = real[best];
            }
        }
        memcpy(s_Mat, next, w * h);
    }
}

void ArmourGlintPlates(const uint8_t* idx, int w, int h, int row, int head, uint8_t* plate) {
    static uint8_t todo[CELLS], core[CELLS], seam[CELLS];
    int cells = w * h, n, top = h, figure = 0, red = 0;
    memset(plate, 0, cells);
    if (w > SIDE || h > SIDE) {
        return;
    }
    for (int c = 0; c < cells; c++) {
        s_Mat[c] = idx[c] ? MATERIAL[row][idx[c] & 15] : EMPTY;
        s_Mask[c] = idx[c] != 0;
        figure += s_Mask[c];
        red += s_Mat[c] == RED;
    }
    if (row && red < .2 * figure) { // the axe, not the shield: its edges stay as painted
        return;
    }
    if (!row) { // warm metal with much dark red in it is red; a thin orange trim is gold
        for (int c = 0; c < cells; c++) {
            todo[c] = s_Mat[c] == RED;
        }
        n = Components(todo, w, h, 4);
        for (int k = 1; k <= n; k++) {
            int dark = 0, size = s_Start[k + 1] - s_Start[k];
            for (int i = s_Start[k]; i < s_Start[k + 1]; i++) {
                int v = idx[s_List[i]];
                dark += v == 7 || v == 8 || v == 11;
            }
            if (dark < .3 * size) {
                for (int i = s_Start[k]; i < s_Start[k + 1]; i++) {
                    s_Mat[s_List[i]] = GOLD;
                }
            }
        }
    }
    if (head) { // the plume: the warm dots at the very top of the head piece; feathers do not shine
        for (int c = cells - 1; c >= 0; c--) {
            if (s_Mat[c] == RED || s_Mat[c] == GOLD) {
                top = c / w;
            }
        }
        for (int c = 0; c < cells; c++) {
            if ((s_Mat[c] == RED || s_Mat[c] == GOLD) && c / w <= top + 6) {
                s_Mat[c] = PLUME;
            }
        }
    }
    for (int c = 0; c < cells; c++) {
        todo[c] = s_Mat[c] == WHITE;
    }
    TakeNeighbour(todo, w, h);
    for (int c = 0; c < cells; c++) {
        if (s_Mat[c] == WHITE) {
            s_Mat[c] = row ? GREY : STEEL;
        }
    }
    // a 3x3 square of shade is cloth or a deep hollow; a thin one is the rim or a seam of the plate beside it
    for (int c = 0; c < cells; c++) {
        core[c] = s_Mat[c] == SHADE;
        for (int k = 0; core[c] && k < 8; k++) {
            int o = Near(c, k, w, h);
            core[c] = o >= 0 && s_Mat[o] == SHADE;
        }
    }
    for (int c = 0; c < cells; c++) {
        int broad = core[c];
        for (int k = 0; !broad && s_Mat[c] == SHADE && k < 8; k++) {
            int o = Near(c, k, w, h);
            broad = o >= 0 && core[o];
        }
        broad = broad && s_Mat[c] == SHADE;
        todo[c] = s_Mat[c] == SHADE && !broad; // thin
        seam[c] = todo[c];
        for (int k = 0; seam[c] && k < 4; k++) {
            int o = Near(c, k, w, h);
            seam[c] = o >= 0 && s_Mask[o];
        }
        s_Left[c] = broad;
    }
    for (int c = 0; c < cells; c++) {
        if (s_Left[c]) {
            s_Mat[c] = row ? DARK : CLOTH;
        }
    }
    TakeNeighbour(todo, w, h);
    for (int c = 0; c < cells; c++) {
        if (s_Mat[c] == SHADE) {
            s_Mat[c] = row ? DARK : CLOTH;
        }
    }
    static const uint8_t metal[5] = {STEEL, GREY, RED, GOLD, DARK};
    int plates = 0;
    for (int m = 0; m < 5; m++) {
        if (row && metal[m] == RED) { // the frame and the straps of the shield: trim, its glints stay
            continue;
        }
        for (int c = 0; c < cells; c++) {
            todo[c] = s_Mat[c] == metal[m] && !seam[c];
        }
        n = Components(todo, w, h, 4);
        for (int k = 1; k <= n && plates < 255; k++) {
            plates++;
            for (int i = s_Start[k]; i < s_Start[k + 1]; i++) {
                plate[s_List[i]] = plates;
            }
        }
    }
    if (row) { // the dark face of the shield is the shield's metal in shadow
        for (int c = 0; c < cells; c++) {
            todo[c] = s_Mat[c] == GREY || s_Mat[c] == DARK;
        }
        n = Components(todo, w, h, 4);
        for (int k = 1; k <= n; k++) {
            int least = 256;
            for (int i = s_Start[k]; i < s_Start[k + 1]; i++) {
                int c = s_List[i];
                if (s_Mat[c] == GREY && !seam[c] && plate[c] < least) {
                    least = plate[c];
                }
            }
            for (int i = s_Start[k]; least < 256 && i < s_Start[k + 1]; i++) {
                if (!seam[s_List[i]]) {
                    plate[s_List[i]] = least;
                }
            }
        }
    }
}

static int Channel(uint16_t colour, int shift) { return ((colour >> shift) & 31) * 255 / 31; }

// a glint: its dots are s_Dots[first..first+size), row by row
static int s_Dots[CELLS];
typedef struct {
    int first, size, block, order;
} Glint;

// most of the spot lies outside any 2x2 square of itself: a painted rim or edge, not a glint on a face
static int IsLine(const int* dots, int size, int w, int h) {
    static uint8_t in[CELLS], thick[CELLS];
    int count = 0;
    memset(in, 0, w * h);
    memset(thick, 0, w * h);
    for (int i = 0; i < size; i++) {
        in[dots[i]] = 1;
    }
    for (int i = 0; i < size; i++) {
        int c = dots[i];
        if (c % w < w - 1 && c / w < h - 1 && in[c + 1] && in[c + w] && in[c + w + 1]) {
            thick[c] = thick[c + 1] = thick[c + w] = thick[c + w + 1] = 1;
        }
    }
    for (int i = 0; i < size; i++) {
        count += thick[dots[i]];
    }
    return count < .5 * size;
}

static int Round(double v) { return (int)floor(v + .5); }

void ArmourGlintRelit(const uint8_t* idx, const uint8_t* plate, int w, int h, const uint16_t* clut, int turn,
                      uint8_t* out) {
    static int cellsOf[CELLS], lums[CELLS], ready[CELLS], from[CELLS];
    static int qy[CELLS], qx[CELLS], sy[CELLS], sx[CELLS], ay[CELLS], ax[CELLS], at[CELLS], places[CELLS];
    static int order[CELLS];
    static Glint glints[CELLS / 2];
    static uint8_t spot[CELLS], ok[CELLS];
    int cells = w * h, lum[16], sum[16], most = 0;

    memcpy(out, idx, cells);
    turn &= ARMOUR_GLINT_TURNS - 1;
    if (!turn || w > SIDE || h > SIDE) {
        return;
    }
    for (int i = 0; i < 16; i++) {
        int r = Channel(clut[i], 0), g = Channel(clut[i], 5), b = Channel(clut[i], 10);
        lum[i] = 3 * r + 6 * g + b;
        sum[i] = r + g + b;
    }
    double angle = 2 * PI * turn / ARMOUR_GLINT_TURNS;
    double tx = cos(angle) * PAINTED_X - sin(angle) * PAINTED_Y;
    double ty = sin(angle) * PAINTED_X + cos(angle) * PAINTED_Y;
    double kx = fmin(1, fmax(-1, tx / PAINTED_X)), ky = fmin(1, fmax(-1, ty / PAINTED_Y));
    int signY = ky < -.01 ? -1 : 1, signX = kx < -.01 ? -1 : 1;
    double goneY = (1 - ky) / 2, goneX = (1 - kx) / 2; // 0 the artist's side, 1 the far one
    double wayY = ty - PAINTED_Y, wayX = tx - PAINTED_X, len = sqrt(wayY * wayY + wayX * wayX);
    wayY = len > .01 ? wayY / len : 0; // which way the light has moved
    wayX = len > .01 ? wayX / len : 0;
    memcpy(s_Base, idx, cells);
    for (int c = 0; c < cells; c++) {
        if (plate[c] > most) {
            most = plate[c];
        }
    }
    for (int k = 1; k <= most; k++) {
        int n = 0, lit = 0;
        for (int c = 0; c < cells; c++) {
            if (plate[c] == k) {
                cellsOf[n++] = c;
            }
        }
        if (n < LEAST_PLATE) {
            continue;
        }
        for (int i = 0; i < n; i++) { // the middle tone
            int v = lum[idx[cellsOf[i]] & 15], j = i;
            for (; j > 0 && lums[j - 1] > v; j--) {
                lums[j] = lums[j - 1];
            }
            lums[j] = v;
        }
        int middle = lums[(n - 1) / 2] + lums[n / 2]; // twice the median
        memset(spot, 0, cells);
        for (int i = 0; i < n; i++) {
            spot[cellsOf[i]] = 2 * lum[idx[cellsOf[i]] & 15] > middle;
            lit += spot[cellsOf[i]];
        }
        if (!lit || lit == n) {
            continue;
        }
        memcpy(s_Left, spot, cells); // fill the ground under the glints from round them
        for (int left = lit; left > 0;) {
            int found = 0;
            for (int i = 0; i < n; i++) {
                int c = cellsOf[i], round_[9], m = 0;
                if (!s_Left[c]) {
                    continue;
                }
                for (int dy = -1; dy <= 1; dy++) {
                    for (int dx = -1; dx <= 1; dx++) {
                        int y = c / w + dy, x = c % w + dx, o = y * w + x;
                        if (y < 0 || y >= h || x < 0 || x >= w || plate[o] != k || s_Left[o]) {
                            continue;
                        }
                        int j = m++; // sorted by the drawn brightness, equals in reading order
                        for (; j > 0 && lum[idx[round_[j - 1]] & 15] > lum[idx[o] & 15]; j--) {
                            round_[j] = round_[j - 1];
                        }
                        round_[j] = o;
                    }
                }
                if (m) {
                    ready[found] = c;
                    from[found++] = round_[m / 2];
                }
            }
            if (!found) {
                break;
            }
            for (int i = 0; i < found; i++) {
                s_Base[ready[i]] = s_Base[from[i]];
                s_Left[ready[i]] = 0;
            }
            left -= found;
        }

        int loY = h, loX = w, hiY = 0, hiX = 0;
        double centreY = 0, centreX = 0;
        memset(s_Free, 0, cells);
        for (int i = 0; i < n; i++) {
            int y = cellsOf[i] / w, x = cellsOf[i] % w;
            out[cellsOf[i]] = s_Base[cellsOf[i]];
            s_Free[cellsOf[i]] = 1;
            centreY += y;
            centreX += x;
            loY = y < loY ? y : loY;
            loX = x < loX ? x : loX;
            hiY = y > hiY ? y : hiY;
            hiX = x > hiX ? x : hiX;
        }
        centreY /= n;
        centreX /= n;

        int count = Components(spot, w, h, 8);
        memcpy(s_Dots, s_List, s_Start[count + 1] * sizeof(s_Dots[0]));
        for (int g = 0; g < count; g++) { // thin lines take their own places first, then the big ones
            Glint glint = {s_Start[g + 1], s_Start[g + 2] - s_Start[g + 1], 0, g};
            glint.block = !IsLine(s_Dots + glint.first, glint.size, w, h);
            int j = g;
            for (; j > 0 && (glints[j - 1].block > glint.block ||
                             (glints[j - 1].block == glint.block && glints[j - 1].size < glint.size));
                 j--) {
                glints[j] = glints[j - 1];
            }
            glints[j] = glint;
        }

        for (int g = 0; g < count; g++) {
            int size = glints[g].size, block = glints[g].block, found = 0;
            const int* dots = s_Dots + glints[g].first;
            double midY = 0, midX = 0;
            for (int i = 0; i < size; i++) {
                qy[i] = dots[i] / w;
                qx[i] = dots[i] % w;
                midY += qy[i];
                midX += qx[i];
            }
            midY /= size;
            midX /= size;
            // a thin line (a rim, a blade's edge) stays. The others go down and right, as the light leaves the
            // artist's up left: as far as the far side of the plate. One painted there already does not cross over.
            int turnedY = !block || midY > centreY ? 1 : signY;
            int turnedX = !block || midX > centreX ? 1 : signX;
            double targetY = centreY + fmax(fabs(midY - centreY), FAR_SIDE * (hiY - loY) / 2);
            double targetX = centreX + fmax(fabs(midX - centreX), FAR_SIDE * (hiX - loX) / 2);
            double wantY = block ? midY + (targetY - midY) * goneY : midY;
            double wantX = block ? midX + (targetX - midX) * goneX : midX;
            double bestDist = 0, bestFits = 0;
            for (int flip = 0; flip < 2 && !found; flip++) { // mirrored first, as painted if that fits nowhere
                int fy = flip ? 1 : turnedY, fx = flip ? 1 : turnedX;
                int minY = h, minX = w, maxY = -h, maxX = -w, sumY = 0, sumX = 0;
                for (int i = 0; i < size; i++) {
                    sy[i] = Round(midY + (qy[i] - midY) * fy);
                    sx[i] = Round(midX + (qx[i] - midX) * fx);
                    sumY += sy[i];
                    sumX += sx[i];
                    minY = sy[i] < minY ? sy[i] : minY;
                    minX = sx[i] < minX ? sx[i] : minX;
                    maxY = sy[i] > maxY ? sy[i] : maxY;
                    maxX = sx[i] > maxX ? sx[i] : maxX;
                }
                for (int dy = loY - minY; dy <= hiY - maxY; dy++) {
                    for (int dx = loX - minX; dx <= hiX - maxX; dx++) {
                        double meanY = (double)(sumY + size * dy) / size, meanX = (double)(sumX + size * dx) / size;
                        int open_ = 0;
                        if ((meanY - midY) * wayY + (meanX - midX) * wayX < -.5) { // never against the light
                            continue;
                        }
                        double dist = (meanY - wantY) * (meanY - wantY) + (meanX - wantX) * (meanX - wantX);
                        if (found && dist > bestDist) {
                            continue;
                        }
                        for (int i = 0; i < size; i++) {
                            open_ += s_Free[(sy[i] + dy) * w + sx[i] + dx];
                        }
                        double fits = (double)open_ / size;
                        if (fits < WHOLE || (found && dist == bestDist && fits <= bestFits)) {
                            continue;
                        }
                        found = 1;
                        bestDist = dist;
                        bestFits = fits;
                        for (int i = 0; i < size; i++) {
                            ay[i] = sy[i] + dy;
                            ax[i] = sx[i] + dx;
                        }
                    }
                }
            }
            if (!found) {
                memcpy(ay, qy, size * sizeof(ay[0]));
                memcpy(ax, qx, size * sizeof(ax[0]));
            }
            for (int i = 0; i < size; i++) {
                ok[i] = s_Free[ay[i] * w + ax[i]];
            }
            for (int i = 0; i < size; i++) {
                at[i] = ok[i] ? ay[i] * w + ax[i] : -1;
                if (ok[i]) {
                    s_Free[at[i]] = 0;
                }
            }
            for (int i = 0; i < size; i++) { // what hangs over the edge goes to the nearest free dot of the plate
                int nearest = 0;
                if (ok[i]) {
                    continue;
                }
                for (int j = 0; j < n; j++) {
                    int c = cellsOf[j], dy = c / w - ay[i], dx = c % w - ax[i];
                    if (s_Free[c] && (at[i] < 0 || dy * dy + dx * dx < nearest)) {
                        at[i] = c;
                        nearest = dy * dy + dx * dx;
                    }
                }
                if (at[i] >= 0) {
                    s_Free[at[i]] = 0;
                }
            }
            // the brightest pick first and keep their side of the glint; the dim ones give way where it overhung
            int held = 0, picks = 0;
            for (int i = 0; i < size; i++) {
                if (at[i] < 0) {
                    continue;
                }
                places[held++] = at[i];
                int j = picks++;
                for (; j > 0 && sum[idx[dots[order[j - 1]]] & 15] < sum[idx[dots[i]] & 15]; j--) {
                    order[j] = order[j - 1];
                }
                order[j] = i;
            }
            for (int p = 0; p < picks; p++) {
                int i = order[p], best = 0, nearest = 0;
                for (int j = 0; j < held; j++) {
                    int dy = places[j] / w - ay[i], dx = places[j] % w - ax[i];
                    if (!j || dy * dy + dx * dx < nearest) {
                        best = j;
                        nearest = dy * dy + dx * dx;
                    }
                }
                out[places[best]] = idx[dots[i]];
                memmove(places + best, places + best + 1, (--held - best) * sizeof(places[0]));
            }
        }
    }
}
