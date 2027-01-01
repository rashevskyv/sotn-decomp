"""python burst_card.py FRAMES_DIR OUT.mp4 [--step N] [--crf 15] [--sound LOGO.wav]   puts the Konami movie together: rendered frames of `burst`, light in the lens, grain, the sound of the disc.
Only for this computer: the logo and the sound belong to Konami."""
import argparse, os, subprocess, sys
import cv2
import numpy as np
import edit
from burst_set import END, FPS, HERE


def look(a, n, rng, corner):
    """bright parts run over, corners a little darker, fine grain, in from black"""
    a = edit.bloom(np.clip(a[:, :, :3], 0, 1), .55) * corner; t = n / FPS; a = a * min(t / .35, 1) ** 1.5; h, w = a.shape[:2]
    g = cv2.GaussianBlur(rng.normal(size=(h, w)).astype(np.float32), (0, 0), .7) * 2.1; return np.clip(a * 255 + (g * (1.3 - a.mean(2)))[..., None] + .5, 0, 255).astype(np.uint8)


def main():
    ap = argparse.ArgumentParser(); ap.add_argument("folder"); ap.add_argument("out"); ap.add_argument("--step", type=int, default=1); ap.add_argument("--crf", default="15"); ap.add_argument("--sound", default="LOGO_long.wav", help="LOGO.wav = only the sound of the disc; LOGO_long.wav = with the tail of burst_sound.py"); a = ap.parse_args()
    read = lambda n: edit.frame(os.path.join(a.folder, f"{n - n % a.step:05d}.png")); h, w = read(0).shape[:2]; rng = np.random.default_rng(1); y, x = np.mgrid[-1:1:h * 1j, -1:1:w * 1j]; corner = (1 - .30 * np.clip((x * x + y * y - .45) / 1.55, 0, 1) ** 1.3)[..., None].astype(np.float32)
    p = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "bgr24", "-s", f"{w}x{h}", "-r", str(FPS), "-i", "-", "-i", os.path.join(HERE, "snd", a.sound), "-af", "apad", "-t", str(END), "-c:v", "libx264", "-crf", a.crf, "-preset", "slow", "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", a.out], stdin=subprocess.PIPE)
    for n in range(int(END * FPS)):
        q = read(n)
        if q is None: raise SystemExit(f"no frame {n}")
        p.stdin.write(look(q, n, rng, corner).tobytes())
    p.stdin.close(); sys.exit(p.wait())


if __name__ == "__main__": main()
