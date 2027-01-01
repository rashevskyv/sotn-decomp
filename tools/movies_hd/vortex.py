"""The storm of the TYK lake shot: where its vortex stands, when its lightning strikes and what colour it is. cloudwp.py (Warp, outside Blender) and
cloudsky.py (inside Blender) both read it. Frame of the view of the camera at 2 s: x right, y forward from its eye, z = world height. Metres."""
import math, random
import numpy as np

AXIS = (70.0, 735.0, 0.0)                    # the upright axis of the vortex: over the castle, on the screen right above its highest spire (owner)
LENS, SHIFT = 1.10, 55   # the camera of the storm shot: a little wider, and lens shift up (px of 540). The whole vortex needs sky above the castle
BASE = 285.0                                 # the flat underside of the ceiling; the heaps hang lower (spire top: 103)
SUN = (-0.75, -0.45, -0.3)                   # the dim light between the flashes: a low glow from the horizon, it shows the underside

THICK = .034                                 # extinction per metre of the full cloud
AMB = (.170, .108, .095)                     # the dim red-brown cloud between flashes
FLASH = (.62, .68, .90)                      # cold white lightning
FAR = (.034, .033, .034)                     # what distance takes the cloud to
GAIN = 1.0
POWER = 3.4                                  # the brightness of a full flash in the cloud
HOLE = (3.0, 9.0)                            # degrees round the cavity where the sky behind is black


def at(dx, dy, z):
    """right and beyond the axis, world height -> view frame"""
    return (AXIS[0] + dx, AXIS[1] + dy, z)


def seen(t):
    """the middle of the cavity"""
    return at(0.0, 0.0, BASE + 40.0)


# (second, where the light is, its reach in metres, strength, where its bolt ends on the ground or None)
STRIKES = [(.20, at(-520, 250, 150), 320, .8, None),
           (.55, at(430, 150, 140), 300, .7, None),
           (.90, at(-430, 570, 190), 340, 1.0, (-470, 1150, -150)),
           (1.30, at(230, -60, 130), 260, .8, None),
           (1.62, at(-600, 120, 150), 360, .7, None),
           (1.96, at(-340, 420, 180), 320, 1.0, (-330, 1000, -150)),
           (1.98, at(20, 40, 300), 240, .9, None),                              # inside the cavity
           (2.35, at(330, 760, 180), 340, 1.0, (360, 1300, -150)),              # behind the castle
           (2.70, at(-160, 620, 180), 360, 1.0, (-130, 1250, -150)),
           (3.10, at(250, -40, 140), 280, .8, None),
           (3.45, at(-480, 520, 180), 340, 1.0, (-520, 1200, -150)),
           (3.80, at(-30, 20, 310), 240, .9, None),
           (4.20, at(-520, 320, 170), 340, 1.0, (-500, 1100, -150)),
           (4.58, at(210, 40, 290), 240, .9, None),
           (4.90, at(340, 560, 180), 340, 1.0, (360, 1300, -150))]


def fork(a, b, rng, levels, rough):
    """a jagged line from a to b"""
    pts = [a, b]
    for _ in range(levels):
        new = [pts[0]]
        for p, q in zip(pts, pts[1:]):
            new += [(p + q) / 2 + rng.normal(size=3) * np.linalg.norm(q - p) * rough, q]
        pts = new
    return pts


def bolt(a, b, seed):
    """the lines of one lightning bolt from a to b -> [(points, radius at the start, at the end)]: the trunk, then its branches"""
    rng = np.random.default_rng(seed); a, b = np.array(a, float), np.array(b, float)
    main = fork(a, b, rng, 7, .095); lines = [(main, .65, .3)]
    for i in rng.integers(4, len(main) - 8, 4):
        end = main[i] + (b - a) * rng.uniform(.12, .3) + rng.normal(size=3) * np.linalg.norm(b - a) * .12
        lines.append((fork(main[i], end, rng, 4, .18), .25, .04))
    return lines


def flashes(t, strikes=STRIKES):
    """the two strongest lights at t seconds -> [(intensity, strike number)] x 2, 0 = none: each dies in a tenth of a second and flickers"""
    live = sorted(((s[3] * math.exp(-(t - s[0]) / .14) * random.Random(round(t * 24) * 31 + k).uniform(.65, 1.0), k)
                   for k, s in enumerate(strikes) if s[0] - 1e-3 <= t < s[0] + .35), reverse=True)
    return (live + [(0.0, 0)] * 2)[:2]


# ---------------------------------------------------------------- the vortex shot (7..26 s): eyewp.py, vsky.py and storm.py read this. World frame, metres
EYE_AXIS = (8.5, -13.5)                      # storm.EYE: the middle of the black hole
EYE_BASE = 196.0                             # the flat underside of the ceiling: the second castle (170..220) comes out of it
# second, radius of the hole in the world, size of the whole vortex (measured on the frames)
EYE_OPEN = np.array([(8.0, .5, 1.46), (8.6, 2.2, 1.46), (9.4, 4, 1.46), (10, 6, 1.46), (11, 14, 1.46), (12, 22, 1.46), (12.7, 24.5, 1.46), (14.3, 24.5, 1.46),
                     (16, 19, 1.19), (17, 16, 1.03), (18, 16, .97), (22, 16.4, .98), (26, 17.2, 1.04)])


RISE_FROM, RISE_SLOW, RISE = 10.0, 5.07, 95.0     # the second castle starts high in the haze above the eye and comes down slowly, like a great mass
SHIFT = np.array((-9.0, 6.0, 0.0))                # moves it from its fitted place onto the camera's line through the middle of the hole
CLOSE_FROM, CLOSE_SLOW = 24.3, .4                # the close shot (inverted) sees the same storm from under the castle, its time slowed: great things move slowly


def rise(t):
    """metres the second castle is above its final place: it starts softly and creeps on, it never quite stops"""
    u = max(t - RISE_FROM, 0.0)
    return float(RISE * np.exp(-u * u / (u + 2.0) / RISE_SLOW))


def close_time(t):
    """second of the movie in the close shot -> second of the simulation"""
    return CLOSE_FROM + (t - CLOSE_FROM) * CLOSE_SLOW


def over(right, up, z):
    """metres to the right and up on the screen from the eye, world height -> world (the camera looks up)"""
    return (EYE_AXIS[0] + .57 * right + .81 * up, EYE_AXIS[1] + .82 * right - .56 * up, z)


# our own flickers inside the cloud: the same fields as STRIKES. The original has no flash before 21 s, but the light of this storm comes from its lightning
EYE_STRIKES = [(second, over(x, y, z), 45 if second < 16 else 22, gain, None) for second, x, y, z, gain in (
    (7.4, -70, 30, 204, .8), (8.7, 40, 20, 206, .7), (10.2, -45, -40, 202, .9), (11.5, 75, 30, 205, .8), (12.1, -20, 55, 204, .6),
    (13.4, 55, -45, 203, .9), (14.6, -75, -5, 205, .8), (15.9, 20, 45, 204, 1.0), (16.3, 45, -10, 200, .7), (17.6, -40, 25, 203, .9),
    (19.0, 35, 30, 204, .8), (20.3, -35, -28, 201, .9), (24.6, -25, 30, 203, .7), (25.3, 45, -25, 202, .8),
    # round the second castle while it comes out (owner: lightning must strike round it)
    (18.2, -22, 16, 200, .9), (19.6, 26, 20, 198, 1.0), (21.0, 2, 36, 202, 1.0),
    # inside the eye, above and behind the castle: it stands black against its own lightning
    (16.6, -5, 7, 234, .8), (17.9, 8, -6, 232, .9), (19.1, -9, -7, 228, 1.0), (20.7, 9, 8, 222, 1.0), (22.8, -7, 9, 216, .9), (24.0, 8, -8, 214, .8))]
# the close shot: second of the movie, place in the world of the vortex shot round the castle (x -3..50, y -39..1, z 172..219), gain
CLOSE_STRIKES = [(second, np.array(place, float) + SHIFT, 26, gain, None) for second, place, gain in (
    (25.4, (-14, -30, 206), .9), (26.7, (34, 12, 212), 1.0), (28.1, (-6, 14, 198), .8), (29.3, (52, -30, 214), 1.0), (30.4, (-20, -6, 210), .9),
    (32.0, (20, -48, 208), 1.0), (33.1, (48, 8, 196), .8), (34.4, (-8, -36, 190), .7))]
CLOSE_BIG = ((14 + SHIFT[0], -44 + SHIFT[1], 226), 40)                    # where the flash of the original (31 s) strikes in the close shot: behind the castle
# where the flashes that the original film has (storm.FLASH) strike in our cloud: from second, place, reach
EYE_MEASURED = [(21.47, over(27, 6, 197), 30), (22.13, over(-28, 18, 200), 30), (22.47, over(30, -12, 198), 30), (23.47, over(18, 28, 201), 30)]


def eye_flashes(t):
    """-> (intensity, place, reach) of our strongest flicker; place, reach of the measured flash of this time (how bright: storm.flash)"""
    i, k = flashes(t, EYE_STRIKES)[0]
    now = [m for m in EYE_MEASURED if m[0] - .2 <= t] or EYE_MEASURED[:1]
    return (i, EYE_STRIKES[k][1], EYE_STRIKES[k][2]), now[-1][1], now[-1][2]


def close_flashes(t):
    """eye_flashes for the close shot (t = second of the movie)"""
    i, k = flashes(t, CLOSE_STRIKES)[0]
    return (i, CLOSE_STRIKES[k][1], CLOSE_STRIKES[k][2]), *CLOSE_BIG


# ---------------------------------------------------------------- lightning inside the cloud (owner): a jagged channel that flickers two or three times
PULSES = ((0.0, 1.0), (.09, .55), (.17, .85))      # second after the start, brightness


def channels(seed, first, last, pause, centre, ring, height, length, reach, points=8):
    """-> [(start second, points (n, 3), gain, reach)] : places in the ring of radii round centre, heights, lengths in metres; pause = seconds between two"""
    rng = np.random.default_rng(seed); out = []; t = first
    while t < last:
        a = rng.uniform(0, 2 * math.pi); r = rng.uniform(*ring)
        mid = np.array((centre[0] + r * math.cos(a), centre[1] + r * math.sin(a), rng.uniform(*height)))
        along = a + math.pi / 2 + rng.uniform(-.6, .6); long = rng.uniform(*length)      # it crawls along the spiral
        u = np.array((math.cos(along), math.sin(along), 0.0)); v = np.array((-u[1], u[0], 0.0))
        side = np.cumsum(rng.normal(0, .11, points)); side -= side.mean()
        P = mid + np.linspace(-.5, .5, points)[:, None] * u * long + side[:, None] * v * long + rng.normal(0, .03, (points, 3)) * long * (1, 1, .5)
        out.append((round(t * 24) / 24, P.astype(np.float32), float(rng.uniform(.6, 1.0)), reach))
        t += rng.uniform(*pause)
    return out


SKY_INTRA = channels(5, .12, 9.0, (.22, .6), AXIS[:2], (130, 520), (BASE - 15, BASE + 45), (170, 340), 90)        # lake shot and pair
EYE_INTRA = channels(8, 7.2, 26.0, (.3, .85), EYE_AXIS, (24, 75), (EYE_BASE + 3, EYE_BASE + 14), (20, 45), 11)
CLOSE_INTRA = channels(9, 24.4, 36.5, (.35, .9), (23.0 + SHIFT[0], -19.0 + SHIFT[1]), (28, 62), (196, 214), (20, 40), 12)              # second of the movie, world of the vortex shot


def intra(t, events):
    """-> (brightness 0..1, points, reach) of the brightest channel at t seconds"""
    best = (0.0, events[0][1], events[0][3])
    for start, points, gain, reach in events:
        if start - 1e-3 <= t < start + .45:
            i = min(gain * sum(g * math.exp(-(t - start - d) / .05) for d, g in PULSES if t >= start + d - 1e-3), 1.0)
            if i > best[0]:
                best = (i, points, reach)
    return best
