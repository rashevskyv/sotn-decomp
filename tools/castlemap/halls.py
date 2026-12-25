"""The corridors beside a save room: the arcade, its broken lattice and the wall behind it (research make_halls.py,
without the teleport tunnels). Our own art, made from the game's arch object and one set of bricks.

Each picture is the room made wider by EXT px on both sides, 256 px high, drawn over the room: the places that stay as
they are in the room are transparent. back = behind the hero; shut = the same for a side without a door; front = over him.

The arcade in front of the hero has 16 stone shades, so it is put together by shade:
  - cornice and ledge: straight mouldings, so one column drawn out sideways;
  - lattice: a pattern of 16x16 px, kept in step with the lattice of the room;
  - a pillar every BAY px (a multiple of 16), with its brackets on both sides and a pair of scrolls above.
Volume and age (function age() and the arrays D) are a change of shade, so the colours stay the colours of the game.
The random numbers have fixed seeds: the pictures are the same on every run.
"""
import numpy as np

EXT, BAY = 320, 80
RAMP = np.array([[0, 0, 0], [16, 16, 8], [33, 33, 16], [49, 49, 33], [66, 66, 49], [82, 82, 66], [99, 99, 82], [115, 115, 99],
                 [132, 132, 115], [148, 148, 132], [165, 165, 148], [181, 181, 165], [198, 198, 181], [214, 214, 198], [231, 231, 214], [255, 255, 231]])


def shades(im):
    """RGBA picture -> shade 0..15 of each pixel, -1 where it is empty."""
    d = np.abs(im[..., None, :3].astype(int) - RAMP).sum(3)
    return np.where(im[..., 3] > 0, d.argmin(2), -1)


def noise(rng, h, w, a, b):
    """-1, 0 or 1: soft spots of about a x b px"""
    n = rng.random((h + 2 * a, w + 2 * b))
    for _ in range(2):  # twice, or the spots have straight edges
        n = n.cumsum(0).cumsum(1)
        n = n[a:, b:] - n[:-a, b:] - n[a:, :-b] + n[:-a, :-b]
    return (n > np.quantile(n, .8)).astype(int) - (n < np.quantile(n, .2))


def crack(C, rng, x, y, n, a):
    """Marks a broken line of n px that starts at x, y; a: where it goes, in radians from straight down. It has branches."""
    while n > 0:
        b = a + rng.uniform(-.8, .8)
        for _ in range(rng.integers(2, 7)):
            x, y, n = x + np.sin(b), y + np.cos(b), n - 1
            if not (0 <= y < C.shape[0] - 1 and 0 <= x < C.shape[1] - 1):
                return
            C[round(y), round(x)] = True
        if n > 5 and rng.random() < .3:
            crack(C, rng, x, y, n // 2, b + rng.choice([-1., 1.]))


def chip(A, rng, x, y, w, h, to, v=7):
    """A piece broken out of the straight edge y, w px along it and h px deep; to: 1 when the stone lies below, -1 above.
    A: the shades of the broken places; v: the shade inside. The light comes from the left and above."""
    d = h * np.sin(np.pi * (np.arange(w) + .5) / w) ** .6 + rng.uniform(-1.2, 1.2, w)
    d = np.r_[0, np.clip(np.round(d), 1, h).astype(int), 0]
    for i in range(1, w + 1):
        for j in range(d[i]):
            end = j == d[i] - 1
            A[y + to * j, x + i] = v + 4 if (end and to > 0) or d[i + 1] <= j else 2 if end or d[i - 1] <= j else v - rng.integers(0, 3)


KINDS = ["slip", "bite", "holes", "rest", "flap", "nick", "bent", "torn"]  # see torn()


def arcade(f, seed, kinds):
    """f: shades of the arch object, 256x256. kinds: how the lattice of each opening is broken, the opening beside the room first.
    Returns the shades of columns -EXT..31, the left side."""
    W, X = EXT + 32, np.arange(-EXT, 32)
    out = np.full((256, W), -1)
    lat = np.full((16, 16), -1)  # one 16x16 piece of the lattice, whole and at full light
    lat[:, :13], lat[:, 13:] = f[128:144, 16:29], f[128:144, 13:16]
    rng = np.random.default_rng(seed)
    for k in range(1, EXT // BAY + 2):  # the opening between two pillars: columns 43..101 of its bay
        for y0, y1 in ((113, 160), (177, 256)):
            x0 = EXT + 43 - k * BAY
            out[y0:y1, max(x0, 0):x0 + 59] = torn(rng, lat, y0, y1, x0 - EXT, 59, kinds[2 * k - 2 + (y0 > 113)])[:, max(-x0, 0):]
    for y in [*range(34, 107), *range(160, 170)]:
        out[y] = f[y, 31]
    for y in [*range(107, 113), *range(170, 177)]:
        out[y] = f[y, 23]
    # the plain stone between the scrolls: dark at the top, as over the arch
    top = [1, 1, 2, 2, 3, 4, 4, 5, 6, 7, 7, 8]
    spots = 8 + noise(rng, 46, W, 5, 9)
    for y in range(34, 80):
        out[y] = top[y - 34] if y < 46 else spots[y - 34]
    # the sunk panels between the scrolls, light from the left and above
    for y in range(47, 76):
        for x in range(26):
            v = 4 if y == 47 or x == 0 else 12 if y == 75 or x == 25 else 5 if y == 48 or x == 1 else 10 if y == 74 or x == 24 else None
            at = EXT + 65 + x - BAY * np.arange(1, EXT // BAY + 1)
            out[y, at] = out[y, at] - (2 if y < 52 else 1) if v is None else v
    # the cornice: far back between the pillars, a block over each pillar; the block ends as the cornice of the room does
    P = (X - 38 + BAY // 2) % BAY - BAY // 2 + 38  # the column of the room at the same place of its bay
    for y in range(80, 107):
        end = np.flatnonzero(f[y, 40:56] >= 0).max() + 40 if y < 106 else 46
        block = (P <= end) & (P >= 75 - end)
        far = np.maximum(f[y, 31] - 3, 2) - np.select([P == 74 - end, (P > end) & (P <= end + 3), (P > end) & (P <= end + 4 + (y - 80) // 4)], [3, 5, 3], 0)
        b = f[y, np.clip(np.where(P < 38, 75 - P, P), 0, end)]
        less = 2 * (b < 13) + np.select([P == 75 - end, P < 35, P < 41, P < end - 2], [2, 1, 2, 3], 5)
        less[X > 20] = np.where(P == 75 - end, 3, 0)[X > 20]  # the block beside the room: its other half is the room's own
        out[y] = np.where(block, b - less, far).clip(1)
    for y in [*range(107, 113), *range(160, 177)]:  # the shadow of the cornice and of the pillar on what lies behind
        out[y] = (out[y] - (2 if y < 111 else 0) - np.select([(P > 42) & (P < 47), (P > 42) & (P < 52), (P > 42) & (P < 57)], [4, 3, 1], 0)).clip(1)
    # the pillars: columns 22..42 of the room, then the brackets again, turned round; the scrolls in the same way
    pil = np.full((256, 32), -1)
    left = f[:, 22:43].copy()
    left[205:] = left[189 + np.arange(16, 67) % 16]  # the room's pillar goes dark downwards and ends at row 219; this one goes on, 16 rows are one stone
    left[160:170, :10] = -1  # the ledge goes on behind the pillar
    for y in [*range(113, 160), *range(177, 256)]:
        left[y, :7][left[y, :7] == lat[y % 16][np.arange(22, 29) % 16]] = -1  # lattice, not bracket
    pil[107:, :21] = left[107:]
    pil[107:, 21:] = pil[107:, 10::-1][:, :11]
    edge = [scroll_edge(f, y) for y in range(34, 80)]
    for k in range(1, EXT // BAY + 1):
        o = EXT - k * BAY  # column 0 of the room in this bay
        out[:, o + 22:o + 54][pil >= 0] = pil[pil >= 0]
        for y in range(34, 80):
            for x in range(edge[y - 34], 38):
                out[y, o + x] = out[y, o + 75 - x] = f[y, x]
    # the room's own first columns: the scroll and the pillar bracket stay
    for y in range(34, 80):
        out[y, EXT + edge[y - 34]:] = f[y, edge[y - 34]:32]
    for y in [*range(107, 160), *range(170, 256)]:
        out[y, EXT + 22:] = np.where(left[y, :10] >= 0, left[y, :10], out[y, EXT + 22:])
    solid = out >= 0
    D, A = age(rng, W)
    return np.where(solid, np.where(A >= 0, A, np.clip(out + D, 1, 15)), -1)


def torn(rng, lat, y0, y1, x0, w, kind):
    """The lattice of one opening, rows y0..y1, w px from column x0 of the room, broken in one of eight ways. It breaks as a real one does:
    bar after bar, from one crossing to the next, so no hole has a round or an even edge. Nothing lies in the middle of the opening.
    slip: it came off at one upper corner and hangs askew; bite: a big hole that starts at the frame; holes: some small ones; rest: only a
    ragged piece in one corner is left; flap: a torn piece hangs on one crossing; nick: single bars are gone; bent: the bars are pushed apart;
    torn: a hole under the upper edge."""
    h, S, see = y1 - y0, 48, min(y1 - y0, 47)  # see: the rows that the screen shows
    yy, xx = np.mgrid[y0:y1, x0:x0 + w].astype(float)
    side = rng.integers(0, 2)  # 0: the damage is on the left
    px = lambda a, b: x0 + w * ((1 - rng.uniform(a, b)) if side else rng.uniform(a, b))
    py = lambda a, b: y0 + see * rng.uniform(a, b)
    # all is a little out of true: pushed here and there, much more where something hit it
    bx, by, amp = px(.2, .4), py(.3, .7), .4 if kind == "bent" else 0
    push = 1.1 * np.sin(yy / 9 + rng.uniform(0, 6)) * np.sin(xx / 13 + rng.uniform(0, 6))
    hit = amp * np.exp(-((xx - bx) ** 2 + (yy - by) ** 2) / 130)
    U, V = xx + push - hit * (xx - bx), yy + push / 2 - hit * .7 * (yy - by)
    if kind == "slip":
        t, ax = rng.uniform(.12, .2) * (1 if side else -1), x0 + 2 if side else x0 + w - 2  # it still hangs on the other upper corner
        U, V = ax + (xx - ax) * np.cos(t) + (yy - y0) * np.sin(t), y0 + (yy - y0) * np.cos(t) - (xx - ax) * np.sin(t)
    u, v = np.round(U).astype(int), np.round(V).astype(int)
    m = lat[v % 16, u % 16]
    if kind == "slip":
        m = np.where(V < y0, -1, m)
    # bars down to the right: u - v = 13 + 16 a; down to the left: u + v = 13 + 16 b. A piece of a bar lies between two crossings
    a, b = (u - v - 13) // 16, (u + v - 13) // 16
    ta, tb = (u + v - 13) % 16, (u - v - 13) % 16
    a0, b0 = a.min() - 4, b.min() - 4
    at = lambda i, j: (13 + 8 * (i + a0 + j + b0), 8 * (j + b0 - i - a0))  # the place of a crossing
    inside = lambda x, y: x0 - 5 < x < x0 + w + 5 and y0 - 5 < y < y1 + 5
    knots = [(i, j) for i in range(1, S - 1) for j in range(1, S - 1) if inside(*at(i, j))]

    def grow(x, y, n):
        """n pieces of bars that hang together, from the crossing nearest to x, y on: [(0 or 1: the direction, i, j)]"""
        live, got = [min(knots, key=lambda q: np.hypot(at(*q)[0] - x, at(*q)[1] - y))], []
        for _ in range(40 * n):
            i, j = live[-1] if rng.random() < .45 else live[rng.integers(len(live))]
            bar, to = [((0, i, j), (i, j + 1)), ((0, i, j - 1), (i, j - 1)), ((1, i, j), (i + 1, j)), ((1, i - 1, j), (i - 1, j))][rng.integers(4)]
            if len(got) < n and bar not in got and to in knots:
                got.append(bar)
                live.append(to)
        return got
    lost = []
    if kind == "bite": lost += grow(px(0, .1), py(.3, .9), rng.integers(15, 21))
    if kind == "torn": lost += grow(px(.1, .4), py(0, .1), rng.integers(9, 13))
    if kind == "flap": lost += grow(bx, by, rng.integers(12, 16))
    if kind == "bent": lost += grow(bx, by, 4)
    if kind == "slip": lost += grow(px(0, .3), py(.7, 1), rng.integers(4, 8))
    if kind == "holes":
        lost += grow(px(.05, .3), py(.1, .4), rng.integers(5, 8)) + grow(px(.6, .95), py(.6, 1), rng.integers(3, 6))
    gone = np.zeros((2, S, S), bool)
    if kind == "rest":
        gone[:] = True
        for q in grow(px(.85, 1), py(.7, 1) if rng.random() < .5 else py(0, .2), 15) + grow(px(0, .1), py(0, .3), 3):
            gone[q] = False
    for q in lost:
        gone[q] = True
    if kind != "rest":
        for n in rng.permutation(len(knots))[:{"nick": 6}.get(kind, rng.integers(1, 4))]:  # single bars
            gone[(rng.integers(2), *knots[n])] = True
    held = np.zeros((S + 1, S + 1), bool)  # a crossing that still hangs on something
    held[:-1, :-1] |= ~gone[0] | ~gone[1]
    held[:-1, 1:] |= ~gone[0]
    held[1:, :-1] |= ~gone[1]
    stub = rng.integers(0, 8, (2, 2, S, S))
    A, B = np.isin((u - v) % 16, (13, 14)), np.isin((u + v) % 16, (13, 14))
    i, j = a - a0, b - b0
    keep_a = ~gone[0, i, j] | held[i, j] & (ta < stub[0, 0, i, j]) | held[i, j + 1] & (ta > 15 - stub[0, 1, i, j])
    keep_b = ~gone[1, i, j] | held[i, j] & (tb < stub[1, 0, i, j]) | held[i + 1, j] & (tb > 15 - stub[1, 1, i, j])
    m = np.where(A & keep_a | B & keep_b, m, -1)

    def bar(x, y, dx, dy, n):
        for q in range(n):
            c, r = round(x + dx * q - x0), round(y + dy * q - y0)
            if 0 <= c < w - 1 and 0 <= r < h:
                m[r, c], m[r, c + 1] = 7, 1
    if kind == "flap":  # the torn piece: a corner of lattice, 2 x 3 meshes, turned round the crossing it hangs on
        x, y = max((at(i, j) for i, j in knots if held[i, j]), key=lambda q: -np.hypot(q[0] - bx, q[1] - by + 12))
        t = rng.uniform(.3, .6) * rng.choice([-1, 1])
        for d, e in ((t + .78, t - .78), (t - .78, t + .78)):
            for q in range(3):
                bar(x + np.sin(e) * 11 * q, y + np.cos(e) * 11 * q, np.sin(d), np.cos(d), int(rng.integers(22, 27) - 5 * q))
    for q in rng.permutation(len(lost))[:len(lost) // 5]:  # loose bars, each hangs from its own crossing in its own direction
        i, j = lost[q][1:]
        if held[i, j]:
            t = rng.uniform(-.6, .6)
            bar(*at(i, j), np.sin(t), np.cos(t), int(rng.integers(5, 12)))
    return m


def age(rng, W):
    """The damage of one side of the arcade: the change of shade, and the shades of the broken places (-1: not broken).
    It ends before the room begins, so the seam with the room is not seen."""
    A, C = np.full((256, W), -1), np.zeros((256, W), bool)
    for k in range(1, EXT // BAY + 1):
        o, hi = EXT - k * BAY, 66 if k == 1 else 90  # o: column 0 of the room in this bay
        at = lambda a, b: o + int(rng.integers(a, b))
        luck = lambda p: rng.random() < p
        for _ in range(rng.integers(1, 3)):
            chip(A, rng, at(47, hi), 105, rng.integers(5, 14), rng.integers(3, 8), -1, 6)   # the lower edge of the cornice
            chip(A, rng, at(52, hi), 160, rng.integers(5, 13), rng.integers(2, 6), 1, 7)    # the ledge
        if luck(.6): chip(A, rng, at(25, 40), 105, rng.integers(5, 10), rng.integers(3, 7), -1, 8)  # the block over the pillar
        if luck(.7): chip(A, rng, at(48, hi), 86, rng.integers(5, 13), rng.integers(2, 5), 1, 5)
        if luck(.7): chip(A, rng, at(52, hi), 169, rng.integers(5, 10), rng.integers(2, 5), -1, 6)
        for y0, y1 in ((114, 150), (174, 204)):  # the edges of the pillar
            if luck(.6): chip(A.T, rng, int(rng.integers(y0, y1)), o + 33, rng.integers(5, 12), rng.integers(2, 5), 1, 7)
            if luck(.7): chip(A.T, rng, int(rng.integers(y0, y1)), o + 42, rng.integers(5, 12), rng.integers(2, 5), -1, 5)
        if luck(.8): crack(C, rng, at(62, hi), 44, int(rng.integers(16, 36)), rng.uniform(-.7, .7))        # the frieze
        if luck(.6): crack(C, rng, at(28, 46), 105, int(rng.integers(10, 24)), np.pi + rng.uniform(-.4, .4))
        if luck(.8): crack(C, rng, at(34, 41), int(rng.integers(112, 145)), int(rng.integers(16, 40)), rng.uniform(-.2, .2))
        if luck(.6): crack(C, rng, at(56, hi), 160, 9, rng.uniform(-.6, .6))
    D = np.minimum(noise(rng, 256, W, 13, 21), 0) - 2 * (sum(np.roll(rng.random(C.shape) < .008, i, 1) for i in range(3)) > 0)  # stains and small nicks
    D[np.roll(C, 1, 1)] = 2
    D[C] = -6
    D[:, EXT - 4:], A[:, EXT - 4:] = 0, -1
    return D, A


def scroll_edge(f, y):
    """The first column of row y that belongs to the scroll: the stone before it only gets lighter, step by step."""
    if y < 43:
        return 32
    for x in range(15, 32):
        if f[y, x] < f[y, x - 1] or f[y, x] > f[y, x - 1] + 2:
            return x
    return 32


def colour(s):
    out = np.zeros((*s.shape, 4), np.uint8)
    out[s >= 0, :3], out[s >= 0, 3] = RAMP[s[s >= 0]], 255
    return out


# the tiles behind the arcade, rows 7..12; rows 13..15: the stone under the floor, there the room is black
WALL = {7: 0xa, 8: 0xc, 9: 0xc, 10: 0x1c, 11: 0x1c, 12: 0x24, 13: 0x1c, 14: 0x1c, 15: 0x1c}


def save_room(front, atlas, seed):
    f = shades(front)
    fr = np.zeros((256, 256 + 2 * EXT, 4), np.uint8)
    # one deck for both sides: the eight openings of the two corridors that the screen shows are broken in eight different ways
    rng = np.random.default_rng(seed)
    deck = np.concatenate([rng.permutation(KINDS) for _ in range(3)])
    left = [k for i in range(0, len(deck), 4) for k in deck[i:i + 2]]
    right = [k for i in range(0, len(deck), 4) for k in deck[i + 2:i + 4]]
    fr[:, :EXT + 32] = colour(arcade(f, seed, left))
    fr[:, -EXT - 32:] = colour(arcade(f, seed + 1, right)[:, ::-1])
    pil = colour(f[189 + np.arange(16, 67) % 16, 32:43])  # the rest of the two pillars of the room, down to the last row
    fr[205:, EXT + 32:EXT + 43], fr[205:, -EXT - 43:-EXT - 32] = pil, pil[:, ::-1]
    dark = np.ones(fr.shape[:2])  # the shadow of the arcade on the wall behind it: of the lattice, the pillars and the edge above
    dark[208:] = (.62 - np.arange(48) // 6 * .05)[:, None]
    for y in [*range(113, 160), *range(177, 256)]:
        for sg, at in ((1, slice(None, EXT + 22)), (-1, slice(-1, -EXT - 23, -1))):
            k = fr[y - 4, at, 3] > 0
            s = np.where(np.roll(k, 3), .6, 1.)
            P = (np.arange(EXT + 22) - EXT - 38) % BAY
            s = np.minimum(s, np.select([P < 20, P < 24, P < 28], [.4, .6, .8], 1.))
            dark[y, at] = s * min(1, .35 + .13 * ((y - 113 if y < 160 else y - 177) // 2))
    pics = {"front": fr}
    for n in ("back", "shut"):  # shut: a side without a door has stone blocks behind the lattice
        bk = pics[n] = np.zeros_like(fr)
        bk[:, :EXT, 3] = bk[:, -EXT:, 3] = 255
        for row, t in WALL.items():
            for c in [*range(-EXT // 16, 3), *range(13 if row < 13 else 3, 16 + EXT // 16)]:
                bk[row * 16:row * 16 + 16, EXT + c * 16:EXT + c * 16 + 16] = atlas[0x1c if n == "shut" and row < 12 else t]
        bk[..., :3] = snap(bk[..., :3] * dark[..., None])
    for im in pics.values():  # the last rows go into the dark: a tall room beside this one shows what is under the screen edge
        im[..., :3] = snap(im[..., :3] * np.interp(np.arange(256), [220, 254], [1, .1])[:, None, None])
    return pics


def snap(rgb):
    """To the 5 bit colours of the game."""
    return (np.clip(np.round(np.asarray(rgb, float) / 8.23), 0, 31) * 8.23).astype(np.uint8)


def looks(kind, front, atlas):
    """The four looks of "save" or "rsave" (its room is the same one upside down), so that two save rooms near each other
    are not broken in the same places: [{back, shut, front}]. front: the arch object, atlas: the bricks [n,16,16,4]."""
    out = []
    for v in range(4):
        if kind == "save":
            out.append(save_room(front, atlas, 20 + 2 * v))
            continue
        pics = save_room(np.roll(front[::-1], 1, 0), atlas[:, ::-1], 40 + 2 * v)
        out.append({k: (np.r_[im[1:], im[-1:]] if k == "front" else im)[::-1] for k, im in pics.items()})
    return out
