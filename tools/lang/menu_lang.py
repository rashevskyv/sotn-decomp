#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Tools for the port menu translation file (docs/MENU_JSON.md, tools/lang/FORMAT.md).

  menu_lang.py export <uk|es> [-o FILE]
      Write the translation file of a language from its port words (uk/ua_port.json,
      es/es_port.json): one text for every row label and help line that has a word.
  menu_lang.py width [--lang en|uk|es|all] [--menu FILE] [--translation FILE]
                     [--platform pc|switch|both] [--known FILE] [--dump FILE] [--cmap FILE]
      Check that each row of the menu fits the box. For every row it adds the width of the
      label to the width of the widest value and flags a row that is wider than the budget
      (232 px, 226 px when the page has a scroll bar). The sizes are the ones of
      src/pc/port_menu.c: a letter is 6 px under en and 8 px under uk and es, a button mark
      12 px, a value that is too wide loses the two spaces inside its arrows first. Exit 1
      when a row is over the budget and not in the --known list.

The width tool needs no game build: the words come from the port json files, the values from
the table below (it mirrors the Val* functions of port_menu.c) and the ini key table of
src/pc/ini_keys.h. --dump FILE reads a menu dump (tools/test/menu_dump/<lang>.<pc|switch>.txt)
and checks that its label and value widths are the ones this tool computes.
"""
import argparse
import json
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
LAYOUT = os.path.join(REPO, "data", "menu", "menu_default.json")
PORT_JSON = {"uk": os.path.join(HERE, "uk", "ua_port.json"), "es": os.path.join(HERE, "es", "es_port.json")}
PORT_MENU_C = os.path.join(REPO, "src", "pc", "port_menu.c")
INI_KEYS_H = os.path.join(REPO, "src", "pc", "ini_keys.h")
DUMPS = os.path.join(REPO, "tools", "test", "menu_dump")

CELL = {"en": 6, "uk": 8, "es": 8}  # px of one letter (CELL_W, SERIF_W)
MARK = 12  # a button mark: an 11 px disc and 1 px
BUDGET = 232  # FbW() - 8 - 2 * BORDER
BAR = 6  # the scroll bar takes this from the budget
MAIN_LINES = 11  # a page with more rows has a scroll bar
LANGS = ("en", "uk", "es")


def load_json(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


# ---------------------------------------------------------------- the layout

def layout_pages(layout, view):
    """[(page id, [row dict + id])] for the platform view ("pc" or "switch"), as the game keeps them:
    a row of the other platform is hidden, a category row that opens an empty page is dropped."""
    rows = layout["rows"]
    pages = {p["id"]: p for p in layout["categories"]}

    def shown(rid):
        r = rows.get(rid)
        return r is not None and r.get("platform", "all") in ("all", view)

    out = []
    for n, p in enumerate(layout["categories"]):
        ids = [rid for rid in p["rows"] if isinstance(rid, str) and shown(rid)]
        if n == 0:
            ids = [rid for rid in ids if rows[rid]["type"] != "category" or not rows[rid].get("opens")
                   or any(shown(x) for x in pages[rows[rid]["opens"]]["rows"] if isinstance(x, str))]
        out.append((p["id"], [dict(rows[rid], id=rid) for rid in ids]))
    return out


def row_texts(layout, row):
    """(English label, label word, English help, help word) of a row; a category row without a
    label takes the text of the page it opens."""
    label, word, help_, help_word = row.get("label"), row.get("word", -1), row.get("help"), row.get("help_word", -1)
    if not label and row.get("opens"):
        page = next(p for p in layout["categories"] if p["id"] == row["opens"])
        label, word = page.get("label", ""), page.get("word", -1)
        if not help_:
            help_, help_word = page.get("help", ""), page.get("help_word", -1)
    return label or "", word, help_ or "", help_word


# ---------------------------------------------------------------- export

def export(lang, layout):
    """The translation of a language from its port words: {row id: label, row id + ".help": help}."""
    port = load_json(PORT_JSON[lang])
    out = {}
    for _page, rows in [(p, r) for p, r in layout_pages(layout, "pc") + layout_pages(layout, "switch")
                         + layout_pages(layout, "android")]:
        for row in rows:
            _l, word, _h, help_word = row_texts(layout, row)
            if str(word) in port and row["id"] not in out:
                out[row["id"]] = port[str(word)]
            if str(help_word) in port and row["id"] + ".help" not in out:
                out[row["id"] + ".help"] = port[str(help_word)]
    # the order of the layout: all rows once, then the help lines next to their row
    order = {}
    for rid in layout["rows"]:
        order[rid] = 0
        order[rid + ".help"] = 0
    return {k: out[k] for k in order if k in out}


# ---------------------------------------------------------------- the code tables

def port_ids(src):
    """{P_NAME: number} from the enums and defines of port_menu.c."""
    ids = {}
    for m in re.finditer(r"#define\s+(P_\w+)\s+(\d+)", src):
        ids[m.group(1)] = int(m.group(2))
    for blk in re.finditer(r"enum\s*\{(.*?)\};", src, re.S):
        body = re.sub(r"/\*.*?\*/|//[^\n]*", "", blk.group(1), flags=re.S)
        if not re.match(r"\s*P_", body):
            continue
        cur = None
        for item in body.split(","):
            item = item.strip()
            if not item:
                continue
            m = re.match(r"(P_\w+)\s*(?:=\s*(.+))?$", item, re.S)
            if not m:
                cur = None
                continue
            name, expr = m.groups()
            if expr:
                expr = re.sub(r"P_\w+", lambda x: str(ids[x.group()]), expr)
                assert re.fullmatch(r"[\d\s+\-]+", expr), expr
                cur = eval(expr)  # only digits, + and -
            else:
                cur = None if cur is None else cur + 1
            if cur is not None:
                ids[name] = cur
    return ids


def ini_keys(src):
    """{key: ("number", min, max) or ("choice", [names])} from PORT_INI_KEYS."""
    keys = {}
    for m in re.finditer(r"^\s*NUMBER\((\w+), [\w.\[\]]+, -?\d+, (-?\d+), (-?\d+),", src, re.M):
        keys[m.group(1)] = ("number", int(m.group(2)), int(m.group(3)))
    for m in re.finditer(r'^\s*CHOICE\((\w+), [\w.\[\]]+, -?\d+, \w+, "(?:[^"\\]|\\.)*", \w+((?:, "[^"]*")+)\)', src, re.M):
        keys[m.group(1)] = ("choice", re.findall(r'"([^"]*)"', m.group(2)))
    return keys


# ---------------------------------------------------------------- values
# A value is a list of parts: a string (ASCII), ("w", P_NAME or number, English text) or MARK_PART.
# The rows below mirror the Val* functions of src/pc/port_menu.c (a word falls back to the English
# text when the language has none).

MARK_PART = ("mark",)


def w(name, en):
    return ("w", name, en)


def toggle():
    return [["< ", w("P_ON", "On"), " >"], ["< ", w("P_OFF", "Off"), " >"]]


def value_variants(row, keys, names):
    """The values a row can show, as lists of parts."""
    h, ini, kind = row.get("handler", ""), row.get("ini", ""), row["type"]
    out = None
    if h == "scale":
        out = [["< ", w("P_MAX", "Max")], ["< ", w("P_AUTO", "Auto")], ["< 8 >"]]
    elif h == "aspect":
        out = [["< ", w("P_AUTO", "Auto"), " >"]] + [["< " + n[:1].upper() + n[1:] + " >"] for n in keys["aspect"][1][1:]]
    elif h == "fullscreen":
        out = toggle()
    elif h == "stitch":
        out = [["< ", w("P_OFF", "Off"), " >"], ["< ", w(263, "List"), " >"], ["< ", w("P_AUTO", "Auto"), " >"]]
        out += [v + [" ", w(265, "Next stage")] for v in out]
    elif h == "language":
        names = [w(n, en) for n, en in (("P_LANG_EN", "English"), ("P_LANG_UK", "Ukrainian"), ("P_LANG_ES", "Spanish"))]
        out = [["< ", n, " >"] for n in names]
    elif h == "voice":
        out = [["< PS1 ", w("P_LANG_EN", "English"), " >"], ["< ", w("P_JAPANESE", "Japanese"), " >"],
               ["< PSP ", w("P_LANG_EN", "English"), " >"]]
    elif h == "music":
        out = [["< ", w("P_ORIGINAL", "Original"), " >"], ["< ", w("P_ENHANCED", "Enhanced"), " >"],
               ["< ", w("P_ALTERNATIVE", "Alternative"), " >"],
               ["  ", w("P_ORIGINAL", "Original"), " ", w("P_NOFILES", "No files")]]
    elif h == "buttons":
        out = [["< ", w("P_AUTO", "Auto"), ": Nintendo >"], ["< Nintendo >"], ["< Xbox >"], ["< PlayStation >"]]
    elif h == "confirm":
        out = [["< ", w("P_AUTO", "Auto"), ": ", MARK_PART, " >"], ["< ", MARK_PART, " >"]]
    elif h == "pad_letters":
        out = [["< ", w("P_AUTO", "Auto"), " >"], ["< Nintendo >"], ["< Xbox >"]]
    elif h == "second_items":
        out = [["< ", w(380, "Pocket"), " >"], ["< ", w(1014, "Use"), " >"]]
    elif h == "look_range":
        out = [["< %d >" % v] for v in (1, 48, 120)] + [["< ", w("P_OFF", "Off"), " >"]]
    elif h == "minimap_size":
        out = [["< " + n[:1].upper() + n[1:] + " >"] for n in keys["minimap_size"][1]]
    elif h == "minimap_look":
        out = [["< ", w("P_MINIMAP_CLASSIC", "Classic"), " >"], ["< ", w("P_MINIMAP_PAINTED", "Painted"), " >"]]
    elif h == "relic_switch":
        out = [["< ", w("P_ORIGINAL", "Stock"), " >"], ["< ", w(262, "Modern"), " >"]]
    elif h == "rumble":
        out = [["< ", w("P_OFF", "Off"), " >"], ["< ", w("P_RUMBLE_DAMAGE", "Damage"), " >"],
               ["< ", w("P_RUMBLE_SOUND", "Sound"), " >"]]
    elif h == "rumble_balance":
        out = [["< ", w("P_RUMBLE_L", "L"), "100 ", w("P_RUMBLE_R", "R"), "100 >"]]
    elif h == "cheat_character":
        out = [["< ", w(n, en), " >"] for n, en in (("P_GAME", "Game"), ("P_ALUCARD", "Alucard"), ("P_RICHTER", "Richter"),
                                                    ("P_RICHTER_SATURN", "Richter (Saturn)"),
                                                    ("P_MARIA_PSP", "Maria (PSP)"), ("P_MARIA_SATURN", "Maria (Saturn)"))]
    elif h == "balance_set":
        out = [["< ", w("P_BALANCE_" + n.upper(), n), " >"] for n in ("Port", "PS1", "Saturn", "Custom")]
    elif h.startswith("balance_"):
        out = [["< ", w("P_BALANCE_PS1", "PS1"), " >"], ["< ", w("P_BALANCE_SATURN", "Saturn"), " >"]]
    elif h == "room_edge":
        out = [["< ", w(182, "Black"), " >"], ["< ", w(183, "Hybrid"), " >"], ["< ", w(184, "Neighbours"), " >"],
               ["< ", w(185, "Seamless"), " >"]]
    elif h in ("shader", "movie_filter"):
        names = [w("P_OFF", "Off"), w("P_SHADER_SCANLINES", "Scanlines"), w("P_SHADER_LCD", "LCD grid"),
                 "CRT zfast", "CRT Easymode", "CRT Geom"]
        names += ["RetroArch"] if h == "shader" else [w(948, "As game")]
        out = [["< ", n, " >"] for n in names]
    elif h == "castle_map_look":
        names = [w("P_LOOK_" + n.split()[0].upper(), n) for n in ("Classic", "Living tiles", "Engraving", "Ink", "Silhouette", "Parchment")]
        out = [["< ", n, " >"] for n in names + [w("P_NOFILES", "No files")]]
    elif h == "portraits":
        names = [w("P_AUTO", "Auto"), "HD", w("P_PORTRAITS_ORIGINAL", "Original")]
        out = [["< ", n, " >"] for n in names]
    elif h == "easy_spells":
        out = [["< ", v, " >"] for v in (w("P_OFF", "Off"), w(944, "Learned"), w(945, "All"))]
    elif h == "bestiary":
        out = [["< ", v, " >"] for v in (w(1102, "Buy"), w(1103, "From start"), w(1104, "Original"))]
    elif h == "hud_style":
        out = [["< ", w("P_HUD_CLASSIC", "Classic"), " >"], ["< ", w("P_HUD_IMPROVED", "Improved"), " >"]]
    elif h == "jp_cards":
        out = [["< ", w(261, "Extra"), " >"], ["< ", w("P_JP_CARDS", "Japanese"), " >"], ["< ", w("P_OFF", "Off"), " >"]]
    if out is None:  # generic rows: the ini key gives the values
        key = keys.get(ini)
        if kind == "toggle":
            out = toggle()
            if ini.startswith("cheat_") and key and key[0] == "number" and key[2] == 2:
                out.append(["< ", w(651, "Session"), " >"])
        elif kind == "number" and key and key[0] == "number":
            fmt = row.get("format", "< %d >")
            # the ends, 0, and the largest number of each digit count in between
            vals = {key[1], key[2]} | {v for v in [0] + [10 ** k - 1 for k in range(1, 8)] if key[1] <= v <= key[2]}
            out = [[fmt % v] for v in sorted(vals)]
        elif kind == "choice" and key and key[0] == "choice":
            out = [["< " + n[:1].upper() + n[1:] + " >"] for n in key[1]]
        elif kind in ("custom", "action", "category"):
            out = [] if kind != "custom" else [["< ? >"]]
    return out or []


# ---------------------------------------------------------------- widths

class Words:
    """The words of a language and the letters it can draw."""

    def __init__(self, lang, ids, cmap=None):
        self.lang, self.ids, self.cmap = lang, ids, cmap
        self.port = load_json(PORT_JSON[lang]) if lang in PORT_JSON else {}
        self.cell = CELL[lang]
        self.dropped = set()

    def text_w(self, text, upper_ascii=False):
        """px of a text of this language's letters; a letter it has no cell for is dropped."""
        n = 0
        for ch in text:
            if self.lang == "en" or not self.cmap:
                ok = 0x20 <= ord(ch) < 0x7F if self.lang == "en" else True
            else:
                ok = ord(ch) in self.cmap
            if ok:
                n += 1
            else:
                self.dropped.add(ch)
        return n * self.cell

    def english_w(self, text):
        return len(text) * self.cell  # ASCII only: every letter has its cell

    def word_w(self, ref, en):
        num = self.ids[ref] if isinstance(ref, str) else ref
        if self.lang != "en" and str(num) in self.port:
            return self.text_w(self.port[str(num)])
        return self.english_w(en)

    def parts_w(self, parts):
        total = 0
        for p in parts:
            if isinstance(p, str):
                total += self.english_w(p)
            elif p == MARK_PART:
                total += MARK
            else:
                total += self.word_w(p[1], p[2])
        return total

    def parts_text(self, parts):
        out = []
        for p in parts:
            if isinstance(p, str):
                out.append(p)
            elif p == MARK_PART:
                out.append("(mark)")
            else:
                num = self.ids[p[1]] if isinstance(p[1], str) else p[1]
                out.append(self.port[str(num)] if self.lang != "en" and str(num) in self.port else p[2])
        return "".join(out)

    def squeezed_w(self, parts):
        """The width after the game takes the space inside "< " and " >" (DrawMain): the last " >"
        anywhere ("< ON > RESTART" too), then a "< " at the start."""
        w_ = self.parts_w(parts)
        flat = "".join(p if isinstance(p, str) else "\0" for p in parts)
        k = flat.rfind(" >")
        cut = (1 if k > 0 else 0) + (1 if flat.startswith("< ") and k != 1 else 0)
        return w_ - cut * self.cell

    def label_w(self, layout, row, tr):
        label, word, _h, _hw = row_texts(layout, row)
        if tr and row["id"] in tr:
            return self.text_w(tr[row["id"]], True) if self.lang != "en" else self.text_w(tr[row["id"]])
        return self.word_w(word, label) if word >= 0 else self.english_w(label)

    def help_w(self, layout, row, tr):
        _l, _w, help_, help_word = row_texts(layout, row)
        key = row["id"] + ".help"
        if tr and key in tr:
            return self.text_w(tr[key])
        return self.word_w(help_word, help_) if help_word >= 0 else self.english_w(help_)


def load_cmap(path):
    if not path or not os.path.isfile(path):
        return None
    data = open(path, "rb").read()
    if data[:8] != b"SOTNCMAP":
        raise SystemExit(f"{path}: not a cmap.bin")
    n = struct.unpack_from("<I", data, 8)[0]
    return {struct.unpack_from("<I", data, 12 + 8 * i)[0] for i in range(n)}


def read_translation(path):
    if not path:
        return None
    raw = open(path, "rb").read()
    if len(raw) > 65536:
        raise SystemExit(f"{path}: over 64 KiB")
    text = raw.decode("utf-8-sig")  # strict
    tr = json.loads(text)
    assert isinstance(tr, dict) and all(isinstance(v, str) for v in tr.values()), "a flat map of strings"
    return tr


def check(lang, layout, view, tr=None, cmap=None, src_ids=None, src_keys=None):
    """The rows of the menu with their widths: a list of dicts."""
    ids = src_ids or port_ids(open(PORT_MENU_C, encoding="utf-8").read())
    keys = src_keys or ini_keys(open(INI_KEYS_H, encoding="utf-8").read())
    words = Words(lang, ids, cmap)
    rows = []
    for pid, page_rows in layout_pages(layout, view):
        bar = len(page_rows) > MAIN_LINES
        budget = BUDGET - (BAR if bar else 0)
        for row in page_rows:
            lw = words.label_w(layout, row, tr)
            variants = value_variants(row, keys, None)
            best = max(variants, key=words.squeezed_w) if variants else None
            vw = words.squeezed_w(best) if best else 0
            raw = max((words.parts_w(v) for v in variants), default=0)
            rows.append({"lang": lang, "view": view, "page": pid, "row": row["id"], "label": lw, "value": vw,
                         "raw_value": raw, "total": lw + vw, "budget": budget, "bar": bar,
                         "over": lw + vw - budget, "help": words.help_w(layout, row, tr),
                         "worst": words.parts_text(best) if best else "",
                         "_words": words, "_variants": variants})
    return rows, words


def dump_check(lang, view, rows, layout):
    """Compare with a menu dump (tools/test/menu_dump): the width of every label, and of every value
    it shows, must be the width this tool computes. Returns a list of messages."""
    path = os.path.join(DUMPS, f"{lang}.{view}.txt")
    if not os.path.isfile(path):
        return []
    by_row = {(r["page"], r["row"]): r for r in rows}
    bad = []
    for line in open(path, encoding="utf-8"):
        if line.startswith("#") or not line.strip():
            continue
        page, rid, label, value, _help = line.rstrip("\n").split("\t")
        r = by_row.get((page, rid))
        if not r:
            continue

        def px(field):
            if lang == "en":
                n = 0
                for part in re.split(r"(\\x[0-9A-F]{2})", field):
                    n += MARK if re.fullmatch(r"\\x[0-9A-F]{2}", part) else CELL["en"] * len(part)
                return n
            toks, n, i = field.split(), 0, 0
            while i < len(toks):
                if toks[i] == "FE":
                    n += MARK
                    i += 2
                else:
                    n += CELL[lang]
                    i += 1
            return n

        if px(label) != r["label"]:
            bad.append(f"{lang} {view} {page}/{rid}: label is {px(label)} px in the dump, {r['label']} px here")
        if value != "-":
            widths = {r["_words"].parts_w(v) for v in r["_variants"]}
            if px(value) not in widths:
                bad.append(f"{lang} {view} {page}/{rid}: value {px(value)} px in the dump, not one of {sorted(widths)}")
    return bad


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    ex = sub.add_parser("export")
    ex.add_argument("lang", choices=("uk", "es"))
    ex.add_argument("-o", "--out")
    ex.add_argument("--menu", default=LAYOUT)
    wd = sub.add_parser("width")
    wd.add_argument("--lang", default="all", choices=("all",) + LANGS)
    wd.add_argument("--menu", default=LAYOUT, help="a menu.json (default: the built-in one)")
    wd.add_argument("--translation", help="a translation file; it applies to the one --lang")
    wd.add_argument("--platform", default="both", choices=("pc", "switch", "both"))
    wd.add_argument("--known", help="a file of known overflows: 'lang view page row' lines")
    wd.add_argument("--dump", action="store_true", help="also compare with tools/test/menu_dump (default layout only)")
    wd.add_argument("--cmap", help="a cmap.bin of the language (letters it can draw); default: all letters count")
    wd.add_argument("--all", action="store_true", help="list every row, not only the flagged ones")
    args = ap.parse_args(argv)
    layout = load_json(args.menu)
    if args.cmd == "export":
        text = json.dumps(export(args.lang, layout), ensure_ascii=False, indent=1) + "\n"
        if args.out:
            with open(args.out, "w", encoding="utf-8", newline="\n") as f:
                f.write(text)
        else:
            sys.stdout.write(text)
        return 0
    langs = LANGS if args.lang == "all" else (args.lang,)
    if args.translation and len(langs) != 1:
        ap.error("--translation needs one --lang")
    tr = read_translation(args.translation)
    known = set()
    if args.known:
        known = {tuple(l.split()[:4]) for l in open(args.known, encoding="utf-8") if l.strip() and not l.startswith("#")}
    bad = 0
    for lang in langs:
        for view in ("pc", "switch") if args.platform == "both" else (args.platform,):
            rows, words = check(lang, layout, view, tr, load_cmap(args.cmap))
            if args.dump and args.menu == LAYOUT and not tr:
                for msg in dump_check(lang, view, rows, layout):
                    print("MISMATCH", msg)
                    bad += 1
            for r in rows:
                key = (lang, view, r["page"], r["row"])
                if r["over"] > 0:
                    state = "WARN known" if key in known else "OVER"
                    bad += key not in known
                    print(f"{state:10} {lang} {view:6} {r['page']}/{r['row']}: label {r['label']} + value {r['value']}"
                          f" = {r['total']} px, budget {r['budget']}{' (scroll bar)' if r['bar'] else ''}, over by {r['over']},"
                          f" widest value \"{r['worst']}\"")
                elif args.all:
                    print(f"ok         {lang} {view:6} {r['page']}/{r['row']}: {r['total']} of {r['budget']} px")
            if words.dropped:
                print(f"NOTE       {lang}: no cell for {''.join(sorted(words.dropped))}, dropped from the widths")
    print("menu width:", "ok" if not bad else f"{bad} problem(s)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
