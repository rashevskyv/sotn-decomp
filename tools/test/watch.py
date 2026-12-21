#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Background regression runner (tools/test/README_CI.md). Stdlib only.

Every N minutes it looks at the tip of every local branch and every worktree
of this repository. A tip it has not tested yet is checked out into one
scratch worktree (default ~/sotn/ci-scratch), the offline suite
(tools/test/run.py offline) runs there, and the result is compared with the
last run of the base branch (switch). Reports: <reports>/<branch>-<hash>.json
and .md, and <reports>/latest.md for all branches.

Rules: one core (affinity + nice 19), never while ~/sotn/.heavy.lock is held,
stops when <reports>/STOP exists (also in the middle of a suite run). It never
touches another checkout: it only reads the main checkout for assets and
tools/psyz (symlinks in the scratch worktree).
"""
import argparse
import fcntl
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import time
from datetime import datetime
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
SOTN = Path.home() / "sotn"
LINKS = ("assets", "tools/psyz")  # untracked data of the main checkout the tests read
GAME_PATHS = ("src", "include", "CMakeLists.txt", "CMakePresets.json", "cmake")
LINE = re.compile(r"^(PASS|FAIL|SKIP) (\S+?)(?::\s?(.*))?$")

stop_flag = False


def log(*a):
    print(datetime.now().strftime("%Y-%m-%d %H:%M:%S"), *a, flush=True)


def git(*args, cwd=REPO, check=True):
    r = subprocess.run(["git", *args], cwd=cwd, capture_output=True, text=True)
    if check and r.returncode:
        raise RuntimeError("git %s: %s" % (" ".join(args), (r.stderr or r.stdout).strip()[-400:]))
    return r.stdout


def heavy_lock_free(lock):
    """True if nobody holds the heavy-build lock now (it is not kept)."""
    with open(lock, "a") as f:
        try:
            fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            return False
        return True


def main_checkout():
    for line in git("worktree", "list", "--porcelain").splitlines():
        if line.startswith("worktree "):
            return Path(line[9:])  # the first entry is the main worktree


def tips(scratch, only):
    """{name: hash} of every local branch, and of every detached worktree."""
    out = {}
    for line in git("for-each-ref", "--format=%(refname:short) %(objectname) %(committerdate:unix)",
                    "refs/heads").splitlines():
        name, h, when = line.split()
        out[name] = (h, int(when))
    path = None
    for line in git("worktree", "list", "--porcelain").splitlines() + [""]:
        if line.startswith("worktree "):
            path, head, detached = Path(line[9:]), None, False
        elif line.startswith("HEAD "):
            head = line[5:]
        elif line == "detached":
            detached = True
        elif line == "" and path and detached and head and path != scratch:
            when = git("show", "-s", "--format=%ct", head, check=False).strip()
            out["detached-" + path.parent.name + "-" + path.name] = (head, int(when or 0))
    if only:
        out = {k: v for k, v in out.items() if k in only}
    return out


def safe(name):
    return re.sub(r"[^A-Za-z0-9._-]", "_", name)


def parse(text):
    """The output of run.py into {test: {status, detail}}."""
    res, cur = {}, None
    for line in text.splitlines():
        m = LINE.match(line)
        if m:
            cur = m.group(2)
            res[cur] = {"status": m.group(1), "detail": m.group(3) or ""}
        elif cur and not line.startswith("failed:"):
            res[cur]["detail"] += "\n" + line
    return res


def tail(text, lines=30, chars=3000):
    return "\n".join(text.strip().splitlines()[-lines:])[-chars:]


class Runner:
    def __init__(self, a):
        self.a = a
        self.reports = Path(a.reports).expanduser()
        self.scratch = Path(a.scratch).expanduser()
        self.lock = Path(a.lock).expanduser()
        self.main = main_checkout()
        self.state_file = self.reports / "state.json"
        self.state = {"tested": {}, "reports": {}, "base": None}
        if self.state_file.exists():
            self.state.update(json.loads(self.state_file.read_text()))

    # ---- helpers
    def stopped(self):
        return stop_flag or (self.reports / "STOP").exists()

    def save(self):
        tmp = self.state_file.with_suffix(".tmp")
        tmp.write_text(json.dumps(self.state, indent=1))
        tmp.replace(self.state_file)

    def run_child(self, cmd, cwd, timeout, env=None):
        """(returncode, output); kills the child on STOP or timeout (rc None)."""
        p = subprocess.Popen(cmd, cwd=cwd, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             text=True, errors="replace", start_new_session=True)
        end = time.time() + timeout
        while True:
            try:
                out, _ = p.communicate(timeout=2)
                return p.returncode, out
            except subprocess.TimeoutExpired:
                if self.stopped() or time.time() > end:
                    os.killpg(p.pid, signal.SIGKILL)  # the whole group: ninja, cc, tests
                    out, _ = p.communicate()
                    return None, out + ("\n[killed: STOP]" if self.stopped() else "\n[killed: timeout]")

    # ---- the scratch worktree
    def links(self):
        for rel in LINKS:
            src, dst = self.main / rel, self.scratch / rel
            if not src.exists():
                continue
            if dst.is_dir() and not dst.is_symlink() and not any(dst.iterdir()):
                dst.rmdir()  # the empty folder of a submodule
            if not dst.exists() and not dst.is_symlink():
                dst.parent.mkdir(parents=True, exist_ok=True)
                dst.symlink_to(src)

    def checkout(self, h):
        if not (self.scratch / ".git").exists():
            git("worktree", "add", "--detach", "--force", str(self.scratch), h)
        else:
            for rel in LINKS:  # git must not meet our links
                if (self.scratch / rel).is_symlink():
                    (self.scratch / rel).unlink()
            git("checkout", "-q", "-f", "--detach", h, cwd=self.scratch)
            git("clean", "-fdq", cwd=self.scratch)
        self.links()

    # ---- the game binary (only if the scratch folder has a configured build)
    def game(self, h):
        """'absent', 'fresh', 'stale', 'built', 'postponed' or 'failed: ...'."""
        bdir = self.scratch / "build" / "linux-static"
        mark = bdir / ".ci_built_hash"
        if not (bdir / "build.ninja").exists():
            return "absent", None
        built = mark.read_text().strip() if mark.exists() else ""
        if built == h and (bdir / "sotn").exists():
            return "fresh", None
        changed = built == "" or subprocess.run(
            ["git", "diff", "--quiet", built, h, "--", *GAME_PATHS], cwd=self.scratch).returncode != 0
        if not changed:
            mark.write_text(h)
            return "fresh", None
        with open(self.lock, "a") as lk:
            try:
                fcntl.flock(lk, fcntl.LOCK_EX | fcntl.LOCK_NB)  # flock -n: never wait
            except OSError:
                return "postponed", None
            log("game build of", h[:9])
            rc, out = self.run_child(["nice", "-n", "19", "cmake", "--build", str(bdir), "-j", "1", "--target", "sotn"],
                                     self.scratch, self.a.build_timeout)
        if rc == 0:
            mark.write_text(h)
            return "built", None
        return "failed", tail(out, 40)

    # ---- one branch
    def test(self, name, h):
        t0 = time.time()
        self.checkout(h)
        game, game_log = self.game(h)
        if game == "postponed":
            return None
        stale = self.scratch / "build" / "linux-static" / "sotn"
        hidden = stale.with_name("sotn.ci-hidden")
        if game in ("failed",) and stale.exists():  # an old binary must not be tested against new code
            stale.rename(hidden)
        env = dict(os.environ, MAKEFLAGS="-j1", CMAKE_BUILD_PARALLEL_LEVEL="1", PYTHONDONTWRITEBYTECODE="1")
        try:
            rc, out = self.run_child([sys.executable, "-u", "tools/test/run.py", "offline"], self.scratch,
                                     self.a.timeout, env)
        finally:
            if hidden.exists():
                hidden.rename(stale)
        if self.stopped() and rc is None:
            return None
        res = parse(out)
        if game == "failed":
            res["_game_build"] = {"status": "FAIL", "detail": game_log}
        if rc is None:
            res["_suite"] = {"status": "FAIL", "detail": tail(out)}
        elif not res or (rc not in (0, 1)) or (rc == 1 and not any(r["status"] == "FAIL" for r in res.values())):
            res["_suite"] = {"status": "FAIL", "detail": "exit code %s\n%s" % (rc, tail(out))}
        return {"branch": name, "hash": h, "short": h[:9], "when": datetime.now().isoformat(timespec="seconds"),
                "seconds": round(time.time() - t0), "game_binary": game, "tests": res}

    def compare(self, rep):
        base = self.state["base"]
        rep["base_hash"] = base["hash"] if base else None
        bres = base["status"] if base else {}
        fails = sorted(n for n, r in rep["tests"].items() if r["status"] == "FAIL")
        rep["new_failures"] = [n for n in fails if bres.get(n) != "FAIL"]
        rep["fixed"] = sorted(n for n, s in bres.items() if s == "FAIL" and rep["tests"].get(n, {}).get("status") == "PASS")
        c = {"PASS": 0, "FAIL": 0, "SKIP": 0}
        for r in rep["tests"].values():
            c[r["status"]] += 1
        rep["counts"] = c

    def write(self, rep):
        stem = "%s-%s" % (safe(rep["branch"]), rep["short"])
        (self.reports / (stem + ".json")).write_text(json.dumps(rep, indent=1))
        c = rep["counts"]
        md = ["# %s @ %s" % (rep["branch"], rep["short"]), "",
              "- when: %s (%ss), game binary: %s" % (rep["when"], rep["seconds"], rep["game_binary"]),
              "- PASS %d, FAIL %d, SKIP %d; compared with %s (%s)" % (
                  c["PASS"], c["FAIL"], c["SKIP"], self.a.base, (rep["base_hash"] or "none")[:9]),
              "- NEW failures: %s" % (", ".join(rep["new_failures"]) or "none"),
              "- fixed against base: %s" % (", ".join(rep["fixed"]) or "none"), ""]
        for n, r in sorted(rep["tests"].items()):
            if r["status"] == "FAIL":
                md += ["## %s %s" % ("NEW FAIL" if n in rep["new_failures"] else "FAIL (also in base)", n),
                       "```", tail(r["detail"]), "```", ""]
        skips = ["- %s: %s" % (n, r["detail"].splitlines()[0][:100] if r["detail"] else "")
                 for n, r in sorted(rep["tests"].items()) if r["status"] == "SKIP"]
        if skips:
            md += ["## SKIP", *skips, ""]
        (self.reports / (stem + ".md")).write_text("\n".join(md))
        self.state["reports"][rep["branch"]] = stem

    def latest(self, current):
        rows, new = [], []
        for name in sorted(current):
            stem = self.state["reports"].get(name)
            f = self.reports / (stem + ".json") if stem else None
            if not f or not f.exists():
                rows.append("| %s | %s | not tested yet | | |" % (name, current[name][0][:9]))
                continue
            rep = json.loads(f.read_text())
            c = rep["counts"]
            old = " (old tip)" if rep["hash"] != current[name][0] else ""
            rows.append("| %s | %s%s | %d / %d / %d | %s | %s |" % (
                name, rep["short"], old, c["PASS"], c["FAIL"], c["SKIP"],
                ", ".join(rep["new_failures"]) or "-", rep["when"]))
            if rep["new_failures"]:
                new.append((name, rep))
        md = ["# CI latest (%s)" % datetime.now().strftime("%Y-%m-%d %H:%M:%S"), "",
              "Base: %s at %s. NEW = failing here, not failing in the base run." % (
                  self.a.base, (self.state["base"] or {}).get("hash", "none")[:9]), "",
              "| branch | tip | pass / fail / skip | NEW failures | tested |", "|---|---|---|---|---|", *rows, ""]
        for name, rep in new:
            for n in rep["new_failures"]:
                md += ["## %s: NEW failure %s" % (name, n), "```", tail(rep["tests"][n]["detail"]), "```", ""]
        (self.reports / "latest.md").write_text("\n".join(md))

    # ---- a round
    def round(self):
        cur = tips(self.scratch, self.a.branch)
        todo = [n for n, (h, _) in cur.items() if self.state["tested"].get(n) != h]
        todo.sort(key=lambda n: (n != self.a.base, -cur[n][1]))  # the base first, then the newest
        done = 0
        for name in todo:
            if self.stopped():
                break
            if done >= self.a.max_per_round:
                break
            if not heavy_lock_free(self.lock):
                log("heavy lock held: round ends")
                break
            h = cur[name][0]
            twin = next((n for n in cur if n != name and cur[n][0] == h and self.state["tested"].get(n) == h
                         and n in self.state["reports"]), None)
            if twin:  # the same commit as a tested branch: same result
                rep = json.loads((self.reports / (self.state["reports"][twin] + ".json")).read_text())
                rep["branch"] = name
                log(name, h[:9], "= tip of", twin)
            else:
                log("testing", name, h[:9])
                try:
                    rep = self.test(name, h)
                except Exception as e:  # a broken checkout must not stop the watcher
                    log("error on", name, e)
                    self.state["tested"][name] = h
                    self.save()
                    continue
                if rep is None:
                    log("postponed or stopped:", name)
                    continue
                done += 1
            self.compare(rep)  # before the base moves: a regression of the base itself shows
            # the base is the last known-good run: a base run with new failures does not replace it
            if name == self.a.base and (self.state["base"] is None or not rep["new_failures"]):
                self.state["base"] = {"hash": h, "status": {n: r["status"] for n, r in rep["tests"].items()}}
            self.write(rep)
            self.state["tested"][name] = h
            self.save()
            log(name, rep["counts"], "NEW:", rep["new_failures"] or "none")
        self.state["tested"] = {n: h for n, h in self.state["tested"].items() if n in cur}
        self.save()
        self.latest(cur)
        return sum(1 for n in todo if self.state["tested"].get(n) != cur[n][0])


def main():
    global stop_flag
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--interval", type=float, default=5, help="minutes between rounds (default 5)")
    ap.add_argument("--base", default="switch")
    ap.add_argument("--reports", default=str(SOTN / "ci-reports"))
    ap.add_argument("--scratch", default=str(SOTN / "ci-scratch"))
    ap.add_argument("--lock", default=str(SOTN / ".heavy.lock"))
    ap.add_argument("--max-per-round", type=int, default=4, help="new tips tested per round (default 4)")
    ap.add_argument("--timeout", type=int, default=1800, help="seconds for one suite run")
    ap.add_argument("--build-timeout", type=int, default=3600, help="seconds for one game build")
    ap.add_argument("--branch", action="append", help="only this branch (repeatable; for a try-out)")
    ap.add_argument("--once", action="store_true", help="one round, then exit")
    a = ap.parse_args()

    os.nice(19)
    try:  # one core
        os.sched_setaffinity(0, {max(os.sched_getaffinity(0))})
    except (AttributeError, OSError):
        pass
    reports = Path(a.reports).expanduser()
    reports.mkdir(parents=True, exist_ok=True)
    if (reports / "STOP").exists():
        sys.exit("%s exists: remove it to start" % (reports / "STOP"))
    pidf = reports / "watch.pid"
    if pidf.exists():
        try:
            os.kill(int(pidf.read_text()), 0)
            sys.exit("already running, pid %s" % pidf.read_text().strip())
        except (ValueError, ProcessLookupError, PermissionError):
            pass
    pidf.write_text(str(os.getpid()))
    signal.signal(signal.SIGTERM, lambda *_: globals().update(stop_flag=True))
    signal.signal(signal.SIGINT, lambda *_: globals().update(stop_flag=True))
    run = Runner(a)
    log("watching %s every %s min, reports in %s, pid %d" % (REPO, a.interval, reports, os.getpid()))
    try:
        while not run.stopped():
            if heavy_lock_free(run.lock):
                try:
                    left = run.round()
                except Exception as e:
                    log("round failed:", e)
                    left = 0
                if left:
                    log("%d tips wait for the next round" % left)
            else:
                log("heavy lock held: round skipped")
            if a.once:
                break
            end = time.time() + a.interval * 60
            while time.time() < end and not run.stopped():
                time.sleep(2)
    finally:
        pidf.unlink(missing_ok=True)
        log("stopped" + (" (STOP file)" if (reports / "STOP").exists() else ""))


if __name__ == "__main__":
    main()
