#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Builds the other-language scripts of the PSP Maria boss scene.

    python3 tools/lang/maria_boss_text.py GEN_DIR

GEN_DIR holds the PSP scripts cutscene_script_<scene>_<en|sp>.h that
tools/cen_psp_gen.sh made from the disc. Writes GEN_DIR/maria_boss_text.h:
u8 arrays mb_<lang>_<voice>_<scene> for src/st/cen/e_maria_pc.c. Each is the
PSP English script (the PSP Spanish one for es_psp) with the text of each run
replaced: tools/lang/maria_boss_text.json (our lines), or the PSP Spanish
text in the Spanish dialogue font. The glasses scene gets one more box:
Maria gives her ribbon (json "ribbon"). uk and es use the pack's dialogue font
codes (sotn_lang.enc_dialogue: bytes 0x80.. dfont, the rest 8x8 cells + 0x20),
en stays ASCII. A line is at most 24 cells, a box at most 4 lines (the PSP's
own English stays as it is).
"""
import json
import os
import re
import subprocess
import sys
import textwrap

HERE = os.path.dirname(os.path.abspath(__file__))
SCENES = ("prefight", "postfight", "glasses", "helphim")
WIDTH, LINES = 24, 4
TEXT = re.compile(r"^('(?:\\x[0-9A-Fa-f]{2}|\\'|[^'])',)+$")


def lit(s):
    """'A' or '\\xB3' or '\\'' -> its byte"""
    s = s[1:-1]
    return int(s[2:], 16) if s.startswith("\\x") else ord(s[-1])


def runs(path):
    """the script's lines, and the text runs: [first, last] line indexes"""
    lines = [l.strip() for l in open(path, encoding="latin-1")]
    out, start = [], None
    for i, l in enumerate(lines + [""]):
        text = bool(TEXT.match(l)) or l == "LINE_BREAK(),"
        if text and start is None:
            start = i
        elif not text and start is not None:
            out.append([start, i - 1])
            start = None
    return lines, out


def run_text(lines, r):
    """a run -> its bytes, \\n for LINE_BREAK"""
    out = bytearray()
    for l in lines[r[0]:r[1] + 1]:
        if l == "LINE_BREAK(),":
            out.append(10)
        else:
            out += bytes(lit(m) for m in re.findall(r"'(?:\\x..|\\'|[^'])'", l))
    return bytes(out)


def encoder(lang):
    """str -> script bytes (no line breaks) for the language"""
    if lang == "en":
        def enc(s):
            bad = [c for c in s if not 0x20 <= ord(c) < 0x7F]
            return s.encode("ascii", "replace"), bad
        return enc
    os.environ["SOTN_LANG"] = lang
    sys.path.insert(0, HERE)
    sys.dont_write_bytecode = True
    import sotn_lang as L
    L.TABLE, L.TABLE_INDEX = L.rust_table()
    g = json.load(open(os.path.join(HERE, lang, "glyphs.json"),
                       encoding="utf-8"))["dfont"]
    codes = {ch: 0x80 + i for i, ch in enumerate(g["order"])}
    codes.update({ch: 0xC7 + i for i, ch in enumerate(g["punct"])})

    def enc(s):  # sotn_lang.enc_dialogue without the font image
        out, bad = bytearray(), []
        for ch, c in zip(s, L.cells_of(s, ua=True)):
            if ch in codes:
                out.append(codes[ch])
            elif c is None:
                bad.append(ch)
            else:
                out.append(c + 0x20)
        return bytes(out), bad
    return enc


def body(text, enc, where, stock=False):
    """text with \\n -> C initializer lines. stock: the PSP's own English,
    a cell or two wider at times, as the PSP shows it"""
    rows = text.split("\n")
    if not stock and (len(rows) > LINES or max(len(r) for r in rows) > WIDTH):
        sys.exit(f"{where}: more than {LINES} lines or {WIDTH} cells: {text!r}")
    out = []
    for k, row in enumerate(rows):
        if k:
            out.append("LINE_BREAK(),")
        data, bad = enc(row)
        if bad:
            sys.exit(f"{where}: the font has no {''.join(bad)!r}")
        out.append("".join("0x%02X," % b for b in data))
    return out


def script(src, texts, enc, where, stock=False):
    """the script src with its runs replaced by texts"""
    lines, rs = runs(src)
    if len(rs) != len(texts):
        sys.exit(f"{where}: {len(rs)} text runs, {len(texts)} lines given")
    for r, text in reversed(list(zip(rs, texts))):
        lead = 0
        while lines[r[0] + lead] == "LINE_BREAK(),":
            lead += 1
        tail = 0
        while lines[r[1] - tail] == "LINE_BREAK(),":
            tail += 1
        lines[r[0]:r[1] + 1] = (["LINE_BREAK(),"] * lead +
                                body(text, enc, where, stock) +
                                ["LINE_BREAK(),"] * tail)
    lines = [l for l in lines if l and not l.startswith("//")]
    box = ""  # T: a text row, L: a line break, of the box so far
    for l in lines + ["NEXT_DIALOG(),"]:
        if l.startswith("0x") and l.endswith(","):
            box += "T"
        elif l == "LINE_BREAK(),":
            box += "L"
        elif l == "NEXT_DIALOG(),":
            if not stock and box.strip("L").count("L") + 1 > LINES:
                sys.exit(f"{where}: a box of more than {LINES} lines")
            box = ""
    return lines


def keepsake(lines, text, enc, where):
    """Maria's last box in the glasses scene, no voice: flag 10 hands over her
    ribbon (src/st/cen/e_chamber.c)"""
    i = lines.index("CLOSE_DIALOG(),")
    lines[i:i] = (["SET_FLAG(10),", "SET_PORTRAIT(1,0),",
                   "SCRIPT_UNKNOWN_11(),", "SET_SPEED(5),"] +
                  body(text, enc, where) +
                  ["SET_WAIT(104),", "SCRIPT_UNKNOWN_11(),", "NEXT_DIALOG(),"])


def spanish_psp(gen, scene):
    """the PSP Spanish runs of a scene as text, wrapped again: the PSP box is
    wider"""
    import es_extract
    lines, rs = runs(os.path.join(gen, f"cutscene_script_{scene}_sp.h"))
    out = []
    for r in rs:
        s = "".join(es_extract.SE.get(b, chr(b)) for b in run_text(lines, r))
        out.append("\n".join(textwrap.wrap(" ".join(s.split()), WIDTH)))
    return out


def one(gen, lang):
    """the arrays of one language, as C text"""
    data = json.load(open(os.path.join(HERE, "maria_boss_text.json"),
                          encoding="utf-8"))
    enc = encoder(lang)
    out = []
    for voice in ("psp", "jp"):
        key = f"{lang}_{voice}"
        for scene in SCENES:
            src = os.path.join(gen, f"cutscene_script_{scene}_en.h")
            stock = False
            if scene in data.get(key, {}):
                texts = data[key][scene]
            elif lang == "uk":  # the Saturn has no "help him": the psp text
                texts = data["uk_psp"][scene]
            elif lang == "es":  # es_psp, and es_jp "help him"
                src = os.path.join(gen, f"cutscene_script_{scene}_sp.h")
                texts = spanish_psp(gen, scene)
                for k, s in data["es_psp_fix"].get(scene, {}).items():
                    texts[int(k)] = s
            else:  # en_psp, and en_jp "help him": the PSP English
                lines, rs = runs(src)
                texts = [run_text(lines, r).decode("latin-1") for r in rs]
                stock = True
            lines = script(src, texts, enc, f"{key} {scene}", stock)
            if scene == "glasses":
                keepsake(lines, data["ribbon"][lang], enc, f"{key} ribbon")
            out.append(f"static u8 mb_{key}_{scene}[] = {{")
            out += lines
            out.append("};")
    return out


def main():
    gen = sys.argv[1]
    if len(sys.argv) > 2:  # one language, in its own process (SOTN_LANG)
        print("\n".join(one(gen, sys.argv[2])))
        return
    out = ["// made by tools/lang/maria_boss_text.py: do not edit"]
    for lang in ("en", "uk", "es"):
        r = subprocess.run([sys.executable, "-B", __file__, gen, lang],
                           capture_output=True, text=True)
        if r.returncode:
            sys.exit(r.stderr.strip() or f"{lang}: failed")
        out.append(r.stdout)
    tmp = os.path.join(gen, "maria_boss_text.h.tmp")
    with open(tmp, "w", encoding="ascii") as f:
        f.write("\n".join(out) + "\n")
    os.replace(tmp, os.path.join(gen, "maria_boss_text.h"))


if __name__ == "__main__":
    main()
