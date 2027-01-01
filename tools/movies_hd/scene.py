"""blender -b --factory-startup -P scene.py -- --shot lakeA --t 16,20.5 --res 640x360 --spp 32 --out tmp/x_{t}.png
t = seconds in the movie of the shot (shots.py). Without --shot: OPN, orbit before 41 s, then towers.
--out may hold {t} (seconds) or {n} (frame number at 24 a second). More: --exr passes as npz, --clay or --no-env: even light, no sky,
--blur motion blur of the camera, --noise .05: only pixels with more noise get more than 24 samples, --skip leaves finished frames alone, --mods shore: only these modules, --no-castle"""
import argparse, ctypes, importlib, math, os, sys, time
import bpy
import numpy as np
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
WIN = os.name == "nt"      # the render also runs on the Linux boards (--cpu there)
sys.stdout.reconfigure(line_buffering=True); WIN and (ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x20), ctypes.windll.ntdll.NtSetInformationProcess(ctypes.c_void_p(-1), 33, ctypes.byref(ctypes.c_int(2)), 4))      # a job started under a lowered shell inherits Idle and may never get Normal back, so start at Normal
import castle, shots

ap = argparse.ArgumentParser()
ap.add_argument("--t", default="29")
ap.add_argument("--res", default="640x360")
ap.add_argument("--spp", type=int, default=32)
ap.add_argument("--out", required=True)
ap.add_argument("--exr", action="store_true")
ap.add_argument("--no-env", action="store_true")
ap.add_argument("--clay", action="store_true", help="even light, no sky: for the comparison with the movie")
ap.add_argument("--shot"); ap.add_argument("--mods"); ap.add_argument("--no-castle", action="store_true")
ap.add_argument("--blur", action="store_true"); ap.add_argument("--cpu", action="store_true"); ap.add_argument("--noise", type=float, default=.01); ap.add_argument("--skip", action="store_true")
args = ap.parse_args(sys.argv[sys.argv.index("--") + 1:])
TIMES = [float(x) for x in args.t.split(",")]
def to_npz(path, cam):
    """multilayer EXR -> small npz for look_b.py; the EXR (100 MB) is deleted."""
    import OpenImageIO as oiio
    path = path if os.path.exists(path) else path + ".exr"
    f = oiio.ImageInput.open(path); out = {}; k = 0
    while f.seek_subimage(k, 0):                      # Blender 5 writes one part per pass
        sp = f.spec(); a = f.read_image(k, 0, 0, sp.nchannels, "float"); k += 1; got = {}
        for i, ch in enumerate(sp.channelnames):      # ViewLayer.Depth.Z, ViewLayer.Normal.X ... or only X with the part name
            q = ch.split("."); p = q[-2] if len(q) > 1 else sp.getattribute("name").split(".")[-1]
            got.setdefault(p.replace(" ", ""), []).append((("RGBA" if q[-1] in "RGBA" else "XYZ" + q[-1]).index(q[-1]), i))
        for p, v in got.items():
            out[p] = a[:, :, [i for _, i in sorted(v)][:3]].astype("f4" if p in ("Position", "Depth") else "f2")
    f.close()
    assert {"Combined", "Depth", "Normal", "Position"} <= set(out), sorted(out)
    np.savez(path[:-4] + ".npz", Cam=np.array(cam.matrix_world.to_3x3(), "f4"), Eye=np.array(cam.location, "f4"), Tan=math.tan(cam.data.angle / 2), **out)
    os.remove(path)


GAMES = ("eden.exe", "sotn.exe", "ryujinx.exe", "duckstation", "xemu.exe", "pcsx")
def gigabytes():
    """memory of this program"""
    if not WIN:
        import resource; return resource.getrusage(resource.RUSAGE_SELF).ru_maxrss / 2 ** 20      # the peak, from KB
    a = (ctypes.c_size_t * 10)();ctypes.windll.kernel32.K32GetProcessMemoryInfo(ctypes.c_void_p(-1), a, 80); return a[9] / 2 ** 30


def programs():
    """{number: name} of all running programs. Not tasklist: on a busy computer it hangs for minutes"""
    k = ctypes.windll.kernel32; k.CreateToolhelp32Snapshot.restype = ctypes.c_void_p; h = ctypes.c_void_p(k.CreateToolhelp32Snapshot(2, 0)); e = ctypes.create_string_buffer(568); out = {}
    ctypes.memmove(e, (568).to_bytes(4, "little"), 4); more = k.Process32FirstW(h, e)
    while more: out[int.from_bytes(e.raw[8:12], "little")] = e.raw[44:564].decode("utf-16-le", "replace").split("\0")[0].lower(); more = k.Process32NextW(h, e)
    k.CloseHandle(h); return out


def idle():
    """seconds since the owner touched the keyboard or the mouse"""
    a = (ctypes.c_uint32 * 2)(8, 0); ctypes.windll.user32.GetLastInputInfo(a); return (ctypes.windll.kernel32.GetTickCount() - a[1]) % 2 ** 32 / 1000


def step_aside():
    """a render and a game together make the graphics driver restart, and both die: wait until the game is closed.
    A game that stays open for 40 minutes while nobody is at the computer was forgotten: go on. tmp/pause (fresh) = a hidden game test runs"""
    if not WIN: return      # the check of running games uses Windows tools
    forgotten = os.path.join(HERE, "tmp", "forgotten"); pause = os.path.join(HERE, "tmp", "pause")
    def busy():
        if os.path.exists(pause) and time.time() - os.path.getmtime(pause) < 3600: return "pause", "pause"
        old = open(forgotten).read().split() if os.path.exists(forgotten) else []
        return next(((str(i), n) for i, n in programs().items() if any(g in n for g in GAMES) and str(i) not in old), None)
    g = busy(); waited = 0
    if g:
        print(f"NOTE waits for {g} {time.strftime('%H:%M')}")
        while g := busy():
            time.sleep(20); waited += 20 if idle() > 600 and g[0] != "pause" else 0
            if waited > 2400: open(forgotten, "a").write(g[0] + " "); waited = 0
        print(f"NOTE goes on {time.strftime('%H:%M')}")


def clay(col):
    w = bpy.data.worlds.new("w"); bpy.context.scene.world = w; w.use_nodes = True
    next(n for n in w.node_tree.nodes if n.type == "BACKGROUND").inputs["Color"].default_value = (.35, .37, .42, 1)
    d = bpy.data.lights.new("key", "SUN"); d.energy = 3
    o = bpy.data.objects.new("key", d); col.objects.link(o)
    o.rotation_euler = Vector((-.8, -.6, .5)).to_track_quat("Z", "Y").to_euler()


def main():
    t0 = time.time()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene; col = sc.collection
    shot = args.shot or ("orbit" if TIMES[0] < 41 else "towers"); S = shots.SHOTS[shot]
    keep = bpy.data.collections.new("castle")
    if S["castle"] and not args.no_castle:
        import overgrow, scan; overgrow.FAR = shot in ("lakeA", "lakeT", "end"); scan.HALF |= overgrow.FAR
        castle.build(keep)
        if shot != "inverted":
            col.children.link(keep)
        if S["castle"] == 2:                           # the second castle: the same model, upside down
            o = bpy.data.objects.new("castle2", None); col.objects.link(o)
            o.instance_type = "COLLECTION"; o.instance_collection = keep; o.matrix_world = Matrix(shots.castle2(shot))
    mods = []
    if args.clay or args.no_env:
        clay(col)
    names = args.mods.split(",") if args.mods else S["mods"]
    for name in names if not (args.clay or args.no_env) else [m for m in names if m == "shore"]:
        m = importlib.import_module(name); m.build(col, shot); mods.append(m)
    print(f"BUILD {time.time() - t0:.1f}s shot={shot} castle_tris={castle.tri_count(keep)} memory {gigabytes():.1f} GB")

    path = mods[0].camera if mods and hasattr(mods[0], "camera") else shots.camera(shot)   # map and under bring their own camera
    cam = bpy.data.cameras.new("cam"); co = bpy.data.objects.new("cam", cam); col.objects.link(co); sc.camera = co
    cam.sensor_fit = "VERTICAL"; cam.clip_end = 30000

    sc.render.engine = "CYCLES"
    if not args.cpu:
        prefs = bpy.context.preferences.addons["cycles"].preferences
        prefs.compute_device_type = "OPTIX"; prefs.get_devices()
        for d in prefs.devices:
            d.use = d.type == "OPTIX"
    cy = sc.cycles
    cy.device = "GPU"; cy.samples = args.spp; cy.use_denoising = True; cy.denoising_use_gpu = True      # on the processor it takes 15 s a frame
    if args.cpu: cy.device = "CPU"; cy.denoising_use_gpu = False; sc.render.threads_mode = "FIXED"; sc.render.threads = int(os.environ.get("THREADS", 8))     # small test pictures while a game uses the graphics card
    cy.max_bounces = 6; cy.use_adaptive_sampling = True; cy.adaptive_threshold = args.noise; cy.adaptive_min_samples = 0 if args.noise == .01 else 8 if args.noise >= .07 else 24
    sc.render.use_persistent_data = True
    bpy.context.preferences.filepaths.texture_cache_directory = os.path.join(HERE, "cache", "tx"); sc.render.use_auto_generate_texture_cache = True      # only the parts of the photographs that are seen: several GB less
    sc.render.resolution_x, sc.render.resolution_y = map(int, args.res.split("x"))
    sc.render.image_settings.color_depth = "16"         # dark skies show steps in 8 bits
    if shot == "map":                                  # the lake is seen through the holes of the paper
        sc.render.film_transparent = True; sc.render.image_settings.color_mode = "RGBA"
    sc.view_settings.view_transform = "Standard" if args.clay else getattr(mods[0], "TONE", "AgX") if mods else "AgX"
    if sc.view_settings.view_transform == "AgX": sc.view_settings.look = getattr(mods[0], "LOOK", "AgX - High Contrast") if mods else "None"
    if args.exr:
        vl = sc.view_layers[0]
        for p in ("use_pass_z", "use_pass_normal", "use_pass_position", "use_pass_diffuse_direct", "use_pass_diffuse_indirect", "use_pass_diffuse_color",
                  "use_pass_ambient_occlusion", "use_pass_object_index"):
            setattr(vl, p, True)
        img = sc.render.image_settings
        if hasattr(img, "media_type"):
            img.media_type = "MULTI_LAYER_IMAGE"
        img.file_format = "OPEN_EXR_MULTILAYER"; img.color_depth = "16"

    def aim(t, frame=None):
        eye, look, up, hfov = path(t)
        look, up = Vector(look), Vector(up); right = look.cross(up)
        co.location = eye
        co.rotation_mode = "QUATERNION"
        q = Matrix((right, up, -look)).transposed().to_quaternion()
        if frame is not None and frame != TIMES[0] and co.rotation_quaternion.dot(q) < 0:
            q.negate()
        co.rotation_quaternion = q
        cam.angle = 2 * math.atan(math.tan(math.radians(hfov) / 2) * .75)   # vertical field of the 4:3 movie frame
        if frame is not None:
            co.keyframe_insert("location", frame=frame); co.keyframe_insert("rotation_quaternion", frame=frame)

    if args.blur and path:
        sc.render.use_motion_blur = True; sc.render.motion_blur_shutter = .5
    for t in TIMES:
        n = round(t * shots.FPS)
        png = os.path.abspath(args.out.replace("{t}", f"{t:05.2f}").replace("{n}", f"{n:05d}"))
        if args.skip and os.path.exists(os.path.join(HERE, "tmp", "hold")): print("NOTE hold"); break      # touch tmp/hold ends the long renders after this frame
        if args.skip and os.path.exists(png):
            continue
        if args.blur and path:
            co.animation_data_clear()
            cut = getattr(mods[0], "CUT", -1) if mods else -1
            for k in (-1, 1, 0):
                near = t + k / shots.FPS; aim(near if (near < cut) == (t < cut) else t, n + k)      # the blur must not mix the cameras of two shots
            for c in ([] if co.animation_data is None else getattr(co.animation_data.action, "fcurves", [])):
                for p in c.keyframe_points:
                    p.interpolation = "LINEAR"
            sc.frame_set(n)
        elif path:
            aim(t)
        for m in mods:
            m.update(t)
        args.cpu or step_aside(); sc.render.filepath = png[:-4] + ".exr" if args.exr else png
        t1 = time.time()
        bpy.ops.render.render(write_still=True)
        if args.exr:                                  # one render gives the picture and the passes
            to_npz(sc.render.filepath, co)
            img.media_type = "IMAGE"; img.file_format = "PNG"
            bpy.data.images["Render Result"].save_render(png, scene=sc)
            img.media_type = "MULTI_LAYER_IMAGE"; img.file_format = "OPEN_EXR_MULTILAYER"; img.color_depth = "16"
        print(f"RENDER {time.time() - t1:.1f}s {gigabytes():.1f} GB -> {sc.render.filepath}")
    if os.environ.get("LIVE"):                         # look development: the scene stays in memory, live.sh sends python to it
        box = os.environ["LIVE"]; G = dict(globals(), sc=sc, col=col, co=co, cam=cam, mods=mods, aim=aim)
        def shot_at(t, out, res=None, spp=None):
            if res: sc.render.resolution_x, sc.render.resolution_y = res
            if spp: cy.samples = spp
            aim(t); [m.update(t) for m in mods]; args.cpu or step_aside(); sc.render.filepath = os.path.abspath(out); t1 = time.time(); bpy.ops.render.render(write_still=True); print(f"RENDER {time.time() - t1:.1f}s", flush=True)
        G["shot_at"] = shot_at; import traceback
        while not os.path.exists(box + "/quit"):
            if os.path.exists(box + "/cmd.py"):
                code = open(box + "/cmd.py", encoding="utf-8").read(); os.remove(box + "/cmd.py")
                try: exec(compile(code, "cmd", "exec"), G)
                except Exception: traceback.print_exc()
                sys.stdout.flush(); sys.stderr.flush(); open(box + "/done", "w").close()
            time.sleep(.2)


main()
sys.stdout.flush(); sys.stderr.flush(); os._exit(0)      # Blender needs more than a minute to free a big scene on a loaded computer; the frames are on the disk already
