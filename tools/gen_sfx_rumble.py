#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Generate the PC rumble table from the extracted US sound configuration."""

import argparse
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SFX_HEADER = ROOT / "include/sfx.h"
US_CONFIG = ROOT / "src/dra/gen/us/sfx_config.h"
SATURN_SFX = ROOT / "src/pc/saturn_sfx.c"
TABLE = ROOT / "src/pc/sfx_rumble_table.h"
US_FIELDS = ROOT / "tools/sfx_rumble_us_fields.txt"
TEXTURES = ROOT / "tools/sfx_rumble_textures.txt"
HITS = ROOT / "tools/sfx_rumble_hits.txt"
TAP_LEN = {1: 2, 2: 1}  # texture rows TAP_LOW, TAP_HIGH: frames of a tap
GAP_FRAMES = 2          # still frames after every tick (sfx_rumble.c)

FIRST = 0x600
US_LAST = 0x8E0
SATURN_FIRST = 0x8F6
LAST = 0x916

BOSS_HURT_IDS = (
    0x70B, 0x70C, 0x7EF, 0x7F7, 0x7F8, 0x801, 0x802, 0x807, 0x819, 0x81B,
    *range(0x836, 0x83C), *range(0x85B, 0x85E), 0x879, 0x87A, 0x8C2, 0x813,
    *range(0x7D7, 0x7DD),
)
EXPLICIT = {
    0x705: "HIT",
    0x706: "SWING",
    0x707: "STOMP_SOFT",
    0x708: "MAGIC",
    **dict.fromkeys(BOSS_HURT_IDS, "BOSS_HURT"),
}

# Apply these patterns in order to names without the SFX_ prefix.
RULES = [
    ("NONE",
     r"UNUSED|(?:^|_)UI(?:_|$)|DEBUG_SELECT|^VO_|FAERIE|YOUSEI|NOSE_DEMON|"
     r"^DEMON_|SWORD_SERVANT_|^MARIA_|_LOOP$|CLOCK|_TICK$|AMBIENCE|SNORE|"
     r"BIRD|BELL|JINGLE|HEARTBEAT|OAR_ROW|CROAK|MEOW|CAW|BLIPS|QUIET_STEPS|"
     r"BAT_ECHO|CREAK|RATTLE|BUBBLE(?!_BURST)|BUZZ|GALLOP|NEIGH|CURTAIN|"
     r"SHUTTER|PHOTOGRAPH|WOLF_BARK|SCREECH"),
    ("LEVEL_UP", r"LEVEL_UP"),
    ("PICKUP", r"_PICKUP$|ITEM_YOINK|DEATH_TAKES_ITEMS"),
    ("BOSS_BIG",
     r"BOSS_DEFEATED|DRACULA_FLY_IN|GRANFALOON_(APPEAR|SCREAMS|BODIES)|"
     r"DOPPLEGANGER_APPEAR|SUC_APPEAR|MONSTER_SILHOUETTE|_ROAR|"
     r"WARG_DEATH_HOWL|WARG_GROWL|OLROX_TRANSFORM|CASTLE_GATE_RISE|"
     r"WOODEN_BRIDGE_EXPLODE|ELEVATOR_START"),
    ("EXPLODE_BIG",
     r"STUTTER_EXPLODE|^EXPLODE_[A-F]$|FM_EXPLODE|FM_THUNDER_EXPLODE|"
     r"CANNON_EXPLODE|_EXPLODE$|EXPLODE_8|TELEPORT_BANG|SCIFI_BLAST|ORB_BREAK|"
     r"GLASS_BREAKS|MAGIC_GLASS_BREAK|TREE_BRANCH_SNAP|OUIJA_TABLE_DEATH|"
     r"CORNER_GUARD_DEATH|HEAD_FALL"),
    ("EXPLODE_SMALL",
     r"EXPLODE_SMALL|EXPLODE_FAST|SMALL_FLAME_IGNITE|SKELETON_DEATH|"
     r"RED_SKEL_COLLAPSE|FIRE_BURST|SPLAT|BUBBLE_BURST|WEAPON_BREAK|BODY_RIP"),
    ("FIRE",
     r"FIRE_SHOT|FIREBALL|FIRE_ATTACK|LARGE_FLAMES|BREATH_ATTACK|MUSKET_SHOT|"
     r"FLAME_WHIP|CURSE_PROJ|CURSE_ATTACK|SEED|NAPALM|TRIANGLE_ATTACK|"
     r"MAGIC_ATTACK|HOMING_ORB|ROLLING_ORB|POISON|VENOM|FIRE_DEMON"),
    ("ELECTRIC", r"THUNDER|ELECTRICITY|LASER|PENTAGRAM|BLOOD_CROSS|BLIZZARD"),
    # The regular breakable aliases use CANDLE_HIT or CANDLE_HIT_WHOOSH_A.
    # A skull knock is a small bounce, not a metal clang.
    ("BREAK_SMALL",
     r"CANDLE_HIT|CONTAINER_BREAK|GLASS_BREAK|GLASS_SHARDS|BREAKABLE|SKULL_KNOCK"),
    ("HIT", r"WEAPON_HIT|WEAPON_STAB|WHIP_HIT|_HIT$|SKULL_BONK|BODY_HIT|MEDUSA_STONE"),
    ("CLANG",
     r"METAL_CLANG|GUARD_TINK|RSTONE_TINK|SUBWEAPON_TINK|SCRAPE_ECHO|"
     r"SKELERANG_CATCH|MUSKET_RELOAD|ORB_BOUNCE"),
    ("STOMP_HARD",
     r"STOMP_HARD|_STOMP$|BALL_IMPACT|CREATURE_HAMMER|ELEVATOR_SLAM|"
     r"LEVER_METAL_BANG|START_SLAM|JUMP_ATTACK|CHARGE_STAB|CHARGE_ATTACK|"
     r"SPIN_ATTACK|ARM_STRETCH|AKMODAN_II_MOVE|SPEAR_GUARD_MOVE"),
    ("STOMP_SOFT", r"STOMP_SOFT|SLIDE_SKID|WATER_SPLASH|^SCRAPE_"),
    ("DOOR", r"DOOR|SHUTTING_WINDOW|SWITCH_CLICK|COFFIN_SWISH"),
    ("RUBBLE", r"WALL_DEBRIS|STONE_MOVE|TOMBSTONE_MOVE|DEBRIS|DISSOLVE|RAPID_SCRAPE"),
    ("MAGIC",
     r"TRANSFORM|WEAPON_APPEAR|MAGIC_SWITCH|NOISE_SWEEP|TELEPORT_SYNTH|"
     r"CRASH_CROSS|HOLY_CROSS|HOLY_WATER|HYDRO_STORM|ITEM_CRASH|CLONE|"
     r"DUPLICATES|REVIVE|ANIMALS_APPEAR|CARDINAL_CRASH|WIND_"),
    ("SWING",
     r"(?<!WING_)SWISH|ANIME_SWORD|RUNESWORD_ATTACK|WHIP_ATTACK|WHIP_TWIRL|"
     r"ARROW_SHOT|BONE_THROW|BIBLE_SCRAPE|PSWORD|WEAPON_SWING|SCYTHE|"
     r"SWIPE_ATTACK|STAB_ATTACK|TONGUE|WING_ATTACK|BAT_ATTACK"),
    ("WING", r"WING_FLAP|WING_SWISHES"),
]
RULES = [(cls, re.compile(pattern)) for cls, pattern in RULES]

# The order of SfxRumbleClass in src/pc/sfx_rumble.h.
CLASSES = [
    "NONE", "SWING", "HIT", "CLANG", "BREAK_SMALL", "EXPLODE_SMALL",
    "EXPLODE_BIG", "FIRE", "ELECTRIC", "STOMP_SOFT", "STOMP_HARD", "DOOR",
    "RUBBLE", "MAGIC", "WING", "PICKUP", "LEVEL_UP", "BOSS_BIG", "BOSS_HURT",
    "PLAYER_HURT",
]
# How far a class is felt: the fade distance of sfx_rumble.c (FAR_PX) times
# this. Big booms carry further.
REACH = {
    **dict.fromkeys(CLASSES, 1.0),
    **dict.fromkeys(("EXPLODE_BIG", "BOSS_BIG", "RUBBLE"), 2.0),
    **dict.fromkeys(("STOMP_HARD", "DOOR", "BOSS_HURT"), 1.5),
}


def read_names():
    names = {}
    previous = FIRST
    for label, name, assigned in re.findall(
        r"^\s*/\* (0x[\dA-F]+) \*/ (SFX_\w+)(?:\s*=\s*(0x[\dA-F]+))?\s*[,\n]",
        SFX_HEADER.read_text(encoding="utf-8"),
        re.MULTILINE,
    ):
        sfx_id = int(assigned, 16) if assigned else previous + 1
        if sfx_id != int(label, 16) or sfx_id in names:
            raise ValueError(f"inconsistent SFX id for {name}: {label}")
        names[sfx_id] = name.removeprefix("SFX_")
        previous = sfx_id
    if min(names) != FIRST + 1 or max(names) != SATURN_FIRST - 1:
        raise ValueError("unexpected SFX enum range")
    return names


def read_us_fields():
    fields = []
    for row in US_CONFIG.read_text(encoding="utf-8").splitlines():
        row = row.split("//", 1)[0].strip()
        if row:
            vab, _prog, _note, _volume, mode, _tone, _unk6 = map(
                int, row.removeprefix("{").removesuffix("},").split(",")
            )
            fields.append((vab, mode))
    if len(fields) != US_LAST - FIRST + 1:
        raise ValueError("unexpected US sound configuration length")
    return fields


def render_us_fields(fields):
    # Preserve just the fields used by the rules so offline tests need no disc.
    lines = [
        "# Generated by tools/gen_sfx_rumble.py from the US sound config.",
        "# Hex pairs: VAB and mode for consecutive SFX ids from 0x600 to 0x8E0.",
    ]
    for i in range(0, len(fields), 16):
        lines.append(" ".join(f"{vab:X}{mode:X}" for vab, mode in fields[i:i + 16]))
    return "\n".join(lines) + "\n"


def read_offline_fields():
    rows = US_FIELDS.read_text(encoding="utf-8").splitlines()
    fields = [tuple(int(field, 16) for field in pair)
              for row in rows if not row.startswith("#") for pair in row.split()]
    if len(fields) != US_LAST - FIRST + 1:
        raise ValueError("unexpected offline sound configuration length")
    return fields


def read_textures():
    # One byte per US SFX id: burst << 4 | texture row (sfx_rumble.c), from
    # research/haptic_patterns/texture_features.py; 00 = the class row.
    rows = TEXTURES.read_text(encoding="utf-8").splitlines()
    textures = [int(token, 16) for row in rows if not row.startswith("#")
                for token in row.split()]
    if len(textures) != US_LAST - FIRST + 1:
        raise ValueError("unexpected rumble texture table length")
    for i, byte in enumerate(textures):
        if not 0 <= byte <= 0xFF or byte & 15 >= 10:
            raise ValueError(f"invalid rumble texture 0x{byte:02X} of 0x{FIRST + i:03X}")
    return textures


def read_hits(textures):
    # Tap trains of percussive sounds: id, the 64-bit tap frames, the weak ones.
    hits = []
    for row in HITS.read_text(encoding="utf-8").splitlines():
        if row.startswith("#"):
            continue
        sfx_id, on, weak = (int(field, 16) for field in row.split())
        tap = TAP_LEN.get(textures[sfx_id - FIRST] & 15) if FIRST <= sfx_id <= US_LAST else None
        frames = [n for n in range(64) if on >> n & 1]
        if (tap is None or on >= 1 << 64 or not on & 1 or weak & ~on
                or any(b - a < tap + GAP_FRAMES for a, b in zip(frames, frames[1:]))):
            raise ValueError(f"invalid tap train of 0x{sfx_id:03X}")
        hits.append((sfx_id, on, weak))
    return hits


def read_stand_ins(names):
    by_name = {name: sfx_id for sfx_id, name in names.items()}
    source = SATURN_SFX.read_text(encoding="utf-8")
    stand_ins = re.search(r"\bs_StandIns\[\]\s*=\s*\{(.*?)\};", source, re.DOTALL)
    if stand_ins is None:
        raise ValueError("missing s_StandIns in saturn_sfx.c")
    entries = {}
    for row in stand_ins[1].splitlines():
        row = row.split("//", 1)[0].strip()
        if not row:
            continue
        entry = re.fullmatch(r"\{\s*(0x[\dA-F]+),\s*SFX_(\w+)\s*\},", row)
        if entry is None:
            raise ValueError(f"invalid Saturn stand-in: {row}")
        sfx_id = int(entry[1], 16)
        ps1_id = by_name[entry[2]]
        if not SATURN_FIRST <= sfx_id <= LAST or sfx_id in entries:
            raise ValueError(f"invalid Saturn stand-in id: {entry[1]}")
        entries[sfx_id] = ps1_id
    return entries


def classify(sfx_id, name, vab, mode):
    if sfx_id in EXPLICIT:
        return EXPLICIT[sfx_id]
    if mode in (1, 2, 3) or vab in (1, 2):
        return "NONE"
    return next((cls for cls, pattern in RULES if pattern.search(name)), "NONE")


def generate(names, fields, stand_ins, us_textures):
    classes = ["NONE"] * (LAST - FIRST + 1)
    textures = [0] * (LAST - FIRST + 1)
    leftovers = []
    for sfx_id, name in names.items():
        # The US table ends at 0x8E0. The subsequent named sounds are PSP
        # Maria voice ids, supplied separately by sound_data.c with bank 1.
        vab, mode = fields[sfx_id - FIRST] if sfx_id <= US_LAST else (1, 0)
        cls = classify(sfx_id, name, vab, mode)
        classes[sfx_id - FIRST] = cls
        if cls != "NONE" and sfx_id <= US_LAST:
            textures[sfx_id - FIRST] = us_textures[sfx_id - FIRST]
        if cls == "NONE" and vab in (0, 9):
            leftovers.append(f"0x{sfx_id:03X} vab {vab}: SFX_{name}")
    for sfx_id, ps1_id in stand_ins.items():
        classes[sfx_id - FIRST] = classes[ps1_id - FIRST]
        textures[sfx_id - FIRST] = textures[ps1_id - FIRST]
    # a stale texture table after a change of the class rules
    for i, cls in enumerate(classes):
        texture = us_textures[i] if FIRST + i <= US_LAST else textures[i]
        if (cls == "NONE") != (texture == 0):
            raise ValueError(f"0x{FIRST + i:03X} class {cls} but rumble texture "
                             f"0x{texture:02X}: run texture_features.py again")
    return classes, textures, leftovers


def render_table(classes, textures, hits):
    lines = [
        "// SPDX-License-Identifier: AGPL-3.0-or-later",
        "// Generated by tools/gen_sfx_rumble.py. Do not edit.",
        f"#define SFX_RUMBLE_FIRST 0x{FIRST:03X}",
        f"#define SFX_RUMBLE_LAST 0x{LAST:03X}",
        "",
        "static const u8 s_SfxRumbleClasses[] = {",
    ]
    for i in range(0, len(classes), 4):
        ids = ", ".join(f"SFX_RUMBLE_{cls}" for cls in classes[i:i + 4])
        lines.append(f"    /* 0x{FIRST + i:03X} */ {ids},")
    lines += ["};", "", "// burst << 4 | texture row (sfx_rumble.c)",
              "static const u8 s_SfxRumbleTex[] = {"]
    for i in range(0, len(textures), 8):
        bytes_ = ", ".join(f"0x{byte:02X}" for byte in textures[i:i + 8])
        lines.append(f"    /* 0x{FIRST + i:03X} */ {bytes_},")
    lines += ["};", "", "// tap trains: bit n = a tap n frames after the play; weak taps",
              "static const struct {", "    u16 id;", "    u64 on, weak;",
              "} s_SfxRumbleHits[] = {"]
    lines += [f"    {{0x{sfx_id:03X}, 0x{on:X}, 0x{weak:X}}}," for sfx_id, on, weak in hits]
    lines += ["};", "", "static const float s_SfxRumbleReach[SFX_RUMBLE_CLASSES] = {"]
    lines += [f"    [SFX_RUMBLE_{cls}] = {REACH[cls]:.1f}f," for cls in CLASSES]
    return "\n".join([*lines, "};", ""])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true",
                        help="verify the committed table, with no disc required")
    args = parser.parse_args()

    outputs = {}
    if not args.check or US_CONFIG.is_file():
        fields = read_us_fields()
        outputs[US_FIELDS] = render_us_fields(fields).encode("ascii")
    else:
        fields = read_offline_fields()

    names = read_names()
    us_textures = read_textures()
    stand_ins = read_stand_ins(names)
    classes, textures, leftovers = generate(names, fields, stand_ins, us_textures)
    hits = read_hits(us_textures)
    trains = {sfx_id: (on, weak) for sfx_id, on, weak in hits}
    hits += [(sfx_id, *trains[ps1_id]) for sfx_id, ps1_id in sorted(stand_ins.items())
             if ps1_id in trains]
    outputs[TABLE] = render_table(classes, textures, hits).encode("ascii")

    for path, data in outputs.items():
        if args.check:
            if path.read_bytes() != data:
                parser.exit(1, f"Out of date: {path.relative_to(ROOT)}\n")
        else:
            path.write_bytes(data)

    print(f"NONE with VAB 0 or 9 ({len(leftovers)}):")
    print("\n".join(leftovers))


if __name__ == "__main__":
    main()
