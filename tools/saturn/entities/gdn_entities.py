#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Underground Garden (Saturn STAGE_15) and Cursed Prison (STAGE_16) enemy
data for the PC stage modules.

Reads the Saturn disc files and writes one C header into the build folder:
the converted sprite frames (ANIMSET_OVL banks), their 4bpp pages as one
graphics bank per room, the sprite palettes, the decorations' inits and the
Saturn-only enemy records 400-425. Nothing it writes is kept in git.

The frame tables, palettes and offsets follow sotn-ultimate's gdn_assets.py
(SPRITE_SETS, DECORATIONS, PALETTE_BLOCKS); the packing is its
saturn_sprites.py. The PC has the whole PS1 sprite area free (tpages 18-23:
the stage tiles are drawn by the native 8x8 renderer), so each room gets one
bank and no zone streaming is needed.

The Prison's Spear Guard, Bone Archer and Slinger run the PS1 code (NO4,
NO0): the Saturn frames keep the PS1 frame numbers, so frame n of a Saturn
bank becomes frame n of its ANIMSET_OVL bank.

usage: gdn_entities.py <saturn disc dir> <output header> [STAGE_15|STAGE_16|RSTAGE16]
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import saturn_sprites  # noqa: E402
from saturn_sprites import PsxSpriteSheet, SaturnStage  # noqa: E402

SAT_BANK16 = (0x060F0858, 0x060F079C)
TREE_FRAMES = (set(range(1, 21)) | {23} | set(range(26, 34)) | {35, 47} |
               set(range(54, 67)) | set(range(68, 74)) | {87, 88})


# Saturn -> PSX sprite narrowing per stage (saturn_sprites' settings, keyed
# by bank address and image). From sotn-ultimate v1.6 (renanbianchi,
# AGPL-3.0); measured with help of rips by Soldjermon (The Spriters Resource).
def narrow_breeder(bank):
    ss = saturn_sprites
    ss.SHAPE_BANKS.add(bank)
    # the head and jaw: hand edits (columns kept, pixels taken); per width,
    # as the image is stored once at its widest
    ss.COLUMN_KEEP[bank, 1] = {13: [0, 2, 3, 4, 5, 6, 7, 8, 11, 12, 13, 14, 15],
                               12: None}
    ss.PIXEL_FIX[bank, 1] = [(5, 1, (4, 3))]
    ss.COLUMN_KEEP[bank, 2] = {7: [0, 1, 3, 4, 5, 6, 7], 6: None}
    ss.PIXEL_FIX[bank, 2] = [(3, 1, (3, 2)), (3, 2, (3, 2)), (4, 3, (3, 4))]
    ss.FRAME_DX[bank, 2, 2] = 1
    ss.FRAME_DX[bank, 11, 2] = 1
    # the death and debris spin: a clear border round their images
    ss.PAD_IMAGES.update((bank, i) for i in (1, 2, 3, 12, 13, 20, 47, 48, 49, 50, 51))


def narrow_garden():
    ss = saturn_sprites
    leaper, tree, boss = 0x060F82C8, 0x060F6DC4, 0x060F43C4
    ss.COLUMN_PICK.update((leaper, boss))
    ss.RARE_PICK.update((leaper, boss))
    ss.PAD_IMAGES.update((boss, i) for i in (46, 49, 50))
    narrow_breeder(0x060FA7B8)
    ss.SHAPE_BANKS.add(tree)
    ss.GUARD_BANKS.add(leaper)
    ss.GUARD_BANKS.update((tree, i) for i in range(27, 42))  # fruits
    ss.GUARD_BANKS.update((tree, i) for i in range(64, 77))  # leaves
    # the face in frames 3-4 and 12-14: the upper teeth 3, 3, 3, 2 wide
    face = [0, 1, 3, 4, 5, 6, 8, 9, 11, 12, 13, 14, 15, 16, 17, 18, 19,
            21, 23, 24, 25, 26, 28, 29, 30, 31, 33, 34, 35, 36, 37, 38,
            40, 41, 43, 44, 45, 46, 48, 49, 50, 51, 52, 53, 54]
    for img in (7, 18, 19, 20):
        ss.COLUMN_KEEP[tree, img] = face
    ss.PAD_IMAGES.update((tree, i) for i in range(27, 42))
    ss.FRAME_DX[tree, 8, 16] = 2
    ss.FRAME_DX[tree, 9, 8] = 1  # ours, not the mod's: the eye touched the nose


def narrow_prison_decorations(bank):
    """Both Prisons' bank 16: the decorations' columns and pixel touch-ups
    (prs_deco_columns.txt), the candle flames, the sconce's glow and stand."""
    ss = saturn_sprites
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                        "prs_deco_columns.txt")
    with open(path) as f:
        for line in f:
            key, sep, val = line.split("#")[0].partition(":")
            key, val = key.split(), val.split()
            if not sep or key[0] == "nudge":
                continue
            if key[0] == "px":
                img, y, x = map(int, key[1:])
                # ours, not the mod's: the corpses (14-19) keep the Saturn's
                # opaque black between the ribs, which the rip has not
                if val == ["-"] and img >= 14:
                    continue
                src = None if val == ["-"] else (int(val[0]), int(val[1]))
                ss.PIXEL_FIX.setdefault((bank, img), []).append((y, x, src))
            else:
                ss.COLUMN_KEEP[bank, int(key[0])] = [int(v) for v in val]
    ss.COLUMN_PICK.update((bank, i) for i in (0, 2, 4, 5))
    ss.COLUMN_SAME[bank, 8] = ((bank, 7), 0)
    # the broken candelabra's stand jumped a pixel left
    ss.PART_DX[bank, 6] = 1


def narrow_prison():
    ss = saturn_sprites
    narrow_prison_decorations(0x060E8F60)
    ss.PAD_BANKS.add(0x060ECB58)  # the Specter
    ss.COLUMN_PICK.add(0x060ECB58)
    # the sinking block and its floor plate keep their see-through rivet edges;
    # one pixel left, where the narrowed room has their place
    for img, keep in ((0, [0, 1, 2, 4, 5, 6, 7, 8, 10, 11, 12, 14, 15, 16]),
                      (1, [0, 1, 2, 4, 5, 6, 7, 8, 10, 11, 12, 13, 15, 16])):
        ss.COLUMN_KEEP[0x060E900C, img] = keep + [17, 18, 19, 20, 21]
        ss.PART_DX[0x060E900C, img] = -1
    narrow_breeder(0x060EE2A0)  # the Garden's bank byte for byte


def narrow_reverse_prison():
    narrow_prison_decorations(0x060E88F0)
    # the Wraith's last wisp shrinks spinning
    saturn_sprites.PAD_IMAGES.add((0x060ECFA0, 60))


# (ANIMSET_OVL n, frames): frame = (group, bank, frame table, index[, dy[, pal]])
SPRITE_SETS = [
    (2, [("candles",) + SAT_BANK16 + (f,) for f in (0x26, 0x27, 0x28, 0x29, 0x2A)]),
    (3, "decorations"),
    (4, [("drips",) + SAT_BANK16 + (f,)
         for f in (1, 2, 3, 0x13, 0x14, 0x15, 0x16, 0x17)]),
    (7, [("gargoyles", 0x060F2ED8, 0x060F4018, f) for f in range(1, 60)]),
    (8, [("skbreeder", 0x060FA7B8, 0x060FAF64, f,
          32 if 13 <= f <= 31 else 16 if f <= 12 else 0) for f in range(1, 38)]),
    (9, [("leaper", 0x060F82C8, 0x060F86CC, f) for f in range(1, 26)]),
    (10, [("gardener", 0x060F96D8, 0x060FA59C, f) for f in range(1, 46)]),
    (11, [("tree", 0x060F6DC4, 0x060F7EFC, f, 0, -3 if 54 <= f <= 66 else 0)
          if f in TREE_FRAMES else None for f in range(1, 89)]),
    (12, [("maneater", 0x060F8BFC, 0x060F9470, f) for f in range(1, 56)]),
    (13, [("boss", 0x060F43C4, 0x060F6A90, f) for f in range(1, 87)]),
    (14, [("boss",) + SAT_BANK16 + (46,)]),
    # Saturn 0x20, the Slinger: the Prison's bank (0x060EC6AC) byte for byte,
    # so it runs the PS1 code (NO0) like the Prison's
    (15, [("slinger", 0x060F2AF4, 0x060F2E20, f) for f in range(1, 23)]),
    # Saturn 0x36, Thornweed (params 0) and Corpseweed (1): the PS1's code
    # (CHI). The Saturn keeps its anims, hitboxes and sensors; frames 17, 18
    # and 28 are the leaves, stalk and splash its primitives draw
    (5, [("thornweed", 0x060F8858, 0x060F8B10, f) for f in range(1, 29)]),
]
# primitive textures: name -> (ANIMSET_OVL n, frame); each frame has one part
PRIM_PARTS = {"CORPSEWEED_LEAVES": (5, 17), "CORPSEWEED_STALK": (5, 18),
              "CORPSEWEED_PROJ": (5, 28)}
DECORATIONS = (0x060F1F90, 6)
DECORATION_GROUPS = ["candles", "candles", "scene", "scene", "scene", "scene"]
PALETTE_BLOCKS = {"GARGOYLE": ("gargoyles", 0x060F2ED8),
                  "TREE": ("tree", 0x060F6DC4)}
BLEED_BANKS = (0x060F82C8, 0x060F6DC4)
STP_BANKS = ()
# the ordinary rooms (s_SaturnStageRooms 0-3) each group is used in
GROUP_ROOMS = {
    "candles": (0, 1, 3), "scene": (2,), "drips": (1, 3), "gargoyles": (0,),
    "skbreeder": (0,), "leaper": (0,), "gardener": (1,), "tree": (0,),
    "maneater": (3,), "boss": (2,), "banner": (0,), "slinger": (0,),
    "thornweed": (1, 3),
}
ROOMS = 4
# the area name banner (Saturn 0x09, room 0): bank 18's three 64x48 thirds of
# "地下庭園 / Underground Garden" and its 16x16 star (e_mod_banner.c)
BANNER = (0x060F08D4, (0, 1, 2, 6), "banner")
GARDEN = dict(SPRITE_SETS=SPRITE_SETS, DECORATIONS=DECORATIONS,
              DECORATION_GROUPS=DECORATION_GROUPS, PALETTE_BLOCKS=PALETTE_BLOCKS,
              BLEED_BANKS=BLEED_BANKS, STP_BANKS=STP_BANKS,
              GROUP_ROOMS=GROUP_ROOMS, ROOMS=ROOMS, BANNER=BANNER,
              PRIM_PARTS=PRIM_PARTS, NARROW=narrow_garden)
# Cursed Prison: bank and frame table addresses from config/saturn
# stage_16_user_syms.txt and the gfx segments of stage_16.prg.yaml
P_BANK16 = (0x060E8F60, 0x060E8F08)
PRISON = dict(
    SPRITE_SETS=[
        # the breakables' frames keep their Saturn numbers (stdata.c)
        (2, [("candles",) + P_BANK16 + (f,) for f in range(1, 13)]),
        (3, "decorations"),
        (7, [("gargoyles", 0x060ECEF0, 0x060EE030, f) for f in range(1, 60)]),
        (8, [("spearguard", 0x060EB498, 0x060EC46C, f) for f in range(1, 65)]),
        (9, [("archer", 0x060EABC4, 0x060EB218, f) for f in range(1, 41)]),
        (10, [("slinger", 0x060EC6AC, 0x060EC9D8, f) for f in range(1, 23)]),
        # Specter (Saturn 0x20) and Will-o'-Wisp (0x28-0x2C): e_mod_ghosts.c
        (11, [("specter", 0x060ECB58, 0x060ECE10, f) for f in range(1, 25)]),
        (12, [("wisp", 0x060EEC7C, 0x060EEFBC, f) for f in range(1, 42)]),
        # bank 19: the room 0 stone pillar (1) and its switch (2), Saturn
        # 0x17 / 0x16 (e_mod_pillar.c)
        (13, [("pillar", 0x060E900C, 0x060E9000, f) for f in (1, 2)]),
        # Saturn 0x24, the Skeleton Breeder: the Garden's bank byte for byte
        # (frame table at bank + 0x7AC), no layout places it
        (14, [("skbreeder", 0x060EE2A0, 0x060EEA4C, f,
               32 if 13 <= f <= 31 else 16 if f <= 12 else 0)
              for f in range(1, 38)]),
    ],
    DECORATIONS=(0x060EA1CC, 6),
    DECORATION_GROUPS=["candles"] * 6,
    PALETTE_BLOCKS={"GARGOYLE": ("gargoyles", 0x060ECEF0),
                    "SPECTER": ("specter", 0x060ECB58),
                    "WISP": ("wisp", 0x060EEC7C)},
    BLEED_BANKS=(),
    # drawn translucent (the Saturn's colour calculation on sprite type 5)
    STP_BANKS=(0x060ECB58, 0x060EEC7C),
    GROUP_ROOMS={"candles": (0, 1), "gargoyles": (1,), "spearguard": (0,),
                 "archer": (0,), "slinger": (0,), "specter": (1,),
                 "wisp": (1,), "pillar": (0,), "banner": (0, 1),
                 "skbreeder": (0,)},
    # the area name banner (Saturn 0x09, rooms 0 and 1): bank 18's two
    # 128x48 halves of "呪われた牢獄 / Cursed Prison" (e_mod_banner.c)
    BANNER=(0x060E8FA8, (0, 1), "banner"),
    ROOMS=2,
    PRIM_PARTS={},
    NARROW=narrow_prison,
)
# Anti-Chapel's mirror, the inverted Cursed Prison (RSTAGE16): banks and
# frame tables from the entity updates of RSTAGE16.PRG (the Saturn enemy
# table: 0x15 Wight, 0x18 Wraith, 0x1C Flying Zombie, 0x20 Gargoyle, 0x23
# Jack O'Bones, 0x26 Nova Skeleton)
R_BANK16 = (0x060E88F0, 0x060E8898)
RPRISON = dict(
    SPRITE_SETS=[
        # the Prison's candles, byte for byte (the breakables' frames)
        (2, [("candles",) + R_BANK16 + (f,) for f in range(1, 13)]),
        (3, "decorations"),
        (7, [("gargoyles", 0x060EDE90, 0x060EEFD0, f) for f in range(1, 60)]),
        # the PS1 enemies (RNO2, RNO4 code): their frames keep the PS1 numbers
        (8, [("zombie", 0x060EDA00, 0x060EDDE4, f) for f in range(1, 26)]),
        (9, [("jack", 0x060EF2C8, 0x060EF510, f) for f in range(1, 22)]),
        (10, [("nova", 0x060EF730, 0x060EFB84, f) for f in range(1, 39)]),
        # the Saturn-only Wight and Wraith (e_mod_wight.c, e_mod_wraith.c)
        # (the Saturn draws the Wight at the entity + (0, 32): converted down)
        (11, [("wight", 0x060EA3BC, 0x060ECA7C, f, 32) for f in range(1, 101)]),
        (12, [("wraith", 0x060ECFA0, 0x060ED788, f) for f in range(1, 46)]),
    ],
    DECORATIONS=(0x060E9A30, 6),
    DECORATION_GROUPS=["candles"] * 6,
    PALETTE_BLOCKS={"GARGOYLE": ("gargoyles", 0x060EDE90),
                    # the Wight's palette shimmer (e_mod_wight.c)
                    "WIGHT": ("wight", 0x060EA3BC),
                    # one block, so STP_BANKS applies to it
                    "NOVA": ("nova", 0x060EF730)},
    BLEED_BANKS=(),
    # the Nova Skeleton's ring, laser and pulse are drawn additive: their
    # dark texels must blend away (opaque, they are big black shapes)
    STP_BANKS=(0x060EF730,),
    GROUP_ROOMS={"candles": (0, 1), "gargoyles": (0,), "zombie": (0,),
                 "jack": (0,), "nova": (0,), "wight": (0, 1),
                 "wraith": (1,)},
    BANNER=None,
    ROOMS=2,
    # the Nova Skeleton's charge ring (frame 35, palette A; 38, palette B)
    # and its laser (frame 37: the near end, the beam, the far end)
    PRIM_PARTS={"NOVA_RING": (10, 35), "NOVA_RING_B": (10, 38),
                "NOVA_LASER0": (10, 37, 0), "NOVA_LASER1": (10, 37, 1),
                "NOVA_LASER2": (10, 37, 2)},
    NARROW=narrow_reverse_prison,
)
STAGES = {"STAGE_15": GARDEN, "STAGE_16": PRISON, "RSTAGE16": RPRISON}
# Reverse Garden (RSTAGE15): its own table, rstage15_entities.py
from rstage15_entities import RGARDEN  # noqa: E402
STAGES["RSTAGE15"] = RGARDEN
QUADRANTS = [(t, q) for t in range(18, 24) for q in range(4)]
CLUT_BASE = 0x210
GAME_BASE, ENEMY_DEFS, FIRST, COUNT = 0x06066000, 0x06080288, 400, 26
# The names of the Saturn-only records (the Japanese names of GAME.PRG,
# src/saturn/game/cfgjp.c g_EnemyDefs[400..425]). The other records are
# projectiles and hazards with no name. Ukrainian: tools/lang/uk/ua_items.json
ENEMY_NAMES = {
    400: "Gargoyle", 401: "Copper Armor", 402: "Efreet",
    404: "Skeleton Leader", 405: "Gardener", 406: "Human Face Tree",
    408: "Maria Renard", 413: "Water Leaper", 414: "Man Eater",
    415: "Gargoyle", 416: "Gargoyle", 417: "Spectre", 418: "Will O' Wisp",
    420: "Skeleton Breeder", 421: "Skeleton Beast", 423: "Wight",
    424: "Wraith", 425: "Skeleton Guardian",
}


# Saturn-only hand items that enemies drop -> the drop id of the port's own
# item (items.h SATURN_DROP_BASE: 0x183 + k is ITEM_ASTRAL_DAGGER + k).
SATURN_ONLY_DROPS = {
    173: 0x185,  # Woodland Shield (Man Eater 414, rare): ITEM_WOODLAND_SHIELD
    175: 0x186,  # Double Blade Axe (Gargoyle 416, rare): ITEM_DOUBLE_BLADE_AXE
}


def ps1_drop(n):
    """A Saturn drop number as the PS1's (ItemDrops, items.h); 0: no drop.

    Below 0x80 the prizes (hearts, gold, subweapons) are the PS1's table.
    0x80 + n: Saturn hand item n (176 of them, GAME.PRG g_EquipDefs). 0-69
    are the PS1's, 72-168 the PS1's 70-166 (Mana Prism 292 -> 0x122,
    Antivenom 274 -> 0x110); 70-71, 169-175 are Saturn-only or unchecked
    (SATURN_ONLY_DROPS gives two of them the port's own item).
    0x130 + n: Saturn armor n (104, g_AccessoryDefs; the names decoded):
    0-52 are the PS1's (0x129 + n), 55-74 the PS1's 54-73 (Zircon 64 ->
    0x168); 53-54 and 75 on are Saturn-only or unchecked.
    """
    if n < 0x80:
        return n
    h = n - 0x80
    if h in SATURN_ONLY_DROPS:
        return SATURN_ONLY_DROPS[h]
    if h < 70:
        return 0x80 + h
    if 72 <= h <= 168:
        return 0x80 + h - 2
    a = h - 176
    if 0 <= a <= 52:
        return 0x129 + a
    if 55 <= a <= 74:
        return 0x129 + a - 1
    return 0


assert (ps1_drop(292), ps1_drop(274), ps1_drop(289), ps1_drop(314),
        ps1_drop(368), ps1_drop(301), ps1_drop(303), ps1_drop(298),
        ps1_drop(5)) == (0x122, 0x110, 0x11F, 0x133, 0x168, 0x185, 0x186, 0, 5)


def quad_vram(tpage, quad):
    return ((tpage & 15) * 64 + (quad & 1) * 32,
            (tpage >> 4) * 256 + (quad >> 1) * 128)


def allocate(sizes):
    """Quadrant indices per group; groups that share a room never overlap."""
    slots = {}
    for g in sorted(sizes, key=lambda g: -sizes[g]):
        used = {i for h, s in slots.items()
                if set(GROUP_ROOMS[h]) & set(GROUP_ROOMS[g]) for i in s}
        free = [i for i in range(len(QUADRANTS)) if i not in used]
        if len(free) < sizes[g]:
            raise SystemExit("gdn: %s needs %d quadrants, %d free"
                             % (g, sizes[g], len(free)))
        slots[g] = free[:sizes[g]]
    return slots


# The bestiary's pictures of the Saturn-only enemies (src/pc/saturn_bestiary.c):
# record id -> (ANIMSET_OVL bank, frame, palette offset). The Gargoyles' offset
# is GargoyleSetPalette's (e_mod_gargoyle.h).
PICS = {
    "STAGE_15": {400: (7, 2, 0x12), 404: (13, 1, 0), 405: (10, 21, 0),
                 406: (11, 5, 0), 413: (9, 2, 0), 414: (12, 1, 0),
                 415: (7, 2, 0), 416: (7, 2, 9), 420: (8, 13, 0),
                 421: (8, 1, 0)},
    "STAGE_16": {417: (11, 4, 0), 418: (12, 9, 0)},
    "RSTAGE15": {401: (5, 1, 0), 402: (6, 25, 0), 425: (10, 1, 0)},
    "RSTAGE16": {423: (11, 1, 0), 424: (12, 9, 0)},
}
PIC_W, PIC_H = 96, 112  # MONSTER.BIN's pictures


def picture(parts, sheet, cluts, pal):
    """A sprite frame as a librarian picture: 15-bit, 0 transparent, centred,
    made smaller (nearest) when it is larger than the picture."""
    px = {}
    for p in parts[::-1]:  # the first part is drawn on top
        page = sheet.pages[sheet.quadrants.index(
            (p["tileset"] >> 2, p["tileset"] & 3))]
        for y in range(p["height"]):
            for x in range(p["width"]):
                i = page[p["top"] + y][p["left"] + x]
                if i:
                    px[p["x"] + x, p["y"] + y] = cluts[p["clut"] - CLUT_BASE + pal][i]
    x0, y0 = min(x for x, _ in px), min(y for _, y in px)
    w = max(x for x, _ in px) - x0 + 1
    h = max(y for _, y in px) - y0 + 1
    s = max(1, w / PIC_W, h / PIC_H)
    nw, nh = min(PIC_W, int(w / s)), min(PIC_H, int(h / s))
    ox, oy = (PIC_W - nw) // 2, (PIC_H - nh) // 2
    out = [0] * (PIC_W * PIC_H)
    for y in range(nh):
        for x in range(nw):
            out[(oy + y) * PIC_W + ox + x] = px.get(
                (x0 + int(x * s), y0 + int(y * s)), 0)
    return out


def write_header(path, lines):
    head = ["// Generated by tools/saturn/entities/gdn_entities.py, do not commit"]
    with open(path, "w") as f:
        f.write("\n".join(head + lines) + "\n")


def main(disc, out_path, stage="STAGE_15"):
    # the stage's tables replace the module's (allocate() reads GROUP_ROOMS)
    globals().update(STAGES[stage])
    st = SaturnStage(os.path.join(disc, stage + ".PRG"),
                     os.path.join(disc, stage + ".CHR"),
                     os.path.join(disc, "0.BIN"))
    decos = []
    for v in range(DECORATIONS[1]):
        o = DECORATIONS[0] - st.base + v * 28
        bank, frames, _pal, z, order = struct.unpack_from(">IIHHB", st.prg, o)
        anim = struct.unpack_from(">I", st.prg, o + 24)[0]
        decos.append(((DECORATION_GROUPS[v], bank, frames, st.prg[anim - st.base + 1]),
                      0x67 + order if z == 0x20 else z))
    sets = [(n, [d[0] for d in decos] if f == "decorations" else f)
            for n, f in SPRITE_SETS]
    saturn_sprites.BLEED_BANKS.update(BLEED_BANKS)
    saturn_sprites.STP_BANKS.update(STP_BANKS)
    saturn_sprites.TRIM_BANKS.update(STAGES[stage].get("TRIM_BANKS", {}))
    STAGES[stage]["NARROW"]()

    def fill(sheets):
        for g, bank in PALETTE_BLOCKS.values():
            sheets[g].palette_block(st, bank)
        out = []
        for n, frames in sets:
            bank = []
            for e in frames:
                if e is None:
                    bank.append(None)
                    continue
                parts = sheets[e[0]].frame(st, *e[1:4], e[5] if len(e) > 5 else 0)
                dy = e[4] if len(e) > 4 else 0
                bank.append([dict(p, y=p["y"] + dy) for p in parts])
            out.append((n, bank))
        if BANNER:
            bank, imgs, g = BANNER[:3]
            clut = sheets[g]._clut(st.palettes(bank)[0])
            out.append(("banner", [sheets[g]._place(st, bank, i) + (clut,)
                                   for i in imgs]))
        return out

    seen = {g: PsxSpriteSheet([(0, 0)] * 16, CLUT_BASE) for g in GROUP_ROOMS}
    fill(seen)
    sizes = {}
    for g in GROUP_ROOMS:
        probe = PsxSpriteSheet(QUADRANTS * 2, CLUT_BASE)
        probe.prepack(st, seen[g].requests)
        sizes[g] = probe.used_quadrants()
    while True:
        slots = allocate(sizes)
        cluts = []
        sheets = {g: PsxSpriteSheet([QUADRANTS[i] for i in slots[g]], CLUT_BASE, cluts)
                  for g in GROUP_ROOMS}
        short = None
        for g in GROUP_ROOMS:
            try:
                sheets[g].prepack(st, seen[g].requests)
            except AssertionError:
                short = g
                break
        if short is None:
            break
        sizes[short] += 1
    banks = fill(sheets)
    # parts drawn together from one point still meet (JOIN_GROUPS)
    saturn_sprites.check_join_groups()
    assert CLUT_BASE + len(cluts) <= 0x300, "too many sprite palettes"

    game = open(os.path.join(disc, "GAME.PRG"), "rb").read()
    L = []
    w = L.append
    w("// Generated by tools/saturn/entities/gdn_entities.py from the Saturn")
    w("// disc. Build output: do not commit.")
    w("// clang-format off")
    blocks = []
    for g in GROUP_ROOMS:
        for k in range(sheets[g].used_quadrants()):
            name = "s_GdnGfx_%s%d" % (g, k)
            data = sheets[g].quadrant_pixels(k)
            blocks.append((sheets[g].quadrants[k], name, g))
            w("static u8 %s[%d] __attribute__((aligned(4))) = {" % (name, len(data)))
            for i in range(0, len(data), 32):
                w("    " + ",".join("%d" % b for b in data[i:i + 32]) + ",")
            w("};")
    for r in range(ROOMS):
        w("static u_long* s_GdnGfxBankRoom%d[] = {" % r)
        w("    (u_long*)GFX_BANK_4BPP,")
        for (tpage, quad), name, g in blocks:
            if r in GROUP_ROOMS[g]:
                vx, vy = quad_vram(tpage, quad)
                w("    GFX_ENTRY(0x%03X, 0x%03X, 128, 128, %s)," % (vy, vx, name))
        w("    GFX_TERMINATE(),")
        w("};")
    w("#define GDN_ROOM_GFX_BANKS %s" % ", ".join(
        "(GfxBank*)s_GdnGfxBankRoom%d" % r for r in range(ROOMS)))
    w("#define GDN_ROOM_GFX_COUNT %d" % ROOMS)
    w("#define GDN_SPRITE_CLUT_BASE 0x%03X" % CLUT_BASE)
    w("#define GDN_SPRITE_CLUT_COUNT %d" % len(cluts))
    w("static u16 s_GdnSpritePals[] = {")
    for pal in cluts:
        w("    " + ", ".join("0x%04X" % c for c in pal) + ",")
    w("};")
    keys = ("flags", "x", "y", "width", "height", "clut", "tileset",
            "left", "top", "right", "bottom")
    table = []
    banner = [b for n, b in banks if n == "banner"]
    banks = [(n, b) for n, b in banks if n != "banner"]
    for n, frames in banks:
        # 16-19 are the weapons' banks, 20 the familiar's (w_*, servant)
        assert n < 16, "gdn: sprite bank %d is the player's" % n
        for i, parts in enumerate(frames):
            if parts is None:
                continue
            w("static s16 s_GdnSpr%d_%d[] = {%d," % (n, i + 1, len(parts)))
            for p in parts:
                w("    " + ", ".join("%d" % p[k] for k in keys) + ",")
            w("};")
        w("static s16* s_GdnSprites%d[] = {NULL, %s};" % (n, ", ".join(
            "NULL" if p is None else "s_GdnSpr%d_%d" % (n, i + 1)
            for i, p in enumerate(frames))))
        table.append(n)
    w("#define GDN_SPRITE_BANKS %s" % " ".join(
        "X(%d, s_GdnSprites%d)" % (n, n) for n in table))
    w("// the decorations (Saturn entity 0x11): ANIMSET_OVL(3) frame n + 1")
    for v in range(len(decos)):
        w("static u8 g_GdnBgBlockAnim%d[] = {0x40, %d, 0xFF, 0x00};" % (v, v + 1))
    w("ObjInit2 BackgroundBlockInit[] = {")
    for v, (_, z) in enumerate(decos):
        w("    {.animSet = ANIMSET_OVL(3), .zPriority = 0x%02X, .unk5A = 0, "
          ".palette = 0, .drawFlags = ENTITY_DEFAULT, .blendMode = BLEND_NO, "
          ".flags = 0, .animFrames = g_GdnBgBlockAnim%d}," % (z, v))
    w("};")
    records_at = len(L)
    w("#define GDN_ENEMY_FIRST %d" % FIRST)
    w("#define GDN_ENEMY_COUNT %d" % COUNT)
    w("static EnemyDef s_GdnEnemyDefs[%d] = {" % COUNT)
    for i in range(FIRST, FIRST + COUNT):
        r = struct.unpack_from(">IhhHhHHHHHHHHHHHBBI", game,
                               ENEMY_DEFS - GAME_BASE + i * 0x28)
        (_name, hp, atk, elem, dfn, hbs, weak, strong, imm, absorb, level, exp,
         rare, unc, rr, ur, bw, bh, flags) = r
        # the Saturn's drops use its own item numbers (ps1_drop): the
        # Saturn-only items drop nothing
        rare, unc = ps1_drop(rare), ps1_drop(unc)
        rr, ur = rr if rare else 0, ur if unc else 0
        # _S(): sotn_str ends the name with the 0xFF 0x00 the popup reads
        w("    {_S(\"%s\"), %d, %d, 0x%X, %d, %d, 0x%X, 0x%X, 0x%X, 0x%X, %d, %d, "
          "0x%X, 0x%X, %d, %d, %d, %d, 0x%X}," % (
              ENEMY_NAMES.get(i, ""), hp, atk, elem, dfn, hbs, weak, strong, imm, absorb, level, exp,
              rare, unc, rr, ur, bw, bh, flags))
    w("};")
    records = L[records_at:]
    w("// clang-format on")
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    out_dir = os.path.dirname(os.path.abspath(out_path))
    write_header(os.path.join(out_dir, "gdn_records.h"), records)
    pics = []
    for eid, (n, frame, pal) in sorted(PICS[stage].items()):
        group = next(e[0] for sn, fr in sets if sn == n for e in fr if e)
        parts = next(b for sn, b in banks if sn == n)[frame - 1]
        pics.append("static const u16 s_BestPic%d[] = {" % eid)
        data = picture(parts, sheets[group], cluts, pal)
        for i in range(0, len(data), 16):
            pics.append("    " + ",".join("0x%X" % c for c in data[i:i + 16]) + ",")
        pics.append("};")
    pics.append("#define GDN_PICS_%s %s" % (
        stage.replace("_", ""), " ".join("PIC(%d)" % e for e in sorted(PICS[stage]))))
    write_header(os.path.join(out_dir, "gdn_pics.h"), pics)
    with open(out_path, "w") as f:
        f.write("\n".join(L) + "\n")
    defs = ["// Generated by tools/saturn/entities/gdn_entities.py, do not commit"]
    for name, (g, bank) in PALETTE_BLOCKS.items():
        base = sheets[g].blocks[bank]
        defs.append("#define MOD_%s_PAL 0x%03X" % (name, base))
        # the block's first palette, for primitives drawn in its colours
        defs.append("#define MOD_%s_COLORS %s" % (name, ", ".join(
            "0x%04X" % c for c in cluts[base - CLUT_BASE])))
    # the area name banner's images: {tpage, clut, u, v, width, height} each
    # (PSX texel coordinates inside the 4bpp tpage); BANNER[3] renames them
    for parts in banner:
        defs.append("#define MOD_%s_PARTS %s" % ((BANNER + ("BANNER",))[3], ", ".join(
            "{%d, 0x%03X, %d, %d, %d, %d}" % (
                sheets[BANNER[2]].quadrants[q][0], clut,
                (sheets[BANNER[2]].quadrants[q][1] & 1) * 128 + u,
                (sheets[BANNER[2]].quadrants[q][1] >> 1) * 128 + v, w, h)
            for q, u, v, w, h, clut in parts)))
    # the primitives' textures: tpage, clut and u, v, width, height in it
    # (n, frame): a frame's first part; (n, frame, k): part k
    for name, (n, f, *k) in PRIM_PARTS.items():
        parts = dict(banks)[n][f - 1]
        p = parts[k[0]] if k else parts[0]
        quad = p["tileset"] & 3
        for k, val in (("TPAGE", p["tileset"] >> 2), ("CLUT", p["clut"]),
                       ("U", (quad & 1) * 128 + p["left"]),
                       ("V", (quad >> 1) * 128 + p["top"]),
                       ("W", p["width"]), ("H", p["height"])):
            defs.append("#define MOD_%s_%s %d" % (name, k, val))
    with open(os.path.join(os.path.dirname(os.path.abspath(out_path)), "gdn_defs.h"), "w") as f:
        f.write("\n".join(defs) + "\n")
    for r in range(ROOMS):
        print("gdn: room %d: %d of %d quadrants" % (
            r, sum(1 for _, _, g in blocks if r in GROUP_ROOMS[g]), len(QUADRANTS)))
    print("gdn: %d sprite palettes, %d enemy records" % (len(cluts), COUNT))


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4) or sys.argv[3:] and sys.argv[3] not in STAGES:
        raise SystemExit(__doc__)
    main(*sys.argv[1:])
