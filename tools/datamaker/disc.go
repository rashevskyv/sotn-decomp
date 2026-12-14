package main

// Container handling: every accepted format is turned into something the disc
// readers already understand (a .cue, a raw 2352-byte track, a 2048-byte .iso
// or a PSP .cso), in a temporary folder when a conversion is needed.

import (
	"archive/zip"
	"bufio"
	"bytes"
	"compress/bzip2"
	"context"
	"encoding/binary"
	"errors"
	"fmt"
	"hash/crc32"
	"io"
	"io/fs"
	"os"
	"path/filepath"
	"sort"
	"strings"
	"sync"

	"github.com/bodgit/sevenzip"
	"github.com/klauspost/compress/zstd"
	"github.com/nwaples/rardecode/v2"
	"github.com/ulikunitz/xz/lzma"
)

// discLog receives the "unpacking" messages; the CLI and the GUI set it.
var discLog = func(string) {}

var discTemps struct {
	sync.Mutex
	dirs    map[string]bool
	closers map[int]func() error
	next    int
}

// discCtx cancels a long unpack. The MCP server sets it (under its disc lock).
var discCtx = context.Background()

// Limits against damaged or hostile files: bytes written and files extracted
// for one disc. Variables so that the tests can lower them.
var (
	maxDiscBytes   = int64(2 << 30) // PS1 and Saturn
	maxPSPBytes    = int64(4 << 30) // PSP, and identification of any disc
	maxMemberCount = 1000
)

const maxArchiveDict = 256 << 20 // dictionary of a 7z or rar stream

var errTooBig = errors.New("the image is larger than any disc of this game; refusing to unpack it")

// removeDiscTemps closes the open temporary images and removes their folders.
// Call it before every exit: os.Exit runs no defers, and Windows cannot remove
// an open file.
func removeDiscTemps() {
	discTemps.Lock()
	closers := discTemps.closers
	discTemps.closers = nil
	discTemps.Unlock()
	for _, c := range closers { // any order: each one is independent
		_ = c()
	}
	discTemps.Lock()
	defer discTemps.Unlock()
	for d := range discTemps.dirs {
		if os.RemoveAll(d) == nil {
			delete(discTemps.dirs, d)
		}
	}
}

// closeAtExit registers c for removeDiscTemps; call forget when c is done.
func closeAtExit(c func() error) (forget func()) {
	discTemps.Lock()
	defer discTemps.Unlock()
	if discTemps.closers == nil {
		discTemps.closers = map[int]func() error{}
	}
	discTemps.next++
	id := discTemps.next
	discTemps.closers[id] = c
	return func() {
		discTemps.Lock()
		defer discTemps.Unlock()
		delete(discTemps.closers, id)
	}
}

type discWork struct {
	dir  string // "" until something has to be written
	left int64  // bytes that may still be written
}

// budget counts what is written and stops at the limit or at a cancel.
func (w *discWork) budget(dst io.Writer) io.Writer { return &budgetWriter{dst, w} }

type budgetWriter struct {
	dst io.Writer
	w   *discWork
}

func (b *budgetWriter) Write(p []byte) (int, error) {
	if err := discCtx.Err(); err != nil {
		return 0, err
	}
	if b.w.left -= int64(len(p)); b.w.left < 0 {
		return 0, errTooBig
	}
	return b.dst.Write(p)
}

func (w *discWork) temp() (string, error) {
	if w.dir == "" {
		d, err := os.MkdirTemp("", "sotn-disc-")
		if err != nil {
			return "", fmt.Errorf("cannot make a temporary folder: %w", err)
		}
		w.dir = d
		discTemps.Lock()
		if discTemps.dirs == nil {
			discTemps.dirs = map[string]bool{}
		}
		discTemps.dirs[d] = true
		discTemps.Unlock()
	}
	return w.dir, nil
}

func (w *discWork) remove() {
	if w.dir == "" {
		return
	}
	if os.RemoveAll(w.dir) == nil {
		discTemps.Lock()
		delete(discTemps.dirs, w.dir)
		discTemps.Unlock()
	}
}

// write creates <temp>/<step>/<name> and fills it.
func (w *discWork) write(name string, fill func(io.Writer) error) (string, error) {
	root, err := w.temp()
	if err != nil {
		return "", err
	}
	dir, err := os.MkdirTemp(root, "step-")
	if err != nil {
		return "", err
	}
	out := filepath.Join(dir, name)
	f, err := os.Create(out)
	if err != nil {
		return "", err
	}
	forget := closeAtExit(f.Close) // Windows cannot remove an open file
	err = fill(w.budget(f))
	if cerr := f.Close(); err == nil {
		err = cerr
	}
	forget()
	if errors.Is(err, errTooBig) || errors.Is(err, context.Canceled) {
		return "", err
	}
	if err != nil {
		return "", fmt.Errorf("cannot unpack into the temporary folder %s (check the free disk space there): %w", root, err)
	}
	return out, nil
}

const discFormatsHelp = ".cue+.bin, .iso, .bin, .img/.ccd, .mdf/.mds, .nrg, .cdi, .chd, .ecm, .pbp, .cso, .zso, or a .zip/.7z/.rar with one of these"

// prepareDisc returns a path the readers can open for inputPath and a cleanup
// for the temporary files (never nil). keepCSO leaves a plain CSO as it is:
// the PSP reader and the Python tools read it themselves.
func prepareDisc(inputPath string, keepCSO bool) (string, func(), error) {
	w := &discWork{left: maxDiscBytes}
	if keepCSO {
		w.left = maxPSPBytes
	}
	p := inputPath
	for depth := 0; depth < 4; depth++ {
		next, done, err := prepareStep(w, p, keepCSO)
		if err != nil {
			w.remove()
			return "", func() {}, fmt.Errorf("%s: %w", filepath.Base(inputPath), err)
		}
		p = next
		if done {
			return p, w.remove, nil
		}
	}
	w.remove()
	return "", func() {}, fmt.Errorf("%s: too many archives inside each other", filepath.Base(inputPath))
}

// prepareStep undoes one layer. done=false: run it again on the result.
func prepareStep(w *discWork, p string, keepCSO bool) (string, bool, error) {
	st, err := os.Stat(p)
	if err != nil {
		if os.IsNotExist(err) {
			return "", false, fmt.Errorf("file does not exist: %s", p)
		}
		return "", false, err
	}
	if st.IsDir() {
		return "", false, fmt.Errorf("expected a disc image file, got folder: %s", p)
	}
	// a sheet that came out of an archive or a converted image must not point
	// anywhere else on this computer
	if w.dir != "" && strings.HasPrefix(p, w.dir+string(filepath.Separator)) &&
		(strings.EqualFold(filepath.Ext(p), ".cue") || st.Size() < 65536) {
		if tracks, err := ParseCue(p); err == nil {
			for _, t := range tracks {
				if !filepath.IsLocal(filepath.FromSlash(strings.ReplaceAll(t.File, "\\", "/"))) {
					return "", false, fmt.Errorf("the cue sheet points outside its archive: %q", t.File)
				}
			}
		}
	}
	head := make([]byte, 24)
	f, err := os.Open(p)
	if err != nil {
		return "", false, err
	}
	n, _ := io.ReadFull(f, head)
	f.Close()
	head = head[:n]
	ext := strings.ToLower(filepath.Ext(p))
	name := filepath.Base(p)
	stem := name[:len(name)-len(ext)]
	magic := func(m string) bool { return bytes.HasPrefix(head, []byte(m)) }

	switch {
	case magic("PK\x03\x04"), magic("7z\xBC\xAF\x27\x1C"), magic("Rar!\x1A\x07"):
		discLog("Unpacking " + name + "...")
		out, err := unpackArchive(w, p)
		return out, false, err
	case magic("ECM\x00"):
		discLog("Decoding " + name + " (ECM)...")
		if ext != ".ecm" {
			stem = name + ".bin"
		}
		out, err := w.write(stem, func(dst io.Writer) error { return decodeECM(dst, p) })
		return out, false, err
	case magic("MComprHD"):
		discLog("Reading " + name + " (CHD)...")
		out, err := decodeCHD(w, p, stem)
		return out, true, err
	case magic("\x00PBP"):
		discLog("Reading " + name + " (PBP)...")
		out, err := w.write(stem+".bin", func(dst io.Writer) error { return decodePBP(dst, p) })
		return out, true, err
	case magic("CISO"), magic("ZISO"):
		if keepCSO && plainCSO(head) {
			return p, true, nil
		}
		discLog("Decompressing " + name + "...")
		out, err := w.write(stem+".iso", func(dst io.Writer) error { return decodeCISO(dst, p) })
		return out, false, err // the result may be a raw dump
	}

	switch ext {
	case ".cue":
		out, err := cueWithECM(w, p)
		return out, true, err
	case ".ccd", ".sub":
		out, err := sibling(p, ".img", ".bin")
		return out, false, err
	case ".mds":
		out, err := sibling(p, ".mdf")
		return out, false, err
	}
	if st.Size() < 65536 { // a cue sheet under another name, or junk: the reader says which
		return p, true, nil
	}
	out, err := rawDump(w, p, stem)
	return out, true, err
}

func plainCSO(head []byte) bool {
	return len(head) >= 24 && string(head[:4]) == "CISO" && head[20] <= 1 &&
		binary.LittleEndian.Uint32(head[16:20]) == 2048
}

// sibling finds the data file of a descriptor (game.ccd -> game.img).
func sibling(p string, exts ...string) (string, error) {
	stem := strings.TrimSuffix(p, filepath.Ext(p))
	for _, e := range exts {
		for _, c := range []string{stem + e, stem + strings.ToUpper(e)} {
			if st, err := os.Stat(c); err == nil && !st.IsDir() {
				return c, nil
			}
		}
	}
	return "", fmt.Errorf("the %s file with the same name is missing next to %s", exts[0], filepath.Base(p))
}

// cueWithECM decodes "track.bin.ecm" when the cue names "track.bin".
func cueWithECM(w *discWork, cuePath string) (string, error) {
	tracks, err := ParseCue(cuePath)
	if err != nil {
		return cuePath, nil // the reader reports it
	}
	first := tracks[0]
	bin := resolveCueRef(cuePath, first.File)
	if _, err := os.Stat(bin); !os.IsNotExist(err) {
		return cuePath, nil
	}
	if _, err := os.Stat(bin + ".ecm"); err != nil {
		return cuePath, nil
	}
	discLog("Decoding " + filepath.Base(bin) + ".ecm...")
	out, err := w.write("track01.bin", func(dst io.Writer) error { return decodeECM(dst, bin+".ecm") })
	if err != nil {
		return "", err
	}
	cue := filepath.Join(filepath.Dir(out), "track01.cue")
	sheet := fmt.Sprintf("FILE \"track01.bin\" BINARY\n  TRACK 01 %s\n    INDEX 01 %02d:%02d:%02d\n",
		first.Mode, first.Index01LBA/75/60, first.Index01LBA/75%60, first.Index01LBA%75)
	return cue, os.WriteFile(cue, []byte(sheet), 0644)
}

// isSectorStart: a raw sector sync followed by the given BCD address.
func isSectorStart(b []byte, min, sec, frame byte) bool {
	return len(b) >= 16 && bytes.Equal(b[:12], syncPattern) && b[12] == min && b[13] == sec && b[14] == frame
}

// rawDump finds the first data sector of a raw image whatever wraps it:
// .img/.mdf (with or without subchannel bytes), .nrg, .cdi, .bin, .iso.
func rawDump(w *discWork, p, stem string) (string, error) {
	f, err := os.Open(p)
	if err != nil {
		return "", err
	}
	defer f.Close()
	st, err := f.Stat()
	if err != nil {
		return "", err
	}
	at := func(off int64, n int) []byte {
		b := make([]byte, n)
		m, _ := f.ReadAt(b, off)
		return b[:m]
	}
	// already in the shape the readers want
	if b := at(0, 16); len(b) == 16 && bytes.Equal(b[:12], syncPattern) && isSectorStart(at(2352, 16), 0, 2, 1) {
		return p, nil
	}
	if string(at(16*2048+1, 5)) == "CD001" {
		return p, nil
	}

	const window = 64 << 20
	buf := at(0, int(min(st.Size(), window)))
	for off := 0; ; {
		i := bytes.Index(buf[off:], syncPattern)
		if i < 0 {
			break
		}
		start := int64(off + i)
		off += i + 1
		if !isSectorStart(at(start, 16), 0, 2, 0) { // LBA 0
			continue
		}
		for _, stride := range []int64{2352, 2368, 2448} {
			if !isSectorStart(at(start+stride, 16), 0, 2, 1) {
				continue
			}
			discLog("Copying the data track of " + filepath.Base(p) + "...")
			return w.write(stem+".bin", func(dst io.Writer) error {
				src := io.NewSectionReader(f, start, st.Size()-start)
				sector := make([]byte, stride)
				for {
					n, err := io.ReadFull(src, sector)
					if n < 2352 || !bytes.Equal(sector[:12], syncPattern) {
						return nil // end of file or of the data track
					}
					if _, werr := dst.Write(sector[:2352]); werr != nil {
						return werr
					}
					if err != nil {
						return nil
					}
				}
			})
		}
	}

	// 2048-byte sectors behind a header (.nrg, .cdi, .mdf of a cooked image)
	if i := bytes.Index(buf, []byte("\x01CD001\x01")); i >= 0 {
		if i == 16*2336+8 {
			return "", errors.New("this image has 2336-byte sectors, which are not supported; make a .bin/.cue (2352-byte) image of the disc")
		}
		if base := int64(i) - 16*2048; base > 0 {
			discLog("Copying the data track of " + filepath.Base(p) + "...")
			return w.write(stem+".iso", func(dst io.Writer) error {
				_, err := io.Copy(dst, io.NewSectionReader(f, base, st.Size()-base))
				return err
			})
		}
	}
	return p, nil // the reader explains what is missing
}

// archive members by preference: the sheet or container first, raw data last
var imageExts = []string{".cue", ".chd", ".pbp", ".ccd", ".mds", ".iso", ".cso", ".zso",
	".nrg", ".cdi", ".img", ".mdf", ".ecm", ".bin", ".zip", ".7z", ".rar"}

func imageRank(name string) int {
	ext := strings.ToLower(filepath.Ext(name))
	for i, e := range imageExts {
		if ext == e {
			return i
		}
	}
	return -1
}

var errEncrypted = errors.New("the archive is password protected; unpack it yourself and select the image")

// unpackArchive extracts the image files (audio tracks are never read) and
// returns the one to open.
func unpackArchive(w *discWork, p string) (string, error) {
	root, err := w.temp()
	if err != nil {
		return "", err
	}
	dir, err := os.MkdirTemp(root, "step-")
	if err != nil {
		return "", err
	}
	type member struct {
		path string
		size int64
		rank int
	}
	var got []member
	save := func(name string, r io.Reader) error {
		rel := filepath.FromSlash(strings.ReplaceAll(name, "\\", "/"))
		if !filepath.IsLocal(rel) {
			return fmt.Errorf("the archive has an unsafe file name %q", name)
		}
		out := filepath.Join(dir, rel)
		if err := os.MkdirAll(filepath.Dir(out), 0755); err != nil {
			return err
		}
		if len(got) >= maxMemberCount {
			return fmt.Errorf("the archive holds more than %d disc files", maxMemberCount)
		}
		f, err := os.Create(out)
		if err != nil {
			return err
		}
		forget := closeAtExit(f.Close)
		n, err := io.Copy(w.budget(f), r)
		if cerr := f.Close(); err == nil {
			err = cerr
		}
		forget()
		if errors.Is(err, errTooBig) || errors.Is(err, context.Canceled) {
			return err
		}
		if err != nil {
			return fmt.Errorf("cannot unpack %s into %s (check the free disk space there): %w", filepath.Base(rel), root, err)
		}
		got = append(got, member{out, n, imageRank(rel)})
		return nil
	}
	wanted := func(name string, mode fs.FileMode) bool {
		return mode.IsRegular() && imageRank(name) >= 0
	}

	head := make([]byte, 4)
	f, err := os.Open(p)
	if err != nil {
		return "", err
	}
	_, _ = io.ReadFull(f, head)
	f.Close()
	switch head[0] {
	case 'P':
		err = unzipDisc(p, wanted, save)
	case '7':
		err = un7z(p, wanted, save)
	default:
		err = unrar(p, wanted, save)
	}
	if err != nil {
		return "", err
	}
	if len(got) == 0 {
		return "", fmt.Errorf("no disc image inside the archive (accepted: %s)", discFormatsHelp)
	}
	sort.SliceStable(got, func(i, j int) bool {
		if got[i].rank != got[j].rank {
			return got[i].rank < got[j].rank
		}
		return got[i].size > got[j].size
	})
	best := got[0]
	// several sheets or containers = several discs; several .bin files = tracks
	if len(got) > 1 && got[1].rank == best.rank && imageExts[best.rank] != ".bin" {
		return "", fmt.Errorf("the archive holds more than one disc (%s and %s); unpack it and select the one you need",
			filepath.Base(best.path), filepath.Base(got[1].path))
	}
	return best.path, nil
}

type wantFn func(string, fs.FileMode) bool
type saveFn func(string, io.Reader) error

func init() {
	zip.RegisterDecompressor(12, func(r io.Reader) io.ReadCloser { return io.NopCloser(bzip2.NewReader(r)) })
	// xz in zip (95) stays out: its reader cannot be held to a dictionary size
	zip.RegisterDecompressor(93, func(r io.Reader) io.ReadCloser {
		d, err := zstd.NewReader(r, zstd.WithDecoderMaxWindow(64<<20), zstd.WithDecoderConcurrency(1))
		if err != nil {
			return io.NopCloser(errReader{err})
		}
		return d.IOReadCloser()
	})
	// the 7z library sizes its dictionaries from the archive: hold them to a limit
	sevenzip.RegisterDecompressor([]byte{0x03, 0x01, 0x01}, sevenLZMA)
	sevenzip.RegisterDecompressor([]byte{0x21}, sevenLZMA2)
}

type readFrom struct {
	io.Reader
	io.Closer
}

func sevenLZMA(p []byte, size uint64, rs []io.ReadCloser) (io.ReadCloser, error) {
	if len(rs) != 1 || len(p) != 5 {
		return nil, errors.New("bad LZMA stream in the 7z")
	}
	h := binary.LittleEndian.AppendUint64(append([]byte{}, p...), size)
	r, err := lzma.ReaderConfig{DictCap: maxArchiveDict}.NewReader(bufio.NewReader(io.MultiReader(bytes.NewReader(h), rs[0])))
	if err != nil {
		return nil, err
	}
	return readFrom{r, rs[0]}, nil
}

func sevenLZMA2(p []byte, _ uint64, rs []io.ReadCloser) (io.ReadCloser, error) {
	if len(rs) != 1 || len(p) != 1 || p[0] > 40 {
		return nil, errors.New("bad LZMA2 stream in the 7z")
	}
	dict := int64(2|p[0]&1) << (p[0]/2 + 11)
	if dict > maxArchiveDict {
		return nil, fmt.Errorf("this 7z needs a %d MB dictionary; unpack it with 7-Zip first", dict>>20)
	}
	r, err := lzma.Reader2Config{DictCap: int(dict)}.NewReader2(bufio.NewReader(rs[0]))
	if err != nil {
		return nil, err
	}
	return readFrom{r, rs[0]}, nil
}

type errReader struct{ err error }

func (e errReader) Read([]byte) (int, error) { return 0, e.err }

// zipLZMA opens a method 14 entry (archive/zip passes no size to a
// decompressor, and LZMA needs it) and checks its CRC.
func zipLZMA(f *zip.File) (io.Reader, error) {
	raw, err := f.OpenRaw()
	if err != nil {
		return nil, err
	}
	var h [9]byte // version(2), property size(2), properties(5)
	if _, err := io.ReadFull(raw, h[:]); err != nil {
		return nil, err
	}
	if binary.LittleEndian.Uint16(h[2:4]) != 5 {
		return nil, errors.New("bad LZMA entry in the zip")
	}
	var lh [13]byte
	copy(lh[:5], h[4:])
	binary.LittleEndian.PutUint64(lh[5:], f.UncompressedSize64)
	// buffered: the decoder reads byte by byte
	r, err := lzma.ReaderConfig{DictCap: 64 << 20}.NewReader(bufio.NewReader(io.MultiReader(bytes.NewReader(lh[:]), raw)))
	if err != nil {
		return nil, err
	}
	return &crcReader{r: r, want: f.CRC32}, nil
}

type crcReader struct {
	r    io.Reader
	sum  uint32
	want uint32
}

func (c *crcReader) Read(p []byte) (int, error) {
	n, err := c.r.Read(p)
	c.sum = crc32.Update(c.sum, crc32.IEEETable, p[:n])
	if err == io.EOF && c.sum != c.want {
		err = errors.New("damaged archive: CRC mismatch")
	}
	return n, err
}

func unzipDisc(p string, wanted wantFn, save saveFn) error {
	z, err := zip.OpenReader(p)
	if err != nil {
		return fmt.Errorf("cannot read the zip: %w", err)
	}
	defer z.Close()
	for _, f := range z.File {
		if !wanted(f.Name, f.Mode()) {
			continue
		}
		if f.Flags&1 != 0 {
			return errEncrypted
		}
		var r io.Reader
		if f.Method == 14 {
			r, err = zipLZMA(f)
		} else {
			var rc io.ReadCloser
			if rc, err = f.Open(); err == nil {
				defer rc.Close()
				r = rc
			}
		}
		if errors.Is(err, zip.ErrAlgorithm) {
			return fmt.Errorf("this zip uses compression method %d, which is not supported; unpack it with 7-Zip first", f.Method)
		}
		if err != nil {
			return err
		}
		if err := save(f.Name, r); err != nil {
			return err
		}
	}
	return nil
}

func un7z(p string, wanted wantFn, save saveFn) error {
	z, err := sevenzip.OpenReader(p)
	if err != nil {
		return fmt.Errorf("cannot read the 7z archive: %w", err)
	}
	defer z.Close()
	for _, f := range z.File {
		if !wanted(f.Name, f.Mode()) {
			continue
		}
		rc, err := f.Open()
		if err != nil {
			return fmt.Errorf("cannot read %s from the 7z archive: %w", f.Name, err)
		}
		err = save(f.Name, rc)
		rc.Close()
		if err != nil {
			return err
		}
	}
	return nil
}

func unrar(p string, wanted wantFn, save saveFn) error {
	r, err := rardecode.OpenReader(p, rardecode.MaxDictionarySize(maxArchiveDict))
	if err != nil {
		return fmt.Errorf("cannot read the rar archive: %w", err)
	}
	defer r.Close()
	for {
		h, err := r.Next()
		if err == io.EOF {
			return nil
		}
		if err != nil {
			return fmt.Errorf("cannot read the rar archive: %w", err)
		}
		if h.IsDir || !wanted(h.Name, h.Mode()) {
			continue
		}
		if h.Encrypted {
			return errEncrypted
		}
		if err := save(h.Name, r); err != nil {
			return err
		}
	}
}
