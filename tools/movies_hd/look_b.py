"""Look B: ink and wash drawing from the render passes. python look_b.py [gold] [half] in1.npz out1.png [in2.npz out2.png ...]
Several pairs = drawings of one clip: the light levels stay as in the first one, so a flash of lightning stays a flash.
Rules (refs/web/STYLE_KOJIMA.md): black brush ink, hatching that follows the form, sepia and wine washes, gold accents, old paper.
All strokes are computed from the passes of our own model. No picture of another artist is used as input."""
import sys, time
import cv2
import numpy as np
import torch
import torch.nn.functional as F

D = "cuda" if torch.cuda.is_available() and any(f"sm_{a}{b}" in torch.cuda.get_arch_list() for a, b in [torch.cuda.get_device_capability()]) else "cpu"
T0 = time.time()


def T(a):                                               # H W C numpy -> 1 C H W
    a = torch.from_numpy(np.nan_to_num(np.asarray(a, np.float32), posinf=1e6, neginf=-1e6)).to(D)
    return a.permute(2, 0, 1)[None]


def blur(x, s):
    k = int(s * 3) | 1
    g = torch.exp(-.5 * ((torch.arange(k, device=D) - k // 2) / s) ** 2); g = g / g.sum()
    c = x.shape[1]; p = k // 2
    x = F.conv2d(F.pad(x, (p, p, 0, 0), "reflect"), g.view(1, 1, 1, -1).expand(c, 1, 1, k), groups=c)
    return F.conv2d(F.pad(x, (0, 0, p, p), "reflect"), g.view(1, 1, -1, 1).expand(c, 1, k, 1), groups=c)


def step(a, b, x):
    x = ((x - a) / (b - a)).clamp(0, 1)
    return x * x * (3 - 2 * x)


def noise(h, w, scale, gen, octaves=1):
    """smooth noise 0..1, one blob is about `scale` pixels"""
    out = 0; amp = 0
    for o in range(octaves):
        s = max(scale / 2 ** o, 1)
        n = torch.rand(1, 1, int(h / s) + 3, int(w / s) + 3, device=D, generator=gen)
        out = out + F.interpolate(n, (h, w), mode="bicubic", align_corners=False) / 2 ** o; amp += .5 ** o
    return (out / amp).clamp(0, 1)


def grid(h, w):
    y, x = torch.meshgrid(torch.arange(h, device=D), torch.arange(w, device=D), indexing="ij")
    return torch.stack([x, y], -1)[None].float()


def sample(img, p):                                     # p in pixels
    h, w = img.shape[-2:]
    q = torch.stack([(p[..., 0] + .5) / w * 2 - 1, (p[..., 1] + .5) / h * 2 - 1], -1)
    return F.grid_sample(img, q, align_corners=False, padding_mode="border")


def lic(tex, field, n, ds=1.0):
    """drag the noise along the direction field: gives strokes that follow the form"""
    h, w = tex.shape[-2:]
    acc = tex.clone(); tot = torch.ones_like(tex)
    for sgn in (1, -1):
        p = grid(h, w); d = field.permute(0, 2, 3, 1) * sgn
        for i in range(n):
            p = p + d * ds
            nd = sample(field, p).permute(0, 2, 3, 1)
            d = torch.where((nd * d).sum(-1, keepdim=True) < 0, -nd, nd)     # a direction has no sign
            d = d / d.norm(dim=-1, keepdim=True).clamp(min=1e-4)
            k = .5 + .5 * np.cos(np.pi * i / n)
            acc += sample(tex, p) * k; tot += k
    return acc / tot


def uniform(x):
    """rank -> 0..1, so a threshold t covers exactly the share t of the paper"""
    f = x.flatten(); s = torch.sort(f[::17])[0]
    return (torch.searchsorted(s, f).float() / len(s)).view_as(x)


def diff(x):                                            # central differences
    gx = F.pad(x, (1, 1, 0, 0), "replicate"); gy = F.pad(x, (0, 0, 1, 1), "replicate")
    return (gx[..., 2:] - gx[..., :-2]) / 2, (gy[..., 2:, :] - gy[..., :-2, :]) / 2


def kuwahara(img, field, r=7, stretch=1.8):
    """brush paint: 8 sectors of an ellipse along the stroke direction, the calmest sector wins"""
    h, w = img.shape[-2:]; p0 = grid(h, w); d = field.permute(0, 2, 3, 1); e = torch.stack([-d[..., 1], d[..., 0]], -1)
    num = 0; den = 0
    for k in range(8):
        m = 0; m2 = 0; n = 0
        for rr in (.35, .7, 1.0):
            for da in (-.3, 0, .3):
                a = np.pi / 4 * k + da
                s = sample(img, p0 + d * (np.cos(a) * r * rr * stretch) + e * (np.sin(a) * r * rr))
                m = m + s; m2 = m2 + s * s; n += 1
        m = m / n; v = (m2 / n - m * m).clamp(min=0).sum(1, keepdim=True)
        wgt = 1 / (1e-5 + v) ** 2
        num = num + m * wgt; den = den + wgt
    return num / den


def col(*c):
    return torch.tensor(c, device=D).view(1, 3, 1, 1).float()


def ramp(t, stops):
    out = stops[0][1].expand(1, 3, *t.shape[-2:])
    for (a, _), (b, c) in zip(stops, stops[1:]):
        k = step(a, b, t); out = out * (1 - k) + c * k
    return out


def surface_noise(pos, cell, seed):
    """white noise that is glued to the stone: a cube grid in the world, the cube is about one pen width on the screen"""
    L = torch.log2(cell.clamp(min=1e-5)); l0 = L.floor(); f = L - l0
    def hashed(l):
        q = torch.floor(pos / 2 ** l + .371).long()
        k = (q[:, :1] * 73856093) ^ (q[:, 1:2] * 19349663) ^ (q[:, 2:] * 83492791) ^ (l.long() * 2654435 + seed * 97711)
        k = (k ^ (k >> 13)) * 1274126177
        return ((k ^ (k >> 16)) & 0xffff).float() / 65535
    return hashed(l0) * (1 - f) + hashed(l0 + 1) * f


LEVELS = {}


def paint(z, drawing=0, style="ink"):
    gen = torch.Generator(device=D); gen.manual_seed(1000 + drawing); fixed = torch.Generator(device=D); fixed.manual_seed(5)
    rgb = T(z["Combined"][..., :3]); dep = T(z["Depth"][..., :1]); nor = T(z["Normal"][..., :3]); pos = T(z["Position"][..., :3])
    ao = T(z["AmbientOcclusion"][..., :1]); idx = T(z["ObjectIndex"][..., :1]); alb = T(z["DiffuseColor"][..., :3])
    h, w = dep.shape[-2:]; u = h / 1080
    lum = (rgb * col(.25, .6, .15)).sum(1, keepdim=True)
    bolt = ((lum > 20) & (idx < .5) & (dep < 9000)).float(); dep = torch.where(bolt > 0, 1e4, dep)       # the bolt is part of the sky, white paper with a dark rim
    core = (blur(bolt, 1.3 * u) * 2.2).clamp(0, 1); rim_b = (blur(bolt, 4 * u) * 2.5).clamp(0, 1) * (1 - core)
    def strike(c):
        return (c * (1 - .55 * rim_b)) * (1 - core) + col(1., .995, .97) * core
    sky = (dep > 9000).float()
    solid = 1 - sky; castle = ((idx > .5) & (dep < 9000)).float(); land = solid * (1 - castle)

    # ---- tone: what the pen sees. Light of the render + form + occlusion
    def level(name, m, lo=.03, hi=.985):
        v = lum[m > .5]
        if v.numel() < 100:
            return lum
        if name not in LEVELS:
            LEVELS[name] = torch.quantile(v.flatten()[::13][:2_000_000], torch.tensor([lo, hi], device=D)).tolist()
        a, b = LEVELS[name]
        if name == "sky":                               # a flash is brighter, but the clouds stay readable
            b *= max(1, torch.quantile(v.flatten()[::13][:2_000_000], .985).item() / b) ** .7
        return ((lum - a) / (b - a)).clamp(0, 1) ** .62
    side = np.asarray(z["Cam"], "f4") @ np.array([-.74, .42, .40], "f4") if "Cam" in z else np.array([-.80, -.42, .42], "f4")     # one light, from the upper left of the picture
    key = F.normalize(col(*side.tolist()), dim=1)
    far = step(450, 2600, dep) * land; far_t = .16 + .34 * step(1500, 9000, dep)        # hills behind the lake: only a pale wash
    form = (nor * key).sum(1, keepdim=True).clamp(0, 1) ** 1.25
    tone_c = (.42 * level("castle", castle) + .64 * form) * (.25 + .75 * ao[:, :1].clamp(0, 1) ** 1.5)
    tone_l = .82 * (.55 * level("land", land) + .50 * form) * (.25 + .75 * ao[:, :1].clamp(0, 1))
    tone_s = level("sky", sky); near = blur(sky, 40 * u)      # behind the castle the sky goes on: no halo, no strokes that bend round it
    tone_s = tone_s * sky + (1 - sky) * torch.where(near > .02, blur(tone_s * sky, 40 * u) / near.clamp(min=.02), torch.full_like(near, .3)); tone_s = blur(tone_s, 2.5 * u)
    yn = grid(h, w)[..., 1][:, None] / h; tone_s = tone_s * (.45 + .55 * step(-.08, .40, yn))       # the top of the picture is dark
    tone = tone_c * castle + (tone_l * (1 - far) + far_t * far) * land + tone_s * sky

    # ---- directions of the strokes, in screen space
    up = col(0, 0, 1.).expand_as(nor)
    around = torch.cross(up, nor, dim=1); flat = nor[:, 2:3].abs()
    down = torch.cross(nor, around, dim=1)              # falls along roofs, walls and rock
    fine = pos * solid
    px, py = diff(fine)
    def project(t):
        a, b, c = (px * px).sum(1), (px * py).sum(1), (py * py).sum(1)
        e, f = (px * t).sum(1), (py * t).sum(1); det = (a * c - b * b).clamp(min=1e-9)
        v = torch.stack([(c * e - b * f) / det, (a * f - b * e) / det], 1)
        return v / v.norm(dim=1, keepdim=True).clamp(min=1e-6)
    d_around, d_down = project(around), project(down)
    # sky: strokes run along the clouds (structure tensor)
    sx, sy = diff(blur(tone_s, 5 * u))
    J = blur(torch.cat([sx * sx, sx * sy, sy * sy], 1), 42 * u)
    ang = .5 * torch.atan2(2 * J[:, 1:2], J[:, 0:1] - J[:, 2:3]) + np.pi / 2
    power = J[:, 0:1] + J[:, 2:3]; power = power / (power + power.mean() * 1.2)          # clear clouds lead, the wind fills the rest
    g = grid(h, w); wind = -.16 + .30 * torch.sin(g[..., 0] / w * 2.6 + g[..., 1] / h * 1.7 + .6)[:, None]
    a2 = torch.atan2(torch.sin(2 * ang) * power + torch.sin(2 * wind) * (1.15 - power), torch.cos(2 * ang) * power + torch.cos(2 * wind) * (1.15 - power)) / 2
    d_sky = torch.cat([torch.cos(a2), torch.sin(a2)], 1)
    def smooth_dir(v, s):                               # average of directions without sign: double angle
        a = 2 * torch.atan2(v[:, 1:2], v[:, 0:1])
        c = blur(torch.cat([torch.cos(a), torch.sin(a)], 1), s); a = torch.atan2(c[:, 1:2], c[:, 0:1]) / 2
        return torch.cat([torch.cos(a), torch.sin(a)], 1)
    slope = (nor[:, 2:3] > .12).float()                 # roofs and ledges
    main = torch.where(sky > .5, d_sky, torch.where((slope > .5) | (land > .5), d_down, d_around))
    main = smooth_dir(main, 2.2 * u)
    c, s = np.cos(.62), np.sin(.62)
    cross = torch.cat([main[:, 0:1] * c - main[:, 1:2] * s, main[:, 0:1] * s + main[:, 1:2] * c], 1)

    # ---- hatching: noise dragged along the form, then cut by the tone
    g = grid(h, w); tan = float(z["Tan"]); q = (h / 2 - g[..., 1] - .5) / (h / 2) * tan
    ray = torch.stack([(g[..., 0] + .5 - w / 2) / (h / 2) * tan, q, -torch.ones_like(q)], -1) @ torch.tensor(z["Cam"], device=D).float().T
    where = pos * solid + ray.permute(0, 3, 1, 2) * 4000 * sky; dist = dep * solid + 4000 * sky
    def strokes(field, width, length, seed):
        n = surface_noise(where, dist * 2 * tan / h * max(1.6 * width * u, 1), seed)
        return uniform(lic(blur(n, max(.6 * width * u, .5)), field, max(int(length * u / 1.7), 3), 1.7))
    s1, s2, s3 = strokes(main, .85, 26, 1), strokes(cross, .8, 20, 2), strokes(main, 2.6, 60, 3)
    press = noise(h, w, 90 * u, fixed, 3) * .16 - .08     # the hand presses unevenly
    t = (tone + press).clamp(0, 1)
    soft = .10
    def cut(st, amount):                                # amount = share of the paper under ink
        return 1 - step(amount - soft, amount + soft, st)
    a1 = (1 - step(.05, .62, t)) * .74; a2 = (1 - step(.02, .34, t)) * .62; a3 = 1 - step(.02, .16, t)
    ink = 1 - (1 - cut(s1, a1) * step(.02, .06, a1)) * (1 - cut(s2, a2) * step(.02, .06, a2))
    ink = torch.maximum(ink, cut(s3, a3) * step(.02, .1, a3))
    ink = ink * solid * (1 - far * .85)
    sk = 1 - step(.0, .48, tone_s + press * .7)              # sky: long loose strokes in the dark clouds only
    patch = step(.36, .62, noise(h, w, 170 * u, fixed, 3))      # groups of strokes with empty paper between them
    ink_sky = patch * cut(s1, sk * .34) * step(.08, .5, sk) * .62 + cut(s3, sk * .30) * step(.25, .8, sk) * .45
    ink = ink + ink_sky.clamp(0, 1) * sky

    # ---- contour lines with a brush: thick outside, thin inside, uneven
    wob = torch.cat([noise(h, w, 46 * u, gen, 2), noise(h, w, 46 * u, gen, 2)], 1) * 2 - 1
    p = grid(h, w) + (wob * 1.7 * u).permute(0, 2, 3, 1)
    dw, nw, iw, mw = sample(dep.clamp(max=9000), p), sample(nor, p), sample(idx * solid + 40 * sky, p), sample(castle, p)
    def edges(r):
        e_d = e_n = e_i = 0
        for dx, dy in ((r, 0), (0, r), (r, r), (r, -r)):
            q = torch.tensor([dx, dy], device=D).float(); g = p
            d0, d1 = sample(dep.clamp(max=9000), g + q), sample(dep.clamp(max=9000), g - q)
            e_d = torch.maximum(torch.as_tensor(e_d, device=D), ((d0 + d1 - 2 * dw).abs() / dw.clamp(min=1)))
            e_n = torch.maximum(torch.as_tensor(e_n, device=D), (1 - (sample(nor, g + q) * sample(nor, g - q)).sum(1, keepdim=True)))
            e_i = torch.maximum(torch.as_tensor(e_i, device=D), (sample(castle, g + q) - sample(castle, g - q)).abs())
        return e_d, e_n * sample(solid, p), e_i
    thick = noise(h, w, 60 * u, fixed, 2)
    e_d, e_n, e_i = edges(1.0 * u)
    fine_l = torch.maximum(step(.008, .03, e_d), step(.45, 1.1, e_n) * .7)
    e_d2, _, e_i2 = edges(1.5 * u)
    bold = torch.maximum(step(.05, .12, e_d2), step(.3, .8, e_i2)) * (.45 + .75 * thick)
    line = torch.maximum(fine_l * (.35 + .75 * thick) * (1 - .55 * step(.45, .9, t)), bold).clamp(0, 1)
    line = line * (1 - .5 * land)
    ink = 1 - (1 - ink.clamp(0, 1)) * (1 - line)

    # ---- washes: a few pigments, painted with a wide wet brush
    paper = col(.965, .950, .915)
    stone = [(0, col(.050, .046, .052)), (.10, col(.060, .055, .060)), (.36, col(.275, .265, .270)), (.62, col(.520, .525, .520)), (.84, col(.790, .785, .755)), (1., col(.985, .970, .930))]
    roof = [(0, col(.040, .042, .056)), (.12, col(.045, .048, .066)), (.42, col(.170, .185, .230)), (.70, col(.420, .450, .480)), (1., col(.900, .900, .880))]
    rock = [(0, col(.050, .026, .032)), (.12, col(.060, .030, .036)), (.42, col(.270, .120, .125)), (.72, col(.540, .400, .375)), (1., col(.900, .840, .780))]
    air = [(0, col(.050, .050, .060)), (.14, col(.085, .086, .100)), (.40, col(.290, .295, .310)), (.64, col(.560, .560, .550)), (.84, col(.820, .800, .750)), (1., col(.985, .970, .920))]
    blue = step(1.02, 1.35, alb[:, 2:3] / alb[:, 0:1].clamp(min=.01)) * castle   # slate
    tw = (tone * 1.12 + .05).clamp(0, 1)
    wash = ramp(tw, stone) * castle * (1 - blue) + ramp(tw, roof) * blue + (ramp(tw, rock) * (1 - far) + ramp(tone, air) * far) * land + ramp(tone_s, air) * sky
    if style == "gold":
        now = max(torch.quantile(lum[m > .5].flatten()[::13][:2_000_000], .985).item() / LEVELS[k][1] for k, m in (("castle", castle), ("sky", sky)) if k in LEVELS and m.sum() > 99)
        c = oil(tone, tone_s, far, main, castle, land, sky, blue, rgb, dep, e_d, e_d2, e_n, thick, s1, s3, gen, fixed, u, strike)
        cold = min(max((now - 1.25) / 4, 0), 1); v = c @ np.array([.3, .6, .1], "f4")[:, None]      # lightning: the lights lose their gold and go white
        k = np.clip((v - .16) / .34, 0, 1); k = cold * .8 * k * k * (3 - 2 * k)
        lamp = blur((rgb[:, 0:1] > 2.2 * rgb[:, 2:3]).float() * castle * step(.15, .6, rgb[:, 0:1]), 1.6 * u)[0, 0].cpu().numpy(); k *= (1 - np.clip(lamp * 1.6, 0, 1))[..., None]      # lit windows stay gold
        return np.clip(c * (1 - k) + (v * 1.12) * np.array([.97, .985, 1.], "f4") * k, 0, 1)
    brush = kuwahara(wash, main, 6 * u); brush = kuwahara(brush, main, 9 * u) * .55 + brush * .45
    wet = blur(wash, 5 * u) * .65 + blur(sample(wash, grid(h, w) + (wob * 9 * u).permute(0, 2, 3, 1)), 1.5 * u) * .35     # wet in wet: clouds have no hard border
    wash = brush * solid + (wet * .75 + brush * .25) * sky
    edge = (blur(wash, 7 * u) - blur(wash, 1.6 * u)).mean(1, keepdim=True)         # pigment gathers at the edge of a wash
    wash = wash * (1 - (edge.abs() * 1.6).clamp(0, .22))
    pool = noise(h, w, 210 * u, fixed, 5) - .5
    wash = wash * (1 + pool * .34)

    # ---- windows and the moon side in gold
    warm = (rgb[:, 0:1] > 2.2 * rgb[:, 2:3]).float() * castle * step(.15, .6, rgb[:, 0:1])
    warm = blur(warm, 1.2 * u).clamp(0, 1); halo = blur(warm, 9 * u) * 2.4
    gold = col(.93, .66, .22)
    ink = ink * (1 - warm)
    wash = wash * (1 - warm) + gold * 1.05 * warm + gold * halo * .30
    # ---- paper
    fib = noise(h, w, 3 * u, fixed, 2) - .5; tooth = noise(h, w, 1.6 * u, fixed, 1) - .5; stain = noise(h, w, 420 * u, fixed, 5) - .5
    mult = wash / paper
    out = paper * (1 + fib * .05 + stain * .22) * mult
    dry = step(.10, .42, tooth + .5 + ink * .62)        # dry brush: the ink misses the bottom of the paper grain
    a = (ink * dry).clamp(0, 1) * .955
    out = out * (1 - a) + col(.040, .030, .036) * a
    out = out * (1 + tooth * .05)
    # white gouache on the lit edges against the dark
    lit = step(.42, .80, tone) * castle * torch.maximum(step(.004, .02, e_d), step(.3, .8, e_n) * .6) * step(.36, .60, thick)
    out = out * (1 - lit * .8) + col(.965, .925, .83) * lit * .8
    yy = grid(h, w); r = (((yy[..., 0] / w - .5) / .62) ** 2 + ((yy[..., 1] / h - .5) / .60) ** 2)[:, None]
    out = out * (1 - .42 * step(.45, 1.25, r + stain * .5))
    return strike(out).clamp(0, 1)[0].permute(1, 2, 0).cpu().numpy()


def oil(tone, tone_s, far, main, castle, land, sky, blue, rgb, dep, e_d, e_d2, e_n, thick, s1, s3, gen, fixed, u, strike):
    """dark oil with gold glaze: near-black ground, one warm lit side, lost edges in the shadow, thick paint in the light"""
    h, w = tone.shape[-2:]
    stone = [(0, col(.040, .030, .040)), (.16, col(.070, .048, .055)), (.40, col(.300, .165, .095)), (.64, col(.640, .400, .205)), (.84, col(.880, .670, .360)), (1., col(.985, .900, .690))]
    roof = [(0, col(.030, .028, .045)), (.20, col(.055, .055, .085)), (.48, col(.140, .150, .190)), (.74, col(.420, .370, .310)), (1., col(.930, .780, .520))]
    rock = [(0, col(.040, .020, .026)), (.18, col(.085, .035, .040)), (.48, col(.300, .110, .080)), (.80, col(.600, .310, .160)), (1., col(.880, .640, .370))]
    air = [(0, col(.045, .036, .050)), (.22, col(.090, .062, .070)), (.46, col(.270, .150, .105)), (.68, col(.590, .350, .165)), (.86, col(.865, .640, .330)), (1., col(.985, .895, .660))]
    ts = blur(tone_s, 4 * u)
    t = (tone * 1.06 - .05).clamp(0, 1)
    c = ramp(t, stone) * castle * (1 - blue) + ramp(t, roof) * blue + (ramp(t, rock) * (1 - far) + ramp(tone, air) * far) * land + ramp(ts, air) * sky
    big = kuwahara(c, main, 11 * u, 2.4) * .5 + blur(kuwahara(c, main, 7 * u, 2.4), 6 * u) * .5; fine = kuwahara(c, main, 2.6 * u) * .7 + c * .3
    detail = (step(.004, .03, blur(e_d, 2 * u)) + castle * .55).clamp(0, 1)            # small brush on the castle, wide brush in the sky
    c = big * (1 - detail) + fine * detail
    # contour: only in the light, it disappears in the shadow
    dark = torch.maximum(step(.01, .04, e_d), step(.35, .9, e_n) * .75) * step(.08, .35, t) * (.45 + .55 * thick) * (1 - sky)
    c = c * (1 - .80 * dark)
    rim = step(.02, .06, e_d2) * castle * step(.34, .72, t) * step(.35, .62, thick)
    c = c + (col(1., .90, .66) - c) * rim * .75
    warm = (rgb[:, 0:1] > 2.2 * rgb[:, 2:3]).float() * castle * step(.15, .6, rgb[:, 0:1]); warm = blur(warm, 1.2 * u).clamp(0, 1)
    c = c * (1 - warm) + col(1., .80, .36) * warm + col(.95, .52, .16) * blur(warm, 11 * u) * 1.1
    # relief of the paint: bristles along the stroke, lit from the upper left; canvas under it
    lum = c.mean(1, keepdim=True)
    height = (s3 * .40 + s1 * .60 - .5) * (.25 + .75 * lum) * (1 - .3 * (castle + land)) * .40 + (noise(h, w, 2.4 * u, fixed, 1) - .5) * .22
    gx, gy = diff(blur(height, .7 * u))
    c = c * (1 + ((-gx - gy) * .8 / u).clamp(-.20, .28)) + ((-gx - gy) * .20 / u).clamp(0, .10) * lum
    c = c * (1 + (s3 - .5) * (.10 - .02 * castle))
    c = c + col(.86, .60, .22) * step(.965, .995, s1) * step(.30, .6, lum) * .22      # flakes of gold leaf
    g = grid(h, w); r = (((g[..., 0] / w - .47) / .66) ** 2 + ((g[..., 1] / h - .55) / .66) ** 2)[:, None]
    c = c * (1 - .55 * step(.4, 1.3, r))
    c = c + col(.018, .012, .020)
    return strike(c).clamp(0, 1)[0].permute(1, 2, 0).cpu().numpy()


if __name__ == "__main__":
    files = [a for a in sys.argv[1:] if a not in ("ink", "gold", "half")]
    for i, (src, dst) in enumerate(zip(files[::2], files[1::2])):
        data = {k: v[::2, ::2] if v.ndim == 3 and "half" in sys.argv else v for k, v in np.load(src).items()}
        im = paint(data, i, "gold" if "gold" in sys.argv else "ink")
        assert .02 < im.mean() < .95, im.mean()
        cv2.imwrite(dst, (im[..., ::-1] * 255).astype(np.uint8))
        print(f"LOOK B {time.time() - T0:.1f}s -> {dst}", flush=True)
