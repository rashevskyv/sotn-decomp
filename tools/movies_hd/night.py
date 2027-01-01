"""python night.py     renders everything that is left and builds the movies, one job after another, without any help.
It can be stopped (Ctrl+C or the file tmp/hold) and started again: finished frames stay. State: night.html, log: tmp/night.log
Order: TYK to the end, then every 4th, every 2nd (movies with 12 pictures a second) and all frames of OPN and END, then the old prints."""
import ctypes, os, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__)); os.chdir(HERE)
import cv2, numpy as np
import edit, shots
BASH = r"C:\Program Files\Git\bin\bash.exe"; D = "frames/final"; T0 = time.time(); note = "start"; speed = []
MOVIES = {m: [s for s in shots.SHOTS if shots.SHOTS[s]["movie"] == m] for m in ("TYK", "END", "OPN")}


def left(s, k):
    """frames of a shot that are still missing for every k-th frame (the same rule as movie.sh)"""
    S = shots.SHOTS[s]; a, b = (round(x * shots.FPS) for x in S["t"]); b = min(b, shots.LENGTH[S["movie"]] - 1)
    return [n for n in range(-(-a // k) * k, b + 1, k) if not os.path.exists(f"{D}/{s}/{n:05d}.png") and any(s == q for i in range(k) for q, _ in edit.layers(S["movie"], (n + i) / shots.FPS))]


def page():
    rows = ""
    for m, L in MOVIES.items():
        for s in L:
            n = len(left(s, 1)); done = len([f for f in os.listdir(f"{D}/{s}") if f.endswith(".png")]) if os.path.isdir(f"{D}/{s}") else 0
            rows += f"<tr><td>{m}<td>{s}<td><progress value={done} max={done + n}></progress><td>{done} / {done + n}"
    todo = sum(len(left(s, 1)) for L in MOVIES.values() for s in L); per = float(np.median(speed[-40:])) if speed else 0
    vids = "".join(f"<h3>{f}</h3><video controls preload=metadata src='out/{f}'></video>" for f in sorted(os.listdir("out")) if f.endswith("_new.mp4") or f.endswith("_film.mp4") or f.endswith("_12.mp4"))
    open("night.html", "w", encoding="utf8").write(f"""<!doctype html><meta charset=utf-8><meta http-equiv=refresh content=120><title>Рендер замку</title>
<style>body{{background:#111;color:#ddd;font:16px sans-serif;margin:2em;max-width:1100px}}td{{padding:4px 14px 4px 0}}progress{{width:320px}}video{{width:100%}}</style>
<h1>Рендер замку</h1><p>Стан на {time.strftime('%d.%m %H:%M')}: {note}<p>Лишилося кадрів: {todo}{f", близько {todo * per / 3600:.1f} год за {per:.0f} с на кадр" if per and todo else ""}<table>{rows}</table>{vids}""")


def say(x):
    global note
    note = x; print(time.strftime("%d.%m %H:%M:%S"), x, flush=True); page()


def free():
    a = (ctypes.c_uint64 * 8)(); a[0] = 64; ctypes.windll.kernel32.GlobalMemoryStatusEx(a); return a[2] / 2 ** 30      # GB
def memory():
    """WSL keeps memory that its programs gave back; compacting returns it to Windows. No build is touched"""
    if free() < 8:
        try: subprocess.run(["wsl", "-u", "root", "-e", "sh", "-c", "echo 1 > /proc/sys/vm/compact_memory"], timeout=240, stdin=subprocess.DEVNULL)
        except subprocess.TimeoutExpired: pass
        print("free memory", round(free(), 1), "GB", flush=True)


def kill():
    """only the Blender of this folder's final frames"""
    subprocess.run(["powershell", "-NoProfile", "-Command", "Get-CimInstance Win32_Process -Filter \"Name='blender.exe'\" | ? { $_.CommandLine -like '*scene.py*frames/final/*' } | % { Stop-Process -Id $_.ProcessId -Force }"], timeout=300)


def render(s, k):
    bad = 0
    while (todo := left(s, k)) and bad < 3 and not os.path.exists("tmp/hold"):
        memory(); say(f"рендер {s}, кожен {k}-й кадр, лишилося {len(todo)}"); last = n0 = len(todo); t = time.time()
        p = subprocess.Popen([BASH, "final.sh", s], env=dict(os.environ, STEP=str(k)), stdin=subprocess.DEVNULL)
        while p.poll() is None:
            time.sleep(20); n = len(left(s, k))
            if n < last: speed.extend([(time.time() - t) / (last - n)] * (last - n)); last = n; t = time.time(); page()
            elif time.time() - t > 5400: say(f"{s}: 90 хвилин без нового кадру, перезапуск"); kill(); t = time.time()
        bad = 0 if last < n0 else bad + 1
        if bad: time.sleep(300)
    if not left(s, k): sheet(s)


def sheet(s):
    F = sorted(os.listdir(f"{D}/{s}")); F = [F[i] for i in np.linspace(0, len(F) - 1, 12).astype(int)]
    I = [cv2.resize(cv2.imread(f"{D}/{s}/{f}"), (640, 360), interpolation=cv2.INTER_AREA) for f in F]
    cv2.imwrite(f"tmp/night_{s}.jpg", np.vstack([np.hstack(I[i:i + 3]) for i in range(0, 12, 3)]))


def movie(m, k, film=False):
    out = f"out/{m}_{'film' if film else 'new' if k == 1 else '12'}.mp4"
    if any(left(s, k) for s in MOVIES[m]) or os.path.exists(out) and os.path.getmtime(out) > max(os.path.getmtime(f"{D}/{s}/{f}") for s in MOVIES[m] for f in os.listdir(f"{D}/{s}")): return
    say(f"збираю {out}")
    r = subprocess.run([sys.executable, "edit.py", m, D, "tmp/night_movie.mp4", "--step", str(k)] + ["--film"] * film, stdin=subprocess.DEVNULL).returncode
    if r == 0: os.replace("tmp/night_movie.mp4", out)
    say(f"{out}: {'готово' if r == 0 else 'помилка, див. tmp/night.log'}")


def main():
    ctypes.windll.kernel32.SetThreadExecutionState(0x80000001)      # no sleep while this runs; the monitors may go off
    lock = ctypes.windll.kernel32.CreateMutexW(None, False, "castle_night"); assert ctypes.windll.kernel32.WaitForSingleObject(lock, 0) in (0, 0x80), "it runs already"
    for _ in range(3):                                              # again for what failed
        for s in MOVIES["TYK"]: render(s, 1)
        movie("TYK", 1)
        for k in (4, 2, 1):
            for s in ("lakeA", "under", "orbit", "towers", "end", "map"): render(s, k)
            for m in ("END", "OPN"):
                if k < 4: movie(m, k)
        for m in MOVIES: movie(m, 1, film=True)
        if os.path.exists("tmp/hold") or not any(left(s, 1) for L in MOVIES.values() for s in L): break
    n = sum(len(left(s, 1)) for L in MOVIES.values() for s in L)
    say("усе готово" if not n else f"зупинено, лишилося {n} кадрів")


if __name__ == "__main__":
    if sys.argv[1:] == ["check"]:                                   # counts and page only
        assert len(left("pair", 1)) == 0 and set(left("end", 4)) <= set(left("end", 1)); say("перевірка"); print({s: len(left(s, 1)) for L in MOVIES.values() for s in L}, "free", round(free(), 1), "GB")
    else: main()
