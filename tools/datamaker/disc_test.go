package main

// Fixtures are synthetic sectors made here; the repository holds no disc data.

import (
	"archive/zip"
	"bytes"
	"compress/flate"
	"crypto/sha1"
	"encoding/binary"
	"hash/crc32"
	"io"
	"math/rand"
	"os"
	"path/filepath"
	"strings"
	"testing"

	"github.com/ulikunitz/xz/lzma"
)

func bcd(n int) byte { return byte(n/10<<4 | n%10) }

// testSector is a valid raw mode 2 form 1 sector at logical address lba.
func testSector(lba int, rng *rand.Rand) []byte {
	s := make([]byte, 2352)
	copy(s, syncPattern)
	a := lba + 150
	s[12], s[13], s[14], s[15] = bcd(a/75/60), bcd(a/75%60), bcd(a%75), 2
	s[18], s[22] = 0x08, 0x08
	rng.Read(s[24 : 24+2048])
	if lba%3 == 0 { // some compressible sectors
		clear(s[24:])
	}
	binary.LittleEndian.PutUint32(s[0x818:], edcSum(0, s[0x10:0x818]))
	eccGenerate(s, true)
	return s
}

func testTrack() []byte {
	rng := rand.New(rand.NewSource(1))
	var b []byte
	for i := 0; i < 40; i++ {
		b = append(b, testSector(i, rng)...)
	}
	return b
}

func testFile(t *testing.T, name string, data []byte) string {
	t.Helper()
	p := filepath.Join(t.TempDir(), name)
	if err := os.WriteFile(p, data, 0644); err != nil {
		t.Fatal(err)
	}
	return p
}

// wantPrepared checks that path opens as exactly the wanted bytes and that the
// temporary files are gone afterwards.
func wantPrepared(t *testing.T, path string, want []byte) {
	t.Helper()
	plain, cleanup, err := prepareDisc(path, false)
	if err != nil {
		t.Fatalf("%s: %v", filepath.Base(path), err)
	}
	got, err := os.ReadFile(plain)
	if err != nil {
		t.Fatal(err)
	}
	if !bytes.Equal(got, want) {
		t.Fatalf("%s: %d bytes, want %d", filepath.Base(path), len(got), len(want))
	}
	cleanup()
	if len(discTemps.dirs) != 0 {
		t.Fatalf("%s: temporary folders left: %v", filepath.Base(path), discTemps.dirs)
	}
}

func TestRawLayouts(t *testing.T) {
	track := testTrack()
	wantPrepared(t, testFile(t, "a.img", track), track)

	var withSub []byte // .mdf with 96 subchannel bytes per sector
	for i := 0; i < len(track); i += 2352 {
		withSub = append(append(withSub, track[i:i+2352]...), make([]byte, 96)...)
	}
	mdf := testFile(t, "a.mdf", withSub)
	wantPrepared(t, mdf, track)
	mds := filepath.Join(filepath.Dir(mdf), "a.mds")
	os.WriteFile(mds, []byte("MEDIA DESCRIPTOR"), 0644)
	wantPrepared(t, mds, track)

	// header and pregap before LBA 0, trailer after (.nrg, .cdi)
	pre := testSector(0, rand.New(rand.NewSource(2)))
	pre[12], pre[13], pre[14] = 0, 0, 0
	wrapped := append(append(append(make([]byte, 100), pre...), track...), []byte("NER5 trailer of the image file")...)
	wantPrepared(t, testFile(t, "a.nrg", wrapped), track)
}

func TestCookedBehindHeader(t *testing.T) {
	iso := make([]byte, 40*2048)
	copy(iso[16*2048:], "\x01CD001\x01")
	wantPrepared(t, testFile(t, "a.iso", iso), iso)
	wantPrepared(t, testFile(t, "a.cdi", append(make([]byte, 300), iso...)), iso)
}

func zipOf(t *testing.T, files map[string][]byte, method uint16) string {
	t.Helper()
	var b bytes.Buffer
	z := zip.NewWriter(&b)
	for name, data := range files {
		if method != 14 {
			w, err := z.CreateHeader(&zip.FileHeader{Name: name, Method: method})
			if err != nil {
				t.Fatal(err)
			}
			w.Write(data)
			continue
		}
		var c bytes.Buffer
		lw, err := lzma.WriterConfig{SizeInHeader: true, Size: int64(len(data))}.NewWriter(&c)
		if err != nil {
			t.Fatal(err)
		}
		lw.Write(data)
		lw.Close()
		body := append([]byte{9, 20, 5, 0}, c.Bytes()[:5]...)
		body = append(body, c.Bytes()[13:]...)
		h := &zip.FileHeader{Name: name, Method: 14, UncompressedSize64: uint64(len(data)),
			CompressedSize64: uint64(len(body)), CRC32: crc32.ChecksumIEEE(data)}
		w, err := z.CreateRaw(h)
		if err != nil {
			t.Fatal(err)
		}
		w.Write(body)
	}
	z.Close()
	return testFile(t, "disc.zip", b.Bytes())
}

func TestZip(t *testing.T) {
	track := testTrack()
	cue := []byte("FILE \"t1.bin\" BINARY\n TRACK 01 MODE2/2352\n  INDEX 01 00:00:00\n")
	for _, method := range []uint16{zip.Store, zip.Deflate, 14} {
		p := zipOf(t, map[string][]byte{"x/t1.bin": track, "x/g.cue": cue, "x/t2.wav": []byte("skip me")}, method)
		plain, cleanup, err := prepareDisc(p, false)
		if err != nil {
			t.Fatalf("method %d: %v", method, err)
		}
		if filepath.Base(plain) != "g.cue" {
			t.Fatalf("method %d: picked %s", method, plain)
		}
		got, _ := os.ReadFile(filepath.Join(filepath.Dir(plain), "t1.bin"))
		if _, err := os.Stat(filepath.Join(filepath.Dir(plain), "t2.wav")); err == nil || !bytes.Equal(got, track) {
			t.Fatalf("method %d: wrong files", method)
		}
		cleanup()
	}
}

func TestBadArchives(t *testing.T) {
	two := []byte("FILE \"a.bin\" BINARY\n TRACK 01 MODE2/2352\n")
	for want, p := range map[string]string{
		"more than one disc": zipOf(t, map[string][]byte{"a.cue": two, "b.cue": two}, zip.Deflate),
		"no disc image":      zipOf(t, map[string][]byte{"readme.txt": two}, zip.Deflate),
		"unsafe file name":   zipOf(t, map[string][]byte{"../evil.bin": two}, zip.Deflate),
	} {
		_, _, err := prepareDisc(p, false)
		if err == nil || !strings.Contains(err.Error(), want) {
			t.Errorf("want %q, got %v", want, err)
		}
		if len(discTemps.dirs) != 0 {
			t.Errorf("%s: temporary folders left", want)
		}
	}
}

// ecmOf writes every sector as one literal or mode 2 form 1 record.
func ecmOf(track []byte) []byte {
	out := []byte("ECM\x00")
	record := func(kind byte, num int) {
		v := uint32(num - 1)
		c := kind | byte(v&0x1F)<<2
		for v >>= 5; v != 0; v >>= 7 {
			out = append(out, c|0x80)
			c = byte(v & 0x7F)
		}
		out = append(out, c)
	}
	for i := 0; i < len(track); i += 2352 {
		s := track[i : i+2352]
		record(0, 0x10) // sync, address and mode as literal bytes
		out = append(out, s[:0x10]...)
		kind, n := byte(2), 0x804
		if s[0x12]&0x20 != 0 {
			kind, n = 3, 0x918
		}
		if ecmRebuilds(s, kind) {
			record(kind, 1)
			out = append(out, s[0x14:0x14+n]...)
		} else { // no standard EDC/ECC: keep the bytes
			record(0, 2352-0x10)
			out = append(out, s[0x10:]...)
		}
	}
	record(0, 0) // the end marker: num-1 = 0xFFFFFFFF
	var check [4]byte
	binary.LittleEndian.PutUint32(check[:], edcSum(0, track))
	return append(out, check[:]...)
}

// ecmRebuilds reports whether the decoder gets this mode 2 sector back exactly.
func ecmRebuilds(s []byte, kind byte) bool {
	c := make([]byte, 2352)
	copy(c, s)
	if !bytes.Equal(s[0x10:0x14], s[0x14:0x18]) || s[15] != 2 {
		return false
	}
	if kind == 3 {
		binary.LittleEndian.PutUint32(c[0x92C:], edcSum(0, c[0x10:0x92C]))
	} else {
		binary.LittleEndian.PutUint32(c[0x818:], edcSum(0, c[0x10:0x818]))
		eccGenerate(c, true)
	}
	return bytes.Equal(c, s)
}

func TestECM(t *testing.T) {
	track := testTrack()
	data := ecmOf(track)
	wantPrepared(t, testFile(t, "a.bin.ecm", data), track)
	// a cue that names the .bin while only the .bin.ecm is there
	p := testFile(t, "t.bin.ecm", data)
	cue := filepath.Join(filepath.Dir(p), "t.cue")
	os.WriteFile(cue, []byte("FILE \"t.bin\" BINARY\n TRACK 01 MODE2/2352\n  INDEX 01 00:00:00\n"), 0644)
	src, err := OpenDiscSource(cue, true)
	if err != nil {
		t.Fatal(err)
	}
	got := make([]byte, len(track))
	if _, err := src.ReadAt(got, 0); err != nil || !bytes.Equal(got, track) {
		t.Fatalf("cue with ecm: %v", err)
	}
	src.Close()
	data[len(data)-1] ^= 1
	if _, _, err := prepareDisc(testFile(t, "bad.ecm", data), false); err == nil {
		t.Fatal("damaged ECM accepted")
	}
}

func deflated(p []byte) []byte {
	var b bytes.Buffer
	w, _ := flate.NewWriter(&b, 9)
	w.Write(p)
	w.Close()
	return b.Bytes()
}

// cisoOf writes CSO v1 (deflate) or ZSO (stored LZ4 literals).
func cisoOf(magic string, data []byte) []byte {
	n := len(data) / 2048
	head := make([]byte, 24+4*(n+1))
	copy(head, magic)
	binary.LittleEndian.PutUint32(head[4:], 24)
	binary.LittleEndian.PutUint64(head[8:], uint64(len(data)))
	binary.LittleEndian.PutUint32(head[16:], 2048)
	head[20] = 1
	var body []byte
	for i := 0; i < n; i++ {
		binary.LittleEndian.PutUint32(head[24+4*i:], uint32(len(head)+len(body)))
		block := data[i*2048:][:2048]
		if magic == "CISO" {
			body = append(body, deflated(block)...)
			continue
		}
		// one LZ4 sequence: literals only
		body = append(body, 0xF0)
		for left := 2048 - 15; ; left -= 255 {
			if left < 255 {
				body = append(body, byte(left))
				break
			}
			body = append(body, 255)
		}
		body = append(body, block...)
	}
	binary.LittleEndian.PutUint32(head[24+4*n:], uint32(len(head)+len(body)))
	return append(head, body...)
}

func TestCISO(t *testing.T) {
	iso := make([]byte, 40*2048)
	rand.New(rand.NewSource(3)).Read(iso[:20*2048])
	copy(iso[16*2048:], "\x01CD001\x01")
	wantPrepared(t, testFile(t, "a.cso", cisoOf("CISO", iso)), iso)
	wantPrepared(t, testFile(t, "a.zso", cisoOf("ZISO", iso)), iso)
	// a PSP CSO stays as it is
	p := testFile(t, "b.cso", cisoOf("CISO", iso))
	plain, cleanup, err := prepareDisc(p, true)
	if err != nil || plain != p {
		t.Fatalf("keepCSO: %s %v", plain, err)
	}
	cleanup()
	got := make([]byte, 16)
	if err := lz4Block(got, []byte{0x17, 'a', 1, 0, 0x50, 'b', 'c', 'd', 'e'}); err == nil && string(got) != "aaaaaaaaaaaabcde" {
		t.Fatalf("lz4 overlap: %q", got)
	}
}

func pbpOf(track []byte) []byte {
	const psar = 0x100
	const block = 16 * 2352
	padded := append([]byte{}, track...)
	for len(padded)%block != 0 {
		padded = append(padded, 0)
	}
	f := make([]byte, psar+0x100000)
	copy(f, "\x00PBP")
	binary.LittleEndian.PutUint32(f[0x24:], psar)
	copy(f[psar:], "PSISOIMG0000")
	var body []byte
	for i := 0; i*block < len(padded); i++ {
		c := deflated(padded[i*block:][:block])
		e := f[psar+0x4000+32*i:]
		binary.LittleEndian.PutUint32(e, uint32(len(body)))
		binary.LittleEndian.PutUint16(e[4:], uint16(len(c)))
		body = append(body, c...)
	}
	return append(f, body...)
}

func TestPBP(t *testing.T) {
	track := testTrack()[:32*2352]
	data := pbpOf(track)
	wantPrepared(t, testFile(t, "EBOOT.PBP", data), track)
	copy(data[0x100+0x400:], "\x00PGD")
	_, _, err := prepareDisc(testFile(t, "psn.pbp", data), false)
	if err == nil || !strings.Contains(err.Error(), "encrypted") {
		t.Fatalf("encrypted PBP: %v", err)
	}
}

func TestCookedPS1Refused(t *testing.T) {
	iso := make([]byte, 40*2048)
	copy(iso[16*2048:], "\x01CD001\x01")
	_, err := OpenAndValidatePS1US(zipOf(t, map[string][]byte{"g.iso": iso}, zip.Deflate))
	if err == nil || !strings.Contains(err.Error(), "XA audio") {
		t.Fatalf("2048-byte PS1 image: %v", err)
	}
	copy(iso[16*2048+8:], "PSP GAME")
	_, err = OpenAndValidatePS1US(zipOf(t, map[string][]byte{"g.iso": iso}, zip.Deflate))
	if err == nil || !strings.Contains(err.Error(), "PSP field") {
		t.Fatalf("PSP image in the PS1 slot: %v", err)
	}
	removeDiscTemps()
}

// TestCHDFiles decodes whole CHD files made by chdman and compares the data
// with the SHA-1 stored in their headers:
// SOTN_CHD_VERIFY="a.chd|b.chd" go test -run CHDFiles -v
func TestCHDFiles(t *testing.T) {
	list := os.Getenv("SOTN_CHD_VERIFY")
	if list == "" {
		t.Skip("set SOTN_CHD_VERIFY to check real CHD files")
	}
	for _, path := range strings.Split(list, "|") {
		c, err := openCHD(path)
		if err != nil {
			t.Errorf("%s: %v", filepath.Base(path), err)
			continue
		}
		h := sha1.New()
		used := map[string]int{}
		left := c.logical
		for i := 0; left > 0 && err == nil; i++ {
			var b []byte
			if b, err = c.hunk(i); err != nil {
				break
			}
			if e := c.entries[i]; e.kind < 4 {
				used[c.codecs[e.kind]]++
			}
			n := min(left, int64(len(b)))
			h.Write(b[:n])
			left -= n
		}
		want, _ := c.at(64, 20)
		mode, frames, _, isCD, _ := c.cdTrack1()
		c.f.Close()
		switch {
		case err != nil:
			t.Errorf("%s: %v (codecs %v)", filepath.Base(path), err, c.codecs)
		case !bytes.Equal(h.Sum(nil), want):
			t.Errorf("%s: SHA-1 differs (codecs %v, used %v)", filepath.Base(path), c.codecs, used)
		default:
			t.Logf("OK %s: cd=%v track1=%s/%d, hunks per codec %v", filepath.Base(path), isCD, mode, frames, used)
		}
	}
}

// TestRealImages opens each image as the program does and compares the start of
// its data track with a reference Track 1 file:
// SOTN_RT="image|reference|image|reference" go test -run RealImages -v
func TestRealImages(t *testing.T) {
	list := os.Getenv("SOTN_RT")
	if list == "" {
		t.Skip("set SOTN_RT to check real images")
	}
	p := strings.Split(list, "|")
	for i := 0; i+1 < len(p); i += 2 {
		src, err := OpenDiscSource(p[i], false)
		if err != nil {
			t.Errorf("%s: %v", filepath.Base(p[i]), err)
			continue
		}
		ref, err := os.Open(p[i+1])
		if err != nil {
			t.Fatal(err)
		}
		st, _ := ref.Stat()
		a, b := sha1.New(), sha1.New()
		io.Copy(a, ref)
		n, _ := io.Copy(b, io.NewSectionReader(src, 0, st.Size()))
		if n != st.Size() || !bytes.Equal(a.Sum(nil), b.Sum(nil)) {
			t.Errorf("%s: data track differs (%d of %d bytes)", filepath.Base(p[i]), n, st.Size())
		} else {
			t.Logf("OK %s: %d bytes identical", filepath.Base(p[i]), n)
		}
		ref.Close()
		src.Close()
	}
}

// TestECMRealTrack packs a real raw track as ECM and unpacks it again:
// SOTN_ECM_MAKE="track.bin|out.ecm" go test -run ECMRealTrack -v
func TestECMRealTrack(t *testing.T) {
	spec := os.Getenv("SOTN_ECM_MAKE")
	if spec == "" {
		t.Skip("set SOTN_ECM_MAKE")
	}
	in, out, _ := strings.Cut(spec, "|")
	track, err := os.ReadFile(in)
	if err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(out, ecmOf(track), 0644); err != nil {
		t.Fatal(err)
	}
	wantPrepared(t, out, track)
}
