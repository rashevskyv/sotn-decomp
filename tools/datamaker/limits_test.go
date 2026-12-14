package main

// Hostile and damaged input: every case must end in an error, not in a crash, a
// huge allocation or a file outside the work folder.

import (
	"archive/zip"
	"bytes"
	"context"
	"encoding/base64"
	"encoding/binary"
	"fmt"
	"io"
	"os"
	"strings"
	"testing"

	"github.com/klauspost/compress/zstd"
)

// testCHD is an uncompressed CD CHD: one hunk of 8 frames, one data track.
func testCHD(hunk uint32, logical uint64, meta string) []byte {
	b := make([]byte, 2*8*chdFrame)
	copy(b, "MComprHD")
	be := binary.BigEndian
	be.PutUint32(b[8:], 124)
	be.PutUint32(b[12:], 5)
	be.PutUint64(b[32:], logical)
	be.PutUint64(b[40:], 124) // map: the data is hunk 1 of the file
	be.PutUint64(b[48:], 200) // metadata
	be.PutUint32(b[56:], hunk)
	be.PutUint32(b[124:], 1)
	copy(b[200:], "CHT2")
	be.PutUint32(b[204:], uint32(len(meta)))
	copy(b[216:], meta)
	for i := range 8 {
		b[8*chdFrame+i*chdFrame] = byte(i + 1)
	}
	return b
}

func TestCHDLimits(t *testing.T) {
	const good = "TRACK:1 TYPE:MODE2_RAW FRAMES:8"
	const hunk, logical = 8 * chdFrame, 8 * chdFrame
	plain, cleanup, err := prepareDisc(testFile(t, "a.chd", testCHD(hunk, logical, good)), false)
	if err != nil {
		t.Fatal(err)
	}
	if got, _ := os.ReadFile(plain); len(got) != 8*2352 || got[0] != 1 || got[7*2352] != 8 {
		t.Fatalf("small CHD: %d bytes", len(got))
	}
	cleanup()
	for name, b := range map[string][]byte{
		"tiny hunk":       testCHD(1, 8<<30, good),
		"too many hunks":  testCHD(2048, 8<<30+1, good),
		"hunk not frames": testCHD(4096, logical, good),
		"negative pregap": testCHD(hunk, logical, "TRACK:1 TYPE:MODE2_RAW FRAMES:8 PREGAP:-5 PGTYPE:VMODE2"),
		"too many frames": testCHD(hunk, logical, "TRACK:1 TYPE:MODE2_RAW FRAMES:2000000000"),
		"negative frames": testCHD(hunk, logical, "TRACK:1 TYPE:MODE2_RAW FRAMES:-1"),
	} {
		if _, _, err := prepareDisc(testFile(t, "a.chd", b), false); err == nil {
			t.Errorf("%s: accepted", name)
		}
	}
}

// chdman compresses as a stream: the window it declares is larger than a hunk.
func TestZstdHunkDecoder(t *testing.T) {
	var z bytes.Buffer
	w, _ := zstd.NewWriter(&z, zstd.WithWindowSize(8<<20))
	for range 4 {
		w.Write(bytes.Repeat([]byte("hunk"), 1024))
		w.Flush()
	}
	w.Close()
	d, err := zstdHunkDecoder()
	if err != nil {
		t.Fatal(err)
	}
	if out, err := d.DecodeAll(z.Bytes(), make([]byte, 0, 16384)); err != nil || len(out) != 16384 {
		t.Fatalf("hunk with a wide window: %d bytes, %v", len(out), err)
	}
	if _, err := d.DecodeAll(z.Bytes(), make([]byte, 0, 4096)); err == nil {
		t.Fatal("output larger than the hunk was accepted")
	}
}

func TestCueOutsideArchive(t *testing.T) {
	sheet := func(ref string) []byte {
		return []byte(fmt.Sprintf("FILE \"%s\" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n", ref))
	}
	outside := testFile(t, "outside.bin", testTrack())
	for _, ref := range []string{outside, "../../x.bin", `\\server\share\x.bin`, "//server/share/x.bin"} {
		p := zipOf(t, map[string][]byte{"g.cue": sheet(ref)}, zip.Deflate)
		if src, err := OpenDiscSource(p, false); err == nil {
			src.Close()
			t.Errorf("cue in an archive with %q: accepted", ref)
		}
	}
	// the user's own sheet may use a full path, never a network path
	src, err := OpenDiscSource(testFile(t, "own.cue", sheet(outside)), false)
	if err != nil {
		t.Fatalf("own cue with a full path: %v", err)
	}
	src.Close()
	if len(discTemps.closers) != 0 {
		t.Fatalf("%d closers left after Close", len(discTemps.closers))
	}
	if _, err := ParseCue(testFile(t, "unc.cue", sheet(`\\server\share\x.bin`))); err == nil || !strings.Contains(err.Error(), "network path") {
		t.Fatalf("UNC in a sheet: %v", err)
	}
}

func TestUnpackLimits(t *testing.T) {
	z := zipOf(t, map[string][]byte{"a.bin": testTrack(), "b.bin": testTrack()}, zip.Deflate)
	size, members := maxDiscBytes, maxMemberCount
	defer func() { maxDiscBytes, maxMemberCount, discCtx = size, members, context.Background() }()
	fails := func(want string) {
		t.Helper()
		if _, _, err := prepareDisc(z, false); err == nil || !strings.Contains(err.Error(), want) {
			t.Fatalf("want %q, got %v", want, err)
		}
		if len(discTemps.dirs) != 0 || len(discTemps.closers) != 0 {
			t.Fatalf("left over: %v, %d closers", discTemps.dirs, len(discTemps.closers))
		}
	}
	maxDiscBytes = 1000
	fails("larger than any disc")
	maxDiscBytes, maxMemberCount = size, 1
	fails("more than 1 disc files")
	maxMemberCount = members
	ctx, cancel := context.WithCancel(context.Background())
	cancel()
	discCtx = ctx
	fails("context canceled")
}

func TestLZMA2Dictionary(t *testing.T) {
	rs := []io.ReadCloser{io.NopCloser(bytes.NewReader(nil))}
	for _, p := range []byte{33, 40} { // 384 MB and 4 GB
		if _, err := sevenLZMA2([]byte{p}, 0, rs); err == nil || !strings.Contains(err.Error(), "dictionary") {
			t.Fatalf("LZMA2 property %d: %v", p, err)
		}
	}
}

// Small archives made by 7-Zip (-m0=lzma and the default LZMA2): they go
// through the decompressors that replace the ones of the 7z library.
func TestSevenZip(t *testing.T) {
	want := bytes.Repeat([]byte("sotn 7z fixture\n"), 2500)
	for name, b64 := range map[string]string{
		"lzma":  "N3q8ryccAARe707GWAAAAAAAAABGAAAAAAAAAHhE73gAOZvK75jpA8snwvpx5RAmQA773dfWDNAxjE3EdM2lYxTRTxabJUbC+tG6Dt7l3kgxykBRbTBjF9DL18s08GC0qfpvW7JnlHPAk0IEWeKgFwZ3iInrjAAAAQQGAAEJWAAHCwEAASMDAQEFXQDAAAAMwECcAAgKAWVbxAYAAAUBGQQAAAAAEQ0AYQAuAGIAaQBuAAAAFQYBACAAAAAAAA==",
		"lzma2": "N3q8ryccAATHGh1sXwAAAAAAAABGAAAAAAAAAFJXAYbgnD8AV10AOZvK75jpA8snwvpx5RAmQA773dfWDNAxjE3EdM2lYxTRTxabJUbC+tG6Dt7l3kgxykBRbTBjF9DL18s08GC0qfpvW7JnlHPAk0IEWeKgFwZ3iInrjAAAAAEEBgABCV8ABwsBAAEhIQEHDMBAnAAICgFlW8QGAAAFARkKAAAAAAAAAAAAABENAGEALgBiAGkAbgAAABUGAQAgAAAAAAA=",
	} {
		b, err := base64.StdEncoding.DecodeString(b64)
		if err != nil {
			t.Fatal(err)
		}
		t.Run(name, func(t *testing.T) { wantPrepared(t, testFile(t, "g.7z", b), want) })
	}
}
