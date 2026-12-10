#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Build tools/menu_editor/menu_editor.html from menu_editor.src.html.

The page is one file with no network use. Three things are inlined, so the page never drifts from the game:
  default   data/menu/menu_default.json (the built-in layout, byte for byte)
  keys      the menu keys of src/pc/ini_keys.h (PORT_INI_KEYS): NUMBER and CHOICE keys that are not legacy
  handlers  the table `handlers` of src/pc/port_menu.c: the names a row can give as "handler"
  defaults  tools/menu_editor/ini_defaults.json: the keys a "defaults" section can set, their limits,
            built-in values per platform and the denied keys
  preview   what the game preview draws with: the 5x7 font of port_menu.c, the face button marks of
            buttons.c (Switch, Xbox, PSX), the serif cells and cmap of the uk and es packs (preview_font.json), the port
            words, the ini defaults, the C-drawn values of tools/test/menu_dump and the widest value
            of each row (tools/lang/menu_lang.py)
  translations  tools/lang/uk/menu.json and tools/lang/es/menu.json: the page opens with all three languages

The title screen preview also needs game art (gothic font, arrows; see ART_DIRS). It is inlined only into
the pages written outside git (--out, --copy), and only when the art is there.

usage: build_page.py [--check] [--out FILE] [--copy DIR] [--fonts REPO]
  --check  write nothing; exit 1 when menu_editor.html is not what this script makes now
  --copy   also copy the page into DIR (play\\win next to sotn.exe)
  --fonts  first write preview_font.json from the packs of a built tree (REPO/build/...)
"""
import base64
import io
import json
import os
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
SRC = HERE / "menu_editor.src.html"
OUT = HERE / "menu_editor.html"
DEFAULT = REPO / "data/menu/menu_default.json"
INI_KEYS = REPO / "src/pc/ini_keys.h"
PORT_MENU = REPO / "src/pc/port_menu.c"
GAME_H = REPO / "include/game.h"  # the BalanceRule bits of the balance rows
INI_DEFAULTS = HERE / "ini_defaults.json"  # made by tools/pc/gen_ini_defaults.py


def ini_keys():
    """[{key, kind: number|choice, min, max, names, desc}] in the order of the table."""
    out = []
    for line in INI_KEYS.read_text(encoding="utf-8").splitlines():
        m = re.match(r'\s*NUMBER\((\w+), [\w.]+, (-?\d+), (-?\d+), (-?\d+), \w+, (\w+), "(.*)"\)\s*\\?$', line)
        if m:
            key, _dflt, lo, hi, save, desc = m.groups()
            if save != "LEGACY":
                out.append({"key": key, "kind": "number", "min": int(lo), "max": int(hi), "names": None,
                            "desc": desc})
            continue
        m = re.match(r'\s*CHOICE\((\w+), [\w.]+, -?\d+, \w+, "(.*?)", \w+, ((?:"[^"]*"(?:, )?)+)\)\s*\\?$', line)
        if m:
            key, desc, names = m.groups()
            names = re.findall(r'"([^"]*)"', names)
            out.append({"key": key, "kind": "choice", "min": 0, "max": len(names) - 1, "names": names,
                        "desc": desc})
    assert len(out) > 40, "ini_keys.h: the table was not read"
    return out


def handlers():
    """[{name, kind: action|value|custom, pc}]. action: Cross runs it. value: only the text of the
    value (a toggle, number or choice row). custom: the value and the change (a custom row).
    A balance row also has balance: True, bit: its BalanceRule of include/game.h, and port: True when
    the Port set of saturn_balance.c takes the Saturn value."""
    text = PORT_MENU.read_text(encoding="utf-8")
    body = text[text.index("static const MenuHandler handlers[] = {"):]
    body = body[:body.index("\n};")]
    rules = {k: 1 << int(n) for k, n in re.findall(r'BALANCE_(\w+) = 1 << (\d+)', GAME_H.read_text(encoding="utf-8"))}
    sets = (REPO / "src/pc/saturn_balance.c").read_text(encoding="utf-8")
    port = set(re.findall(r'BALANCE_(\w+)', sets[sets.index("[BALANCE_PORT] ="):sets.index("[BALANCE_PS1] =")])) - {"PORT"}
    assert port, "saturn_balance.c: the Port set was not read"
    out = []
    for line in body.splitlines():
        s = line.strip()
        m = re.match(r'BAL\((\w+), (\w+)\)', s)
        if m:
            out.append({"name": "balance_" + m.group(1), "kind": "custom", "pc": False, "balance": True,
                        "bit": rules[m.group(2)], "port": m.group(2) in port})
            continue
        m = re.match(r'\{"(\w+)",\s*(\w+)(?:,\s*(\w+))?(?:,\s*(\w+))?', s)
        if not m:
            continue
        name, val, ch, act = m.groups()
        if val == "NULL":
            kind = "action"
        elif ch and ch != "NULL":
            kind = "custom"
        else:
            kind = "value"
        out.append({"name": name, "kind": kind, "pc": name == "fullscreen"})
    assert len(out) >= 30 and any(h["kind"] == "action" for h in out), "port_menu.c: handlers not read"
    return out


# ---- the game preview (<script id="preview-model">): fonts, marks, words, default values ----------
# preview_font.json: the serif menu cells (mfont.bin) and the code point -> cell map (cmap.bin) of the
# uk and es packs. The packs are build output, so the cells are kept in git; --fonts writes the file again.
FONTS = HERE / "preview_font.json"
BUTTONS = REPO / "src/pc/buttons.c"
DUMPS = REPO / "tools/test/menu_dump"
PACKS = {"uk": "build/linux-static/lang/uk", "es": "build/lang/es"}


def read_pack(path):
    """{cells: {code hex: 88 hex digits, 11 rows x 4 bytes}, cmap: [[code point, cell]]} of a pack folder."""
    import struct
    m, c = (Path(path) / "mfont.bin").read_bytes(), (Path(path) / "cmap.bin").read_bytes()
    assert m[:8] == b"SOTNMFN1" and c[:8] == b"SOTNCMAP", path
    cells = {}
    for i in range(struct.unpack_from("<I", m, 8)[0]):
        rec = m[12 + 48 * i:12 + 48 * (i + 1)]
        cells["%02X" % rec[0]] = rec[4:].hex().upper()
    cmap = [list(struct.unpack_from("<IB", c, 12 + 8 * i)) for i in range(struct.unpack_from("<I", c, 8)[0])]
    return {"cells": cells, "cmap": cmap}


def write_fonts(root):
    data = {lang: read_pack(Path(root) / sub) for lang, sub in PACKS.items()}
    FONTS.write_text(json.dumps(data, indent=0, sort_keys=True) + "\n", encoding="utf-8", newline="\n")
    print(f"wrote {FONTS} from {root}")


def font5x7():
    """{char: 7 row bit masks, bit 4 the left pixel} of the 5x7 font of port_menu.c."""
    text = PORT_MENU.read_text(encoding="utf-8")
    body = text[text.index("} font[] = {"):]
    body = body[:body.index("\n};")]
    out = {}
    for m in re.finditer(r"\{'(\\.|[^\\'])', G\(([^)]*)\)\}", body):
        rows = re.findall(r'"([.#]{5})"', m.group(2))
        assert len(rows) == 7, m.group(0)
        out[m.group(1)[-1]] = [int(r.replace("#", "1").replace(".", "0"), 2) for r in rows]
    assert len(out) > 50 and "A" in out and "<" in out, "port_menu.c: font not read"
    return out


def face_marks():
    """The face button marks 0..3 (Square/West, Circle/East, Cross/South, Triangle/North) of the Switch,
    Xbox and PSX sets as Buttons_Rows of buttons.c draws them: 11 strings of 11 colour indexes, and the
    colours. Keys: switch, xbox, pc (the PSX set)."""
    src = BUTTONS.read_text(encoding="utf-8")
    block = lambda name: src[src.index(name):src.index("};", src.index(name))]
    disc = re.findall(r'"([.#]{11})"', block("art[][11]"))[:11]
    glyphs = {}
    for name, w in (("big[]", 5), ("sym7[]", 7)):
        for m in re.finditer(r'"(.)"((?:\s*"[.#]+")+)', block(name)):
            glyphs[m.group(1)] = (w, "".join(re.findall(r'"([.#]+)"', m.group(2))))
    ink = {"INK_W": 1}
    names = re.search(r"enum \{ INK_W = 1, (PS_T) = 3, ([^}]*)\}", src)
    for i, n in enumerate([names.group(1)] + [x.strip() for x in names.group(2).split(",") if x.strip()]):
        ink[n] = 3 + i
    sets = re.findall(r'\{(DISC|TAB_L|TAB_R|PILL|DPAD), "([^"]*)"(?:, (\w+))?\}', block("sets[BUTTON_SETS]"))
    rgb = [list(map(int, x)) for x in re.findall(r"\{(\d+), (\d+), (\d+)\}", block("g_ButtonRgb"))]
    assert len(disc) == 11 and len(sets) == 33 and len(rgb) >= 11, "buttons.c: tables not read"
    inside = lambda x, y: 0 <= x < 11 and 0 <= y < 11 and disc[y][x] == "#"
    out = {}
    for plat, k in (("switch", 0), ("xbox", 1), ("pc", 2)):
        marks = []
        for b in range(4):
            shape, t, ik = sets[k * 11 + b]
            assert shape == "DISC", (plat, b)
            px = [[1 if disc[y][x] == "#" else 0 for x in range(11)] for y in range(11)]
            if ik:
                c = ink[ik]
                for y in range(11):
                    for x in range(11):
                        if px[y][x] and inside(x - 1, y) and inside(x + 1, y) and inside(x, y - 1) and inside(x, y + 1):
                            px[y][x] = 2
                gw, g = glyphs[t[0]]
                for y in range(7):
                    for x in range(gw):
                        if g[y * gw + x] == "#":
                            px[2 + y][(11 - gw) // 2 + x] = c
            else:
                gw, g = glyphs[t[0]]
                for y in range(7):
                    for x in range(5):
                        if g[y * 5 + x] == "#":
                            px[2 + y][3 + x] = 0
            marks.append(["".join("%x" % v for v in row) for row in px])
        out[plat] = marks
    return {"marks": out, "rgb": rgb}


def ini_defaults():
    """{key: default} of the NUMBER and CHOICE keys of ini_keys.h (a CHOICE default is the index)."""
    out = {}
    for line in INI_KEYS.read_text(encoding="utf-8").splitlines():
        m = re.match(r"\s*(?:NUMBER|CHOICE)\((\w+), [\w.]+, (-?\d+),", line)
        if m:
            out[m.group(1)] = int(m.group(2))
    return out


def dump_values(layout, hds):
    """{lang: {pc|switch: {handler: value field}}} from the menu_dump baselines: the value of every row
    whose handler draws the value in C (the default settings of a first run)."""
    kinds = {h["name"]: h["kind"] for h in hds}
    out = {}
    for f in sorted(DUMPS.glob("*.txt")):
        lang, plat = f.stem.split(".")
        vals = out.setdefault(lang, {}).setdefault(plat, {})
        for line in f.read_text(encoding="utf-8").splitlines():
            if line.startswith("#") or not line:
                continue
            _page, rid, _label, value, _help = line.split("\t")
            h = layout["rows"].get(rid, {}).get("handler")
            if h and kinds.get(h) in ("value", "custom") and value != "-":
                vals[h] = value
    return out


def value_widths(layout, hds):
    """{lang: {signature: px}}: the widest value a row can show, after the squeeze of DrawMain, as
    tools/lang/menu_lang.py width counts it. Signatures: "h:<handler>" for a row whose handler draws the
    value, "<type>:<ini>:<format>:<restart 0|1>" for the others (every ini key in each type it allows)."""
    sys.path.insert(0, str(REPO / "tools/lang"))
    import menu_lang as ml
    ids = ml.port_ids(PORT_MENU.read_text(encoding="utf-8"))
    keys = ml.ini_keys(INI_KEYS.read_text(encoding="utf-8"))
    value_h = [h["name"] for h in hds if h["kind"] in ("value", "custom")]
    rows = [dict(r) for r in layout["rows"].values()]
    rows += [{"type": "custom", "handler": h} for h in value_h]
    for k, v in keys.items():
        # a cheat key with 2 (on for this session) is a toggle too
        toggle = v[1:] == (0, 1) or (k.startswith("cheat_") and v[1:] == (0, 2))
        types = ["number"] + (["toggle"] if toggle else []) if v[0] == "number" else \
            ["choice"] + (["toggle"] if len(v[1]) == 2 else [])
        rows += [{"type": t, "ini": k, "restart": rs} for t in types for rs in (False, True)]
    out = {}
    for lang in ml.LANGS:
        words, sig = ml.Words(lang, ids), {}
        for r in rows:
            h = r.get("handler", "")
            if r["type"] not in ("toggle", "number", "choice", "custom"):
                continue
            key = "h:" + h if h in value_h else "%s:%s:%s:%d" % (r["type"], r.get("ini", ""), r.get("format", ""), bool(r.get("restart")))
            variants = ml.value_variants(r, keys, None)
            if variants and key not in sig:
                sig[key] = max(words.squeezed_w(v) for v in variants)
        out[lang] = sig
    return out


def preview():
    layout = json.loads(DEFAULT.read_text(encoding="utf-8"))
    hds = handlers()
    sys.path.insert(0, str(REPO / "tools/lang"))
    import menu_lang as ml
    ids = ml.port_ids(PORT_MENU.read_text(encoding="utf-8"))
    fonts = json.loads(FONTS.read_text(encoding="utf-8"))
    words = {lang: json.loads((REPO / "tools/lang" / lang / f"{pre}_port.json").read_text(encoding="utf-8"))
             for lang, pre in (("uk", "ua"), ("es", "es"))}
    return {"font": font5x7(), **face_marks(), "serif": fonts, "words": words,
            "P": {n: ids[n] for n in ("P_ON", "P_OFF", "P_OK", "P_BACK", "P_BALANCE_PORT", "P_BALANCE_PS1",
                                      "P_BALANCE_SATURN", "P_BALANCE_CUSTOM", "P_MAX", "P_AUTO", "P_RESTART",
                                      "P_RUMBLE_SOUND", "P_RUMBLE_DAMAGE", "P_RUMBLE_L", "P_RUMBLE_R", "P_SESSION",
                                      "P_LANG_EN", "P_JAPANESE", "P_JP_CARDS")},
            "ini": ini_defaults(), "values": dump_values(layout, hds), "widths": value_widths(layout, hds)}


def js(value):
    # safe inside <script>: no "</"; ensure_ascii keeps U+2028/9 escaped
    s = json.dumps(value, ensure_ascii=True, indent=None)
    return s.replace("</", "<\\/")


# The art of the title screen preview is game-derived: never in git, so never in menu_editor.html.
# First folder that has the font: $SOTN_TITLEMENU_ART, the game's disks/titlemenu, the owner's art folder.
ART_DIRS = (os.environ.get("SOTN_TITLEMENU_ART"), REPO / "disks/titlemenu",
            "/mnt/d/git/dev/sotn-native/runs/saturn_menu_art")


def data_url(data, mime="image/png"):
    return f"data:{mime};base64," + base64.b64encode(data).decode("ascii")


def background(lang):
    """The port's title background of a language, as a small JPEG when Pillow is there; None when absent."""
    found = sorted((REPO / "tools/lang/textures" / lang).glob(f"titlebg_{lang}__*.png"))
    if not found:
        return None
    try:
        from PIL import Image
    except ImportError:
        return data_url(found[0].read_bytes())
    im = Image.open(found[0]).convert("RGB")
    im.thumbnail((1280, 1280))
    buf = io.BytesIO()
    im.save(buf, "JPEG", quality=75)  # it is drawn darkened
    return data_url(buf.getvalue(), "image/jpeg")


def font_atlas(path, scale=0.5):
    """(data URL, scale): the atlas at half size (as the game packs it) when Pillow is there."""
    try:
        from PIL import Image
    except ImportError:
        return data_url(path.read_bytes()), 1
    im = Image.open(path).convert("RGBA")
    im = im.resize((round(im.width * scale), round(im.height * scale)), Image.LANCZOS)
    buf = io.BytesIO()
    im.save(buf, "WEBP", quality=85)
    return data_url(buf.getvalue(), "image/webp"), scale


def title_art():
    """{cap, glyphs: {char: [x, y, w, h, baseline, advance]}, atlas, up, down, bg} or None."""
    for d in filter(None, ART_DIRS):
        font = Path(d) / "gothic_font"
        if (font / "atlas.png").is_file() and (font / "metrics.json").is_file():
            break
    else:
        print("no title screen art: the title Options preview stays plain")
        return None
    m = json.loads((font / "metrics.json").read_text(encoding="utf-8"))
    arrow = lambda n: data_url(p.read_bytes()) if (p := Path(d) / "hd" / n).is_file() else None
    atlas, k = font_atlas(font / "atlas.png")
    return {"cap": m["cap_height"] * k,
            "glyphs": {g["char"]: [v * k for v in (*g["rect"], g["baseline"], g["advance"])]
                       for g in m["glyphs"] if g["rect"][2] and g["rect"][3]},
            "atlas": atlas,
            "up": arrow("arrow_up.png"), "down": arrow("arrow_down.png"),
            "bg": {lang: background(lang) for lang in ("en", "uk")}}


def build(art=False):
    page = SRC.read_text(encoding="utf-8")
    repl = {
        "/*@@DEFAULT@@*/": js(DEFAULT.read_text(encoding="utf-8")),
        "/*@@KEYS@@*/": js(ini_keys()),
        "/*@@HANDLERS@@*/": js(handlers()),
        "/*@@DEFAULTS@@*/": js({k: v for k, v in json.loads(INI_DEFAULTS.read_text(encoding="utf-8")).items()
                                if k in ("keys", "not_defaultable")}),
        "/*@@PREVIEW@@*/": js(preview()),
        "/*@@TITLEART@@*/": js(title_art() if art else None),
        "/*@@TRANSLATIONS@@*/": js({lang: json.loads((REPO / "tools/lang" / lang / "menu.json").read_text(encoding="utf-8"))
                                    for lang in ("uk", "es")}),
    }
    for marker, value in repl.items():
        quoted = '"' + marker + '"'  # the source holds the marker as a string, so it is valid JS
        assert page.count(quoted) == 1, marker
        page = page.replace(quoted, value)
    return page


def main(argv):
    if "--fonts" in argv:
        write_fonts(argv[argv.index("--fonts") + 1])
    page = build()
    out = OUT
    if "--out" in argv:
        out = Path(argv[argv.index("--out") + 1])
    if "--check" in argv:  # the page in git: always without art
        if not OUT.is_file() or OUT.read_text(encoding="utf-8") != page:
            print("menu_editor.html is out of date: run tools/menu_editor/build_page.py")
            return 1
        print("menu_editor.html is current")
        return 0
    if out.resolve() != OUT:
        page = build(art=True)
    out.write_text(page, encoding="utf-8", newline="\n")
    print(f"wrote {out} ({len(page)} bytes)")
    if "--copy" in argv:
        dest = Path(argv[argv.index("--copy") + 1]) / "menu_editor.html"
        dest.write_text(build(art=True), encoding="utf-8", newline="\n")
        print(f"copied to {dest}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
