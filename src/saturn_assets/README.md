# Saturn sprite assets

`saturn_assets.c` and `saturn_assets.h` form an allocation-free C99 decoder
for Saturn Symphony of the Night sprite data. Copy both files into your port
and compile the C file with its header. The repository licenses this code under
AGPL-3.0-or-later. See the repository LICENSE. The weapon container and
resource-list layout follow renanbianchi's sotn-ultimate
`mods/sotn-ultimate/tools/port_saturn_weapon.py`.

## Calling the decoder

1. Obtain PRG and CHR bytes from the user's disc. For a weapon, use
   `SatAsset_WeaponSlot` on both files, then `SatAsset_WeaponResource` on the
   PRG slot. Use `SAT_WEAPON0_PRG_BASE` or `SAT_WEAPON1_PRG_BASE` for the
   corresponding PRG. Other sprite resources can use a known address.
2. Fill `SatAssetSource` with the PRG bytes, their original Saturn base
   address, the resource address, and the CHR bytes starting at this
   resource. Supply the image depth and the frame table address and count
   from the game code. Set the frame count to zero to decode art only.
3. Call `SatAsset_Open`. Use the output only after `SAT_ASSET_OK`. Keep the
   input bytes in memory and immutable while using the view and its images.
4. Iterate the counts in the view. `SatAsset_GetImage` gives you dimensions,
   depth and a packed span. `SatAsset_DecodeRow` writes one byte per pixel to
   a caller-owned buffer. `SatAsset_GetColor` returns RGBA5551 and RGBA8.
5. Read frame parts with `SatAsset_GetFrame` and `SatAsset_GetPart`. Parts
   contain signed center coordinates, attributes and an image index. Use
   the same image indices when your game code builds textured primitives.

PRG fields are big-endian. Image records store half-width, half-height and
an offset in eight-byte units. The record with two zero dimensions marks
the end of the CHR region. For 4 bpp art the high nibble comes first. For
8 bpp art each byte is one index. Palette entries store RGB555 with red in
the low five bits. A native bank has 16 colors for either image depth.
For 4 bpp the decoder makes entry zero transparent. For 8 bpp the renderer
groups banks according to the resource's CRAM layout and makes pixel index
zero transparent. Palette header flags are available in the view.

The caller supplies the CHR placement of each resource. The disc can store
resources in load order. It also supplies frame counts because the pointer
table has no count. The renderer owns texture packing, platform palette
conversion, aspect ratio, blending, VRAM lifetime and primitive vertices.

For program 61, slot 61 of WEAPON0.PRG and WEAPON0.CHR contains resource 0.
Its frame table starts at 0x060D76BC and has 66 entries. Its 16 images and two
palettes use 4 bpp. See `tools/test/saturn_assets.c` for a call using these
files and a fixture that requires no disc.
