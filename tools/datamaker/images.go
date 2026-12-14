package main

// Decoders for ECM, PSX EBOOT.PBP and CSO/ZSO images.

import (
	"bufio"
	"bytes"
	"compress/flate"
	"encoding/binary"
	"errors"
	"fmt"
	"io"
	"os"
)

// ---- CD sector EDC/ECC (ECMA-130), for ECM and CHD ----

var edcLUT, eccF, eccB = func() (edc [256]uint32, f, b [256]byte) {
	for i := 0; i < 256; i++ {
		j := i << 1
		if i&0x80 != 0 {
			j ^= 0x11D
		}
		f[i] = byte(j)
		b[byte(i^j)] = byte(i)
		c := uint32(i)
		for k := 0; k < 8; k++ {
			if c&1 != 0 {
				c = c>>1 ^ 0xD8018001
			} else {
				c >>= 1
			}
		}
		edc[i] = c
	}
	return
}()

func edcSum(crc uint32, p []byte) uint32 {
	for _, b := range p {
		crc = crc>>8 ^ edcLUT[byte(crc)^b]
	}
	return crc
}

func eccBlock(src []byte, majorCount, minorCount, majorMult, minorInc int, dest []byte) {
	size := majorCount * minorCount
	for major := 0; major < majorCount; major++ {
		index := (major>>1)*majorMult + (major & 1)
		var a, b byte
		for minor := 0; minor < minorCount; minor++ {
			t := src[index]
			index += minorInc
			if index >= size {
				index -= size
			}
			a ^= t
			b ^= t
			a = eccF[a]
		}
		a = eccB[eccF[a]^b]
		dest[major] = a
		dest[major+majorCount] = a ^ b
	}
}

// eccGenerate fills the P and Q parity of a 2352-byte sector. Mode 2 form 1
// computes them with a zero address.
func eccGenerate(s []byte, zeroAddress bool) {
	var addr [4]byte
	if zeroAddress {
		copy(addr[:], s[12:16])
		clear(s[12:16])
	}
	eccBlock(s[0x0C:], 86, 24, 2, 86, s[0x81C:])
	eccBlock(s[0x0C:], 52, 43, 86, 88, s[0x8C8:])
	if zeroAddress {
		copy(s[12:16], addr[:])
	}
}

// ---- ECM ----

func decodeECM(dst io.Writer, path string) error {
	f, err := os.Open(path)
	if err != nil {
		return err
	}
	defer f.Close()
	r := bufio.NewReaderSize(f, 1<<20)
	bad := errors.New("damaged ECM file")
	var magic [4]byte
	if _, err := io.ReadFull(r, magic[:]); err != nil || string(magic[:]) != "ECM\x00" {
		return bad
	}
	out := bufio.NewWriterSize(dst, 1<<20)
	var check uint32
	emit := func(p []byte) error {
		check = edcSum(check, p)
		_, err := out.Write(p)
		return err
	}
	s := make([]byte, 2352)
	for {
		c, err := r.ReadByte()
		if err != nil {
			return bad
		}
		kind, num, bits := c&3, uint32(c>>2)&0x1F, uint(5)
		for c&0x80 != 0 {
			if c, err = r.ReadByte(); err != nil || bits > 31 {
				return bad
			}
			num |= uint32(c&0x7F) << bits
			bits += 7
		}
		if num == 0xFFFFFFFF {
			break
		}
		for n := int64(num) + 1; n > 0; {
			clear(s)
			switch kind {
			case 0: // literal bytes
				k := min(n, int64(len(s)))
				if _, err := io.ReadFull(r, s[:k]); err != nil {
					return bad
				}
				if err := emit(s[:k]); err != nil {
					return err
				}
				n -= k
				continue
			case 1: // mode 1: address + 2048 bytes
				copy(s, syncPattern)
				s[15] = 1
				_, e1 := io.ReadFull(r, s[12:15])
				_, e2 := io.ReadFull(r, s[16:16+2048])
				if e1 != nil || e2 != nil {
					return bad
				}
				binary.LittleEndian.PutUint32(s[0x810:], edcSum(0, s[:0x810]))
				eccGenerate(s, false)
				err = emit(s)
			case 2: // mode 2 form 1: subheader + 2048 bytes
				if _, err := io.ReadFull(r, s[0x14:0x14+0x804]); err != nil {
					return bad
				}
				copy(s[0x10:0x14], s[0x14:0x18])
				s[15] = 2
				binary.LittleEndian.PutUint32(s[0x818:], edcSum(0, s[0x10:0x818]))
				eccGenerate(s, true)
				err = emit(s[0x10:])
			case 3: // mode 2 form 2: subheader + 2324 bytes
				if _, err := io.ReadFull(r, s[0x14:0x14+0x918]); err != nil {
					return bad
				}
				copy(s[0x10:0x14], s[0x14:0x18])
				binary.LittleEndian.PutUint32(s[0x92C:], edcSum(0, s[0x10:0x92C]))
				err = emit(s[0x10:])
			}
			if err != nil {
				return err
			}
			n--
		}
	}
	var want [4]byte
	if _, err := io.ReadFull(r, want[:]); err != nil || binary.LittleEndian.Uint32(want[:]) != check {
		return errors.New("damaged ECM file (checksum mismatch)")
	}
	return out.Flush()
}

// ---- PSX EBOOT.PBP made by converters ----

var errPBPEncrypted = errors.New("this is an encrypted official PSN PlayStation 1 PBP; it cannot be read. Use an image of your own disc")

func decodePBP(dst io.Writer, path string) error {
	f, err := os.Open(path)
	if err != nil {
		return err
	}
	defer f.Close()
	read := func(off int64, n int) ([]byte, error) {
		b := make([]byte, n)
		if _, err := f.ReadAt(b, off); err != nil {
			return nil, errors.New("truncated PBP file")
		}
		return b, nil
	}
	hdr, err := read(0, 0x28)
	if err != nil {
		return err
	}
	psar := int64(binary.LittleEndian.Uint32(hdr[0x24:]))
	id, err := read(psar, 16)
	if err != nil {
		return err
	}
	iso := psar
	switch {
	case string(id[:12]) == "PSISOIMG0000":
	case string(id) == "PSTITLEIMG000000": // multi-disc: take disc 1
		tab, err := read(psar+0x200, 4)
		if err != nil {
			return err
		}
		iso = psar + int64(binary.LittleEndian.Uint32(tab))
		if b, err := read(iso, 12); err != nil || string(b) != "PSISOIMG0000" {
			return errPBPEncrypted
		}
	case bytes.HasPrefix(id, []byte("NPUMDIMG")):
		return errors.New("this PBP holds a PSP game, not a PlayStation 1 disc; the PSP slot needs .iso, .cso, .zso or .chd")
	default:
		return errors.New("this PBP holds no PlayStation 1 disc image")
	}
	if b, err := read(iso+0x400, 4); err == nil && string(b) == "\x00PGD" {
		return errPBPEncrypted
	}
	index, err := read(iso+0x4000, 0x100000-0x4000)
	if err != nil {
		return err
	}
	const blockLen = 16 * 2352
	total := 0
	for i := 0; i+32 <= len(index); i += 32 {
		off := int64(binary.LittleEndian.Uint32(index[i:]))
		size := int(binary.LittleEndian.Uint16(index[i+4:]))
		if size == 0 {
			break
		}
		block, err := read(iso+0x100000+off, size)
		if err != nil {
			return err
		}
		if size < blockLen {
			out := make([]byte, blockLen)
			if _, err := io.ReadFull(flate.NewReader(bytes.NewReader(block)), out); err != nil {
				return errPBPEncrypted
			}
			block = out
		}
		if total == 0 && !bytes.HasPrefix(block, syncPattern) {
			return errPBPEncrypted
		}
		if _, err := dst.Write(block); err != nil {
			return err
		}
		total++
	}
	if total == 0 {
		return errPBPEncrypted
	}
	return nil
}

// ---- CSO (v0-v2) and ZSO ----

func decodeCISO(dst io.Writer, path string) error {
	f, err := os.Open(path)
	if err != nil {
		return err
	}
	defer f.Close()
	bad := errors.New("damaged CSO/ZSO file")
	var h [24]byte
	if _, err := f.ReadAt(h[:], 0); err != nil {
		return bad
	}
	zso := string(h[:4]) == "ZISO"
	total := binary.LittleEndian.Uint64(h[8:])
	block := int(binary.LittleEndian.Uint32(h[16:]))
	version, align := h[20], h[21]
	if version > 2 || align > 16 || total == 0 || total > 4<<30 || block < 2048 || block > 1<<20 {
		return fmt.Errorf("unsupported CSO/ZSO header (version %d, block %d, size %d)", version, block, total)
	}
	n := int((total + uint64(block) - 1) / uint64(block))
	raw := make([]byte, 4*(n+1))
	if _, err := f.ReadAt(raw, 24); err != nil {
		return bad
	}
	out := bufio.NewWriterSize(dst, 1<<20)
	buf := make([]byte, block)
	left := int64(total)
	for i := 0; i < n; i++ {
		a := binary.LittleEndian.Uint32(raw[4*i:])
		b := binary.LittleEndian.Uint32(raw[4*i+4:])
		off := int64(a&0x7FFFFFFF) << align
		size := int64(b&0x7FFFFFFF)<<align - off
		if size <= 0 || size > int64(block)*2 {
			return bad
		}
		comp := make([]byte, size)
		if m, err := f.ReadAt(comp, off); err != nil && !(err == io.EOF && m > 0) {
			return bad
		}
		want := int(min(left, int64(block)))
		flag := a&0x80000000 != 0
		var data []byte
		switch {
		case version == 2 && size >= int64(block), version < 2 && flag: // stored
			if len(comp) < want {
				return bad
			}
			data = comp[:want]
		case zso || (version == 2 && flag):
			if err := lz4Block(buf[:want], comp); err != nil {
				return err
			}
			data = buf[:want]
		default:
			if _, err := io.ReadFull(flate.NewReader(bytes.NewReader(comp)), buf[:want]); err != nil {
				return bad
			}
			data = buf[:want]
		}
		if _, err := out.Write(data); err != nil {
			return err
		}
		left -= int64(want)
	}
	return out.Flush()
}

// lz4Block fills dst from one LZ4 block; src may have padding after it.
func lz4Block(dst, src []byte) error {
	bad := errors.New("damaged LZ4 block")
	d, s := 0, 0
	length := func(n int) int {
		if n == 15 {
			for s < len(src) {
				c := src[s]
				s++
				n += int(c)
				if c != 255 {
					break
				}
			}
		}
		return n
	}
	for d < len(dst) {
		if s >= len(src) {
			return bad
		}
		token := src[s]
		s++
		lit := length(int(token >> 4))
		if s+lit > len(src) || d+lit > len(dst) {
			return bad
		}
		d += copy(dst[d:], src[s:s+lit])
		s += lit
		if d == len(dst) {
			return nil
		}
		if s+2 > len(src) {
			return bad
		}
		off := int(src[s]) | int(src[s+1])<<8
		s += 2
		m := length(int(token&15)) + 4
		if off == 0 || off > d || d+m > len(dst) {
			return bad
		}
		for i := 0; i < m; i++ { // overlapping copy
			dst[d] = dst[d-off]
			d++
		}
	}
	return nil
}
