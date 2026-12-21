#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Link helpers of the WebAssembly build (cmake/web.cmake, docs/WEBDEV.md).

wasm_link.py ovl NAME OBJ_LIST OUT_OBJ OUT_ENTRY HEADER WASM_LD CC
    Pre-links one static module (overlay): the wasm twin of
    tools/psyz/psyz/cmake/vita_ovl_link.cmake. GNU ld -r -T and the objcopy
    symbol edits do not exist for wasm objects, so the same edits are made on
    the "linking" section of the merged object:
      - wasm-ld -r merges the module objects
      - every defined symbol becomes local, so modules that share sources
        with the host or with each other do not clash; undefined symbols
        still bind to the host
      - psyz_module_start/stop become psyzovl_<name>_start/stop
      - psyzovl_<name>_{data,bss}_{begin,end} mark the first and last
        writable segment; wasm-ld keeps the segments of one object in order
        inside .data and .bss, so the range is the module's own memory
        (vita_module_host.c saves and restores it on every open)

wasm_link.py link OUT_DIR CC -- <link command...>
    Runs the host link (RULE_LAUNCH_LINK) after the signature fix below.

Signature fix. The game is PS1 C: many calls go through an implicit
declaration (int f() for a void f(u8)). Native ABIs do not care. Wasm does:
wasm-ld links such a call to a stub that traps. Before each link, every
undefined function symbol whose type differs from the definition is renamed
to an adapter __sigfix_<name>_<type>, a small function with the caller's
type that calls the real one (missing arguments are 0, a missing result is 0).
"""
import os
import shlex
import subprocess
import sys

WEAK, LOCAL, UNDEFINED, EXPORTED, EXPLICIT_NAME = 1, 2, 0x10, 0x20, 0x40
VAL = {0x7F: "i32", 0x7E: "i64", 0x7D: "f32", 0x7C: "f64"}
ZERO = {"i32": "i32.const\t0", "i64": "i64.const\t0",
        "f32": "f32.const\t0x0p0", "f64": "f64.const\t0x0p0"}


def uleb(buf, pos):
    val = shift = 0
    while True:
        b = buf[pos]
        pos += 1
        val |= (b & 0x7F) << shift
        shift += 7
        if not b & 0x80:
            return val, pos


def enc(val):
    out = bytearray()
    while True:
        b = val & 0x7F
        val >>= 7
        out.append(b | (0x80 if val else 0))
        if not val:
            return bytes(out)


def string(buf, pos):
    n, pos = uleb(buf, pos)
    return buf[pos:pos + n].decode(), pos + n


def enc_str(s):
    s = s.encode()
    return enc(len(s)) + s


def limits(buf, pos):
    flags, pos = uleb(buf, pos)
    _, pos = uleb(buf, pos)
    if flags & 1:
        _, pos = uleb(buf, pos)
    return pos


class Obj:
    """One relocatable wasm object: types, functions and the symbol table."""

    def __init__(self, buf, path=""):
        assert buf[:8] == b"\0asm\1\0\0\0", "not a wasm object: " + path
        self.path = path
        self.raw = buf
        self.secs = []
        self.types = []
        self.imports = []  # type index of each function import
        self.funcs = []    # type index of each defined function
        self.seg_sizes = []
        self.seg_names = []
        self.syms = None   # [kind, flags, name, index bytes, data tail bytes]
        pos = 8
        while pos < len(buf):
            sid = buf[pos]
            size, body = uleb(buf, pos + 1)
            self.secs.append([sid, buf[body:body + size]])
            pos = body + size
        for sec in self.secs:
            sid, body = sec
            if sid == 1:
                self.read_types(body)
            elif sid == 2:
                self.read_imports(body)
            elif sid == 3:
                n, p = uleb(body, 0)
                for _ in range(n):
                    t, p = uleb(body, p)
                    self.funcs.append(t)
            elif sid == 11:
                self.read_data(body)
            elif sid == 0 and body[1:8] == b"linking":
                self.read_linking(sec)

    def read_types(self, body):
        n, p = uleb(body, 0)
        for _ in range(n):
            assert body[p] == 0x60, "unknown type form in " + self.path
            p += 1
            sig = []
            for _ in range(2):
                k, p = uleb(body, p)
                sig.append(tuple(VAL.get(b, "i32") for b in body[p:p + k]))
                p += k
            self.types.append(tuple(sig))

    def read_imports(self, body):
        n, p = uleb(body, 0)
        for _ in range(n):
            _, p = string(body, p)
            _, p = string(body, p)
            kind = body[p]
            p += 1
            if kind == 0:  # function
                t, p = uleb(body, p)
                self.imports.append(t)
            elif kind == 1:  # table
                p = limits(body, p + 1)
            elif kind == 2:  # memory
                p = limits(body, p)
            elif kind == 3:  # global
                p += 2
            else:  # tag
                _, p = uleb(body, p + 1)

    def read_data(self, body):
        n, p = uleb(body, 0)
        for _ in range(n):
            flags, p = uleb(body, p)
            if flags & 2:
                _, p = uleb(body, p)
            if not flags & 1:
                p += 1  # i32.const
                _, p = uleb(body, p)
                p += 1  # end
            size, p = uleb(body, p)
            self.seg_sizes.append(size)
            p += size

    def read_linking(self, sec):
        body = sec[1]
        _, p = string(body, 0)
        self.link_version, p = uleb(body, p)
        self.link_sec = sec
        self.subs = []
        while p < len(body):
            kind = body[p]
            size, start = uleb(body, p + 1)
            self.subs.append([kind, body[start:start + size]])
            p = start + size
        for kind, payload in self.subs:
            if kind == 5:  # segment info
                n, p = uleb(payload, 0)
                for _ in range(n):
                    s, p = string(payload, p)
                    _, p = uleb(payload, p)
                    _, p = uleb(payload, p)
                    self.seg_names.append(s)
            elif kind == 8:  # symbol table
                self.syms = []
                n, p = uleb(payload, 0)
                for _ in range(n):
                    k = payload[p]
                    flags, p = uleb(payload, p + 1)
                    name = None
                    index = tail = b""
                    if k == 1:  # data
                        name, p = string(payload, p)
                        q = p
                        if not flags & UNDEFINED:
                            for _ in range(3):
                                _, p = uleb(payload, p)
                        tail = payload[q:p]
                    else:
                        q = p
                        _, p = uleb(payload, p)
                        index = payload[q:p]
                        if k != 3 and (not flags & UNDEFINED or
                                       flags & EXPLICIT_NAME):
                            name, p = string(payload, p)
                    self.syms.append([k, flags, name, index, tail])

    def sig(self, sym):
        """The type of a function symbol."""
        i = uleb(sym[3], 0)[0]
        n = len(self.imports)
        return self.types[self.imports[i] if i < n else self.funcs[i - n]]

    def import_name(self, sym):
        """The name of an undefined function symbol without EXPLICIT_NAME."""
        if not hasattr(self, "import_names"):
            self.import_names = []
            for sid, body in self.secs:
                if sid != 2:
                    continue
                n, p = uleb(body, 0)
                for _ in range(n):
                    _, p = string(body, p)
                    field, p = string(body, p)
                    kind = body[p]
                    p += 1
                    if kind == 0:
                        _, p = uleb(body, p)
                        self.import_names.append(field)
                    elif kind == 1:
                        p = limits(body, p + 1)
                    elif kind == 2:
                        p = limits(body, p)
                    elif kind == 3:
                        p += 2
                    else:
                        _, p = uleb(body, p + 1)
        return self.import_names[uleb(sym[3], 0)[0]]

    def name(self, sym):
        return sym[2] if sym[2] is not None else self.import_name(sym)

    def dump(self):
        if self.syms is None:
            return self.raw
        syms = bytearray()
        for k, flags, name, index, tail in self.syms:
            syms += bytes([k]) + enc(flags) + index
            if name is not None:
                syms += enc_str(name)
            syms += tail
        body = enc_str("linking") + enc(self.link_version)
        for kind, payload in self.subs:
            if kind == 8:
                payload = enc(len(self.syms)) + bytes(syms)
            body += bytes([kind]) + enc(len(payload)) + payload
        self.link_sec[1] = body
        out = bytearray(b"\0asm\1\0\0\0")
        for sid, body in self.secs:
            out += bytes([sid]) + enc(len(body)) + body
        return bytes(out)


def archive_objs(path):
    """The wasm members of a static library (read only)."""
    buf = open(path, "rb").read()
    if buf[:8] != b"!<arch>\n":
        return
    pos = 8
    while pos + 60 <= len(buf):
        size = int(buf[pos + 48:pos + 58])
        data = buf[pos + 60:pos + 60 + size]
        if data[:4] == b"\0asm":
            try:
                yield Obj(data, path)
            except (AssertionError, IndexError):
                pass
        pos += 60 + size + (size & 1)


def code(sig):
    return "".join(t[0] + t[-2:] for t in sig[0]) + "_" + \
        "".join(t[0] + t[-2:] for t in sig[1])


def sigfix(objs, libs, asm_path):
    """Renames mismatched calls in objs. Returns the adapter count; the
    adapters are written to asm_path."""
    defs = {}
    for o in list(objs) + list(libs):
        for sym in o.syms or []:
            if sym[0] == 0 and not sym[1] & (UNDEFINED | LOCAL):
                defs.setdefault(sym[2], o.sig(sym))
    # a function defined elsewhere (the host of a module) and called with
    # two types: wasm-ld -r refuses that. The most used type stays, the
    # other callers get an adapter to it; the host link fixes the rest.
    seen = {}
    for o in objs:
        for sym in o.syms or []:
            if sym[0] == 0 and sym[1] & UNDEFINED and o.name(sym) not in defs:
                votes = seen.setdefault(o.name(sym), {})
                votes[o.sig(sym)] = votes.get(o.sig(sym), 0) + 1
    for name, votes in seen.items():
        if len(votes) > 1:
            defs[name] = max(votes, key=votes.get)
    adapters = {}
    for o in objs:
        o.dirty = False
        for sym in o.syms or []:
            if sym[0] != 0 or not sym[1] & UNDEFINED:
                continue
            name = o.name(sym)
            want, real = o.sig(sym), defs.get(name)
            if real is None or real == want or name.startswith("__sigfix_"):
                continue
            fix = "__sigfix_%s_%s" % (name, code(want))
            adapters[fix] = (name, want, real)
            sym[2] = fix
            sym[1] |= EXPLICIT_NAME
            o.dirty = True
    if not adapters:
        return 0
    out = ["\t.text"]
    for name, real in sorted({(a[0], a[2]) for a in adapters.values()}):
        out.append("\t.functype\t%s (%s) -> (%s)" % (
            name, ", ".join(real[0]), ", ".join(real[1])))
    for fix, (name, want, real) in sorted(adapters.items()):
        out += ["\t.section\t.text.%s,\"\",@" % fix, "\t.hidden\t" + fix,
                "\t.globl\t" + fix, "\t.type\t%s,@function" % fix, fix + ":",
                "\t.functype\t%s (%s) -> (%s)" % (
                    fix, ", ".join(want[0]), ", ".join(want[1]))]
        for i, t in enumerate(real[0]):
            have = want[0][i] if i < len(want[0]) else None
            if have == t:
                out.append("\tlocal.get\t%d" % i)
            elif have == "i64" and t == "i32":
                out += ["\tlocal.get\t%d" % i, "\ti32.wrap_i64"]
            elif have == "i32" and t == "i64":
                out += ["\tlocal.get\t%d" % i, "\ti64.extend_i32_u"]
            else:
                out.append("\t" + ZERO[t])
        out.append("\tcall\t" + name)
        if real[1] != want[1]:
            out += ["\tdrop"] * len(real[1])
            out += ["\t" + ZERO[t] for t in want[1]]
        out.append("\tend_function")
    with open(asm_path, "w") as f:
        f.write("\n".join(out) + "\n")
    return len(adapters)


def write_if_changed(path, data):
    mode = "b" if isinstance(data, bytes) else ""
    try:
        if open(path, "r" + mode).read() == data:
            return
    except OSError:
        pass
    open(path, "w" + mode).write(data)


def ovl(name, obj_list, out_obj, out_entry, header, wasm_ld, cc):
    paths = [l.strip() for l in open(obj_list) if l.strip()]
    objs = [Obj(open(p, "rb").read(), p) for p in paths]
    tmp = out_obj + ".tmp"
    os.makedirs(tmp, exist_ok=True)
    # calls inside the module; calls into the host are fixed at the host link
    if sigfix(objs, [], os.path.join(tmp, "sigfix.s")):
        for i, o in enumerate(objs):
            if o.dirty:
                paths[i] = os.path.join(tmp, "%d.o" % i)
                open(paths[i], "wb").write(o.dump())
        paths.append(os.path.join(tmp, "sigfix.o"))
        subprocess.run([cc, "-c", os.path.join(tmp, "sigfix.s"), "-o",
                        paths[-1]], check=True)
    merged = os.path.join(tmp, "merged.o")
    subprocess.run([wasm_ld, "-r", "-o", merged] + paths, check=True)
    o = Obj(open(merged, "rb").read(), merged)
    rename = {"psyz_module_start": "psyzovl_%s_start" % name,
              "psyz_module_stop": "psyzovl_%s_stop" % name}
    for sym in o.syms:
        if sym[1] & UNDEFINED or sym[0] == 3:
            continue
        if sym[2] in rename:
            sym[2] = rename[sym[2]]
            sym[1] &= ~(WEAK | LOCAL)
        else:
            sym[1] = (sym[1] & ~(WEAK | EXPORTED)) | LOCAL
    made = []
    for sec in ("data", "bss"):
        idx = [i for i, s in enumerate(o.seg_names)
               if s == "." + sec or s.startswith("." + sec + ".")]
        if not idx:
            continue
        for edge, seg, off in (("begin", idx[0], 0),
                               ("end", idx[-1], o.seg_sizes[idx[-1]])):
            o.syms.append([1, 0, "psyzovl_%s_%s_%s" % (name, sec, edge), b"",
                           enc(seg) + enc(off) + enc(0)])
        made.append(sec)
    open(out_obj, "wb").write(o.dump())
    for f in os.listdir(tmp):
        os.remove(os.path.join(tmp, f))
    os.rmdir(tmp)

    decl = init = ""
    for sec in made:
        decl += "extern char psyzovl_%s_%s_begin[], psyzovl_%s_%s_end[];\n" % (
            name, sec, name, sec)
        init += ("    psyzovl_%s_entry.%s = psyzovl_%s_%s_begin;\n"
                 "    psyzovl_%s_entry.%s_len = (unsigned)(psyzovl_%s_%s_end - "
                 "psyzovl_%s_%s_begin);\n") % ((name, sec) * 5)
    write_if_changed(out_entry, """// generated by tools/web/wasm_link.py, do not edit
#include "%s"

void psyzovl_%s_start(void* param);
void psyzovl_%s_stop(void);
%s
// not const: the section lengths are known only after the final link
PsyzVitaOverlay psyzovl_%s_entry = {
    "%s", psyzovl_%s_start, psyzovl_%s_stop, 0, 0, 0, 0,
};
__attribute__((constructor)) static void Init(void) {
%s}
""" % (header, name, name, decl, name, name, name, name, init))


def link(out_dir, cc, cmd):
    os.makedirs(out_dir, exist_ok=True)
    args = []
    for a in cmd:  # ninja passes long object lists in a response file
        if a.startswith("@") and os.path.isfile(a[1:]):
            args += shlex.split(open(a[1:]).read())
        else:
            args.append(a)
    # psyz calls its own PS1 library code with other types too: its members
    # become objects (lazy, as in the archive), so the fix reaches them
    for i, a in enumerate(args):
        if os.path.basename(a) == "libpsyz.a" and os.path.isfile(a):
            members = []
            for n, o in enumerate(archive_objs(a)):
                members.append(os.path.join(out_dir, "psyz_%d.o" % n))
                write_if_changed(members[-1], o.dump())
            args[i:i + 1] = ["-Wl,--start-lib"] + members + ["-Wl,--end-lib"]
            break
    where = [i for i, a in enumerate(args)
             if a.endswith(".o") and os.path.isfile(a)]
    objs = [Obj(open(args[i], "rb").read(), args[i]) for i in where]
    libs = []
    sysroot = os.path.join(os.path.dirname(cc), "cache", "sysroot", "lib",
                           "wasm32-emscripten")
    for a in args + [os.path.join(sysroot, n) for n in ("libc.a",)]:
        if a.endswith(".a") and os.path.isfile(a):
            libs += list(archive_objs(a))
    asm = os.path.join(out_dir, "sigfix.s")
    count = sigfix(objs, libs, asm)
    if count:
        for n, (i, o) in enumerate(zip(where, objs)):
            if o.dirty:
                args[i] = os.path.join(out_dir, "%d.o" % n)
                write_if_changed(args[i], o.dump())
        subprocess.run([cc, "-c", asm, "-o", asm[:-1] + "o"], check=True)
        args.insert(where[-1] + 1, asm[:-1] + "o")
    print("[sigfix] %d adapters for %d objects" % (count, len(objs)),
          flush=True)
    rsp = os.path.join(out_dir, "link.rsp")
    with open(rsp, "w") as f:
        f.write("\n".join(shlex.quote(a) for a in args[1:]) + "\n")
    sys.exit(subprocess.run([args[0], "@" + rsp]).returncode)


if __name__ == "__main__":
    if sys.argv[1] == "ovl":
        ovl(*sys.argv[2:9])
    else:
        link(sys.argv[2], sys.argv[3], sys.argv[sys.argv.index("--") + 1:])
