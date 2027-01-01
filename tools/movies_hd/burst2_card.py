"""BURSTSET=2 python burst2_card.py FRAMES_DIR OUT.mp4   the movie of the second take: its renders (0..5.66 s) with the look of burst_card,
then the white flash and the flat logo of logo_card, 9.5 s, the sound of the disc. Only for this computer: logo and sound belong to Konami."""
import os, subprocess, sys

import numpy as np

import edit
import logo_card
from burst_card import look
from logo_card import END, FPS, SOUND, card, smooth

logo_card.YELLOW, logo_card.RED = (0, 156, 251), (0, 0, 253)      # blue green red of the ribbons on the PS1 disc (logo_card has the yellower ones of the PSP)


def glint(flat, mask):
    """the light that runs over the logo with the "bzz" of the sound (disc: 5.6..5.9 s): returns f(t) -> (amount, colour), both for the whole picture"""
    ys, xs = np.nonzero(mask[..., 0] > .5); size = ys.max() - ys.min(); y, x = np.indices(mask.shape[:2]).astype(np.float32); x = (x - (xs.max() + xs.min()) / 2) / size; y = (y - (ys.max() + ys.min()) / 2) / size
    s = .8 * x - .6 * y                                       # the bands run from the lower left to the upper right
    red = (flat[..., 2:] > .8) & (flat[..., 1:2] < .2); orange = (flat[..., 2:] > .8) & ~red & (flat[..., :1] < .3)
    tint = np.where(red, np.float32((.80, .45, 1.0)), np.where(orange, np.float32((.78, .97, 1.0)), np.float32((1.0, .66, .40))))      # BGR: pink on red, cream on orange, blue on the word

    def at(t):
        c = -1.0 + 2.0 * smooth(5.52, 6.02, t); ray = s + .035 * np.sin(11 * (.6 * x + .8 * y) + 9 * t)
        band = sum(a * np.exp(-((ray - c - o) / wide) ** 2) for a, o, wide in ((1.0, 0, .055), (.55, -.26, .14), (.8, .15, .025)))
        return np.clip(band, 0, 1)[..., None] * mask * smooth(5.50, 5.60, t) * (1 - smooth(5.90, 6.05, t)), tint
    return at


def main(folder, out):
    h, w = edit.frame(os.path.join(folder, "00000.png")).shape[:2]; flat, mask = card(w, h); shine = glint(flat, mask); rng = np.random.default_rng(1); y, x = np.mgrid[-1:1:h * 1j, -1:1:w * 1j]; corner = (1 - .30 * np.clip((x * x + y * y - .45) / 1.55, 0, 1) ** 1.3)[..., None].astype(np.float32)
    p = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "bgr24", "-s", f"{w}x{h}", "-r", str(FPS), "-i", "-", "-i", SOUND, "-af", "apad", "-t", str(END), "-c:v", "libx264", "-crf", "16", "-preset", "slow", "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", out], stdin=subprocess.PIPE)
    for n in range(int(END * FPS)):
        t = n / FPS; white = smooth(5.42, 5.66, t); done = smooth(5.50, 5.86, t); ink_in = smooth(5.44, 5.56, t)      # the blend of logo_card.frame, without its star
        if done >= 1: pic, body = np.ones_like(flat), flat
        else:
            a = edit.frame(os.path.join(folder, f"{min(n, 135):05d}.png"))      # the ground is white from 5.66 s, the sign and the word blend on to 5.86 s as on the disc; the last render is held
            if a is None: raise SystemExit(f"no frame {n}")
            a = look(a, n, rng, corner).astype(np.float32) / 255; body = 1 - (1 - a) * (1 - .35 * white); pic = 1 - (1 - a) * (1 - white) ** 1.6
        pic = pic * (1 - mask * ink_in) + (body * (1 - done) + flat * done) * mask * ink_in
        if 5.50 < t < 6.05: g, tint = shine(t); pic = pic * (1 - g) + tint * g
        p.stdin.write(np.clip(pic * 255 + .5, 0, 255).astype(np.uint8).tobytes())
    p.stdin.close(); sys.exit(p.wait())


if __name__ == "__main__": main(*sys.argv[1:])
