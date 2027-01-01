"""python mapdraw.py: draws the old sea chart of the shot "map" into cache/map_color.png, map_height.png and map_mesh.npy (system Python, about 40 s).
Our own drawing; the places of the tears, holes, lines and signs are measured in the game (solve/map_track.py).
Unit: one pixel of the 320x240 frame at 4.6 s, u right, v down. Z texture pixels for each unit. `python mapdraw.py small` = a quick look."""
import os, sys
import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__)); CACHE = os.path.join(HERE, "cache")
U0, V0, U1, V1 = -80, -80, 415, 290
Z = 4 if "small" in sys.argv else 12
W, H = (U1 - U0) * Z, (V1 - V0) * Z
rng = np.random.default_rng(1797)
C = np.array([164.0, 130.0])                                             # the medallion

TEAR = [(-10, -8), (-4, -6), (3, -2), (13, -5), (14, 2), (12.5, 9), (17, 8), (23, 0), (28, -5), (35, -5), (38, -13), (47, -15), (56, -20), (73, -14), (72, -20), (90, -23), (94, -20), (97, -12), (100, -14), (99, -23),
        (112, -23), (118, -18), (133, -16), (155, -19), (175, -21), (190, -25), (198, -25), (203, -22), (200, -17), (205, -7), (207, -2), (202, -1), (198, -5), (192, -5), (188, -8), (187, -1), (183, 1), (189, 5), (188, 14), (191, 18),
        (187, 22), (192, 27), (193, 40), (190, 50), (192, 53), (196, 50), (197, 58), (202, 56), (205, 61), (210, 60), (218, 56), (226, 62), (231, 66), (238, 61), (248, 59), (250, 66), (253, 68), (253, 76), (262, 82), (266, 76), (275, 70),
        (285, 64), (296, 61), (305, 64), (310, 74), (318, 73), (326, 66), (332, 58), (340, 50), (352, 54), (360, 46), (372, 52), (385, 44), (400, 50), (420, 46)]
PAPER = [(-90, -9), (-72, 1), (-58, -10), (-44, -5), (-30, -14), (-20, -11)] + TEAR + [(420, 300), (-90, 300)]
HOLES = [[(76, 23), (80, 22), (84, 21.5), (91, 22), (97, 28), (99.5, 36), (98, 37), (94, 34.5), (88, 35), (86, 35), (85, 32), (83, 31), (83, 29), (81.5, 25)],
         [(78.5, 41), (80, 40), (82, 40.5), (85, 42), (88, 43.5), (90, 46), (86, 49.5), (83, 47), (79, 44)],
         [(42, 99), (46, 98), (49, 103), (53, 110), (55, 115), (50, 117), (46, 118), (35, 117), (33, 112), (36, 103)],
         [(275, 108), (283, 107), (290, 108), (303, 108), (308, 114), (303, 122), (300, 132), (297, 143), (292, 147), (283, 145), (272, 143), (266, 137), (270, 126), (275, 118), (272, 112)],
         [(291, 193), (300, 196), (302, 200), (297, 207), (293, 209), (288, 205), (284, 202), (286, 198)]]
FLAPS = [[(87, 36), (94, 35.5), (99, 38), (100, 45), (96, 48), (91, 45), (88, 42)], [(83, 56), (87, 54), (90, 57), (88, 61), (84, 60)], [(192, -6), (199, -6), (206, -2), (200, -16), (194, -15), (190, -10)]]
LAND = [[(-90, -30), (56, -30), (54, 0), (56, 8), (52, 14), (45, 20), (35, 20), (32, 28), (30, 45), (28, 58), (16, 64), (10, 75), (8, 90), (10, 110), (14, 120), (16, 140), (13, 160), (10, 175), (13, 189), (4, 194), (-10, 191), (-30, 199), (-55, 193), (-90, 204)],
        [(203, 40), (252, 40), (251, 83), (244, 82), (236, 77), (226, 70), (214, 66), (205, 62)],
        [(420, 30), (262, 30), (256, 90), (262, 96), (270, 100), (266, 106), (266, 112), (300, 120), (296, 146), (298, 165), (302, 175), (301, 192), (306, 200), (320, 206), (334, 214), (352, 208), (380, 219), (420, 212)]]


def smooth(a, b, x):
    x = np.clip((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x)


def noise(size, seed, stretch=(1, 1)):
    """smooth random field, size in units, deviation 1"""
    r = np.random.default_rng(seed); g = r.standard_normal((int((V1 - V0) / size / stretch[1]) + 4, int((U1 - U0) / size / stretch[0]) + 4)).astype(np.float32)
    f = cv2.resize(g, (W, H), interpolation=cv2.INTER_CUBIC) if g.size < W * H else cv2.resize(g, (W, H), interpolation=cv2.INTER_AREA); return f / f.std()


def fbm(seed, size, n, rough=.55):
    return sum(rough ** i * noise(size / 2 ** i, seed + i) for i in range(n)) / sum(rough ** (2 * i) for i in range(n)) ** .5


def rough(poly, amp, seed, step=.12):
    """a torn line: the polygon with random steps of all sizes"""
    p = np.array(poly + poly[:1], float); s = np.r_[0, np.cumsum(np.hypot(*np.diff(p, axis=0).T))]; q = np.arange(0, s[-1], step); r = np.random.default_rng(seed)
    out = np.stack([np.interp(q, s, p[:, i]) for i in (0, 1)], 1); size = 6.0
    while size > .25:
        k = np.arange(0, s[-1] + size, size); out += amp * (size / 6) ** .8 * np.stack([np.interp(q, k, r.standard_normal(len(k))) for _ in (0, 1)], 1); size /= 2
    return out


def px(p):
    return np.round((np.asarray(p, float) - (U0, V0)) * Z * 16).astype(np.int32)


def fill(img, poly, v=255):
    cv2.fillPoly(img, [px(poly)], v, cv2.LINE_AA, 4)


def line(img, p, w, v=255, wob=.05):
    """an ink line with a slightly uneven hand"""
    p = np.array(p, float); s = np.r_[0, np.cumsum(np.hypot(*np.diff(p, axis=0).T))]
    if s[-1] < 1e-6: return
    q = np.linspace(0, s[-1], max(int(s[-1] / 3), 1) + 1); q = np.unique(np.r_[q, s]); p = np.stack([np.interp(q, s, p[:, i]) for i in (0, 1)], 1) + rng.normal(0, wob, (len(q), 2))
    cv2.polylines(img, [px(p)], False, v, max(int(round(w * Z)), 1), cv2.LINE_AA, 4)


def pen(img, p, nib=1.5, ang=35, v=255):
    """a broad pen: thick and thin strokes"""
    p = np.array(p, float); t = np.linspace(0, len(p) - 1, 60 * (len(p) - 1)); k = np.arange(len(p))
    q = np.stack([np.interp(t, k, p[:, i]) for i in (0, 1)], 1)
    for i in (0, 1): q[:, i] = np.convolve(np.pad(q[:, i], 12, "edge"), np.hanning(27)[1:-1] / np.hanning(27).sum(), "valid")
    d = np.array([np.cos(np.radians(ang)), -np.sin(np.radians(ang))]) * nib / 2; e = np.array([d[1], -d[0]]) * .16
    for a, b in zip(q[:-1], q[1:]):
        cv2.fillConvexPoly(img, cv2.convexHull(px([a + d + e, a - d + e, a - d - e, a + d - e, b + d + e, b - d + e, b - d - e, b + d - e])), v, cv2.LINE_AA, 4)


def arc(cx, cy, rx, ry, a0, a1, n=9):
    a = np.radians(np.linspace(a0, a1, n)); return [(cx + rx * np.cos(x), cy + ry * np.sin(x)) for x in a]


# round letters of the old charts in a box 1 wide, 1 high, v down
LETTERS = {
    "M": [[(.08, 1), (.0, .55), (.12, .12), (.34, .05), (.46, .3), (.46, .95)], [(.46, .3), (.60, .05), (.82, .10), (.95, .5), (.88, .95), (1.02, 1.02)]],
    "A": [[(.05, 1.02), (.2, .9), (.52, .02)], [(.50, .0), (.86, .92), (1.0, .98)], [(.24, .62), (.72, .62)], [(.30, .02), (.62, .02)]],
    "R": [[(.18, .02), (.18, .98)], [(.0, .06), (.3, .0), (.72, .08), (.70, .42), (.24, .50)], [(.38, .5), (.74, .92), (1.0, 1.0)]],
    "E": [arc(.56, .5, .46, .5, -50, -310), [(.14, .5), (.80, .5)]], "C": [arc(.56, .5, .46, .5, -48, -312)], "O": [arc(.5, .5, .46, .5, -90, 90), arc(.5, .5, .46, .5, 270, 90)],
    "N": [[(.10, .0), (.14, .5), (.10, 1.0)], [(.12, .22), (.42, .0), (.80, .16), (.84, .6), (.72, .98), (.95, 1.03)]], "U": [[(.06, .02), (.12, .6), (.34, .98), (.66, .90), (.82, .5)], [(.80, .0), (.84, .6), (.84, .94), (1.0, 1.0)]]}
_fonts = {}


def small_text(img, s, x, y, size, turn=0, v=255):
    """names in a chancery hand, mirrored as the whole chart is seen in the game"""
    n = max(int(size * Z), 5)
    f = _fonts.setdefault(n, ImageFont.truetype("C:/Windows/Fonts/MTCORSVA.TTF", n)); b = f.getbbox(s); im = Image.new("L", (b[2] + 8, b[3] + 8)); ImageDraw.Draw(im).text((4, 4), s, font=f, fill=v)
    im = im.transpose(Image.FLIP_LEFT_RIGHT).rotate(turn, expand=True, resample=Image.BICUBIC); a = np.array(im); X, Y = int((x - U0) * Z), int((y - V0) * Z)
    if X < 0 or Y < 0 or X + a.shape[1] >= W or Y + a.shape[0] >= H: return
    c = img[Y:Y + a.shape[0], X:X + a.shape[1]]; np.maximum(c, a, out=c)


NAMES = "Valachia Tergoviste Danubius Cronstadt Bistrita Hermannstadt Poienari Severin Giurgiu Braila Kilia Moncastro Varna Mesembria Sozopoli Constantia Caliacra Lycostomo Vicina Snagov Targsor Cotnari Suceava Hotin Soroca Orhei Tighina Caffa Soldaia Cembalo Tana Matrega Trapezus Sinope Samastro Heraclea".split()


def rose(ink, cx, cy, R, seed):
    for r, w in ((R, .5), (R * .92, .25), (R * .60, .3)): line(ink, arc(cx, cy, r, r, 0, 360, 73), w, 230, .02)
    for k in range(32):
        a = np.radians(k * 11.25); d = np.array([np.cos(a), np.sin(a)]); n = np.array([-d[1], d[0]]); c = np.array([cx, cy])
        fill(ink, [c + d * R * .90, c + d * R * .62 + n * R * .055, c + d * R * .62 - n * R * .055], 220 if k % 2 else 120)
    for k in range(8):
        a = np.radians(k * 45); d = np.array([np.cos(a), np.sin(a)]); n = np.array([-d[1], d[0]]); c = np.array([cx, cy]); L = R * (.58 if k % 2 == 0 else .4)
        fill(ink, [c, c + (d + n) * R * .09, c + d * L], 235); line(ink, [c, c + (d - n) * R * .09, c + d * L], .2, 200, .01)


def medallion(ink, wash):
    """sun ring with a ship, like the badge of the chart; radius 31 with the rays"""
    c = C; P = lambda x, y: (c[0] + x, c[1] + y)
    fill(wash, arc(*c, 23, 23, 0, 360, 90), 150); fill(wash, arc(*c, 15.6, 15.6, 0, 360, 90), 215)
    for k in range(48):                                                    # rays: long, short, and a fine line between
        a = np.radians(k * 7.5 + 3.75); d = np.array([np.cos(a), np.sin(a)]); n = np.array([-d[1], d[0]]); L = (31.5, 26.5, 28.5, 26.5)[k % 4]; w = (1.25, .75, 1.0, .75)[k % 4]
        fill(ink, [c + d * 22.6 + n * w, c + d * 22.6, c + d * L], 245); line(ink, [c + d * 22.6 - n * w, c + d * L], .28, 230, .02)
        for q in (.3, .6): line(ink, [c + d * 22.8 - n * w * q, c + d * (22.8 + (L - 22.8) * (1 - q)) - n * w * q * .4], .12, 180, .01)
    for r, w in ((22.6, .75), (21.4, .3), (16.9, .3), (15.6, 1.0), (14.6, .25)): line(ink, arc(*c, r, r, 0, 360, 120), w, 250, .03)
    for k in range(24):                                                    # bright leaves on a hatched ring
        a = np.radians(k * 15); d = np.array([np.cos(a), np.sin(a)]); n = np.array([-d[1], d[0]])
        leaf = [c + d * 17.3, c + d * 19 + n * 1.35, c + d * 21, c + d * 19 - n * 1.35]; fill(wash, leaf, 0); line(ink, leaf + leaf[:1], .3, 235, .02); line(ink, [c + d * 17.5, c + d * 20.6], .16, 190, .01)
        for q in np.linspace(-.105, .105, 9):
            if abs(q) > .055: e = np.array([np.cos(a + q + .13), np.sin(a + q + .13)]); line(ink, [c + e * 17.1, c + e * 21.2], .2, 215, .01)
    disc = np.zeros((H, W), np.uint8); fill(disc, arc(*c, 14.4, 14.4, 0, 360, 90)); pic = np.zeros((H, W), np.uint8)
    for i, y in enumerate(np.arange(-14, 4, .62)):                          # sky: long hatches, darker at the top and at the left
        x = np.linspace(-14, 14, 60); w = .10 + .22 * np.clip((-y / 14) * .7 + .25 * np.sin(i * .9 + x.mean()) + .3, 0, 1); line(pic, np.stack([c[0] + x, c[1] + y + .25 * np.sin(x * .5 + i)], 1), w, 190, .02)
    for y in np.arange(4.2, 15, .8):                                       # sea
        x = np.linspace(-14, 14, 90); line(pic, np.stack([c[0] + x, c[1] + y + .42 * np.sin(x * (1.5 - y * .05) + y * 2.1)], 1), .34, 225, .02)
    ship = np.zeros((H, W), np.uint8); hull = [(-10.5, 1.0), (-9.4, 1.4), (-8.2, 3.2), (5.2, 3.4), (7.2, .2), (10.2, -1.6), (9.4, 3.2), (7.4, 6.4), (3, 7.6), (-5.5, 7.4), (-8.6, 5.4)]
    sails = [[(-8.6, -5.8), (-4.2, -6.4), (-3.6, -1.6), (-9.2, -1.0)], [(-3.6, -7.0), (2.6, -7.4), (3.4, -.6), (-4.0, -.2)], [(-2.6, -11.2), (1.8, -11.4), (2.4, -7.9), (-3.2, -7.6)], [(4.2, -8.6), (7.6, -4.2), (7.0, -1.0), (4.6, -1.8)], [(-8.2, -8.8), (-4.8, -9.2), (-4.4, -6.9), (-8.6, -6.4)]]
    for s in sails + [hull]: fill(ship, [P(*q) for q in s])
    pic[ship > 0] = 0
    for s in sails:
        s = np.array(s); line(pic, [P(*q) for q in s] + [P(*s[0])], .34, 250, .03)
        for u in np.linspace(.12, .45, 5): line(pic, [P(*(s[0] + (s[1] - s[0]) * u)), P(*(s[3] + (s[2] - s[3]) * u))], .16, 190, .02)
    line(pic, [P(*q) for q in hull] + [P(*hull[0])], .42, 250, .03)
    for u in np.linspace(0, 1, 9): line(pic, [P(-8.6 + u, 3.3 + 4 * u), P(8.0 - 3 * u, 3.4 + 4 * u)], .30, 235, .03)
    for x, a, b in ((-6.4, -10.5, 2.4), (-.6, -13, 3), (4.4, -10.4, 1)): line(pic, [P(x, a), P(x, b)], .42, 250, .02); fill(pic, [P(x, a), P(x + 2.8, a + .5), P(x, a + 1.3)], 250)
    line(pic, [P(-9.5, 1.4), P(-13.6, -1.6)], .36, 250)
    for q in ((-6.4, -10), (-.6, -12.5), (4.4, -10)): line(pic, [P(*q), P(-9.6, 1.2)], .1, 200, .01); line(pic, [P(*q), P(8.6, 0)], .1, 200, .01)
    np.maximum(ink, np.where(disc > 0, pic, 0).astype(np.uint8), out=ink); wash[(ship > 0) & (disc > 0)] = 60


def signs(ink, wash):
    """squares, shields, small towns, a mountain with a castle, a sea serpent"""
    def square(u, v, s, kind):
        q = lambda a, b, c, d: [(u + a * s, v + b * s), (u + c * s, v + b * s), (u + c * s, v + d * s), (u + a * s, v + d * s)]
        fill(wash, q(-.5, -.5, .5, .5), 130); line(ink, q(-.5, -.5, .5, .5) + q(-.5, -.5, .5, .5)[:1], .35, 230)
        if kind == 0: fill(ink, q(-.5, -.5, 0, 0), 240); fill(ink, q(0, 0, .5, .5), 240)
        elif kind == 1: fill(ink, q(-.42, -.42, .42, .42), 235); fill(ink, q(-.14, -.4, .14, .4), 60); fill(ink, q(-.4, -.14, .4, .14), 60)
        else:
            for k in np.linspace(-.4, .4, 7): line(ink, [(u + k * s, v - .5 * s), (u + k * s, v + .5 * s)], .22, 200)
    for u, v, s, k in ((51, 52, 7.5, 0), (34, 82, 7.5, 2), (40, 123, 8, 0), (20, 174, 5.5, 1), (43, 184, 7, 0), (41, 165, 7, 0), (70, 176, 7.5, 2), (118, 36, 7, 2), (169, 52, 6, 0), (187, 84, 6, 0), (238, 115, 7.5, 0), (246, 142, 7.5, 2), (180, 213, 7, 1), (99, 210, 7, 2),
                       (105, 234, 6.5, 1), (170, 235, 6.5, 1), (219, 232, 6.5, 1), (66, 235, 7, 2), (127, 235, 6, 0), (164, -12, 7.5, 0), (112, 10, 5, 2), (62, -8, 5, 2), (87, 9, 7, 2), (-28, 226, 7, 0), (-52, 240, 6.5, 1), (352, 238, 7, 0), (384, 228, 6.5, 1), (288, 235, 6, 2)):
        square(u, v, s, k)

    def town(u, v, k):
        line(ink, [(u - 3 * k, v), (u + 3 * k, v)], .3, 220)
        for x, h, w in ((-2, 3, .9), (0, 5, 1.1), (1.9, 3.6, .8)):
            b = [(u + (x - w) * k, v), (u + (x - w) * k, v - h * k), (u + x * k, v - (h + 2.2) * k), (u + (x + w) * k, v - h * k), (u + (x + w) * k, v)]; line(ink, b, .3, 235); fill(ink, [b[1], b[2], b[3]], 220); line(ink, [(u + (x + .4) * k, v), (u + (x + .4) * k, v - h * k)], .5 * k, 190)
    for u, v, k in ((42, 34, 1.5), (90, -3, .9), (112, 2, .8), (125, -6, 1.0), (84, 3, .7), (126, 20, .8), (10, 238, 1.0), (85, 232, .7), (-40, 60, 1.6), (-20, 120, 1.4), (-60, 150, 1.5), (0, 30, 1.2), (330, 120, 1.5), (372, 150, 1.6), (345, 185, 1.2), (395, 100, 1.3), (300, 90, 1.1)): town(u, v, k)
    base = np.array([140.0, 36.0])                                          # the mountain and the castle
    for i in range(9):
        w = 9.5 - .9 * i; y = -4.4 * i; ridge = [base + (x, y - 3.2 * np.exp(-((x / w) ** 2) * 2.5) + .8 * np.sin(x * 1.7 + i)) for x in np.linspace(-w, w, 15)]; line(ink, ridge, .35, 225, .12)
        for j, q in enumerate(ridge):
            if j > 5: line(ink, [q, q + np.array([1.0, 3.0 + rng.uniform(0, 1.6)])], .24, 205, .05)
    for x, h, w in ((-3.0, 7, .9), (-1.0, 11, 1.0), (1.4, 14, 1.1), (3.4, 8, .8)):
        q = base + (x, -36.5); fill(ink, [q + (-w, 0), q + (-w, -h * .62), q + (0, -h), q + (w, -h * .62), q + (w, 0)], 245)
    fill(ink, [base + (-4.2, -34.5), base + (-4.2, -39), base + (4.4, -39), base + (4.6, -34.5)], 240)
    s = np.linspace(0, 1, 90); body = np.stack([264 + 20 * s + 4.5 * np.sin(s * 9), 199 - 44 * s + 3.4 * np.cos(s * 14)], 1); t = np.gradient(body, axis=0); t /= np.linalg.norm(t, axis=1)[:, None]; nn = np.stack([-t[:, 1], t[:, 0]], 1)
    w = (2.3 * np.sin(np.pi * np.clip(s * .93 + .05, 0, 1)) ** .6)[:, None]; line(ink, body + nn * w, .32, 235, .03); line(ink, body - nn * w, .42, 240, .03)
    for i in range(3, 88, 2): line(ink, [body[i] - nn[i] * w[i], body[i] + nn[i] * w[i] * .2 + t[i]], .2, 205, .03)
    for i in range(6, 84, 6): fill(ink, [body[i] + nn[i] * w[i], body[i] + nn[i] * (w[i] + 1.8) + t[i], body[i] + nn[i] * w[i] + t[i] * 2], 220)
    h = body[-1]; line(ink, [h, h + (-3.4, -3.6), h + (-6.6, -2.4), h + (-3.0, -.6), h + (-6.0, 1.2), h + (-1.0, 2.0)], .4, 240, .05); fill(ink, arc(h[0] - 2, h[1] - 2, .5, .5, 0, 360), 250)


def main():
    os.makedirs(CACHE, exist_ok=True)
    paper = np.zeros((H, W), np.uint8); fill(paper, rough(PAPER, .75, 3))
    for i, h in enumerate(HOLES):
        fill(paper, rough(h, .42, 20 + i), 0)
    land = np.zeros((H, W), np.uint8); coasts = [rough(p, .55, 40 + i) for i, p in enumerate(LAND)]
    for c in coasts: fill(land, c)
    ink, wash = np.zeros((H, W), np.uint8), np.zeros((H, W), np.uint8)
    # rhumb net: 16 roses on a ring round the medallion, each tied to the others
    N = [C + 98 * np.array([np.cos(a), np.sin(a)]) for a in np.radians(np.arange(16) * 22.5)]; net = np.zeros((H, W), np.uint8)
    for i in range(16):
        line(net, [C, C + (N[i] - C) * 3.6], .22, 200, .03)
        for j in range(i):
            if (i - j) % 16 in (3, 5, 7, 8, 9, 11, 13): d = N[i] - N[j]; line(net, [N[j] - d * 1.2, N[i] + d * 1.2], .20, 150 if (i + j) % 3 else 190, .03)
    d = np.zeros((H, W), np.uint8); fill(d, arc(*C, 31, 31, 0, 360, 60)); net[d > 0] = 0; ink = np.maximum(ink, net)
    for a, b in (((151, -40), (154.5, 97)), ((155, 163), (156.5, 300)), ((252, 60), (258, 300)), ((50, 222.5), (50, 300)), ((354, 222.5), (355, 300))):
        for o, w in ((0, .85), (.95, .28)): line(ink, [np.add(a, (o, 0)), np.add(b, (o, 0))], w, 235, .06)
    for o, w in ((0, .9), (1.6, .3)): line(ink, [(-90, 222.6 + o), (420, 222.2 + o)], w, 240, .06)
    for i, u in enumerate(np.arange(-90, 420, 3.2)):
        if i % 2: line(ink, [(u, 223.4), (u + 3.2, 223.4)], 1.1, 225, .02)
    # coasts: a double line, fine water lines, names at right angles
    for k, c in enumerate(coasts):
        line(ink, c[::3], .55, 240, .02); m = len(c); t = np.roll(c, -8, 0) - np.roll(c, 8, 0); t /= np.linalg.norm(t, axis=1)[:, None] + 1e-9; nn = np.stack([t[:, 1], -t[:, 0]], 1)
        cen = land[np.clip(((c + nn * 1.5)[:, 1] - V0) * Z, 0, H - 1).astype(int), np.clip(((c + nn * 1.5)[:, 0] - U0) * Z, 0, W - 1).astype(int)] > 0; nn[cen] *= -1
        for i in range(0, m, 7): L = 1.6 + 1.5 * abs(np.sin(i * .013)) + rng.uniform(0, .7); line(ink, [c[i], c[i] + np.array([np.sign(nn[i, 0] or 1) * L, 0]) if abs(nn[i, 0]) > .35 else c[i] + nn[i] * L], .16, 185, .02)
    edge = np.array([(191, 4), (188, 14), (191, 24), (192, 40), (190, 50), (197, 60), (205, 65), (226, 71), (244, 82)], float); q = np.linspace(0, len(edge) - 1, 60)      # the lost coast at the tear: names only
    for i, u in enumerate(q):
        x, y = (np.interp(u, range(len(edge)), edge[:, k]) for k in (0, 1)); L = rng.uniform(3, 8)
        for j in range(2): line(ink, [(x - rng.uniform(0, 1.5), y + j * .5), (x - L, y + j * .5 + rng.uniform(-.3, .3))], .15, 185, .03)
        if i % 3 == 0: small_text(ink, NAMES[i % len(NAMES)].lower(), x - 8 - len(NAMES[i % len(NAMES)]) * .9, y - 1.4, 2.7, v=225)
    for i in range(150):
        k = i % 2; c = coasts[0 if k else 2]; p = c[rng.integers(len(c))]
        if -78 < p[0] < 405 and -5 < p[1] < 280: small_text(ink, NAMES[rng.integers(len(NAMES))].lower(), p[0] + (-11 if k else 2), p[1] - 1.3, 2.8, v=215)
    for u, v, n in ((86, 196, 5), (194, 197, 6), (27, 60, 11), (308, 205, 9), (172, 200, 3), (252, 188, 6), (126, 4, 6), (178, 66, 5), (78, 202, 3), (-20, 205, 5), (330, 232, 5)):  # columns of notes
        for j in range(n): small_text(ink, NAMES[rng.integers(len(NAMES))][:rng.integers(4, 9)], u, v + j * 2.7, 3.0, v=220)
    for i in range(26): small_text(ink, NAMES[i % len(NAMES)].upper() if i % 5 == 0 else NAMES[i % len(NAMES)], *((rng.uniform(-75, 0), rng.uniform(5, 180)) if i % 2 else (rng.uniform(312, 385), rng.uniform(75, 198))), 5.2 if i % 5 else 6.5, rng.uniform(-12, 12), 235)
    x = 250.5                                                               # MARE OCEANUM, mirrored: from the right to the left
    for ch in "MARE OCEANUM":
        if ch == " ": x -= 3.5; continue
        w = {"M": 13.5, "O": 11.5, "N": 11.5, "U": 11.5}.get(ch, 10.5)
        for s in LETTERS[ch]: pen(ink, [(x - a * w, 181 + b * 10.6) for a, b in s], 1.7, 145)
        x -= w + 2.6
    signs(ink, wash); medallion(ink, wash)
    for cx, cy, R in ((36, 262, 14), (295, 259, 14), (-46, 268, 12), (386, 262, 12)): rose(ink, cx, cy, R, 1)

    # ---- pigments (linear light), from below: paper, stains, land colour, wash, ink, scorch
    big, mid, fine = fbm(100, 60, 5), fbm(110, 12, 5), fbm(120, 1.6, 4); fib = noise(.22, 130, (9, 1)) + noise(.22, 131, (1, 9)) + .8 * noise(.35, 132, (4, 2)); weave = np.sin(np.arange(W) / Z * 2 * np.pi / 1.15)[None, :] + np.sin(np.arange(H) / Z * 2 * np.pi / 1.15)[:, None]
    I = lambda a: (cv2.GaussianBlur(a, (0, 0), max(Z * .05, .5)).astype(np.float32) / 255)
    col = np.float32((.72, .545, .39))[None, None] * np.exp(.10 * big + .05 * mid + .035 * fine + .022 * fib + .018 * weave)[..., None]
    age = smooth(.5, 2.3, big + .6 * mid)[..., None]; col = col * (1 - age * .45 * np.float32((.35, .62, .85)))
    spot = smooth(2.2, 3.2, fbm(140, 3.5, 3) + .3 * mid)[..., None]; col = col * (1 - spot * .5 * np.float32((.45, .7, .9)))
    L = I(land); tone = fbm(150, 9, 6, .72); leaf = fbm(160, 1.5, 3, .8); lc = np.float32((.15, .082, .032))[None, None] * np.exp(.42 * tone + .38 * leaf)[..., None]; gold = smooth(.6, 1.9, tone + .5 * leaf)[..., None]; lc = lc * (1 - gold) + np.float32((.36, .21, .085)) * gold
    col = col * (1 - .93 * L[..., None]) + lc * .93 * L[..., None]
    w_ = I(wash)[..., None] * .80; col = col * (1 - w_) + np.float32((.24, .125, .05)) * w_
    worn = np.clip(1.12 + .16 * fine + .12 * mid - .08 * fib, .35, 1.3); k = np.clip(I(ink) * worn, 0, 1)[..., None] * .96; col = col * (1 - k) + np.float32((.050, .021, .009)) * k
    dist = cv2.distanceTransform(paper, cv2.DIST_L2, 5) / Z; warp = dist * np.exp(.5 * mid)                              # scorch along the tears, light torn fibres at the very edge
    burn = (np.exp(-warp / 2.6) * .85)[..., None]; col = col * (1 - burn * np.float32((.62, .80, .92)))
    rim = (smooth(.75, .15, dist * np.exp(.35 * fine)) * (smooth(-.4, .9, mid)))[..., None]; col = col * (1 - rim * .8) + np.float32((.62, .46, .30)) * rim * .8
    flap = np.zeros((H, W), np.uint8)
    for i, f in enumerate(FLAPS): fill(flap, rough(f, .35, 70 + i))
    fl = I(flap)[..., None]; shade = cv2.GaussianBlur(np.roll(flap, (int(1.2 * Z), int(-1.0 * Z)), (0, 1)), (0, 0), .8 * Z).astype(np.float32)[..., None] / 255
    col = col * (1 - .6 * shade * (1 - fl)); col = col * (1 - .85 * fl) + np.float32((.36, .215, .10)) * np.exp(.2 * mid + .1 * fine)[..., None] * .85 * fl
    srgb = np.where(col <= .0031308, col * 12.92, 1.055 * np.clip(col, 0, 1) ** (1 / 2.4) - .055); srgb = np.clip(srgb * 255 + rng.uniform(-.5, .5, srgb.shape), 0, 255).astype(np.uint8)
    cv2.imwrite(os.path.join(CACHE, "map_color.png"), np.dstack([srgb[:, :, ::-1], paper]), [cv2.IMWRITE_PNG_COMPRESSION, 1])
    # ---- relief: fine grain for the bump, big waves and curled edges for the mesh (units)
    crease = sum(np.exp(-np.abs((np.arange(W) / Z + U0) - u - 2 * big * .3) / .5) for u in (58, 205, 330)) + sum(np.exp(-np.abs((np.arange(H) / Z + V0)[:, None] - v - .6 * big) / .5) for v in (68, 166))
    h = .5 + .055 * fib + .03 * fine + .05 * mid + .02 * weave - .10 * crease * (.6 + .4 * np.tanh(mid)) - .05 * I(ink) - .10 * L * leaf + .10 * fl[..., 0]
    cv2.imwrite(os.path.join(CACHE, "map_height.png"), np.clip(h * 65535, 0, 65535).astype(np.uint16), [cv2.IMWRITE_PNG_COMPRESSION, 1])
    n = ((U1 - U0) * 2 + 1, (V1 - V0) * 2 + 1); curl = np.exp(-dist / 5.5) * np.where(paper > 0, 1, 1.0)
    m = 1.6 * fbm(200, 110, 2) + .22 * fbm(210, 18, 2) + 4.2 * curl * (.75 + .6 * np.tanh(noise(18, 220))) - .5 * crease; np.save(os.path.join(CACHE, "map_mesh.npy"), cv2.resize(m.astype(np.float32), n, interpolation=cv2.INTER_AREA).astype(np.float32))
    v = srgb.copy(); v[paper < 128] = (30, 45, 60); s = 1980 / W; cv2.imwrite(os.path.join(HERE, "tmp", "x", "map_draw.jpg"), cv2.resize(v, None, fx=s, fy=s, interpolation=cv2.INTER_AREA)[:, :, ::-1])
    print("map", W, H)


if __name__ == "__main__":
    main()
