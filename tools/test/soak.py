#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Soak test: a scripted random "player" presses the game's own keys for a long time.
Meant for a sanitizer build (ASan + UBSan, build/asan); hidden (Xvfb, dummy audio).

usage: soak.py <mode> <outdir> <minutes> [seed]
modes: walk   new game, cheats on, walk and warp to many rooms and bosses by the cheat map
       menus  title menu, file select, port menu: random button presses on every page
       lang   play, change the language in the port menu, Restart, again (en, uk, es)
       loop   cheats off: pause menu, soft reset, rewind, death and game over, warp
env:   SOTN_TEST_DIR  private copy (tools/test/setup.sh), default ~/sotn/tmp/c213t_<mode>
       SOTN_TEST_DISPLAY  Xvfb display, default :1xx by mode
Output: <outdir>/game.log, asan.*, ubsan.* (the sanitizer reports), result.txt.
Exit code 0: the game ran to the end without a crash. 1: a crash or a sanitizer report.
"""
import glob
import os
import random
import shlex
import subprocess
import sys
import time

if len(sys.argv) < 4:
    sys.exit(__doc__)
MODE, OUT, MINUTES = sys.argv[1], os.path.abspath(sys.argv[2]), float(sys.argv[3])
rnd = random.Random(int(sys.argv[4]) if len(sys.argv) > 4 else 1)
T = os.path.expanduser(os.environ.get("SOTN_TEST_DIR", "~/sotn/tmp/c213t_" + MODE))
DISP = os.environ.get("SOTN_TEST_DISPLAY", ":%d" % (110 + ["walk", "menus", "lang", "loop"].index(MODE)))
os.makedirs(OUT, exist_ok=True)
INI = os.path.join(OUT, "soak.ini")
CHEATS = {"walk": "cheat_skip_prologue=1\ncheat_refill=1\ncheat_invincible=1\ncheat_walls=0\ncheat_items=1\ncheat_map=1\ncheat_max_level=1\n",
          "menus": "", "lang": "cheat_skip_prologue=1\ncheat_refill=1\ncheat_invincible=1\ncheat_map=1\n", "loop": "cheat_skip_prologue=1\ncheat_map=1\ncheat_items=1\n"}[MODE]
env = {k: v for k, v in os.environ.items() if k not in ("WAYLAND_DISPLAY", "DISPLAY")}
env.update(DISPLAY=DISP, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="x11",
           ASAN_OPTIONS="detect_leaks=1:log_path=%s/asan:print_stats=0:malloc_context_size=30" % OUT,
           UBSAN_OPTIONS="print_stacktrace=1:log_path=%s/ubsan" % OUT)
LANGS = ["en", "uk", "es"]
state = {"lang": 0, "crashes": 0, "starts": 0}


def write_ini():
    open(INI, "w").write("scale=1\nlanguage=%s\nfullscreen=0\nhd_textures=1\nmusic_files=0\n%s" %
                         (LANGS[state["lang"]], CHEATS))


def x(*a):
    subprocess.run(["xdotool"] + list(a), env=env, stderr=subprocess.DEVNULL)


def tap(*keys, gap=0.25):
    for k in keys:
        x("keydown", k)
        time.sleep(0.12)
        x("keyup", k)
        time.sleep(gap)


def hold(keys, sec):
    ks = keys.split("+")
    x("keydown", *ks)
    time.sleep(sec)
    x("keyup", *ks)
    time.sleep(0.2)


xv = subprocess.Popen(["Xvfb", DISP, "-screen", "0", "640x480x24", "-nolisten", "tcp"], stderr=subprocess.DEVNULL)
time.sleep(1.5)
log = open(os.path.join(OUT, "game.log"), "a")
g = None


def pids():
    """The game pids: ours, and after a menu Restart the new one (found by its own ini path)."""
    r = subprocess.run(["pgrep", "-f", "^" + T + "/sotn --ini " + INI], capture_output=True, text=True)
    return [int(p) for p in r.stdout.split()]


def start():
    global g
    write_ini()
    state["starts"] += 1
    state["teleport_row"] = False
    g = subprocess.Popen([T + "/sotn", "--ini", INI], cwd=T, env=env, stdout=log, stderr=subprocess.STDOUT)
    time.sleep(20)
    wid = subprocess.run(["xdotool", "search", "--pid", str(g.pid)], env=env, capture_output=True, text=True).stdout.split()
    for w in wid:
        x("windowmove", w, "0", "0")
        x("windowsize", w, "640", "480")


def alive():
    if g.poll() is None:
        return True
    ps = pids()  # a menu Restart: the old process ended, the new one runs
    return bool(ps) and g.poll() == 0


def boot_new():
    """Title -> file select -> name entry -> Player select -> Alucard -> first room."""
    tap("Return"); time.sleep(6)
    tap("x"); time.sleep(5)
    tap("x"); time.sleep(5)
    tap("x"); time.sleep(5)
    tap("x"); time.sleep(1)
    tap("Return"); time.sleep(8)
    tap("x"); time.sleep(30)
    tap("Return"); time.sleep(15)


def menu_open():
    hold("1+2", 0.3)
    time.sleep(0.8)


def warp(listmode=False):
    """Port menu -> Cheats -> Teleport -> a random room of the map (or the list)."""
    menu_open()
    if not state.get("teleport_row"):  # the menu opens where it was closed: on Teleport
        tap(*["Down"] * 4); tap("x"); time.sleep(0.5)
        tap(*["Down"] * 7)
        state["teleport_row"] = True
    tap("x"); time.sleep(2)
    if listmode:
        tap("d"); time.sleep(1)
        tap(*[rnd.choice(["Down", "Down", "Up"])] * rnd.randint(1, 25))
        if rnd.random() < 0.3:
            tap(rnd.choice(["Left", "Right"]))
    else:
        for _ in range(rnd.randint(1, 14)):
            tap(rnd.choice(["Up", "Down", "Left", "Right"]), gap=0.1)
        if rnd.random() < 0.2:
            tap("q", "r")
    tap("x"); time.sleep(1.2)
    tap("x"); time.sleep(5)


PLAY = ["Left", "Right", "Up", "Down", "x", "z", "d", "s", "q", "r", "w", "e"]


def play(sec, extra=None):
    end = time.time() + sec
    while time.time() < end and alive():
        r = rnd.random()
        if r < 0.5:
            hold(rnd.choice(["Left", "Right", "Left+x", "Right+x", "Right+z", "Left+z", "Down+z", "Up+x"]), rnd.uniform(0.3, 2.0))
        elif r < 0.8:
            tap(*[rnd.choice(PLAY) for _ in range(rnd.randint(1, 4))], gap=0.1)
        elif r < 0.9:
            hold("Down+z+x", 0.4)
        else:
            tap(*rnd.choice([["Up", "z"], ["Down", "Right", "z"], ["Down", "Down", "Right", "z"], ["Right", "Down", "Right", "Down", "z"]]), gap=0.06)
        if extra and rnd.random() < extra[0]:
            extra[1]()


def pause_menu():
    tap("Return"); time.sleep(1)
    for _ in range(rnd.randint(2, 12)):
        tap(rnd.choice(["Up", "Down", "Left", "Right", "x", "d", "s", "q", "r"]), gap=0.2)
    tap("Return"); time.sleep(0.5)
    tap("d", "d", "d")


def rewind():
    hold("F9", rnd.uniform(0.5, 4))  # the rewind key of a keyboard


MENU_KEYS = ["Up", "Down", "Left", "Right", "x", "x", "d", "Return", "s", "z", "BackSpace", "q", "r"]


def menus_step():
    r = rnd.random()
    if r < 0.08:
        menu_open()
    elif r < 0.12:
        hold(rnd.choice(["1+2", "x+d", "Down+x"]), rnd.uniform(0.1, 1.0))
    else:
        tap(*[rnd.choice(MENU_KEYS) for _ in range(rnd.randint(1, 6))], gap=rnd.choice([0.1, 0.3, 0.6]))


def lang_switch():
    """Port menu -> Language and sound -> Language: next value; then Restart."""
    menu_open()
    tap("Down"); tap("x"); time.sleep(0.5)
    tap("Right"); time.sleep(0.5)
    tap("d"); time.sleep(0.5)
    tap(*["Down"] * 5); tap("x"); time.sleep(3)
    state["lang"] = (state["lang"] + 1) % 3
    state["teleport_row"] = False  # a new process: the menu starts at the top
    state["starts"] += 1
    time.sleep(10)


def death_dance():
    play(rnd.uniform(5, 20))
    if rnd.random() < 0.3:
        hold("q+w+r+e+Return+BackSpace", 1.5)  # PS1 soft reset
        time.sleep(15)
        tap("Return", "x", "x")


def main():
    deadline = time.time() + MINUTES * 60
    start()
    if MODE == "menus":
        tap("Return")
    else:
        boot_new()
    n = 0
    while time.time() < deadline:
        if not alive():
            state["crashes"] += 1
            open(os.path.join(OUT, "result.txt"), "a").write("game ended early: code %s at iteration %d, after %.0f s\n" % (g.returncode, n, time.time() - (deadline - MINUTES * 60)))
            if state["crashes"] > 6:
                break
            if MODE != "menus":
                start()
                boot_new()
            else:
                start()
            continue
        n += 1
        if MODE == "walk":
            play(rnd.uniform(6, 14))
            warp(listmode=rnd.random() < 0.35)
        elif MODE == "menus":
            for _ in range(20):
                menus_step()
        elif MODE == "lang":
            play(60, (0.02, pause_menu))
            lang_switch()
            start_pid_wait()
            boot_new()
        elif MODE == "loop":
            warp(listmode=rnd.random() < 0.5)
            play(rnd.uniform(20, 40), (0.08, lambda: rnd.choice([pause_menu, rewind, rewind])()))
            if rnd.random() < 0.3:
                death_dance()
    return n


def start_pid_wait():
    global g
    t0 = time.time()
    while time.time() - t0 < 30 and not pids():
        time.sleep(1)


def finish():
    ps = pids()
    for p in ps:  # our own game process (and a Restart child), found by the unique ini path
        try:
            os.kill(p, 15)
        except OSError:
            pass
    try:
        g.wait(60)
    except subprocess.TimeoutExpired:
        g.kill()
    time.sleep(20)
    xv.terminate()


iters = main()
finish()
rep = sorted(glob.glob(OUT + "/asan.*") + glob.glob(OUT + "/ubsan.*"))
glog = open(os.path.join(OUT, "game.log"), errors="replace").read()
bad = state["crashes"] or rep or "runtime error:" in glog or "ERROR: AddressSanitizer" in glog or "LeakSanitizer" in glog
open(os.path.join(OUT, "result.txt"), "a").write("mode %s: %d iterations, %d starts, %d early ends, reports: %s, exit code %s\n" %
                                                  (MODE, iters, state["starts"], state["crashes"], [os.path.basename(r) for r in rep], g.returncode))
sys.exit(1 if bad else 0)
