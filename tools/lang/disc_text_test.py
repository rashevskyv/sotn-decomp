#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""disc_text.py on made-up boxes: the English scripts of five languages, a yaml split over two disc
scripts, and a box whose timing ops differ.  python3 tools/lang/disc_text_test.py"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
import disc_text as dt  # noqa: E402


def box(text, ops, voice=()):
    return {"parts": [""] * (len(ops) - 1) + [text, ""], "ops": ops, "voice": list(voice)}


def us(ops, voice):
    return {"ops": ops, "voice": voice, "text": "stock"}


en1 = [box("what is this", [9, 6], [0x300])]
it1 = [box("che cosa non sono", [9, 6], [0x300])]
en2 = [box("you and the rest of it", [9, 0], [0x301])]
assert dt.english([it1, en1, en2]) == [en1, en2]
thy = [box("thy short line", [9, 6], [964])]  # no common word; the clip that 971 repeats
assert [q["voice"] for s in dt.english([[box("kurz", [9, 6])], thy]) for q in s] == [[971]]

# two disc scripts, one yaml of two segments
got = dt.pair_all([us([9, 0], [0x302]), us([9, 6], [0x303])], [en1, en2], 2)
assert got[0] is en1[0] and got[1] is en2[0], got
# the same clips win over an earlier box that only shares one
both, only = box("both", [9, 9, 6], [0x310, 0x311]), box("only", [9, 6], [0x310])
assert dt.pair_all([us([9, 6], [0x312])], [[both, only]], 2)[0] is only

# same clips, other waits: the US ops stay, the text keeps its place after the clip
q = box("hi", [9, 10, 6], [0x300])
assert dt.fit(q, [9, 17, 10, 11, 17, 6]) is None
assert dt.fit_en(us([9, 10, 17, 17, 6], [0x302]), q) == "{}{}{}{}hi{}"
assert dt.fit_en(us([9, 10, 17, 17, 6], [0x302, 0x303]), q) is None  # other clips: stock
assert dt.fit_loose(box("tail", [6, 9], []), [6]) != "{}tail"
print("disc_text test ok")
