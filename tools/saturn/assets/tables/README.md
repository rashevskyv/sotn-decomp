# Narrowing tables of the Saturn rooms

The Saturn draws 320 px per screen, the PS1 256. These files say which source
columns each 16x16 cell drops, and move single pixels. They hold positions
only, no pixel or colour of the game.

From [sotn-ultimate](https://github.com/renanbianchi/sotn-ultimate) v1.6
(renanbianchi, AGPL-3.0), copied byte for byte from `mods/sotn-ultimate/tools`.
The choices were measured with help of the PS1-proportioned rips by
Soldjermon (The Spriters Resource).

`src/narrow.rs` compiles them into the converter.
