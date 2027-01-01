"""python logo_card.py FRAMES_DIR OUT.mp4 [--step N] [--crf 15]   puts the Konami movie together: the rendered frames (0 - 5.66 s), light of the star in the lens, the white flash and the flat logo.
Only for this computer: the logo and the sound belong to Konami. `python logo_card.py` alone = self-check."""
import argparse, json, os, subprocess, sys
import cv2
import numpy as np
import edit
from logo_shape import outlines

HERE = os.path.dirname(os.path.abspath(__file__)); FPS, END = 24, 9.5; SOUND = os.path.join(HERE, "snd", "LOGO.wav")
YELLOW, RED, GREY = (34, 214, 255), (16, 60, 255), (74, 92, 90)      # blue green red, measured on the last picture of the movie


def smooth(a, b, x):
    u = min(max((x - a) / (b - a), 0), 1); return u * u * (3 - 2 * u)


def card(w, h):
    """(picture, mask of the drawn parts). The logo stands in the 320 x 240 picture of the movie, which fills the height"""
    k = 4; s = h / 240 * k; ox = (w * k - 320 * s) / 2; L, sign = outlines(); pic = np.full((h * k, w * k, 3), 255, np.uint8); mask = np.zeros((h * k, w * k), np.uint8)
    px = lambda r: np.round(((r / 8 + (80, 30)) * s + (ox, 0)) * 16).astype(np.int32)
    for color, group in ((YELLOW, sign[:1]), (RED, sign[1:]), *((GREY, r) for r in L.values())):
        cv2.fillPoly(pic, [px(r) for r in group], color, cv2.LINE_8, 4); cv2.fillPoly(mask, [px(r) for r in group], 255, cv2.LINE_8, 4)
    c = tuple(int(v) for v in np.round((np.array([237.6, 195.7]) * s + (ox, 0)) * 16)); ring = lambda a, v: cv2.circle(a, c, int(5.2 * s * 16), v, max(int(.42 * s), 1), cv2.LINE_8, 4)      # the small R in a ring
    f = cv2.FONT_HERSHEY_DUPLEX; size = 6.4 * s / 21; line = max(int(.62 * s), 1); (tw, th), _ = cv2.getTextSize("R", f, size, line); at = (c[0] // 16 - tw // 2, c[1] // 16 + th // 2)
    for a, v in ((pic, GREY), (mask, 255)): ring(a, v); cv2.putText(a, "R", at, f, size, v, line, cv2.LINE_8)
    small = lambda a: cv2.resize(a, (w, h), interpolation=cv2.INTER_AREA).astype(np.float32) / 255; return small(pic), small(mask)[..., None]


def shafts(pic, at, k):
    """light that runs out of the star: the bright part of the picture drawn longer and longer from that point"""
    h, w = pic.shape[:2]; q = cv2.resize(pic, (w // 4, h // 4), interpolation=cv2.INTER_AREA); y, x = np.mgrid[0:h // 4, 0:w // 4].astype(np.float32); cx, cy = at[0] / 4, at[1] / 4; near = np.exp(-(np.hypot(x - cx, y - cy) / (w * .055)) ** 2)[..., None]
    a = np.maximum(q - .55, 0) * (.25 + near); out = a * 0
    for i in range(40): z = 1 / (1 + i * .055); out += cv2.remap(a, cx + (x - cx) * z, cy + (y - cy) * z, cv2.INTER_LINEAR) * .93 ** i
    return 1 - (1 - pic) * (1 - np.clip(cv2.resize(out, (w, h), interpolation=cv2.INTER_CUBIC) * .17 * k, 0, 1))


def frame(t, folder, step, flat, mask, star):
    n = round(t * FPS); white = smooth(5.42, 5.66, t); done = smooth(5.50, 5.86, t)
    if white >= 1: pic = np.ones_like(flat); body = flat
    else:
        a = edit.frame(os.path.join(folder, f"{n - n % step:05d}.png"))
        if a is None: raise SystemExit(f"no frame {n - n % step}")
        h, w = a.shape[:2]; x, y, k = star[min(n, len(star) - 1)]; a = np.clip(a[:, :, :3], 0, 1); a = shafts(a, (x * w, y * h), k) if k > .01 else a; a = edit.bloom(a, .7); body = 1 - (1 - a) * (1 - .35 * white); pic = 1 - (1 - a) * (1 - white) ** 1.6
    ink = body * (1 - done) + flat * done; return pic * (1 - mask * smooth(5.44, 5.56, t)) + ink * mask * smooth(5.44, 5.56, t)


def main():
    ap = argparse.ArgumentParser(); ap.add_argument("folder"); ap.add_argument("out"); ap.add_argument("--step", type=int, default=1); ap.add_argument("--crf", default="15"); a = ap.parse_args()
    h, w = edit.frame(os.path.join(a.folder, "00000.png")).shape[:2]; flat, mask = card(w, h); star = json.load(open(os.path.join(HERE, "cache", "logo_star.json"))); rng = np.random.default_rng(1)
    p = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "bgr24", "-s", f"{w}x{h}", "-r", str(FPS), "-i", "-", "-i", SOUND, "-af", "apad", "-t", str(END), "-c:v", "libx264", "-crf", a.crf, "-preset", "slow", "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", a.out], stdin=subprocess.PIPE)
    for n in range(int(END * FPS)):
        t = n / FPS; pic = frame(t, a.folder, a.step, flat, mask, star); g = rng.normal(0, 1.0 * (1 - smooth(5.4, 5.7, t)), (h, w, 1)); p.stdin.write(np.clip(pic * 255 + g + .5, 0, 255).astype(np.uint8).tobytes())
    p.stdin.close(); sys.exit(p.wait())


if __name__ == "__main__":
    if len(sys.argv) > 1: main()
    flat, mask = card(960, 540); real = cv2.imread(os.path.join(HERE, "tmp", "kon", "logo.png"))      # the drawn card lies on the last picture of the movie
    d = abs(cv2.resize(flat[:, 120:840], (320, 240), interpolation=cv2.INTER_AREA) * 255 - real).max(2); print("difference: mean %.2f, share of points over 90: %.4f" % (d.mean(), (d > 90).mean())); assert d.mean() < 4
