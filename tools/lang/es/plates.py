# SPDX-License-Identifier: AGPL-3.0-or-later
"""The file-select plates and the card before the opening video, in Spanish. The keys are the ones
of tools/lang/uk/plates.py (see there for their meaning); read as data by sotn_lang.py (ast).

The three small plates are only cleared of their English word: the game draws "datos" (stock
"CARD") with M or N, and "nom." (stock "Name"), at run time in the gothic letters of the file
select (src/pc/lang.c), so the 1x plates and the HD window frames show the same words.
No stock pixel is in git: the pack takes each rect from the disc.
"""
PLATES = {
    "name_plate": {
        "rect": [785, 89, 6, 5], "cols": [3, 20], "rows": [0, 4], "stock_ink": [4, 5],
    },
    "card1_plate": {
        "rect": [819, 4, 6, 12], "cols": [0, 23], "rows": [0, 11], "stock_ink": [1, 5, 9, 10, 11, 12],
        "gold": [6, 7, 8],
    },
    "card2_plate": {"like": "card1_plate", "rect": [875, 4, 6, 12]},
    "title_card": {
        "src": "F_TITLE1.BIN @y256", "rect": [768, 256, 58, 32], "font": "AlegreyaSans-Italic.ttf",
        "ramp": [0, 16, 33, 49, 66, 82, 99, 115, 140, 156, 173, 189, 206, 222, 239, 255],
        "lines": [["VOLVAMOS AL AÑO 1792,", 15.25, 13.25, 115.5, 0.5, 1.5],
                  ["a los campos de Transilvania.", 17.75, 27.0, 115.5, 0.5, 1]],
    },
}
