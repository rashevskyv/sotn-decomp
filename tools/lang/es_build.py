#!/usr/bin/env python3
"""Writes tools/lang/es/es.json, es_psp.json, es_ps1.json and es_jp.json.

    python3 tools/lang/es_extract.py     # PSP Spanish -> disks/text/textos_es_psp.json
    python3 tools/lang/es_build.py       # -> tools/lang/es/es*.json
    SOTN_LANG=es python3 tools/lang/sotn_lang.py pack

Strings: the PSP Spanish text of the same row, else the same English line anywhere in
the PSP tables, else es/es_fixes.json (this project's own text).

Dialogue boxes:
  es.json      the PSP Spanish text, timed on the native US box
  es_ps1.json  own translation (es/dialogue_manual.py) where the US PS1 line differs,
               timed on the native US box; it goes over es.json for the PS1 voices
  es_psp.json  the PSP Spanish script with its own timing, for the PSP voices
"""
import collections
import json
import os
import re
import sys
import unicodedata

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "es"))
sys.dont_write_bytecode = True
os.environ["SOTN_LANG"] = "es"
import sotn_lang as L  # noqa: E402
import dialogue_manual as M  # noqa: E402

ES = os.path.join(HERE, "es")
SOURCE = os.path.join(L.DATA, "disks", "text", "textos_es_psp.json")


# ---------------------------------------------------------------- text cleanup

def clean(s):
    # Shift-JIS pairs the PSP keeps inside its one-byte strings (full-width digits and marks)
    s = re.sub("[\x81\x82][\x40-\xfc]", lambda m: bytes(map(ord, m.group(0))).decode("cp932", "replace"), s)
    s = "".join(unicodedata.normalize("NFKC", c) if "！" <= c <= "～" or c == "　" else c for c in s)
    for a, b in (("””", '"'), ("”", '"'), ("“", '"'), ("’", "'"), ("‘", "'"), ("−", "-"), ("…", "..."),
                 ("［", "["), ("］", "]")):
        s = s.replace(a, b)
    return s


def norm(s):
    s = unicodedata.normalize("NFKC", s or "")
    return re.sub(r"[^a-z0-9]", "", s.lower())


# ---------------------------------------------------------------- strings

def psp_lookup(T):
    """-> match(line, english) giving the PSP Spanish for a native string, or None."""
    anywhere = {}
    for name, rows in T.items():
        for x in rows:
            for fe, fs in (("en", "es"), ("name_en", "name_es"), ("desc_en", "desc_es")):
                if fe in x and fs in x and norm(x[fe]):
                    anywhere.setdefault(norm(x[fe]), []).append((name, x[fs]))
    bestiary = {}
    for a, b in zip(T["BESTIARY_1"], T["BESTIARY_2"]):
        bestiary.setdefault(norm(a["en"] + b["en"]), a["es"].strip() + "@" + b["es"].strip())

    def match(p, en):
        t, w = p.get("table"), p["where"]
        m = re.search(r"#(\d+)(?:\.(\w+))?", w)
        k = int(m.group(1)) if m else -1
        if m and t == "SEL_AREA":
            r = T["AREA_%d" % (int(m.group(2)) + 1)]
            if k < len(r):
                return r[k]["es"]
        elif m and re.match(r"(equipment|accessories|enemydefs)#", w):
            tb = {"equipment": "EQUIP", "accessories": "ACC", "enemydefs": "ENEMY"}[w.split("#")[0]]
            f = "desc" if t.endswith("DESC") else "name"
            r = T[tb]
            if k < len(r) and norm(r[k][f + "_en"]) == norm(en):
                return r[k][f + "_es"]
            hit = [x for x in r if norm(x[f + "_en"]) == norm(en)]
            if hit:
                return hit[0][f + "_es"]
            if k < len(r):  # the same row; the PSP's English differs (mostly punctuation)
                return r[k][f + "_es"]
        elif m and (w.startswith("g_SpellDefs") or w.startswith("g_RelicDefs")):
            r = T["SPELL" if "Spell" in w else "RELIC"]
            f = "name" if m.group(2) == "name" else "desc"
            if k < len(r):
                return r[k][f + "_es"]
        elif m and w.startswith("D_800A2D68"):
            if k < len(T["PAUSE"]):
                return T["PAUSE"][k]["es"]
        elif t == "BESTIARY":
            return bestiary.get(norm(en.replace("@", "")))
        elif m and t == "MENU":
            r = T["MENU"]
            hit = [(abs(i - k), i) for i, x in enumerate(r) if norm(x.get("en")) == norm(en) and "es" in x]
            if hit:
                return r[min(hit)[1]]["es"]
        hit = anywhere.get(norm(en))
        if hit:
            # one English word, several tables: the pause menu's own words come first
            order = {"PAUSE": 0, "HELP": 1, "SELECT": 2, "BOSSES": 3, "ENEMY": 4, "FILE_SELECT": 5, "MENU": 6}
            return sorted(hit, key=lambda h: order.get(h[0], 9))[0][1]
        return None

    return match


def strings(source, places, native):
    fixes = L.load_json(os.path.join(ES, "es_fixes.json"))
    match = psp_lookup(source["tables"])
    out, unresolved, used = {}, [], set()
    for p in places["lines"]:
        if p["kind"] == "script":
            continue
        en = native.get((p["table"], p["where"], p["stock"]))
        if en is None:  # not in the US sources now; sotn_lang.py join() skips it too
            print("  not in the sources:", p["id"], p["table"], p["where"])
            continue
        es = None
        for key, table in (("id", fixes.get("id", {})), (en, fixes.get(p["table"], {})), (en, fixes.get("*", {}))):
            k = p["id"] if key == "id" else key
            if k in table:
                es = table[k]
                used.add(k)
                break
        if es is None:
            es = match(p, en)
            if es is not None:
                es = clean(es)
                if p["table"] == "BESTIARY":
                    es = "@".join(x.strip() for x in es.split("@"))
                    if "@" not in en:
                        es = es.rstrip("@")
                else:
                    es = es.rstrip()
                    if p["table"] == "MENU":  # the native rows that start with spaces keep them
                        es = en[:len(en) - len(en.lstrip())] + es.lstrip()
        if es is None:
            if en.strip():
                unresolved.append((p["table"], p["id"], p["where"], en))
            es = en  # a new string with no Spanish yet: the English one, so the pack still builds
        if out.setdefault(p["id"], es) != es:
            print("  two texts for", p["id"], repr(out[p["id"]]), repr(es), "(", repr(en), ")")
    for table, rows in fixes.items():
        if table.startswith("_"):
            continue
        for k in rows:
            if k not in used:
                print("  es_fixes entry not used:", table, repr(k[:40]))
    return out, unresolved


# ---------------------------------------------------------------- dialogue

TOKEN = re.compile(r"\{([sw]?)(\d*)\}|\n|[^{\n]+")


def tokens(s):
    """('tx', text) with "\\n" part of the text, ('s', n), ('w', n), ('op',)."""
    out = []
    for m in TOKEN.finditer(s):
        g = m.group(0)
        if g.startswith("{"):
            out.append((m.group(1), int(m.group(2))) if m.group(1) else ("op",))
        elif out and out[-1][0] == "tx":
            out[-1] = ("tx", out[-1][1] + g)
        else:
            out.append(("tx", g))
    return out


def render(t):
    if t[0] == "tx":
        return t[1]
    return "{}" if t[0] == "op" else "{%s%d}" % t


def plain(markup):
    return "".join(t[1] for t in tokens(markup) if t[0] == "tx")


def tidy(text):
    """Spanish text with the dialogue font's marks, wrapped to the box (paragraph breaks stay)."""
    text = clean(text)
    text = "\n".join(re.sub(r" +", " ", x).strip() for x in text.strip().split("\n"))
    return L.wrap_markup(text)


def boundary_cost(text, i):
    """How bad a place to pause the position before text[i] is."""
    head = text[:i].rstrip(" \n")
    if text[i - 1] == "\n" and head[-1:] in ".!?":
        return 0
    if text[i - 1] not in " \n":
        return 1000
    if head[-1:] in ".!?":
        return 1
    if head[-1:] in ",;:":
        return 6
    return 14 if text[i - 1] == "\n" else 24


def retime(native, spanish):
    """Puts Spanish text on the script timing of the native box: the ops, waits and speeds keep
    their order and relative place, and the speeds shrink as the Spanish text is longer."""
    nat = tokens(native)
    tx = [i for i, t in enumerate(nat) if t[0] == "tx" and t[1].strip()]
    parts = [tidy(p) for p in spanish.split("||")]
    text = "\n".join(parts)
    forced, n = [], 0
    for p in parts[:-1]:
        n += len(p) + 1
        forced.append(n)
    if not tx:
        return None
    head, body, tail = nat[:tx[0]], nat[tx[0]:tx[-1] + 1], nat[tx[-1] + 1:]
    en_len = sum(len(t[1].replace("\n", "")) for t in body if t[0] == "tx")
    es_len = len(text.replace("\n", ""))
    ratio = min(1.0, max(0.6, en_len / max(1, es_len)))

    def scaled(t):
        return ("s", max(1, int(t[1] * ratio + 0.5))) if t[0] == "s" else t

    # the groups of non-text tokens inside the text, each at its share of the native text
    groups, pos, line_waits = [], 0, collections.Counter()
    cur = []
    for t in body:
        if t[0] == "tx":
            if cur:
                groups.append((pos / max(1, en_len), cur))
                cur = []
            pos += len(t[1].replace("\n", ""))
        elif t == ("w", 4) or t == ("w", 8):
            line_waits[t[1]] += 1  # the short pause after a line break
        else:
            cur.append(scaled(t))
    if cur:
        groups.append((pos / max(1, en_len), cur))

    # a "||" takes the group that runs the most ops (a change of speaker)
    pinned = {}
    free = sorted(range(len(groups)), key=lambda g: -sum(t[0] == "op" for t in groups[g][1]))
    for at, g in zip(forced, sorted(free[:len(forced)])):
        pinned[g] = at
    spots, last = {}, 0
    for g, (share, group) in enumerate(groups):
        if g in pinned:
            i = pinned[g]
        else:
            want = share * len(text)
            limit = min([v for k, v in pinned.items() if k > g], default=len(text))
            cands = range(max(1, last), max(max(1, last), limit) + 1)
            i = min(cands, key=lambda i: abs(i - want) + (boundary_cost(text, i) if i < len(text) else 12))
        spots.setdefault(i, []).extend(group)
        last = i
    line_wait = line_waits.most_common(1)[0][0] if line_waits else 0
    out = [render(scaled(t)) for t in head]
    for i, ch in enumerate(text + "\0"):
        group = spots.get(i, [])
        if i and text[i - 1] == "\n" and line_wait and not any(t[0] == "w" for t in group):
            out.append("{w%d}" % line_wait)
        out += [render(t) for t in group]
        if ch != "\0":
            out.append(ch)
    out += [render(scaled(t)) for t in tail]
    return "".join(out)


def psp_timed(markup):
    """The PSP script, wrapped to the box; a box the PSP ends without a pause gets one."""
    toks = tokens(clean(markup))
    text = "".join(render(t) for t in toks)
    text = L.wrap_markup(text)
    toks = tokens(text)
    speed = 7
    for i, t in enumerate(toks):  # a speed far off the PSP range (one box: 38 frames a letter)
        if t[0] == "s":
            if t[1] > 16:
                toks[i] = ("s", speed)
            speed = toks[i][1]
    tx = [i for i, t in enumerate(toks) if t[0] == "tx" and t[1].strip()]
    if not tx:
        return text
    if not any(t[0] == "s" for t in toks[:tx[0]]) and not any(t[0] == "s" for t in toks):
        toks.insert(tx[0], ("s", 3))
        tx = [i + 1 for i in tx]
    if not any(t[0] == "w" and t[1] >= 16 for t in toks[tx[-1] + 1:]):
        toks.insert(tx[-1] + 1, ("w", 64))
    return "".join(render(t) for t in toks)


def dialogue(source, places, boxes_markup):
    """boxes_markup: {key: (native markup, native ops)}."""
    D, loose = source["dialogue"], source["dialogue_all"]
    extra = L.load_json(os.path.join(ES, "es_fixes.json")).get("_psp_refs", {})

    def ref(r):
        """"<box key>/<n>": the n-th run of the box's loose PSP text; "<zone>:<at>:<box>/<n>" likewise."""
        name, n = r.rsplit("/", 1)
        if ":" in name:
            zone, at, box = name.split(":")
            m = next(s for s in loose[zone] if s["at"] == at)["boxes"][int(box)]
        else:
            m = D[name]["es_loose"]
        runs = [x.strip() for x in re.split(r"(?:\{[sw]?\d*\})+", m)]
        return [x for x in runs if x][int(n)]

    own = L.load_json(os.path.join(ES, "es_fixes.json")).get("_dialogue", {})  # no PSP box
    es, ps1, psp, failed = {}, {}, {}, []
    done = collections.Counter()
    for p in places["lines"]:
        if p["kind"] != "script":
            continue
        key, uid = p["key"], p["id"]
        rel, box = key.rsplit("#", 1)
        box = int(box)
        native, nops = boxes_markup[key]
        x = D.get(key, {})
        if key in extra:
            base = "||".join("\n".join(ref(r) for r in part) for part in extra[key])
        elif x.get("es"):
            base = plain(x["es"])
        else:
            base = own.get(key)
        if base is None:  # a new box with no Spanish yet: the English one, so the pack still builds
            failed.append((key, "no PSP text"))
            es[uid] = native
            continue
        es[uid] = retime(native, base)
        done["es"] += 1
        if box in M.PS1.get(rel, {}):
            ps1[uid] = retime(native, M.PS1[rel][box])
            done["ps1"] += 1
        if x.get("es") and key not in extra:
            m = psp_timed(x["es"])
            if tokens(m).count(("op",)) == nops:
                psp[uid] = m
                done["psp"] += 1
            else:
                print("  PSP script of another shape, native timing used:", key)
    for rel, rows in M.PS1.items():
        for box in rows:
            if f"{rel}#{box}" not in boxes_markup:
                print("  dialogue_manual box not found:", rel, box)
    print("dialogue:", dict(done))
    return es, ps1, psp, failed


def native_markup():
    """{key: (markup with {sN} {wN} {} and "\\n", non-flow ops)} of the native boxes."""
    import yaml
    out = {}
    for path in L.dialogue_files():
        rel = os.path.relpath(path, os.path.join(L.DATA, "assets")).replace(os.sep, "/")
        if rel.endswith("credits.yaml"):
            continue
        box, m, ops = 0, [], 0
        for item in yaml.safe_load(open(path, encoding="utf-8"))["script"]:
            name = item[0]
            if name == "TEXT":
                m.append(item[1])
                continue
            code = L.OPS.index(name) if name in L.OPS else None
            if code == 1:
                m.append("\n")
            elif code in (2, 3):
                m.append("{%s%d}" % ("s" if code == 2 else "w", int(item[1])))
            else:
                m.append("{}")
                ops += 1
            if code in (0, 6):
                out[f"{rel}#{box}"] = ("".join(m), ops)
                box, m, ops = box + 1, [], 0
        if m:
            out[f"{rel}#{box}"] = ("".join(m), ops)
    return out


def main():
    L.TABLE, L.TABLE_INDEX = L.rust_table()
    source = L.load_json(SOURCE)
    places = L.load_json(L.PLACES)
    native = {(t, where, L.fnv(text.encode("utf-8"))): text for t, font, text, where in L.native_strings()}
    es, unresolved = strings(source, places, native)
    print(f"strings: {len(es) - len(unresolved)} ids translated, {len(unresolved)} in English")
    for u in unresolved:
        print("  WARNING: no Spanish, the English text stays:", u)
    des, ps1, psp, failed = dialogue(source, places, native_markup())
    for f in failed:
        print("  WARNING: no Spanish, the English box stays:", f)
    es.update(des)
    ids = {p["id"] for p in places["lines"]
           if p["kind"] == "script" or (p["table"], p["where"], p["stock"]) in native}
    print(f"es.json: {len(es)} of {len(ids)} ids" + ("" if len(es) == len(ids) else " (WARNING: the rest stays English)"))
    for name, data in (("es.json", es), ("es_ps1.json", ps1), ("es_psp.json", psp), ("es_jp.json", {})):
        L.save_json(os.path.join(ES, name), data)
    return 0  # gaps are warnings above: a missing text stays English, the pack still builds


if __name__ == "__main__":
    sys.exit(main())
