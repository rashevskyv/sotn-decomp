#!/usr/bin/env python3
"""Write src/pc/room_light_table.h: the light sources of breakable entities and the rooms that have one.

  python3 tools/pc/gen_room_lights.py           writes src/pc/room_light_table.h
  python3 tools/pc/gen_room_lights.py --check   compares a new run with the header; skips without assets

Every (stage, breakable type) placed in a layout must be in LIGHTS or NOT_LIGHTS, or the run fails.
OPEN lists placed types that are not judged yet: they give no light, and the run prints them.
Entity id 1 is E_BREAKABLE in every stage (decision D3); the id is also written 0x01 in some layouts.
Stage ids come from include/game.h (Saturn ones: src/pc/pc.h). Sprites were checked on contact sheets
(lamps/final_*.png), not here.
"""
import glob, json, os, re, sys

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(REPO, "src", "pc", "room_light_table.h")
BREAKABLE = ("E_BREAKABLE", "0x01")
# the debug stage (mad), the stage left out (st0), and the Saturn stages (SATURN below)
SKIP = ("mad", "st0", "stage15", "stage16", "rstage15", "rstage16")

# (stage, type): (kind, dx, dy, colour, anim). dx, dy: flame from the entity position, as the sprite is
# drawn (rotated by 180 degrees where the reverse castle sets ROT(180)). colour: bake.py rule. anim: the
# animation name in the stage's e_breakable.c. A "flag" note: the flame is judged by eye, not by the mask.
CANDLE = (0.998, 0.882, 1.0)
LIGHTS = {
    # normal castle
    ("no0", 0): ("CANDLE", 0, -7, CANDLE, "anim_1, common candle"),
    ("no0", 1): ("LAMP", 0, 4, (1.0, 0.651, 0.223), "anim_2, glass lamp"),
    ("no0", 2): ("LAMP", 0, 4, (1.0, 0.657, 0.222), "anim_3, ember; flag: kind"),
    ("no0", 8): ("BRAZIER", 0, -1, (1.0, 0.636, 0.207), "anim_10, fire bowl"),
    ("no1", 5): ("BRAZIER", 0, -2, (1.0, 0.636, 0.247), "anim_brazier"),
    ("no1", 6): ("TRIPLE", 0, -5, (1.0, 0.548, 0.269), "anim_candelabra_wall; flag: flame"),
    ("no2", 0): ("CANDLE", 0, -7, CANDLE, "anim_candelabra_wall_double, common candle"),
    ("no2", 2): ("TALL", 0, -61, (1.0, 0.64, 0.256), "anim_candelabra_tall"),
    ("no2", 3): ("CANDELABRA", 0, -39, (1.0, 0.64, 0.256), "anim_candelabra_short"),
    ("no2", 4): ("CANDELABRA", 0, -11, (1.0, 0.64, 0.256), "anim_candelabra_table"),
    ("no2", 6): ("TRIPLE", 0, -5, (1.0, 0.548, 0.269), "anim_candelabra_wall; flag: flame"),
    ("no3", 0): ("CANDLE", 0, -7, CANDLE, "anim_1, common candle"),
    ("np3", 0): ("CANDLE", 0, -7, CANDLE, "anim_1, common candle"),
    ("no4", 0): ("CANDLE", 0, -7, CANDLE, "common candle (D_us_80180DDC)"),
    ("no4", 5): ("BRAZIER", 0, -2, (1.0, 0.636, 0.247), "brazier (D_us_80180E08)"),
    ("no4", 6): ("TRIPLE", 0, -5, (1.0, 0.548, 0.269), "candelabra wall (D_us_80180E14); flag: flame"),
    ("nz0", 0): ("CANDLE", 0, -7, CANDLE, "anim_1, common candle"),
    ("nz0", 1): ("STICK", 0, -3, (1.0, 0.448, 0.273), "anim_2, lamp with a stick"),
    ("nz1", 0): ("CANDLE", 0, -7, CANDLE, "candelabra wall double, common candle"),
    ("nz0", 2): ("TORCH", 0, 1, (1.0, 0.64, 0.25), "anim_3, wall torch; flame seen in the game"),
    ("nz1", 1): ("TORCH", 0, 1, (1.0, 0.64, 0.25), "anim_wall_sconce_flame; flame seen in the game"),
    ("nz1", 4): ("CANDELABRA", 0, -11, (1.0, 0.64, 0.256), "anim_candelabra_table"),
    ("nz1", 5): ("BRAZIER", 0, -2, (1.0, 0.636, 0.247), "anim_brazier"),
    ("nz1", 6): ("TRIPLE", 0, -5, (1.0, 0.548, 0.269), "anim_candelabra_wall_triple; flag: flame"),
    ("mar", 2): ("BRAZIER", 0, -1, (1.0, 0.636, 0.207), "anim_3, the fire bowls of the clock room, as no0 type 8"),
    ("cat", 0): ("LAMP", 1, -3, (1.0, 0.727, 0.298), "anim_wall_lamp_left"),
    ("cat", 1): ("LAMP", 0, -3, (1.0, 0.733, 0.302), "anim_wall_lamp_right"),
    ("cat", 2): ("LANTERN", 0, 1, (1.0, 0.804, 0.645), "anim_hanging_lamp"),
    ("lib", 0): ("LAMP", 0, 12, (1.0, 0.546, 0.242), "anim_hanging_lamp_flame"),
    ("chi", 0): ("BRAZIER", 1, -14, (1.0, 0.645, 0.294), "anim_brazier_short"),
    ("chi", 1): ("TALL", 0, -33, (1.0, 0.645, 0.294), "anim_brazier_tall"),
    ("dai", 0): ("LAMP", 5, 6, (1.0, 0.579, 0.251), "anim_background_flame; flag: kind and flame"),
    ("dai", 1): ("TORCH", 0, -8, (1.0, 0.64, 0.21), "anim_wall_sconce; flame row from bake.py"),
    ("are", 1): ("TORCH", -1, -13, (1.0, 0.62, 0.263), "anim_torch"),
    # reverse castle
    ("rno0", 0): ("CANDLE", -1, 6, CANDLE, "anim_1, common candle, rotated 180"),
    ("rno0", 1): ("LAMP", -1, -5, (1.0, 0.761, 0.222), "anim_2, glass lamp"),
    ("rno0", 2): ("LAMP", -1, -5, (1.0, 0.761, 0.222), "anim_3, ember; flag: kind"),
    ("rno0", 8): ("BRAZIER", -1, -1, (1.0, 0.69, 0.207), "anim_10, fire bowl; flag: flame"),
    ("rno1", 5): ("BRAZIER", -1, 1, (1.0, 0.636, 0.247), "anim_brazier, as drawn; flag: flame"),
    ("rno1", 6): ("TRIPLE", -1, 5, (1.0, 0.548, 0.269), "anim_candelabra_wall_triple; flag: flame"),
    ("rno2", 0): ("CANDLE", -1, 6, CANDLE, "anim_candelabra_wall_double, rotated 180"),
    ("rno2", 2): ("TALL", -1, 60, (1.0, 0.64, 0.256), "anim_candelabra_tall, as drawn"),
    ("rno2", 3): ("CANDELABRA", -1, 38, (1.0, 0.64, 0.256), "anim_candelabra_short, as drawn"),
    ("rno2", 4): ("CANDELABRA", -1, 10, (1.0, 0.64, 0.256), "anim_candelabra_table, as drawn"),
    ("rno2", 6): ("TRIPLE", -1, 5, (1.0, 0.548, 0.269), "anim_candelabra_wall, as drawn; flag: flame"),
    ("rno3", 0): ("CANDLE", -1, 6, CANDLE, "anim_1, rotated 180 (all types of rno3)"),
    ("rno4", 0): ("CANDLE", -1, 6, CANDLE, "rno4 code is asm only; as no4, rotated; flag"),
    ("rno4", 5): ("BRAZIER", -1, 1, (1.0, 0.636, 0.247), "as no4; flag: asm only"),
    ("rno4", 6): ("TRIPLE", -1, 5, (1.0, 0.548, 0.269), "as no4; flag: asm only"),
    ("rcat", 0): ("LAMP", -2, 3, (1.0, 0.65, 0.273), "anim_wall_lamp_left"),
    ("rcat", 1): ("LAMP", -1, 2, (1.0, 0.653, 0.275), "anim_wall_lamp_right"),
    ("rcat", 2): ("LANTERN", -1, -2, (1.0, 0.71, 0.577), "anim_hanging_lamp"),
    ("rlib", 0): ("LAMP", 0, -14, (1.0, 0.616, 0.336), "burning_flame; flag: flame"),
    ("rchi", 0): ("BRAZIER", -2, 13, (1.0, 0.66, 0.384), "anim_brazier_short, as drawn"),
    ("rchi", 1): ("TALL", -1, 32, (1.0, 0.66, 0.384), "anim_brazier_tall, as drawn"),
    ("rdai", 0): ("LAMP", -6, -7, (1.0, 0.56, 0.275), "anim_background_flame; flag: kind and flame"),
    ("rdai", 1): ("TORCH", -1, 3, (1.0, 0.623, 0.277), "anim_wall_sconce"),
    ("rare", 1): ("TORCH", 0, 10, (1.0, 0.546, 0.293), "anim_torch, as drawn; flag: flame"),
    ("rnz0", 0): ("CANDLE", -1, 6, CANDLE, "anim_1, rotated 180"),
    ("rnz0", 1): ("STICK", -1, 2, (1.0, 0.473, 0.31), "anim_2, lamp with a stick"),
    ("rnz0", 2): ("TORCH", -1, -2, (1.0, 0.64, 0.25), "anim_3, wall torch; flame seen in the game"),
    ("rnz1", 1): ("TORCH", -1, -2, (1.0, 0.64, 0.25), "anim2, wall torch; flame seen in the game"),
    ("rnz1", 4): ("CANDELABRA", -1, 10, (1.0, 0.64, 0.256), "anim5, as drawn"),
    ("rnz1", 5): ("BRAZIER", -1, 1, (1.0, 0.636, 0.247), "anim6, as drawn"),
    ("rnz1", 6): ("TRIPLE", -1, 5, (1.0, 0.548, 0.269), "anim7, as drawn; flag: flame"),
    ("rtop", 2): ("TALL", -1, 60, (1.0, 0.64, 0.256), "anim_candelabra_tall, as drawn"),
    ("rtop", 3): ("CANDELABRA", -1, 38, (1.0, 0.64, 0.256), "anim_candelabra_short, as drawn"),
    ("rtop", 6): ("TRIPLE", -1, 5, (1.0, 0.548, 0.269), "anim_candelabra_wall, as drawn; flag: flame"),
    ("top", 2): ("TALL", 0, -61, (1.0, 0.64, 0.256), "anim_candelabra_tall"),
    ("top", 3): ("CANDELABRA", 0, -39, (1.0, 0.64, 0.256), "anim_candelabra_short"),
    ("top", 6): ("TRIPLE", 0, -5, (1.0, 0.548, 0.269), "anim_candelabra_wall; flag: flame"),
}

# (stage, type): anim name. No light: an urn, a jug, a bust, or a frame that draws nothing.
NOT_LIGHTS = {
    ("cat", 7): "anim_urn", ("dai", 7): "anim_urn", ("dai", 8): "anim_jug",
    ("lib", 7): "anim_urn", ("lib", 9): "anim_bust", ("no1", 7): "anim_urn", ("no1", 8): "anim_jug",
    ("no2", 1): "anim_none (frame 0 only)", ("no2", 7): "anim_urn",
    ("no4", 7): "anim_urn (rno4 assumed)", ("rno4", 7): "anim_urn (asm only)",
    ("rcat", 7): "anim_urn", ("rdai", 7): "anim_urn", ("rdai", 8): "anim_jug",
    ("rlib", 7): "anim7 urn", ("rlib", 9): "anim9 bust", ("rno1", 7): "anim_urn", ("rno1", 8): "anim_jug",
    ("rno2", 1): "anim_none (frame 0 only)", ("rno2", 7): "anim_urn",
    ("rtop", 7): "anim_urn", ("rtop", 8): "anim_jug", ("rtop", 9): "anim_bust",
    ("top", 7): "anim_urn", ("top", 8): "anim_jug", ("top", 9): "anim_bust",
    ("bo3", 7): "anim_urn (boss stage bo3)",
}

# placed types not judged yet; they give no light until judged
OPEN = {}

# The Saturn breakables. Their layouts come from the Saturn disc (only build/ has them, not tracked), so the
# types and the lit rooms are listed here and compared with every build that is there. Flames: the mean of
# the fire pixels of the converted frames (the inverted stages draw them hanging, flame down). "np3" is the
# Saturn shaft of NP3 room 1 (stitch.rs, np3_candle.py); the rest of np3 is in LIGHTS above.
# the colour by bake.py: (mean of the flame texels + its WARM) / 2, to max 1
FIRE = (1.0, 0.689, 0.221)
# the Prison's goblet braziers burn blue. The game mixes the warm light into
# each source ("тепло" 30 of a brazier), so this is the blue without that part
BLUE = (0.21, 0.62, 1.27)
SCONCE = "ram head sconce"
# stage folder -> (stage id name, {type: light, None: no flame}, [lit rooms (left, top)])
SATURN = {
    "stage15": ("STAGE_ID_SATURN_15", {0: ("TORCH", -1, -18, FIRE, SCONCE), 1: ("TORCH", -1, -18, FIRE, SCONCE)},
                [(4, 44), (13, 44), (17, 44)]),
    "stage16": ("STAGE_ID_SATURN_16", {0: ("TORCH", -1, -18, FIRE, SCONCE),
                                       1: ("BRAZIER", -1, -35, BLUE, "goblet brazier"), 2: None},
                [(33, 34), (28, 36)]),
    "rstage15": ("STAGE_ID_REVERSE_SATURN_15", {0: ("TORCH", 0, 17, FIRE, SCONCE + ", hanging")},
                 [(51, 18), (47, 19), (43, 19)]),
    "rstage16": ("STAGE_ID_REVERSE_SATURN_16", {0: ("TORCH", 0, 17, FIRE, SCONCE + ", hanging"),
                                                1: ("BRAZIER", 0, 34, BLUE, "goblet brazier, hanging"), 2: None},
                 [(28, 27), (31, 27)]),
    "np3": ("STAGE_NP3", {3: ("BRAZIER", -1, -35, FIRE, "Saturn shaft goblet brazier")}, [(2, 41)]),
}
PC_H = os.path.join(REPO, "src", "pc", "pc.h")

# g_StageId: stage folder -> include/game.h name (STAGE_<NAME>), read from the header
GAME_H = os.path.join(REPO, "include", "game.h")


def game_stage_ids():
    """{STAGE_NAME: value} of include/game.h; the reverse castle is STAGE_<NAME> = STAGE_X | FLAG."""
    text = open(GAME_H, encoding="utf-8", errors="ignore").read()
    vals = {}
    for m in re.finditer(r"^#define\s+(STAGE_\w+)\s+(0x[0-9a-fA-F]+|\d+)\s*$", text, re.M):
        vals[m.group(1)] = int(m.group(2), 0)
    for m in re.finditer(r"^\s*(STAGE_\w+)\s*=\s*([^,\n]+),", text, re.M):
        expr = re.sub(r"STAGE_\w+", lambda n: str(vals.get(n.group(0), 0)), m.group(2).strip())
        try:
            vals[m.group(1)] = eval(expr, {}, {})
        except SyntaxError:
            pass
    return vals


def stage_id(name, ids):
    key = "STAGE_" + name.upper()
    if key not in ids:
        raise SystemExit("stage %s: no %s in include/game.h" % (name, key))
    return ids[key]


def files_of(folder, leaf):
    """The file leaf under folder at the shallowest depth, or None."""
    found = sorted(glob.glob(os.path.join(folder, "**", leaf), recursive=True), key=lambda p: (p.count(os.sep), p))
    return found[0] if found else None


def stages():
    """(name, rooms.json, entity_layouts.json) of every stage and boss stage with a breakable source."""
    for base in ("st", "boss"):
        for folder in sorted(glob.glob(os.path.join(REPO, "assets", base, "*"))):
            name = os.path.basename(folder)
            if name in SKIP or not os.path.isdir(folder):
                continue
            rooms, lay = files_of(folder, "rooms.json"), files_of(folder, "entity_layouts.json")
            src = os.path.join(REPO, "src", base, name)
            has_src = any(os.path.exists(os.path.join(src, f)) for f in ("e_breakable.c", "en_breakable.c"))
            if rooms and lay:
                yield name, rooms, lay
            elif has_src or rooms or lay:
                print("skip %s/%s: rooms.json %s, entity_layouts.json %s" % (
                    base, name, "found" if rooms else "MISSING", "found" if lay else "MISSING"))


def rooms(rooms_path, lay_path):
    """(room, [(x, y, type)]) of each room with breakable entities, in the room order of rooms.json."""
    table = json.load(open(rooms_path))
    layouts = json.load(open(lay_path))
    for r in table:
        if r.get("tileDefId", 0) < 0:
            continue
        ents = layouts["entities"][layouts["indices"][r["entityLayoutId"]]]
        yield r, [(e["x"], e["y"], e["params"] >> 12) for e in ents if str(e["id"]) in BREAKABLE and e["x"] >= 0]


def saturn_id(name):
    """The value of a STAGE_ID_* of src/pc/pc.h."""
    m = re.search(r"\b%s\s*=?\s+(0x[0-9a-fA-F]+|\d+)" % name, open(PC_H, encoding="utf-8").read())
    if not m:
        raise SystemExit("no %s in src/pc/pc.h" % name)
    return int(m.group(1), 0)


def saturn_placed(path):
    """{(left, top): set of breakable types} of a build's saturn_stage_data.h."""
    text = open(path, encoding="utf-8").read()
    layouts = {int(n): [[int(v, 0) for v in r.split(",")] for r in re.findall(r"\{([^{}]*)\}", body)]
               for n, body in re.findall(r"s_SaturnStageLayout(\d+)\[\]\s*=\s*\{(.*?)\n\};", text, re.S)}
    table = re.search(r"s_SaturnStageRooms\[\] = \{(.*?)\n\};", text, re.S).group(1)
    placed = {}
    for r in re.findall(r"\{\s*(\d+), (\d+), (\d+), (\d+), \{ (\d+), (\d+), (\d+), (\d+) \} \}", table):
        left, top, gfx, layout = int(r[0]), int(r[1]), int(r[5]), int(r[7])
        if gfx != 255:  # 255: a connector
            # rows: x, y, entity id | flags, index, params
            types = {e[4] >> 12 for e in layouts.get(layout, []) if e[2] & 0x3FF == 1 and e[0] != 0xFFFF}
            placed.setdefault((left & 63, top & 63), set()).update(types)
    return placed


def saturn_check(name, types, lit):
    """Errors where a build's layouts do not agree with the SATURN row."""
    errors = []
    if name == "np3":
        found = [(rooms_json, os.path.join(os.path.dirname(rooms_json), "us", "entity_layouts.json")) for rooms_json
                 in glob.glob(os.path.join(REPO, "build", "*", "saturn_stitches", "assets", "np3", "rooms.json"))]
        builds = [(rp, {(r["left"] & 63, r["top"] & 63): {t for _, _, t in brk} & set(types)
                        for r, brk in rooms(rp, lp)}) for rp, lp in found]
    else:
        builds = [(p, saturn_placed(p)) for p in glob.glob(
            os.path.join(REPO, "build", "*", "data", "ST", name.upper(), "saturn_stage_data.h"))]
    for path, placed in builds:
        unknown = set().union(*placed.values()) - set(types)
        real = sorted(k for k, ts in placed.items() if any(types.get(t) for t in ts))
        if unknown or real != sorted(lit):
            errors.append("%s: %s has lit rooms %s, types not listed %s" % (name, path, real, sorted(unknown)))
    return errors


def build():
    """(light source rows, room rows, report lines). Exits with a message on an undecided placed type."""
    ids = game_stage_ids()
    sources, room_rows, report, errors, open_seen = {}, [], [], [], {}
    room_of = {}
    for name, rp, lp in stages():
        sid = stage_id(name, ids)
        placed = {}
        found = 0
        for r, brk in rooms(rp, lp):
            types = set(t for _, _, t in brk)
            for t in types:
                placed[t] = placed.get(t, 0) + sum(1 for _, _, u in brk if u == t)
            lit = [t for t in types if (name, t) in LIGHTS]
            key = (sid, r["left"] & 63, r["top"] & 63)
            room_of.setdefault(key, []).append((name, r["id"] if "id" in r else "?", bool(lit)))
            if lit:
                found += 1
                if key not in room_rows:
                    room_rows.append(key)
        for t in sorted(placed):
            if (name, t) in LIGHTS:
                sources[(sid, t)] = (name, t)
            elif (name, t) in NOT_LIGHTS:
                pass
            elif (name, t) in OPEN:
                open_seen[(name, t)] = OPEN[(name, t)]
            else:
                errors.append("%s type %d (%d placed): neither LIGHTS nor NOT_LIGHTS" % (name, t, placed[t]))
        light = sorted(t for n, t in LIGHTS if n == name and t in placed)
        report.append("%-6s 0x%02X rooms with light %3d  light types %-14s not light %-22s open %s" % (
            name, sid, found, light, sorted(t for n, t in NOT_LIGHTS if n == name and t in placed),
            sorted(t for n, t in OPEN if n == name and t in placed)))
    for key, members in room_of.items():
        lit = [m for m in members if m[2]]
        if lit and len(members) > len(lit):
            report.append("warning: room cell %s shared by %d rooms, %d without light" % (
                key, len(members), len(members) - len(lit)))
    for (name, t), why in sorted(open_seen.items()):
        report.append("OPEN %s type %d: %s (no light until judged)" % (name, t, why))
    rows = [(sid, t, *LIGHTS[(n, t)]) for (sid, t), (n, t) in sources.items()]
    for name, (id_name, types, lit) in SATURN.items():
        sid = ids[id_name] if id_name in ids else saturn_id(id_name)
        rows += [(sid, t, *light) for t, light in types.items() if light]
        room_rows += [(sid, left, top) for left, top in lit]
        errors += saturn_check(name, types, lit)
        report.append("%-8s 0x%02X rooms with light %3d  (Saturn table)" % (name, sid, len(lit)))
    rows.sort(key=lambda r: r[:2])
    return rows, room_rows, report, errors


def render(rows, room_rows):
    out = ["// Generated by tools/pc/gen_room_lights.py. Do not edit.",
           "// Light sources: stage = g_StageId, type = params >> 12, dx/dy = flame from the entity position.",
           "#ifndef ROOM_LIGHT_TABLE_H", "#define ROOM_LIGHT_TABLE_H", "",
           "static const LightSource s_LightSources[] = {"]
    for sid, t, kind, dx, dy, col, note in rows:
        out.append("    {0x%02X, %d, LIGHT_%s, %d, %d, {%s}}, // %s" % (
            sid, t, kind, dx, dy, ", ".join("%.3ff" % c for c in col), note))
    out += ["};", "", "// Rooms with a light: stage, map cell left and top (g_Tilemap.left/top & 63)",
            "static const LightRoom s_LightRooms[] = {"]
    for stage, left, top in room_rows:
        out.append("    {0x%02X, %d, %d}," % (stage, left, top))
    out += ["};", "", "#endif", ""]
    return "\n".join(out)


def main(argv):
    if "--check" in argv and not os.path.isdir(os.path.join(REPO, "assets", "st")):
        print("skip: no assets in %s" % REPO)
        return 0
    rows, room_rows, report, errors = build()
    for line in report:
        print(line)
    if errors:
        for e in errors:
            print("ERROR", e)
        print("not written: decide every placed type in LIGHTS or NOT_LIGHTS")
        return 1
    text = render(rows, room_rows)
    if "--check" in argv:
        same = os.path.exists(OUT) and open(OUT, encoding="utf-8").read() == text
        print("%s: %s" % (OUT, "up to date" if same else "differs"))
        return 0 if same else 1
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    print("wrote %s: %d light sources, %d rooms" % (OUT, len(rows), len(room_rows)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
