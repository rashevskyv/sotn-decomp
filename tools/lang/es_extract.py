#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The Spanish text of the owner's PSP image (ULES-00841), next to the English PSP text.

    python3 tools/lang/es_extract.py [--psp IMAGE] [--out disks/text/textos_es_psp.json]

Sources:
  tables    the PSP C sources of this repository (src/**: the English and the Spanish array
            of each GetLang call), and PSPBIN/dra.bin of the image for the item, accessory
            and enemy tables
  dialogue  the cutscene scripts of PSPBIN/<zone>.bin, matched to the US boxes by voice clip
  prologue  src/st/st0/prologue_cutscene_script.h
  pictures  the Spanish area names and title card -> es_banners.json next to it (es/stage_pics.py)
The image is only read. The output holds game text and art: keep it out of git (disks/ is).
"""
import argparse
import collections
import glob
import json
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path[:0] = [HERE, REPO]
sys.dont_write_bytecode = True
import build  # noqa: E402  Disc, identify
import disc_text  # noqa: E402  parse, boxes_of, pair, fit, us_scripts
import sotn_lang  # noqa: E402  OP_ALIAS

DEFAULT_OUT = os.path.join(sotn_lang.DATA, "disks", "text", "textos_es_psp.json")

# The PSP European single byte letters (tools/sotn_str/src/main.rs fix_se)
SE = {0xA6: "ù", 0xA7: "û", 0xA8: "ü", 0xA9: "Œ", 0xAA: "œ", 0xB2: "¡", 0xB3: "¿", 0xB4: "À", 0xB7: "Ä",
      0xAD: ",", 0xB8: "Ç", 0xB9: "È", 0xBA: "É", 0xC5: "Ö",0xCA: "ß", 0xCB: "à", 0xCC: "á", 0xCD: "â", 0xCE: "ä", 0xCF: "ç",
      0xD0: "è", 0xD1: "é", 0xD2: "ê", 0xD4: "ì", 0xD5: "í", 0xD6: "î", 0xD8: "ñ", 0xD9: "ò", 0xDA: "ó",
      0xDB: "ô", 0xDC: "ö", 0xDD: "ú"}

# The PSP 8x8 font: a byte is a glyph index (tools/sotn-assets/sotn/string.go pspFontTable)
FONT8 = [" !'#$%&'()男+,-./", "0123456789:人手=玉?", "石ABCDEFGHIJKLMNO", "PQRSTUVWXYZ[剣]盾_",
         "書abcdefghijklmno", "pqrstuvwxyz炎氷雷~女"]
FONT8_HIGH = {0x90: "ミムÓモÖユヨラリßàáâäﾞè", 0xA0: "éê魔ìíîをñぃóôöùúょü", 0xB0: "金œいうえºかきくけこさしすせそ"}


def text_se(raw):
    return "".join(SE.get(b, chr(b)) for b in raw)


def text_font8(raw):
    out = []
    for b in raw:
        if b >> 4 < len(FONT8):
            out.append(FONT8[b >> 4][b & 15])
        elif (b & 0xF0) in FONT8_HIGH:
            out.append(FONT8_HIGH[b & 0xF0][b & 15])
        else:
            out.append("�")
    return "".join(out)


# -- C initializers ----------------------------------------------------------------------------

TOKEN = re.compile(r"""//[^\n]*|/\*.*?\*/|^\s*\#[^\n]*|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|[A-Za-z_]\w*|-?\d\w*|\S""",
                   re.S | re.M)
ESCAPES = {"n": "\n", "t": "\t", "r": "\r", '"': '"', "'": "'", "\\": "\\", "?": "?"}


def unescape(body):
    def one(m):
        e = m.group(1)
        if e[0] == "x":
            b = int(e[1:], 16)
        elif e[0] in "01234567":
            b = int(e, 8)
        else:
            return ESCAPES[e]
        return SE.get(b, chr(b))
    return re.sub(r"\\(x[0-9A-Fa-f]+|[0-7]{1,3}|.)", one, body, flags=re.S)


class Str(str):
    pass


def initializer(path, symbol):
    """The initializer of `symbol` in a C file: a str, or nested lists of str and token."""
    src = open(os.path.join(REPO, path), encoding="utf-8").read()
    m = re.search(r"\b%s\s*(\[[^\]]*\]\s*)*=\s*" % re.escape(symbol), src)
    if not m:
        raise KeyError(f"{path}: {symbol}")
    toks = (t.group(0) for t in TOKEN.finditer(src, m.end()))
    stack, cur = [], []
    for t in toks:
        t = t.strip()
        if t.startswith(("//", "/*", "#")):
            continue
        if t == "{":
            stack.append(cur)
            cur = []
        elif t == "}":
            done, cur = cur, stack.pop()
            cur.append(done)
            if not stack:
                break
        elif t == ";" and not stack:
            break
        elif t == ",":
            cur.append(None)
        elif t.startswith('"'):
            s = unescape(t[1:-1])
            # adjacent literals join, also through _S( ) and _SE( )
            k = len(cur) - 1
            while k >= 0 and cur[k] in ("(", ")", "_S", "_SE"):
                k -= 1
            if k >= 0 and isinstance(cur[k], Str):
                cur[k] = Str(cur[k] + s)
                del cur[k + 1:]
            else:
                cur.append(Str(s))
        elif t.startswith("'"):
            cur.append(Str(unescape(t[1:-1])))
        else:
            cur.append(t)

    def clean(v):
        if not isinstance(v, list):
            return v
        out, item = [], []
        for t in v + [None]:
            if t is None:
                item = [x for x in item if x not in ("(", ")", "_S", "_SE")]
                if item:
                    out.append(clean(item[0]) if len(item) == 1 else item)
                item = []
            else:
                item.append(t)
        return out

    top = clean(cur)
    return top[0] if len(top) == 1 else top


def pairs(path, en, es):
    """[{en, es}] of two string arrays of the same file."""
    a, b = initializer(path, en), initializer(path, es)
    a = [a] if isinstance(a, str) else a
    b = [b] if isinstance(b, str) else b
    return [{"en": x, "es": y} for x, y in zip(a, b)] + \
           ([{"count": [len(a), len(b)]}] if len(a) != len(b) else [])


SHOP = "src/st/lib_psp/e_shop.c"
STRING_TABLES = {
    "MENU": ("src/dra_psp/d_B4548.c", "D_psp_091C59C0", "D_psp_091C5F58"),
    "AREA_1": ("src/dra_psp/186E8.c", "D_psp_0914A918", "D_psp_0914ADB8"),
    "AREA_2": ("src/dra_psp/186E8.c", "D_psp_0914AB00", "D_psp_0914AFF8"),
    "PAUSE": ("src/dra_psp/menu.c", "D_psp_09147FD8", "D_psp_09148200"),
    "HELP": ("src/dra_psp/menu.c", "D_psp_091488D0", "D_psp_091489A0"),
    "FILE_SELECT": ("src/st/sel/utils_psp.c", "D_psp_092843F0", "D_psp_09284730"),
    "SELECT": ("src/st/sel_psp/select.c", "D_psp_09283BE8", "D_psp_09283CA8"),
    "SHOP_STATS": (SHOP, "D_psp_092A1730", "D_psp_092A2148"),
    "SHOP_MENU": (SHOP, "D_psp_092A1798", "D_psp_092A21A8"),
    "SHOP_SOLD": (SHOP, "D_psp_092A17B8", "D_psp_092A21C8"),
    "SHOP_JEWEL": (SHOP, "D_psp_092A17D8", "D_psp_092A21E8"),
    "SHOP_MAPS": (SHOP, "D_psp_092A1870", "D_psp_092A2280"),
    "BESTIARY_DROPS": (SHOP, "D_psp_092A1990", "D_psp_092A2390"),
    "BESTIARY_RESIST": (SHOP, "D_psp_092A1A20", "D_psp_092A2428"),
    "BESTIARY_ELEMENTS": (SHOP, "D_psp_092A1A88", "D_psp_092A2480"),
    "BESTIARY_NONE": (SHOP, "D_psp_092A1AB8", "D_psp_092A24B0"),
    "BESTIARY_LABELS": (SHOP, "D_psp_092A1B00", "D_psp_092A24E8"),
    "SHOP_TACTIC_LABELS": (SHOP, "D_psp_092A1B60", "D_psp_092A2540"),
    "MUSIC": (SHOP, "D_psp_092A1DC0", "D_psp_092A27F0"),
    "BOSSES": (SHOP, "D_psp_092A1FA8", "D_psp_092A2908"),
    "SCROLL_TEXT": (SHOP, "D_psp_092A2110", "D_psp_092A2A88"),
    "BESTIARY_1": (SHOP, "D_psp_09299A18", "D_psp_0929B4A0"),
    "BESTIARY_2": (SHOP, "D_psp_0929A320", "D_psp_0929BFF0"),
}


def struct_tables():
    path = "src/dra_psp/d_B4548.c"
    out = {}
    out["SPELL"] = [{"name_en": e[0], "name_es": s[0], "desc_en": e[2], "desc_es": s[2]}
                    for e, s in zip(initializer(path, "D_psp_091C7398"), initializer(path, "D_psp_091C7828"))]
    out["RELIC"] = [{"name_en": e[0], "name_es": s[0], "desc_en": e[1], "desc_es": s[1]}
                    for e, s in zip(initializer(path, "D_psp_091C8E40"), initializer(path, "D_psp_091C9560"))]
    return out


# -- dra.bin -----------------------------------------------------------------------------------

DRA_VRAM = 0x090DC980
# (stride, count, offset of the English table, offset of the Spanish table, has descriptions)
DRA_TABLES = {"EQUIP": (0x34, 217, 0xB6530, 0xBACC0, True), "ACC": (0x20, 90, 0xCBE18, 0xCD7B0, True),
              "ENEMY": (0x28, 401, 0xD3770, 0xD7CE0, False)}


def dra_tables(d):
    def cstr(addr, ends=(0, 0xFF)):
        o = addr - DRA_VRAM
        if not 0 <= o < len(d):
            return None
        n = o
        while n < len(d) and d[n] not in ends:
            n += 1
        return d[o:n]

    out = {}
    for name, (stride, count, en, es, desc) in DRA_TABLES.items():
        rows = []
        for i in range(count):
            row = {}
            for lang, base in (("en", en), ("es", es)):
                na, da = struct.unpack_from("<II", d, base + i * stride)
                raw = cstr(na, (0xFF,))  # 8x8 font: byte 0 is the space, FF ends
                if raw is None:
                    sys.exit(f"es_extract: {name} {i} {lang}: bad name pointer {na:08X}")
                row["name_" + lang] = text_font8(raw)
                if desc:
                    raw = cstr(da)
                    if raw is None:
                        sys.exit(f"es_extract: {name} {i} {lang}: bad description pointer {da:08X}")
                    row["desc_" + lang] = text_se(raw)
            rows.append(row)
        out[name] = rows
    return out


# -- dialogue ----------------------------------------------------------------------------------

# Words which only one of the five languages of the image has often
WORDS = {"es": " que el la los las no es y por una pero esta ese mi tu yo muy aqui ",
         "en": " the you and of to is that it this what are your have ",
         "fr": " le les je vous que est pas des une et mais ce qui nous ",
         "it": " il che non di sono una mi ti per ma questo cosa della ",
         "ge": " der die das ich und nicht ist du ein zu sie mit es "}
WORDS = {k: set(v.split()) for k, v in WORDS.items()}


def language(boxes):
    text = " ".join(" ".join(b["parts"]) for b in boxes).lower()
    words = collections.Counter(re.findall(r"[a-zà-ÿœ]+", text))
    score = {k: sum(words[w] for w in v) for k, v in WORDS.items()}
    score["es"] += 3 * sum(text.count(c) for c in "¿¡ñ")
    # French marks that Spanish and Italian lack: a short French script has few common words
    score["fr"] += 3 * sum(text.count(c) for c in "çêâîôûœ")
    best = max(score, key=score.get)
    return best if score[best] else "?"  # no word of any list: not taken for Spanish


def find_scripts(d):
    """disc_text.find with the letters of the five languages."""
    best = {}
    for s in range(0, len(d) - 8):
        if d[s] >= 25:
            continue
        r = disc_text.parse(d, s, False)
        if not r:
            continue
        ops, e = r
        if e in best or e - s < 40:
            continue
        runs = [bytes(o[2][0]) for o in ops if o[1] == "TEXT"]
        tb = b"".join(runs)
        codes = [o[1] for o in ops]
        if 6 not in codes or not {5, 7} & set(codes):
            continue
        if len(tb) < 6 * len(runs) or len(tb) * 3 < e - s:
            continue
        letters = sum(1 for b in tb if chr(b) in " ,.'!?-\"" or chr(b).isascii() and chr(b).isalpha() or b in SE)
        if letters < 0.9 * len(tb) or len(re.findall(rb"[a-z]{3,}", tb)) < 2:
            continue
        best[e] = (s, e, ops)
    out = []
    for v in sorted(best.values(), key=lambda v: v[0]):
        if out and v[0] < out[-1][1]:
            continue
        out.append(v)
    return out


def dialogue(read):
    us = disc_text.us_scripts()
    cache, out, stat = {}, {}, collections.Counter()
    found = collections.defaultdict(list)
    for rel, bs in sorted(us.items()):
        z = disc_text.zone_of(rel)
        if z not in cache:
            d = read(f"PSPBIN/{z}.bin")
            cache[z] = []
            for s, _e, ops in find_scripts(d) if d else []:
                boxes = disc_text.boxes_of(ops, "latin-1")
                for b in boxes:
                    b["parts"] = ["".join(SE.get(ord(c), c) for c in p) for p in b["parts"]]
                lang = language(boxes)
                cache[z].append((lang, s, boxes))
                found[z].append(f"{lang}@{s:X}:{len(boxes)}")
        spanish = [boxes for lang, _s, boxes in cache[z] if lang == "es"]
        got = {}  # one yaml can hold several disc scripts: the best first
        while spanish:
            m = disc_text.pair(bs, spanish, 2)
            fresh = {i: q for i, q in m.items() if i not in got}
            if not m:
                break
            got.update(fresh)
            used = next(iter(m.values()))
            spanish = [s for s in spanish if not any(used is q for q in s)]
        for i, b in enumerate(bs):
            q = got.get(i)
            ops = [sotn_lang.OP_ALIAS.get(o, o) for o in b["ops"]]
            mk = q and disc_text.fit(q, ops)
            row = {"stock": b["text"]}
            if q is None:
                stat["no pair"] += 1
            elif mk is None:
                stat["ops differ"] += 1
                row["es_loose"] = "{}".join(q["parts"])
                row["ops"] = [ops, q["ops"]]
            else:
                row["es"] = mk
                stat["ok"] += 1
            out[b["key"]] = row
    # every Spanish box of the image, also the ones without a US box
    every = {z: [{"at": f"{s:X}", "boxes": ["{}".join(b["parts"]) for b in boxes]}
                 for lang, s, boxes in v if lang == "es"] for z, v in cache.items()}
    return out, every, dict(stat), dict(found)


def prologue():
    s = initializer("src/st/st0/prologue_cutscene_script.h", "prologue_script_es")
    paragraphs = []
    for p in s.rstrip("\0").split("\x02\0"):
        lines = [x for x in p.split("\x01\0") if x.strip("\0")]
        if lines:
            paragraphs.append([x.strip("\0") for x in lines])
    return paragraphs


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--psp", help="PSP image (default: the first one in games/)")
    ap.add_argument("--out", default=DEFAULT_OUT)
    a = ap.parse_args()
    image = a.psp
    if not image:
        for p in sorted(glob.glob(os.path.join(REPO, "games", "**", "*"), recursive=True)):
            if os.path.isfile(p) and build.identify(p)[0] == "pspeu":
                image = p
                break
    if not image or build.identify(image)[0] != "pspeu":
        sys.exit("es_extract: no European PSP image")
    disc = build.Disc(image)

    def read(rel):
        try:
            lba, n, _ = disc.find(disc_text.RES + rel)
        except build.Failed:
            return None
        return disc.read(lba, n)

    tables = {k: pairs(*v) for k, v in STRING_TABLES.items()}
    tables.update(struct_tables())
    tables.update(dra_tables(read("PSPBIN/dra.bin")))
    boxes, every, stat, found = dialogue(read)
    out = {"image": os.path.basename(image), "id": build.identify(image)[1], "tables": tables,
           "dialogue": boxes, "dialogue_all": every, "prologue": prologue()}
    os.makedirs(os.path.dirname(a.out), exist_ok=True)
    with open(a.out, "w", encoding="utf-8", newline="\n") as f:
        json.dump(out, f, ensure_ascii=False, indent=1)
    sys.path.insert(0, os.path.join(HERE, "es"))
    import stage_pics
    pics = stage_pics.extract(read)  # pack reads them: area names and the ST0 title card
    with open(os.path.join(os.path.dirname(a.out), stage_pics.FILE), "w", encoding="utf-8") as f:
        json.dump(pics, f)
    print("es_extract: pictures", " ".join(sorted(pics)))
    print("es_extract:", ", ".join(f"{k} {len(v)}" for k, v in tables.items()))
    for z, v in sorted(found.items()):
        print(f"  {z}: {' '.join(v)}")
    print(f"es_extract: dialogue {stat}, prologue {sum(map(len, out['prologue']))} lines -> {a.out}")


if __name__ == "__main__":
    main()
