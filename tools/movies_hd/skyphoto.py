"""python skyphoto.py   makes the skies of the film look from the photographs in assets/sky: cache/film_NAME.exr (12288 wide, half float) and film_NAME_s.exr (2048, for tests).
Town glow and warm haze go to silver, the exposure is even: the middle brightness of the clouds = .10. Prints where the light is (degrees from north = +Y, minus = left)."""
import os, sys
os.environ["OPENCV_IO_ENABLE_OPENEXR"] = "1"
import cv2
import numpy as np

for name in ("kloppenheim_07_puresky", "overcast_soil_puresky", "snow_field_2_puresky"):
    out = f"cache/film_{name.split('_')[0]}"
    if os.path.exists(out + ".exr") and "--again" not in sys.argv: continue
    im = cv2.resize(cv2.imread(f"assets/sky/{name}.hdr", cv2.IMREAD_UNCHANGED), (12288, 6144), interpolation=cv2.INTER_AREA).astype(np.float32)      # B G R
    lum = im @ np.float32((.0722, .7152, .2126)); warm = np.clip((im[..., 2] - im[..., 0]) / (lum + 1e-6), 0, 1)[..., None]
    grey = lum[..., None] * np.float32((1.10, 1.02, .92)); im = im * (1 - .5 - .5 * warm) + grey * (.5 + .5 * warm)       # half of the colour, warm parts lose all of it
    up = im[1200:3000]; im *= .10 / np.median(up @ np.float32((.0722, .7152, .2126)))
    cv2.imwrite(out + ".exr", im, [cv2.IMWRITE_EXR_TYPE, cv2.IMWRITE_EXR_TYPE_HALF]); cv2.imwrite(out + "_m.exr", cv2.resize(im, (5120, 2560), interpolation=cv2.INTER_AREA), [cv2.IMWRITE_EXR_TYPE, cv2.IMWRITE_EXR_TYPE_HALF]); s = cv2.resize(im, (2048, 1024), interpolation=cv2.INTER_AREA); cv2.imwrite(out + "_s.exr", s, [cv2.IMWRITE_EXR_TYPE, cv2.IMWRITE_EXR_TYPE_HALF])
    l = cv2.GaussianBlur(s[:512] @ np.float32((.0722, .7152, .2126)), (0, 0), 12); y, x = np.unravel_index(l.argmax(), l.shape); print(name, "light at photo lon %.0f el %.0f" % (x / 2048 * 360, 90 - y / 1024 * 180), "peak %.2f" % l.max(), "p99 %.2f" % np.percentile(l, 99))
