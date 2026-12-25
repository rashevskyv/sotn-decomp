//! The 320 -> 256 px narrowing of the Saturn rooms by hand-made tables, and
//! the packing of the narrowed picture into native 8x8 cells.
//!
//! From sotn-ultimate v1.6 (renanbianchi, AGPL-3.0): the table format and its
//! reader (their psx_stage.rs column_table) and the turn by 180 degrees
//! (gdn_assets.py rotated_column_table). The tables and their credits are in
//! ../tables.

use crate::psx_stage::{colour_distance, Raster};
use crate::{Error, Result};
use std::collections::{BTreeSet, HashMap};

/// Bits of a native map's height word: the layer is 256 px per screen, drawn
/// 1:1; its cells are in layer 0's chars file.
pub const NARROW: u16 = 0x8000;
pub const SHARED_CELLS: u16 = 0x4000;
/// 4 VRAM pages of 31x31 cells per room (stage_saturn.c)
pub const ROOM_CELLS: usize = 4 * 31 * 31;

const GARDEN: [&str; 4] = [
    include_str!("../tables/gdn_columns.txt"),
    include_str!("../tables/gdn_cells.txt"),
    include_str!("../tables/gdn_pillar_edit.txt"),
    include_str!("../tables/gdn_pillars.txt"),
];
const PRISON: [&str; 3] = [
    include_str!("../tables/prs_cells.txt"),
    include_str!("../tables/prs_cells_near.txt"),
    include_str!("../tables/prs_cells_plate.txt"),
];

/// The tables of a stage, and whether its rooms are theirs turned around.
/// The Soul Prison takes prs_cells.txt only, as the mod does.
fn tables(stem: &str) -> Option<(&'static [&'static str], bool)> {
    match stem {
        "STAGE_15" => Some((&GARDEN, false)),
        "RSTAGE15" => Some((&GARDEN, true)),
        "STAGE_16" => Some((&PRISON, false)),
        "RSTAGE16" => Some((&PRISON[..1], true)),
        _ => None,
    }
}

pub fn has_tables(stem: &str) -> bool {
    tables(stem).is_some()
}

/// How one layer is narrowed.
#[derive(Default)]
struct PixelMap {
    /// dropped column (0-4) per 20-px strip; past the end: 4
    strips: Vec<u8>,
    /// per 16x16 output cell (row, column): the 4 of its 20 source columns dropped
    cells: HashMap<(usize, usize), [usize; 4]>,
    /// output pixel (y, x) <- source pixel (y, x), or cleared; later wins
    pixels: Vec<((usize, usize), Option<(usize, usize)>)>,
}

/// Lines: `room layer digits` (strips, '.' = 4), `cell room layer cy cx a b c d`,
/// `px room layer y x sy sx` (`- -` clears). None: nothing for this layer.
fn parse(texts: &[&str], room: usize, layer: usize) -> Result<Option<PixelMap>> {
    let mut map = PixelMap::default();
    let mut any = false;
    for text in texts {
        for (n, line) in text.lines().enumerate() {
            let line = line.split('#').next().unwrap_or("").trim();
            let parts: Vec<&str> = line.split_whitespace().collect();
            if parts.is_empty() {
                continue;
            }
            let bad = || Error::Format(format!("narrowing table line {}: {line}", n + 1));
            let num = |s: &str| s.parse::<usize>().map_err(|_| bad());
            let (kind, rest) = match parts[0] {
                "cell" | "px" => (parts[0], &parts[1..]),
                _ => ("strip", &parts[..]),
            };
            if rest.len() < 2 || num(rest[0])? != room || num(rest[1])? != layer {
                continue;
            }
            any = true;
            match (kind, rest.len()) {
                ("strip", 3) => {
                    map.strips = rest[2]
                        .bytes()
                        .map(|c| match c {
                            b'0'..=b'4' => Ok(c - b'0'),
                            b'.' => Ok(4),
                            _ => Err(bad()),
                        })
                        .collect::<Result<_>>()?;
                }
                ("cell", 8) => {
                    let mut d = [0usize; 4];
                    for i in 0..4 {
                        d[i] = num(rest[4 + i])?;
                    }
                    d.sort_unstable();
                    if d[3] >= 20 || d.windows(2).any(|w| w[0] == w[1]) {
                        return Err(bad());
                    }
                    map.cells.insert((num(rest[2])?, num(rest[3])?), d);
                }
                ("px", 6) => {
                    let source = if rest[4] == "-" {
                        None
                    } else {
                        Some((num(rest[4])?, num(rest[5])?))
                    };
                    map.pixels.push(((num(rest[2])?, num(rest[3])?), source));
                }
                _ => return Err(bad()),
            }
        }
    }
    Ok(any.then_some(map))
}

impl PixelMap {
    /// The same choices for a room turned by 180 degrees; `width` x `height`
    /// is the Saturn layer.
    fn turned(&self, width: usize, height: usize) -> Result<PixelMap> {
        let out_width = width * 4 / 5;
        let outside = || Error::Format("narrowing table: outside the layer".to_string());
        let back = |size: usize, at: usize| size.checked_sub(at + 1).ok_or_else(outside);
        let strips = (0..width / 20)
            .rev()
            .map(|i| 4 - self.strips.get(i).copied().unwrap_or(4))
            .collect();
        let mut cells = HashMap::new();
        for (&(cy, cx), d) in &self.cells {
            let mut turned = d.map(|c| 19 - c);
            turned.sort_unstable();
            cells.insert((back(height / 16, cy)?, back(width / 20, cx)?), turned);
        }
        let mut pixels = Vec::with_capacity(self.pixels.len());
        for &((y, x), source) in &self.pixels {
            let source = match source {
                Some((sy, sx)) => Some((back(height, sy)?, back(width, sx)?)),
                None => None,
            };
            pixels.push(((back(height, y)?, back(out_width, x)?), source));
        }
        Ok(PixelMap {
            strips,
            cells,
            pixels,
        })
    }

    fn apply(&self, source: &Raster) -> Result<Raster> {
        let width = source.width * 4 / 5;
        let mut output = Raster {
            width,
            height: source.height,
            pixels: vec![None; width * source.height],
            indices: vec![0; width * source.height],
        };
        for y in 0..output.height {
            for x in 0..width {
                let from = match self.cells.get(&(y / 16, x / 16)) {
                    Some(dropped) => {
                        let mut c = x % 16;
                        for &d in dropped {
                            c += usize::from(c >= d);
                        }
                        x / 16 * 20 + c
                    }
                    None => {
                        let dropped = self.strips.get(x / 16).map_or(4, |&c| usize::from(c));
                        x / 4 * 5 + x % 4 + usize::from(x % 4 >= dropped)
                    }
                };
                output.pixels[y * width + x] = source.pixels[y * source.width + from];
                output.indices[y * width + x] = source.indices[y * source.width + from];
            }
        }
        for &((y, x), from) in &self.pixels {
            let at = y * width + x;
            if y >= output.height || x >= width {
                return Err(Error::Format("narrowing table: pixel outside".to_string()));
            }
            (output.pixels[at], output.indices[at]) = match from {
                Some((sy, sx)) if sy < source.height && sx < source.width => (
                    source.pixels[sy * source.width + sx],
                    source.indices[sy * source.width + sx],
                ),
                Some(_) => {
                    return Err(Error::Format("narrowing table: source outside".to_string()))
                }
                None => (None, 0),
            };
        }
        Ok(output)
    }
}

/// A 320-px layer narrowed to 256 px with the stage's tables.
pub fn narrow(source: &Raster, stem: &str, room: usize, layer: usize) -> Result<Raster> {
    let (texts, turned) =
        tables(stem).ok_or_else(|| Error::Format(format!("{stem} has no narrowing tables")))?;
    // a layer the tables do not name drops column 4, turned or not
    let map = match parse(texts, room, layer)? {
        Some(map) if turned => map.turned(source.width, source.height)?,
        Some(map) => map,
        None => PixelMap::default(),
    };
    map.apply(source)
}

pub struct Packed {
    /// per 8x8 cell, row by row: its 4-bpp pixels and palette number
    pub cells: Vec<([u8; 32], usize)>,
    /// the palette file: 16 little-endian colours each, colour 0 transparent
    pub palettes: Vec<u8>,
    /// pixels of cells with more than 15 colours that took the nearest one
    pub recoloured: usize,
}

/// One 16-colour palette for every cell. None: more than 16 palettes.
pub fn pack(raster: &Raster) -> Option<Packed> {
    let mut recoloured = 0;
    let mut cells = Vec::with_capacity(raster.width * raster.height / 64);
    for cy in 0..raster.height / 8 {
        for cx in 0..raster.width / 8 {
            let mut cell: [Option<u16>; 64] = std::array::from_fn(|i| {
                raster.pixels[(cy * 8 + i / 8) * raster.width + cx * 8 + i % 8]
            });
            let mut count: HashMap<u16, usize> = HashMap::new();
            for &colour in cell.iter().flatten() {
                *count.entry(colour).or_default() += 1;
            }
            if count.len() > 15 {
                let mut ranked: Vec<_> = count.into_iter().collect();
                ranked.sort_unstable_by_key(|&(colour, n)| (usize::MAX - n, colour));
                let kept: Vec<u16> = ranked[..15].iter().map(|&(colour, _)| colour).collect();
                for colour in cell.iter_mut().flatten() {
                    if !kept.contains(colour) {
                        recoloured += 1;
                        *colour = *kept
                            .iter()
                            .min_by_key(|&&k| colour_distance(*colour, k))
                            .unwrap_or(colour);
                    }
                }
            }
            cells.push(cell);
        }
    }
    // the largest colour sets first, each into the palette it grows least
    let sets: Vec<BTreeSet<u16>> = cells
        .iter()
        .map(|cell| cell.iter().flatten().copied().collect())
        .collect();
    let mut order: Vec<usize> = (0..sets.len()).collect();
    order.sort_by_key(|&i| (std::cmp::Reverse(sets[i].len()), &sets[i]));
    let mut palettes: Vec<BTreeSet<u16>> = vec![BTreeSet::new()];
    for &i in &order {
        if palettes.iter().any(|p| sets[i].is_subset(p)) {
            continue;
        }
        let best = palettes
            .iter()
            .enumerate()
            .map(|(n, p)| (sets[i].difference(p).count(), p.union(&sets[i]).count(), n))
            .filter(|&(_, size, _)| size <= 15)
            .min();
        match best {
            Some((_, _, n)) => palettes[n].extend(&sets[i]),
            None => palettes.push(sets[i].clone()),
        }
    }
    if palettes.len() > 16 {
        return None;
    }
    let lists: Vec<Vec<u16>> = palettes
        .iter()
        .map(|p| p.iter().copied().collect())
        .collect();
    let cells = cells
        .iter()
        .zip(&sets)
        .map(|(cell, set)| {
            let bank = palettes.iter().position(|p| set.is_subset(p)).unwrap_or(0);
            let mut baked = [0u8; 32];
            for (i, colour) in cell.iter().enumerate() {
                if let Some(colour) = colour {
                    let index = lists[bank].binary_search(colour).map_or(0, |n| n + 1) as u8;
                    baked[i / 2] |= index << (4 * (i & 1));
                }
            }
            (baked, bank)
        })
        .collect();
    let mut file = vec![0u8; lists.len() * 32];
    for (bank, list) in lists.iter().enumerate() {
        for (n, colour) in list.iter().enumerate() {
            let at = bank * 32 + (n + 1) * 2;
            // a black pixel of the room: 0 would be transparent on the PSX
            let colour = if *colour == 0 { 0x8000 } else { *colour };
            file[at..at + 2].copy_from_slice(&colour.to_le_bytes());
        }
    }
    Some(Packed {
        cells,
        palettes: file,
        recoloured,
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    fn turn(r: &Raster) -> Raster {
        let mut t = r.clone();
        t.pixels.reverse();
        t.indices.reverse();
        t
    }

    #[test]
    fn tables_narrow_a_turned_room_to_the_turned_picture() {
        // 320 x 32 made-up pixels, each one different
        let source = Raster {
            width: 320,
            height: 32,
            pixels: (0..320 * 32).map(|i| Some(i as u16)).collect(),
            indices: vec![1; 320 * 32],
        };
        let texts = [
            "# strips\n0 0 01.3\ncell 0 0 1 2 0 5 6 19\npx 0 0 3 4 7 9\n",
            "px 0 0 3 4 8 9\npx 0 0 31 255 - -\n0 1 2222\n",
        ];
        let map = parse(&texts, 0, 0).unwrap().unwrap();
        assert_eq!(map.strips, [0, 1, 4, 3]);
        assert_eq!(map.cells[&(1, 2)], [0, 5, 6, 19]);
        let narrowed = map.apply(&source).unwrap();
        // strip 0 drops column 0; a later px line wins; "- -" clears
        assert_eq!(narrowed.pixels[0], Some(1));
        assert_eq!(narrowed.pixels[3 * 256 + 4], Some(8 * 320 + 9));
        assert_eq!(narrowed.pixels[31 * 256 + 255], None);
        // cell (1, 2): source columns 40.. without 40, 45, 46 and 59
        assert_eq!(narrowed.pixels[16 * 256 + 36], Some(16 * 320 + 47));
        let turned = map.turned(320, 32).unwrap().apply(&turn(&source)).unwrap();
        assert!(turned.pixels == turn(&narrowed).pixels);
        assert!(parse(&texts, 1, 0).unwrap().is_none());
    }

    #[test]
    fn a_black_pixel_stays_opaque() {
        let mut pixels = vec![Some(0); 64];
        pixels[1] = None;
        let packed = pack(&Raster {
            width: 8,
            height: 8,
            pixels,
            indices: vec![1; 64],
        })
        .unwrap();
        assert_eq!(packed.cells[0].0[..2], [0x01, 0x11]);
        assert_eq!(packed.palettes[..4], [0, 0, 0, 0x80]);
    }
}
