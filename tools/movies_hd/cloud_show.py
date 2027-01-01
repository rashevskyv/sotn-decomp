"""Original at the left, our render at the right, with the darkness rule of grade.py.
python cloud_show.py "tmp/clouds/r_{n}.png" FIRST LAST OUT.mp4|OUT.png [flashes]   (n = frame at 24 a second of the movie TYK)
flashes: our shot has lightning that the original has not. One exposure that follows the dimming of the original, so the flashes stay and nothing goes black."""
import subprocess, sys
import cv2
import numpy as np
import grade


def main(pattern, first, last, out, flashes=False, solo=False):
    orig, rate = grade.lum("orig/TYK.mp4", False); base, _ = grade.curves(orig, rate, last)
    ours = [cv2.imread(pattern.replace("{n}", f"{n:05d}")) for n in range(first, last)]
    assert all(f is not None for f in ours), "frames are missing"
    thumbs = [grade.small(f[:, (f.shape[1] - f.shape[0] * 4 // 3) // 2:(f.shape[1] + f.shape[0] * 4 // 3) // 2]) for f in ours]
    g = np.array([grade.gamma_for(t, max(t.mean(), 1e-3) ** (1 - grade.MIX) * min(t.mean(), b) ** grade.MIX) for t, b in zip(thumbs, base[first:last])])
    g = np.convolve(np.pad(g, 6, mode="edge"), np.ones(13) / 13, "valid")
    k = min(1.0, base[first] / np.percentile([t.mean() for t in thumbs], 10)) * base[first:last] / base[first]      # exposure; the 10th percentile is our picture without a flash
    film = cv2.VideoCapture("orig/TYK.mp4"); pics = []
    for i, f in enumerate(ours):
        film.set(cv2.CAP_PROP_POS_FRAMES, round((first + i) / 24 * rate)); ok, left = film.read(); assert ok
        right = (f * k[i] if flashes else 255 * (f / 255) ** g[i]).astype(np.uint8)
        pics.append(right if solo else np.hstack([cv2.resize(left, (720, 540), interpolation=cv2.INTER_CUBIC), np.zeros((540, 8, 3), np.uint8),
                                                  cv2.resize(right, (960, 540), interpolation=cv2.INTER_AREA)]))
    if out.endswith(".png"):
        cv2.imwrite(out, pics[0]); return
    p = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "bgr24", "-s", f"{pics[0].shape[1]}x{pics[0].shape[0]}", "-r", "24", "-i", "-",
                          "-c:v", "libx264", "-crf", "18", "-pix_fmt", "yuv420p", "-movflags", "+faststart", out], stdin=subprocess.PIPE)
    for f in pics:
        p.stdin.write(f.tobytes())
    p.stdin.close(); assert p.wait() == 0


if __name__ == "__main__":
    main(sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4], "flashes" in sys.argv[5:], "solo" in sys.argv[5:])    # solo: ours only, in full size
