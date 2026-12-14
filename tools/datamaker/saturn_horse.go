package main

import (
	"bytes"
	"encoding/binary"
	"fmt"
	"os"
	"path/filepath"
)

type satImgRec struct {
	w, h, off int
}

type satBank struct {
	recs []satImgRec
	pa   uint32
}

type satStage struct {
	prg   []byte
	chr   []byte
	zero  []byte
	base  uint32
	zbase uint32
	banks map[uint32]satBank
}

func newSatStage(prgPath, chrPath, zeroPath string) (*satStage, error) {
	prg, err := os.ReadFile(prgPath)
	if err != nil {
		return nil, err
	}
	chr, err := os.ReadFile(chrPath)
	if err != nil {
		return nil, err
	}
	zero, err := os.ReadFile(zeroPath)
	if err != nil {
		return nil, err
	}
	s := &satStage{
		prg:   prg,
		chr:   chr,
		zero:  zero,
		base:  0x060DC000,
		zbase: 0x06004080,
		banks: make(map[uint32]satBank),
	}
	if err := s.walkBanks(); err != nil {
		return nil, err
	}
	return s, nil
}

func (s *satStage) res(a uint32) ([]byte, int, bool) {
	if a >= s.base && int(a-s.base) < len(s.prg) {
		return s.prg, int(a - s.base), true
	}
	if a >= s.zbase && int(a-s.zbase) < len(s.zero) {
		return s.zero, int(a - s.zbase), true
	}
	return nil, 0, false
}

func (s *satStage) u32(a uint32) (uint32, error) {
	d, o, ok := s.res(a)
	if !ok || o+4 > len(d) {
		return 0, fmt.Errorf("address 0x%08x out of range", a)
	}
	return binary.BigEndian.Uint32(d[o : o+4]), nil
}

func (s *satStage) u16(a uint32) (uint16, error) {
	d, o, ok := s.res(a)
	if !ok || o+2 > len(d) {
		return 0, fmt.Errorf("address 0x%08x out of range", a)
	}
	return binary.BigEndian.Uint16(d[o : o+2]), nil
}

func (s *satStage) walkBanks() error {
	tab, err := s.u32(s.base + 4)
	if err != nil {
		return err
	}
	cursor := 0
	seen := make(map[uint32]bool)
	for i := uint32(0); i < 256; i++ {
		a, err := s.u32(tab + i*4)
		if err != nil {
			break
		}
		d, o, ok := s.res(a)
		if !ok || o+12 > len(d) {
			break
		}
		ia := binary.BigEndian.Uint32(d[o : o+4])
		pa := binary.BigEndian.Uint32(d[o+4 : o+8])
		al := binary.BigEndian.Uint16(d[o+8 : o+10])
		fl := binary.BigEndian.Uint16(d[o+10 : o+12])
		idd, io, okIA := s.res(ia)
		_, _, okPA := s.res(pa)
		if al != 0xFFFF || fl != 0xFFFF || !okIA || !okPA || seen[ia] {
			continue
		}
		seen[ia] = true
		var recs []satImgRec
		for k := 0; k < 512; k++ {
			if io+k*4+4 > len(idd) {
				break
			}
			w := int(idd[io+k*4])
			h := int(idd[io+k*4+1])
			if w == 0 || h == 0 {
				break
			}
			recs = append(recs, satImgRec{w: w * 2, h: h * 2, off: cursor})
			cursor += ((w*h*2 + 0x1F) / 0x20) * 0x20
		}
		s.banks[a] = satBank{recs: recs, pa: pa}
	}
	return nil
}

func (s *satStage) palettes(bank uint32) ([][]uint16, error) {
	b, ok := s.banks[bank]
	if !ok {
		return nil, fmt.Errorf("missing sprite bank 0x%08x", bank)
	}
	d, o, ok := s.res(b.pa)
	if !ok || o+2 > len(d) {
		return nil, fmt.Errorf("bad palette address 0x%08x", b.pa)
	}
	n := int(binary.BigEndian.Uint16(d[o:o+2]) & 0xFF)
	if n < 1 {
		n = 1
	}
	out := make([][]uint16, n)
	for k := 0; k < n; k++ {
		pal := make([]uint16, 16)
		base := o + 2 + 32*k
		if base+32 > len(d) {
			return nil, fmt.Errorf("palette %d out of range", k)
		}
		for j := 0; j < 16; j++ {
			pal[j] = binary.BigEndian.Uint16(d[base+j*2 : base+j*2+2])
		}
		out[k] = pal
	}
	return out, nil
}

type satFramePart struct {
	attr uint16
	x, y int
	img  int
}

func (s *satStage) frame(frames uint32, i int) ([]satFramePart, error) {
	p, err := s.u32(frames + uint32(4*i))
	if err != nil {
		return nil, err
	}
	d, o, ok := s.res(p)
	if !ok || o+4 > len(d) {
		return nil, fmt.Errorf("frame %d out of range", i)
	}
	n := int(binary.BigEndian.Uint16(d[o:o+2]) >> 8)
	parts := make([]satFramePart, n)
	for k := 0; k < n; k++ {
		po := o + 4 + 8*k
		if po+8 > len(d) {
			return nil, fmt.Errorf("frame %d part %d out of range", i, k)
		}
		parts[k] = satFramePart{
			attr: binary.BigEndian.Uint16(d[po : po+2]),
			x:    int(int16(binary.BigEndian.Uint16(d[po+2 : po+4]))),
			y:    int(int16(binary.BigEndian.Uint16(d[po+4 : po+6]))),
			img:  int(binary.BigEndian.Uint16(d[po+6 : po+8])),
		}
	}
	return parts, nil
}

func (s *satStage) image(bank uint32, img int) (int, int, [][]byte, error) {
	b, ok := s.banks[bank]
	if !ok || img < 0 || img >= len(b.recs) {
		return 0, 0, nil, fmt.Errorf("image %d missing in bank 0x%08x", img, bank)
	}
	rec := b.recs[img]
	if rec.off+rec.w*rec.h/2 > len(s.chr) {
		return 0, 0, nil, fmt.Errorf("CHR data truncated for image %d", img)
	}
	data := s.chr[rec.off : rec.off+rec.w*rec.h/2]
	rows := make([][]byte, rec.h)
	idx := 0
	for y := 0; y < rec.h; y++ {
		row := make([]byte, rec.w)
		for x := 0; x < rec.w; x += 2 {
			v := data[idx]
			idx++
			row[x] = v >> 4
			row[x+1] = v & 15
		}
		rows[y] = row
	}
	return rec.w, rec.h, rows, nil
}

func BuildHorseBin(prgPath, chrPath, zeroPath, outPath string) error {
	const (
		horseBank   = 0x060F3DD4
		horseFrames = 0x060F3CCC
	)
	type frameSpec struct {
		idx, palAdd int
	}
	var frameList []frameSpec
	for f := 9; f < 25; f++ {
		frameList = append(frameList, frameSpec{f, 0})
	}
	frameList = append(frameList, frameSpec{6, 2}, frameSpec{7, 2})
	palettes := []int{2, 3, 4}
	limits := map[int][2]int{
		2: {124, 126},
		3: {120, 126},
		4: {120, 126},
	}

	st, err := newSatStage(prgPath, chrPath, zeroPath)
	if err != nil {
		return err
	}
	pals, err := st.palettes(horseBank)
	if err != nil {
		return err
	}

	var head bytes.Buffer
	head.WriteString("HRS2")
	for _, p := range palettes {
		for j := 0; j < 16; j++ {
			c := pals[p][j]
			var out uint16
			if j != 0 && c != 0 {
				out = c & 0x7FFF
				if out == 0 {
					out = 0x8000
				}
			}
			_ = binary.Write(&head, binary.LittleEndian, out)
		}
	}

	tableSize := len(frameList) * 3 * 16
	var table, data bytes.Buffer
	for _, fs := range frameList {
		parts, err := st.frame(horseFrames, fs.idx)
		if err != nil {
			return err
		}
		type palRun struct {
			pal   int
			parts []satFramePart
		}
		var runs []palRun
		for _, part := range parts {
			pal := int(part.attr>>8) + fs.palAdd
			if len(runs) > 0 && runs[len(runs)-1].pal == pal {
				runs[len(runs)-1].parts = append(runs[len(runs)-1].parts, part)
			} else {
				runs = append(runs, palRun{pal: pal, parts: []satFramePart{part}})
			}
		}
		if len(runs) > 3 {
			return fmt.Errorf("horse frame %d has %d layers (max 3)", fs.idx, len(runs))
		}
		seenPal := map[int]bool{}
		for _, r := range runs {
			if seenPal[r.pal] {
				return fmt.Errorf("horse frame %d uses palette %d twice", fs.idx, r.pal)
			}
			seenPal[r.pal] = true

			type box struct {
				x, y, w, h int
				rows       [][]byte
				attr       uint16
			}
			var boxes []box
			for _, part := range r.parts {
				bw, bh, rows, err := st.image(horseBank, part.img)
				if err != nil {
					return err
				}
				boxes = append(boxes, box{part.x - bw/2, part.y - bh/2, bw, bh, rows, part.attr})
			}
			x0, y0 := boxes[0].x, boxes[0].y
			x1, y1 := boxes[0].x+boxes[0].w, boxes[0].y+boxes[0].h
			for _, b := range boxes[1:] {
				if b.x < x0 {
					x0 = b.x
				}
				if b.y < y0 {
					y0 = b.y
				}
				if b.x+b.w > x1 {
					x1 = b.x + b.w
				}
				if b.y+b.h > y1 {
					y1 = b.y + b.h
				}
			}
			w := ((x1 - x0) + 3) & ^3
			h := y1 - y0
			lim := limits[r.pal]
			if w > lim[0] || h > lim[1] {
				return fmt.Errorf("horse frame %d pal %d size %dx%d exceeds limit %dx%d", fs.idx, r.pal, w, h, lim[0], lim[1])
			}
			canvas := make([][]byte, h)
			for yy := 0; yy < h; yy++ {
				canvas[yy] = make([]byte, w)
			}
			for _, b := range boxes {
				for yy := 0; yy < b.h; yy++ {
					for xx := 0; xx < b.w; xx++ {
						v := b.rows[yy][xx]
						if v == 0 {
							continue
						}
						sx := xx
						if b.attr&0x10 != 0 {
							sx = b.w - 1 - xx
						}
						sy := yy
						if b.attr&0x20 != 0 {
							sy = b.h - 1 - yy
						}
						canvas[b.y-y0+sy][b.x-x0+sx] = v
					}
				}
			}

			palIdx := -1
			for idx, pv := range palettes {
				if pv == r.pal {
					palIdx = idx
					break
				}
			}
			if palIdx < 0 {
				return fmt.Errorf("unexpected horse palette %d", r.pal)
			}
			table.WriteByte(byte(palIdx))
			table.WriteByte(1)
			_ = binary.Write(&table, binary.LittleEndian, int16(x0))
			_ = binary.Write(&table, binary.LittleEndian, int16(y0))
			_ = binary.Write(&table, binary.LittleEndian, uint16(w))
			_ = binary.Write(&table, binary.LittleEndian, uint16(h))
			_ = binary.Write(&table, binary.LittleEndian, uint16(0))
			_ = binary.Write(&table, binary.LittleEndian, uint32(head.Len()+tableSize+data.Len()))

			for _, row := range canvas {
				for i := 0; i < w; i += 2 {
					data.WriteByte(row[i] | (row[i+1] << 4))
				}
			}
		}
		for pad := 0; pad < 3-len(runs); pad++ {
			table.Write(make([]byte, 16))
		}
	}

	if err := os.MkdirAll(filepath.Dir(outPath), 0755); err != nil {
		return err
	}
	tmp := outPath + ".dm_tmp"
	var full bytes.Buffer
	full.Write(head.Bytes())
	full.Write(table.Bytes())
	full.Write(data.Bytes())
	if err := os.WriteFile(tmp, full.Bytes(), 0644); err != nil {
		_ = os.Remove(tmp)
		return err
	}
	return replaceFile(tmp, outPath)
}
