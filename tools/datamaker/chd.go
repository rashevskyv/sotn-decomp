package main

// CHD version 5 reader (MAME's compressed disc format): only what is needed to
// write out the data track of a CD image or a whole DVD image.

import (
	"bufio"
	"bytes"
	"compress/flate"
	"encoding/binary"
	"errors"
	"fmt"
	"io"
	"os"
	"strconv"
	"strings"

	"github.com/klauspost/compress/zstd"
	"github.com/mewkiz/flac/frame"
	"github.com/ulikunitz/xz/lzma"
)

var errCHD = errors.New("damaged or unsupported CHD file")

const chdFrame = 2448 // 2352 sector bytes + 96 subcode bytes

type bitReader struct {
	b   []byte
	pos int // in bits
}

func (r *bitReader) peek(n int) uint32 {
	var v uint32
	for i := 0; i < n; i++ {
		p := r.pos + i
		v <<= 1
		if p/8 < len(r.b) {
			v |= uint32(r.b[p/8]>>(7-p%8)) & 1
		}
	}
	return v
}

func (r *bitReader) read(n int) uint32 {
	v := r.peek(n)
	r.pos += n
	return v
}

type huffman struct {
	maxBits int
	lookup  []uint32 // symbol<<5 | code length
}

// newHuffman assigns MAME's canonical codes to the given code lengths.
func newHuffman(lengths []int, maxBits int) (*huffman, error) {
	var histo [33]uint32
	for _, n := range lengths {
		if n > maxBits {
			return nil, errCHD
		}
		histo[n]++
	}
	var start uint32
	for n := 32; n > 0; n-- {
		next := (start + histo[n]) >> 1
		histo[n] = start
		start = next
	}
	h := &huffman{maxBits: maxBits, lookup: make([]uint32, 1<<maxBits)}
	for sym, n := range lengths {
		if n == 0 {
			continue
		}
		code := histo[n]
		histo[n]++
		lo, hi := int(code)<<(maxBits-n), int(code+1)<<(maxBits-n)
		if hi > len(h.lookup) {
			return nil, errCHD
		}
		for i := lo; i < hi; i++ {
			h.lookup[i] = uint32(sym)<<5 | uint32(n)
		}
	}
	return h, nil
}

func (h *huffman) decode(r *bitReader) int {
	v := h.lookup[r.peek(h.maxBits)]
	r.pos += int(v & 31)
	return int(v >> 5)
}

// treeRLE reads code lengths stored run-length encoded.
func treeRLE(r *bitReader, codes, maxBits int) (*huffman, error) {
	width := 3
	if maxBits >= 16 {
		width = 5
	} else if maxBits >= 8 {
		width = 4
	}
	lengths := make([]int, 0, codes)
	for len(lengths) < codes {
		n := int(r.read(width))
		if n != 1 {
			lengths = append(lengths, n)
			continue
		}
		if n = int(r.read(width)); n == 1 {
			lengths = append(lengths, 1)
			continue
		}
		for rep := int(r.read(width)) + 3; rep > 0; rep-- {
			lengths = append(lengths, n)
		}
	}
	if len(lengths) != codes {
		return nil, errCHD
	}
	return newHuffman(lengths, maxBits)
}

// huffmanCodec is the "huff" hunk codec: 8-bit symbols, the tree itself
// Huffman coded.
func huffmanCodec(dst, src []byte) error {
	r := &bitReader{b: src}
	small := make([]int, 24)
	small[0] = int(r.read(3))
	start := int(r.read(3)) + 1
	count := 0
	for i := 1; i < 24; i++ {
		if i < start || count == 7 {
			continue
		}
		count = int(r.read(3))
		if count != 7 {
			small[i] = count
		}
	}
	sh, err := newHuffman(small, 6)
	if err != nil {
		return err
	}
	rleBits := 0
	for t := 256 - 9; t != 0; t >>= 1 {
		rleBits++
	}
	lengths := make([]int, 256)
	last, cur := 0, 0
	for cur < 256 {
		if v := sh.decode(r); v != 0 {
			last = v - 1
			lengths[cur] = last
			cur++
			continue
		}
		n := int(r.read(3)) + 2
		if n == 7+2 {
			n += int(r.read(rleBits))
		}
		for ; n > 0 && cur < 256; n-- {
			lengths[cur] = last
			cur++
		}
	}
	h, err := newHuffman(lengths, 16)
	if err != nil {
		return err
	}
	for i := range dst {
		dst[i] = byte(h.decode(r))
	}
	return nil
}

type chdEntry struct {
	kind   int
	length int
	offset int64
}

type chd struct {
	f          *os.File
	codecs     [4]string
	logical    int64
	hunkBytes  int
	metaOffset int64
	entries    []chdEntry
	zstd       *zstd.Decoder
	cacheHunk  int
	cache      []byte
}

const (
	chdNone = 4
	chdSelf = 5
)

func openCHD(path string) (*chd, error) {
	f, err := os.Open(path)
	if err != nil {
		return nil, err
	}
	c := &chd{f: f, cacheHunk: -1}
	if err := c.readMap(); err != nil {
		f.Close()
		return nil, err
	}
	return c, nil
}

func (c *chd) at(off int64, n int) ([]byte, error) {
	if n < 0 || n > 1<<28 {
		return nil, errCHD
	}
	b := make([]byte, n)
	if _, err := c.f.ReadAt(b, off); err != nil {
		return nil, errCHD
	}
	return b, nil
}

func (c *chd) readMap() error {
	h, err := c.at(0, 124)
	if err != nil || string(h[:8]) != "MComprHD" {
		return errCHD
	}
	be := binary.BigEndian
	if v := be.Uint32(h[12:]); v != 5 {
		return fmt.Errorf("CHD version %d is not supported (only version 5, which current chdman writes)", v)
	}
	for i := range c.codecs {
		c.codecs[i] = strings.TrimRight(string(h[16+4*i:20+4*i]), "\x00")
	}
	c.logical = int64(be.Uint64(h[32:]))
	mapOffset := int64(be.Uint64(h[40:]))
	c.metaOffset = int64(be.Uint64(h[48:]))
	c.hunkBytes = int(be.Uint32(h[56:]))
	// the hunk and entry limits keep the map below allocation sizes that matter
	if c.hunkBytes < 2048 || c.hunkBytes > 1<<24 || c.logical <= 0 || c.logical > 8<<30 ||
		c.logical/int64(c.hunkBytes) >= 1<<22 {
		return errCHD
	}
	if !bytes.Equal(h[104:124], make([]byte, 20)) {
		return errors.New("this CHD needs a parent CHD; make a standalone one with chdman copy")
	}
	count := int((c.logical + int64(c.hunkBytes) - 1) / int64(c.hunkBytes))
	c.entries = make([]chdEntry, count)

	if c.codecs[0] == "" { // uncompressed: one block offset per hunk
		m, err := c.at(mapOffset, 4*count)
		if err != nil {
			return err
		}
		for i := range c.entries {
			c.entries[i] = chdEntry{kind: chdNone, length: c.hunkBytes, offset: int64(be.Uint32(m[4*i:])) * int64(c.hunkBytes)}
		}
		return nil
	}

	mh, err := c.at(mapOffset, 16)
	if err != nil {
		return err
	}
	first := int64(be.Uint16(mh[4:]))<<32 | int64(be.Uint32(mh[6:]))
	lengthBits, selfBits := int(mh[12]), int(mh[13])
	body, err := c.at(mapOffset+16, int(be.Uint32(mh)))
	if err != nil {
		return err
	}
	r := &bitReader{b: body}
	tree, err := treeRLE(r, 16, 8)
	if err != nil {
		return err
	}
	last, repeat := 0, 0
	for i := range c.entries {
		if repeat > 0 {
			c.entries[i].kind = last
			repeat--
			continue
		}
		switch v := tree.decode(r); v {
		case 7: // short run
			c.entries[i].kind = last
			repeat = 2 + tree.decode(r)
		case 8: // long run
			c.entries[i].kind = last
			repeat = 2 + 16 + tree.decode(r)<<4
			repeat += tree.decode(r)
		default:
			c.entries[i].kind, last = v, v
		}
	}
	offset, lastSelf := first, int64(0)
	for i := range c.entries {
		e := &c.entries[i]
		e.offset = offset
		switch e.kind {
		case 0, 1, 2, 3:
			e.length = int(r.read(lengthBits))
			r.read(16) // CRC
		case chdNone:
			e.length = c.hunkBytes
			r.read(16)
		case chdSelf:
			lastSelf = int64(r.read(selfBits))
			e.offset = lastSelf
		case 9, 10: // the same or the next "self" hunk
			if e.kind == 10 {
				lastSelf++
			}
			e.kind, e.offset = chdSelf, lastSelf
		default:
			return errors.New("this CHD needs a parent CHD; make a standalone one with chdman copy")
		}
		offset += int64(e.length)
	}
	return nil
}

func inflate(dst, src []byte) error {
	_, err := io.ReadFull(flate.NewReader(bytes.NewReader(src)), dst)
	return err
}

func unlzma(dst, src []byte) error {
	var h [13]byte
	h[0] = 0x5D // lc=3 lp=0 pb=2, what chdman uses
	binary.LittleEndian.PutUint32(h[1:], 1<<24)
	binary.LittleEndian.PutUint64(h[5:], uint64(len(dst)))
	r, err := lzma.ReaderConfig{DictCap: 64 << 20}.NewReader(bufio.NewReader(io.MultiReader(bytes.NewReader(h[:]), bytes.NewReader(src))))
	if err != nil {
		return err
	}
	_, err = io.ReadFull(r, dst)
	return err
}

// unflac decodes header-less FLAC frames of 16-bit stereo into dst.
func unflac(dst, src []byte, order binary.ByteOrder) error {
	r := bufio.NewReader(bytes.NewReader(src))
	for n := 0; n < len(dst); {
		f, err := frame.Parse(r)
		if err != nil {
			return err
		}
		if len(f.Subframes) != 2 {
			return errCHD
		}
		left, right := f.Subframes[0].Samples, f.Subframes[1].Samples
		for i := 0; i < len(left) && n+4 <= len(dst); i++ {
			order.PutUint16(dst[n:], uint16(left[i]))
			order.PutUint16(dst[n+2:], uint16(right[i]))
			n += 4
		}
	}
	return nil
}

// zstdHunkDecoder never writes past the buffer given to DecodeAll. The window
// limit stays wide: a streaming compressor declares a window larger than the
// hunk, and the library refuses a window above the memory limit.
func zstdHunkDecoder() (*zstd.Decoder, error) {
	return zstd.NewReader(nil, zstd.WithDecoderMaxMemory(128<<20), zstd.WithDecoderMaxWindow(128<<20),
		zstd.WithDecodeAllCapLimit(true))
}

func (c *chd) codec(name string, dst, src []byte) error {
	switch name {
	case "zlib":
		return inflate(dst, src)
	case "lzma":
		return unlzma(dst, src)
	case "huff":
		return huffmanCodec(dst, src)
	case "zstd":
		if c.zstd == nil {
			d, err := zstdHunkDecoder()
			if err != nil {
				return err
			}
			c.zstd = d
		}
		out, err := c.zstd.DecodeAll(src, dst[:0:len(dst)])
		if err != nil || len(out) != len(dst) {
			return errCHD
		}
		copy(dst, out)
		return nil
	case "flac":
		if len(src) < 1 {
			return errCHD
		}
		var order binary.ByteOrder = binary.LittleEndian
		if src[0] == 'B' {
			order = binary.BigEndian
		}
		return unflac(dst, src[1:], order)
	case "cdzl", "cdlz", "cdzs", "cdfl":
		return c.cdCodec(name, dst, src)
	}
	return fmt.Errorf("CHD codec %q is not supported", name)
}

// cdCodec rebuilds CD frames: sector data and subcode are packed apart, and
// the sync and ECC bytes may be left out. The subcode is not restored.
func (c *chd) cdCodec(name string, dst, src []byte) error {
	frames := len(dst) / chdFrame
	sectors := make([]byte, frames*2352)
	var eccMap []byte
	if name == "cdfl" {
		if err := unflac(sectors, src, binary.BigEndian); err != nil {
			return err
		}
	} else {
		eccBytes, lenBytes := (frames+7)/8, 2
		if len(dst) >= 65536 {
			lenBytes = 3
		}
		if len(src) < eccBytes+lenBytes {
			return errCHD
		}
		eccMap = src[:eccBytes]
		size := 0
		for _, b := range src[eccBytes : eccBytes+lenBytes] {
			size = size<<8 | int(b)
		}
		body := src[eccBytes+lenBytes:]
		if size > len(body) {
			return errCHD
		}
		base := map[string]string{"cdzl": "zlib", "cdlz": "lzma", "cdzs": "zstd"}[name]
		if err := c.codec(base, sectors, body[:size]); err != nil {
			return err
		}
	}
	for i := 0; i < frames; i++ {
		s := dst[i*chdFrame:][:2352]
		copy(s, sectors[i*2352:])
		if eccMap != nil && eccMap[i/8]&(1<<(i%8)) != 0 {
			copy(s, syncPattern)
			eccGenerate(s, s[15] == 2)
		}
	}
	return nil
}

func (c *chd) hunk(i int) ([]byte, error) {
	if i < 0 || i >= len(c.entries) {
		return nil, errCHD
	}
	for n := 0; c.entries[i].kind == chdSelf; n++ {
		j := int(c.entries[i].offset)
		if j < 0 || j >= len(c.entries) || n > 8 {
			return nil, errCHD
		}
		i = j
	}
	if i == c.cacheHunk {
		return c.cache, nil
	}
	e := c.entries[i]
	out := make([]byte, c.hunkBytes)
	if e.kind == chdNone {
		if e.offset != 0 {
			if _, err := c.f.ReadAt(out, e.offset); err != nil {
				return nil, errCHD
			}
		}
	} else {
		if e.kind > 3 {
			return nil, errCHD
		}
		src, err := c.at(e.offset, e.length)
		if err != nil {
			return nil, err
		}
		if err := c.codec(c.codecs[e.kind], out, src); err != nil {
			return nil, fmt.Errorf("damaged CHD file: %w", err)
		}
	}
	c.cacheHunk, c.cache = i, out
	return out, nil
}

// cdTrack1 reads the CD metadata. ok=false for a non-CD (DVD/raw) image.
func (c *chd) cdTrack1() (mode string, frames, skip int, ok bool, err error) {
	for off := c.metaOffset; off != 0; {
		h, err := c.at(off, 16)
		if err != nil {
			return "", 0, 0, false, err
		}
		tag := string(h[:4])
		n := int(binary.BigEndian.Uint32(h[4:]) & 0xFFFFFF)
		next := int64(binary.BigEndian.Uint64(h[8:]))
		if tag == "CHT2" || tag == "CHTR" {
			data, err := c.at(off+16, n)
			if err != nil {
				return "", 0, 0, false, err
			}
			kv := map[string]string{}
			for _, field := range strings.Fields(strings.TrimRight(string(data), "\x00")) {
				k, v, _ := strings.Cut(field, ":")
				kv[k] = v
			}
			if kv["TRACK"] == "1" {
				frames, _ = strconv.Atoi(kv["FRAMES"])
				if strings.HasPrefix(kv["PGTYPE"], "V") { // the pregap is stored
					skip, _ = strconv.Atoi(kv["PREGAP"])
				}
				if skip < 0 || frames < 0 || int64(frames) > c.logical/chdFrame {
					return "", 0, 0, false, errCHD
				}
				return kv["TYPE"], frames, skip, true, nil
			}
		}
		if next <= off && next != 0 {
			break
		}
		off = next
	}
	return "", 0, 0, false, nil
}

// decodeCHD writes track 1 of a CD CHD (.bin or .iso) or a DVD CHD (.iso).
func decodeCHD(w *discWork, path, stem string) (string, error) {
	c, err := openCHD(path)
	if err != nil {
		return "", err
	}
	defer c.f.Close()
	mode, frames, skip, isCD, err := c.cdTrack1()
	if err != nil {
		return "", err
	}
	if !isCD {
		return w.write(stem+".iso", func(dst io.Writer) error {
			for i, left := 0, c.logical; left > 0; i++ {
				h, err := c.hunk(i)
				if err != nil {
					return err
				}
				n := min(left, int64(len(h)))
				if _, err := dst.Write(h[:n]); err != nil {
					return err
				}
				left -= n
			}
			return nil
		})
	}
	size, ext := 2352, ".bin"
	switch mode {
	case "MODE1_RAW", "MODE2_RAW":
	case "MODE1", "MODE1/2048", "MODE2_FORM1":
		size, ext = 2048, ".iso"
	default:
		return "", fmt.Errorf("CHD track 1 type %s is not supported; make the CHD from a .cue with 2352-byte sectors", mode)
	}
	perHunk := c.hunkBytes / chdFrame
	if perHunk == 0 || c.hunkBytes%chdFrame != 0 || frames <= skip {
		return "", errCHD
	}
	return w.write(stem+ext, func(dst io.Writer) error {
		out := bufio.NewWriterSize(dst, 1<<20)
		for i := skip; i < frames; i++ {
			h, err := c.hunk(i / perHunk)
			if err != nil {
				return err
			}
			if _, err := out.Write(h[(i%perHunk)*chdFrame:][:size]); err != nil {
				return err
			}
		}
		return out.Flush()
	})
}
