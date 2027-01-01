"""Fast draft of the storm, a second a frame: the clouds of cloudwp.py and the bolts of vortex.py seen from the camera of the lake shot at 2 s.
The camera stays there.
python storm_draft.py FIRST LAST STEP   -> tmp/clouds/pv00048.exr ... (linear; frames at 24 a second)
It needs tmp/clouds/fg.exr, the shot without the storm (film transparent): without it only the sky is drawn. Into a live Blender (live.sh):
    mods[:] = [m for m in mods if m.__name__ != "cloudsky"]; hide the objects storm, bolt*, flash*; sc.render.film_transparent = True
    the storm camera, after aim(2.0): cam.angle = 2 atan(tan(hfov / 2) .75 vortex.LENS); cam.shift_y = vortex.SHIFT / 540
    sc.render.image_settings: file_format "OPEN_EXR", color_mode "RGBA", color_depth "32"; shot_at(2.0, "tmp/clouds/fg.exr", (960, 540), 16)
The view transform of the .exr frames, also there: bpy.data.images.load(path).save_render(png, scene=sc).
Then python cloud_show.py "tmp/clouds/pv{n}.png" FIRST LAST OUT.mp4"""
import os, sys
os.environ["OPENCV_IO_ENABLE_OPENEXR"] = "1"
import numpy as np, cv2, warp as wp
import vortex, cloudwp, shots

W, Hh = 960, 540


@wp.func
def tri(a: wp.array3d[float], x: wp.vec3) -> float:
    """trilinear, x in cells with the centre of cell 0 at 0"""
    i = int(wp.floor(x[0])); j = int(wp.floor(x[1])); k = int(wp.floor(x[2]))
    if i < 0 or j < 0 or k < 0 or i >= a.shape[2] - 1 or j >= a.shape[1] - 1 or k >= a.shape[0] - 1:
        return 0.0
    u = x[0] - float(i); v = x[1] - float(j); w = x[2] - float(k)
    lo = wp.lerp(wp.lerp(a[k, j, i], a[k, j, i + 1], u), wp.lerp(a[k, j + 1, i], a[k, j + 1, i + 1], u), v)
    hi = wp.lerp(wp.lerp(a[k + 1, j, i], a[k + 1, j, i + 1], u), wp.lerp(a[k + 1, j + 1, i], a[k + 1, j + 1, i + 1], u), v)
    return wp.lerp(lo, hi, w)


@wp.kernel
def march(d: wp.array3d[float], sun: wp.array3d[float], tone: wp.array3d[float], f0: wp.array3d[float], f1: wp.array3d[float], lo: wp.vec3,
          cam: wp.vec3, f: wp.vec3, rt: wp.vec3, up: wp.vec3, half: float, shift: float, pa: wp.vec3, pb: wp.vec3, ka: float, kb: float, sa: float, sb: float,
          amb: wp.vec3, flash: wp.vec3, far: wp.vec3, hole: wp.vec3, hole_in: float, hole_out: float, out: wp.array2d[wp.vec3]):
    j, i = wp.tid()
    x = (2.0 * (float(i) + 0.5) / float(W) - 1.0) * half * float(W) / float(Hh)
    y = (1.0 - 2.0 * (float(j) + 0.5 - shift) / float(Hh)) * half
    ray = wp.normalize(f + rt * x + up * y)
    el = wp.degrees(wp.asin(ray[2]))
    k = wp.clamp((el - 3.0) / 14.0, 0.0, 1.0)
    sky = wp.lerp(wp.vec3(0.058, 0.078, 0.070), wp.vec3(0.040, 0.032, 0.034), k)
    sky = sky * (0.04 + wp.clamp((wp.dot(ray, hole) - hole_in) / (hole_out - hole_in), 0.0, 1.0))
    total = wp.vec3(0.0, 0.0, 0.0); clear = float(1.0)
    for n in range(620):
        s = 200.0 + 6.0 * (float(n) + wp.randf(wp.rand_init(3, j * W + i)))
        p = cam + ray * s
        rel = p - lo
        dens = tri(d, rel / cloudwp_h - wp.vec3(0.5, 0.5, 0.5))
        if dens < 0.004:
            continue
        q = rel / cloudwp_c - wp.vec3(0.5, 0.5, 0.5)
        tn = tri(tone, q)
        c = amb * ((0.35 + 0.65 * tri(sun, q)) * (0.2 + 1.6 * tn * tn))
        da = wp.length(p - pa) / sa; db = wp.length(p - pb) / sb
        c += flash * ((ka * tri(f0, q) / (1.0 + da * da) + kb * tri(f1, q) / (1.0 + db * db)) * (0.1 + 1.2 * tn * tn))
        c = wp.lerp(c, far, wp.clamp((p[1] - 1300.0) / 1000.0, 0.0, 1.0) * 0.75)
        pass_ = wp.exp(-dens * thick * 6.0)
        total += c * (gain * clear * (1.0 - pass_))
        clear *= pass_
        if clear < 0.01:
            break
    out[j, i] = total + sky * clear


cloudwp_h, cloudwp_c = wp.constant(cloudwp.H), wp.constant(cloudwp.COARSE)
thick, gain = wp.constant(vortex.THICK), wp.constant(vortex.GAIN)
wp.init(); noise = {}
eye, look, up = [np.array(v, float) for v in shots.camera("lakeT")(2.0)[:3]]
hf = look[:2] / np.linalg.norm(look[:2]); right = np.array([hf[1], -hf[0]])
view = lambda v: wp.vec3(float(v[0] * right[0] + v[1] * right[1]), float(v[0] * hf[0] + v[1] * hf[1]), float(v[2]))      # world direction -> view frame
cam = wp.vec3(0.0, 0.0, float(eye[2])); half = float(np.tan(np.radians(shots.camera("lakeT")(2.0)[3]) / 2) * .75 * vortex.LENS)
fg = cv2.imread("tmp/clouds/fg.exr", cv2.IMREAD_UNCHANGED)
lo = wp.vec3(*cloudwp.LO)
for n in range(int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3])):
    t = n / 24.0
    dev = cloudwp.device()                                                      # each frame anew: a game may start in the middle
    if dev not in noise: noise[dev] = cloudwp.textures(dev)
    s = vortex.seen(t); hole = wp.normalize(wp.vec3(s[0], s[1], s[2] - float(eye[2])))
    grids = [wp.array(x, dtype=wp.float32, device=dev) for x in cloudwp.frame(t, dev, noise[dev])]
    (ia, a), (ib, b) = vortex.flashes(t)
    sa, sb = vortex.STRIKES[a], vortex.STRIKES[b]
    out = wp.zeros((Hh, W), dtype=wp.vec3, device=dev)
    wp.launch(march, out.shape, [*grids, lo, cam, view(look), view(np.cross(look, up)), view(up), half, float(vortex.SHIFT), wp.vec3(*sa[1]), wp.vec3(*sb[1]),
                                 vortex.POWER * ia, vortex.POWER * ib, float(sa[2]), float(sb[2]), wp.vec3(*vortex.AMB), wp.vec3(*vortex.FLASH), wp.vec3(*vortex.FAR),
                                 hole, float(np.cos(np.radians(vortex.HOLE[0]))), float(np.cos(np.radians(vortex.HOLE[1])))], [out], device=dev)
    img = out.numpy()[..., ::-1]
    basis = [np.array(view(v)) for v in (np.cross(look, up), up, look)]
    for i, k in vortex.flashes(t):                                          # the bolts of cloudsky.strike, flat on the picture
        point, ground = vortex.STRIKES[k][1], vortex.STRIKES[k][4]
        if ground is None or i < .04:
            continue
        ink = np.zeros((Hh, W), np.float32)
        for pts, r0, _ in vortex.bolt(point, ground, 100 + k):
            d = np.array(pts) - np.array([0.0, 0.0, eye[2]]); x, y, z = (d @ axis for axis in basis)
            xy = np.stack([(x / z / (half * W / Hh) + 1) / 2 * W, (1 - y / z / half) / 2 * Hh + vortex.SHIFT], -1)
            cv2.polylines(ink, [(xy * 16).astype(np.int32)], False, 1.0 if r0 > .5 else .45, 1, cv2.LINE_AA, 4)
        glow = ink * 14.0 + cv2.GaussianBlur(ink, (0, 0), 2.5) * 16.0 + cv2.GaussianBlur(ink, (0, 0), 14.0) * 22.0
        img = img + glow[..., None] * i * np.array([1.0, .80, .75], np.float32)
    if fg is not None:
        img = fg[..., :3] + (1.0 - fg[..., 3:]) * img
    cv2.imwrite(f"tmp/clouds/pv{n:05d}.exr", img.astype(np.float32))
    print("pv", n, dev, flush=True)
