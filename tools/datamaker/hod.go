package main

// The SOTN arrangements of Castlevania: Harmony of Despair (Xbox 360), from
// the user's own copy of that game: music/hd/<ID>.flac and loops.txt
// (music_source = alternative). Six tracks are in DLC packages, 31F in the game. SD25
// is its Vampire Killer, for the Saturn track of the Underground Garden.

import (
	"bytes"
	"encoding/binary"
	"errors"
	"fmt"
	"io"
	"io/fs"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
)

const hodRate = 44100

// bank name (lower case) to the file it makes. loopID: the game's track id that
// loops.txt names it by. level: gain in 1/256 that matches the loudness of the
// track it replaces (the XA; the Saturn OGG for SD25).
var hodTracks = []struct {
	bank, id, loopID, title string
	level                   int
}{
	{"bgm_dlc01_01", "301", "301", "Lost Painting (Ch.8)", 113},
	{"bgm_dlc01_03", "30F", "30F", "Dracula's Castle (Ch.9)", 131},
	{"bgm_dlc01_05", "311", "311", "Pitiful Scion (BGM Pack 1)", 100},
	{"bgm_dlc01_04", "31D", "31D", "Festival of Servants (Ch.9)", 123},
	{"bgm_3_b3", "31F", "31F", "Dance of Illusions (game)", 164},
	{"bgm_dlc01_02", "334", "334", "Death Ballad (Ch.8)", 118},
	{"bgm_dlc01_10", "SD25", "539", "Vampire Killer (Ch.10)", 125},
}

// a wave bank file, read when needed
type hodBank struct {
	from string
	read func() ([]byte, error)
}

// limit of one bank file or package table: the largest bank is under 8 MiB
const hodMaxBank = 64 << 20

// findHodBanks looks for BGM_*.xwb under dir: loose files and the files inside
// Xbox 360 packages (STFS).
func findHodBanks(dir string, logFn func(string)) (map[string]hodBank, error) {
	want := map[string]bool{}
	for _, t := range hodTracks {
		want[t.bank] = true
	}
	found := map[string]hodBank{}
	add := func(name, from string, read func() ([]byte, error)) {
		bank, ok := strings.CutSuffix(strings.ToLower(name), ".xwb")
		if ok && want[bank] {
			if _, have := found[bank]; !have {
				found[bank] = hodBank{from, read}
			}
		}
	}
	err := filepath.WalkDir(dir, func(p string, d fs.DirEntry, err error) error {
		if err != nil {
			if p == dir {
				return err
			}
			return nil
		}
		if !d.Type().IsRegular() {
			return nil
		}
		add(d.Name(), p, func() ([]byte, error) {
			st, err := os.Stat(p)
			if err != nil || st.Size() > hodMaxBank {
				return nil, fmt.Errorf("%s: unreadable or too large (%v)", p, err)
			}
			return os.ReadFile(p)
		})
		f, err := os.Open(p)
		if err != nil {
			return nil
		}
		magic := make([]byte, 4)
		_, err = io.ReadFull(f, magic)
		f.Close()
		if m := string(magic); err != nil || m != "LIVE" && m != "PIRS" && m != "CON " {
			return nil
		}
		if err := stfsBanks(p, add); err != nil {
			logFn(fmt.Sprintf("HoD: %s: %v", filepath.Base(p), err))
		}
		return nil
	})
	return found, err
}

// stfsBanks lists an STFS package (layout: Free60 "STFS"): header at 0x340,
// volume descriptor at 0x379, a hash table before every 0xAA data blocks.
// Names inside a package are only compared, never used as paths.
func stfsBanks(path string, add func(name, from string, read func() ([]byte, error))) error {
	f, err := os.Open(path)
	if err != nil {
		return err
	}
	defer f.Close()
	hdr := make([]byte, 0x379+0x24)
	if _, err := f.ReadAt(hdr, 0); err != nil {
		return err
	}
	base := (int64(binary.BigEndian.Uint32(hdr[0x340:])) + 0xFFF) &^ 0xFFF
	vd := hdr[0x379:]
	shift := 1
	if base == 0xB000 || vd[2]&1 != 0 {
		shift = 0
	}
	le24 := func(b []byte) int { return int(b[0]) | int(b[1])<<8 | int(b[2])<<16 }
	raw := func(n int) int {
		r := n + ((n+0xAA)/0xAA)<<shift
		if n >= 0xAA {
			r += ((n + 0x70E4) / 0x70E4) << shift
		}
		if n >= 0x70E4 {
			r += 1 << shift
		}
		return r
	}
	readFile := func(path string, start, blocks int, contiguous bool, size int) ([]byte, error) {
		if blocks <= 0 || blocks > hodMaxBank/0x1000 || size < 0 || size > blocks*0x1000 {
			return nil, errors.New("bad file entry in the package")
		}
		f, err := os.Open(path)
		if err != nil {
			return nil, err
		}
		defer f.Close()
		data := make([]byte, blocks*0x1000)
		for i, n := 0, start; i < blocks; i++ {
			// the last block of a package may be short: size is checked below
			got, err := f.ReadAt(data[i*0x1000:(i+1)*0x1000], base+int64(raw(n))<<12)
			if err != nil && (i != blocks-1 || i*0x1000+got < size) {
				return nil, err
			}
			if contiguous {
				n++
				continue
			}
			next := make([]byte, 3)
			table := int64(raw(n/0xAA*0xAA) - 1<<shift)
			if _, err := f.ReadAt(next, base+table<<12+int64(n%0xAA)*0x18+0x15); err != nil {
				return nil, err
			}
			n = int(next[0])<<16 | int(next[1])<<8 | int(next[2])
		}
		return data[:size], nil
	}
	// the game has 37 table blocks of 64 names
	tableBlocks := min(int(binary.LittleEndian.Uint16(vd[3:])), 64)
	if tableBlocks == 0 {
		return errors.New("bad file table in the package")
	}
	var table []byte
	for i, n := 0, le24(vd[5:]); i < tableBlocks && n != 0xFFFFFF; i++ {
		block, err := readFile(path, n, 1, true, 0x1000)
		if err != nil {
			return err
		}
		table = append(table, block...)
		next := make([]byte, 3)
		t := int64(raw(n/0xAA*0xAA) - 1<<shift)
		if _, err := f.ReadAt(next, base+t<<12+int64(n%0xAA)*0x18+0x15); err != nil {
			return err
		}
		n = int(next[0])<<16 | int(next[1])<<8 | int(next[2])
	}
	for ; len(table) >= 64; table = table[64:] {
		e := table[:64]
		nameLen := int(e[0x28] & 0x3F)
		if nameLen == 0 || nameLen > 0x28 || e[0x28]&0x80 != 0 {
			continue
		}
		start, blocks := le24(e[0x2F:]), le24(e[0x29:])
		size := int(binary.BigEndian.Uint32(e[0x34:]))
		contiguous := e[0x28]&0x40 != 0
		add(string(e[:nameLen]), path, func() ([]byte, error) {
			return readFile(path, start, blocks, contiguous, size)
		})
	}
	return nil
}

// xwbToXMA wraps the single XMA2 entry of a big-endian wave bank in a RIFF
// file ffmpeg reads. loopA, loopB: the loop in frames at rate (0, 0: none).
func xwbToXMA(d []byte) (riff []byte, rate, loopA, loopB int, err error) {
	bad := errors.New("not a Harmony of Despair XMA2 wave bank")
	be := binary.BigEndian
	if len(d) < 52 || string(d[:4]) != "DNBW" {
		return nil, 0, 0, 0, bad
	}
	part := func(off, n uint32) []byte {
		if uint64(off)+uint64(n) > uint64(len(d)) {
			return nil
		}
		return d[off : off+n]
	}
	seg := func(i int) (uint32, uint32) { return be.Uint32(d[12+i*8:]), be.Uint32(d[16+i*8:]) }
	metaOff, _ := seg(1)
	waveOff, _ := seg(4)
	e := part(metaOff, 24)
	if e == nil {
		return nil, 0, 0, 0, bad
	}
	duration := be.Uint32(e) >> 4
	format := be.Uint32(e[4:])
	channels := format >> 2 & 7
	rate = int(format >> 5 & 0x3FFFF)
	data := part(waveOff+be.Uint32(e[8:]), be.Uint32(e[12:]))
	loopStart, loopLen := be.Uint32(e[16:]), be.Uint32(e[20:])
	if format&3 != 1 || channels < 1 || channels > 2 || rate < 8000 || duration == 0 || len(data) == 0 {
		return nil, 0, 0, 0, bad
	}
	const block = 0x10000
	var fmtc, out bytes.Buffer
	le := func(w *bytes.Buffer, v ...any) {
		for _, x := range v {
			binary.Write(w, binary.LittleEndian, x)
		}
	}
	// WAVEFORMATEX, tag 0x166 (XMA2), and XMA2WAVEFORMATEX
	le(&fmtc, uint16(0x166), uint16(channels), uint32(rate),
		uint32(uint64(len(data))*uint64(rate)/uint64(duration)),
		uint16(channels*2), uint16(16), uint16(34))
	le(&fmtc, uint16(1), uint32(3), duration, uint32(block), uint32(0), duration,
		loopStart, loopLen, uint8(0), uint8(4), uint16((len(data)+block-1)/block))
	out.WriteString("RIFF")
	le(&out, uint32(4+8+fmtc.Len()+8+len(data)))
	out.WriteString("WAVEfmt ")
	le(&out, uint32(fmtc.Len()))
	out.Write(fmtc.Bytes())
	out.WriteString("data")
	le(&out, uint32(len(data)))
	out.Write(data)
	if loopLen > 0 {
		loopA, loopB = int(loopStart), int(loopStart+loopLen)
	}
	return out.Bytes(), rate, loopA, loopB, nil
}

// flacFrames reads the total sample count from the STREAMINFO block.
func flacFrames(path string) (int, error) {
	f, err := os.Open(path)
	if err != nil {
		return 0, err
	}
	defer f.Close()
	h := make([]byte, 26)
	if _, err := io.ReadFull(f, h); err != nil || string(h[:4]) != "fLaC" {
		return 0, fmt.Errorf("%s: not a FLAC file (%v)", path, err)
	}
	return int(h[21]&0x0F)<<32 | int(binary.BigEndian.Uint32(h[22:])), nil
}

// ExtractHoD writes the found tracks to outBase/music/hd and returns their
// number. It writes nothing else.
func ExtractHoD(dir, outBase, ffmpegExe string, logFn func(string)) (int, error) {
	if ffmpegExe == "" {
		ffmpegExe = FindHelperBinary("ffmpeg")
	}
	if ffmpegExe == "" {
		ffmpegExe, _ = exec.LookPath("ffmpeg")
	}
	if ffmpegExe == "" {
		return 0, errors.New("ffmpeg is required for the Harmony of Despair music (not found next to sotn-datamaker or in PATH)")
	}
	banks, err := findHodBanks(dir, logFn)
	if err != nil {
		return 0, fmt.Errorf("Harmony of Despair folder: %w", err)
	}
	if len(banks) == 0 {
		return 0, fmt.Errorf("no Harmony of Despair music found in %s (need the game and DLC packages, or their BGM_*.xwb files)", dir)
	}
	out := filepath.Join(outBase, "music", "hd")
	if err := os.MkdirAll(out, 0o755); err != nil {
		return 0, err
	}
	tmp, err := os.MkdirTemp("", "sotn-hod-")
	if err != nil {
		return 0, err
	}
	defer os.RemoveAll(tmp)
	// a run with only a part of the packages keeps the lines of the other tracks
	loopsPath := filepath.Join(out, "loops.txt")
	old, err := os.ReadFile(loopsPath)
	if err != nil && !errors.Is(err, fs.ErrNotExist) {
		return 0, err
	}
	loops := string(old)
	n := 0
	var failed error // a bad package does not stop the other tracks
	for _, t := range hodTracks {
		bank, ok := banks[t.bank]
		if !ok {
			logFn(fmt.Sprintf("HoD: %s not found: %s", t.title, strings.ToUpper(t.bank)))
			continue
		}
		err := func() error {
			d, err := bank.read()
			if err != nil {
				return err
			}
			riff, rate, a, b, err := xwbToXMA(d)
			if err != nil {
				return err
			}
			in := filepath.Join(tmp, t.id+".xma")
			if err := os.WriteFile(in, riff, 0o600); err != nil {
				return err
			}
			part := filepath.Join(out, t.id+".part")
			defer os.Remove(part)
			cmd := exec.Command(ffmpegExe, "-nostdin", "-v", "error", "-y", "-i", in,
				"-ar", "44100", "-ac", "2", "-sample_fmt", "s16", "-f", "flac", part)
			hideCmdWindow(cmd)
			if msg, err := cmd.CombinedOutput(); err != nil {
				return fmt.Errorf("ffmpeg: %v: %s", err, strings.TrimSpace(string(msg)))
			}
			// the game drops a loop that ends after the last frame
			frames, err := flacFrames(part)
			if err != nil {
				return err
			}
			a = a * hodRate / rate
			b = min(b*hodRate/rate, frames)
			if err := os.Rename(part, filepath.Join(out, t.id+".flac")); err != nil {
				return err
			}
			loops = setHodLoop(loops, t.loopID, fmt.Sprintf("0 %d %d %d", a, b, t.level))
			logFn(fmt.Sprintf("HoD: %s.flac: %s, %.1f s", t.id, t.title, float64(frames)/hodRate))
			return nil
		}()
		if err != nil {
			failed = errors.Join(failed, fmt.Errorf("%s (%s): %w", t.title, bank.from, err))
			continue
		}
		n++
	}
	return n, errors.Join(failed, os.WriteFile(loopsPath, []byte(loops), 0o644))
}

// setHodLoop puts the line "id values" in the text of loops.txt, in place of
// an old line of that id.
func setHodLoop(loops, id, values string) string {
	var out strings.Builder
	for _, line := range strings.Split(loops, "\n") {
		f := strings.Fields(line)
		if len(f) > 0 && !strings.EqualFold(f[0], id) {
			out.WriteString(strings.TrimRight(line, "\r") + "\n")
		}
	}
	return out.String() + id + " " + values + "\n"
}
