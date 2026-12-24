package main

import (
	"bytes"
	"compress/flate"
	"crypto/sha1"
	"encoding/binary"
	"encoding/hex"
	"os"
	"os/exec"
	"path/filepath"
	"strconv"
	"testing"
)

func TestPSPRequiredHashesMatchDisksPSPEU(t *testing.T) {
	home, err := os.UserHomeDir()
	if err != nil {
		t.Fatal(err)
	}
	pspDir := filepath.Join(home, "sotn", "sotn-decomp", "disks", "pspeu")
	if _, err := os.Stat(pspDir); err != nil {
		t.Skip("disks/pspeu not present")
	}
	for rel, want := range pspRequiredHashes {
		data, err := os.ReadFile(filepath.Join(pspDir, filepath.FromSlash(rel)))
		if err != nil {
			t.Fatalf("missing %s: %v", rel, err)
		}
		sum := sha1.Sum(data)
		got := hex.EncodeToString(sum[:])
		if got != want {
			t.Fatalf("SHA-1 mismatch for %s: got %s, want %s", rel, got, want)
		}
	}
}

func TestOpenPSPDiscRegionCheck(t *testing.T) {
	iso := os.Getenv("SOTN_PSP_ISO")
	if iso == "" {
		t.Skip("SOTN_PSP_ISO not set")
	}
	info, err := OpenPSPDisc(iso)
	if err != nil {
		t.Fatal(err)
	}
	defer info.Close()
	if info.DiscID == "" {
		t.Fatal("expected non-empty DiscID")
	}
	if info.DiscID != ExpectedPSPID && info.EUAssetsMatch {
		t.Fatalf("unexpected EUAssetsMatch=true for %s", info.DiscID)
	}
}

func TestResolveVoiceManifests(t *testing.T) {
	tmp := t.TempDir()
	exeDir := filepath.Join(tmp, "bin")
	vmDir := filepath.Join(exeDir, "voice_manifests")
	if err := os.MkdirAll(vmDir, 0o755); err != nil {
		t.Fatal(err)
	}
	jpF := filepath.Join(vmDir, ManifestVoiceJP)
	pspF := filepath.Join(vmDir, ManifestVoicePSPEN)
	if err := os.WriteFile(jpF, []byte(`{"pack":"voice_jp","clips":[]}`), 0o644); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(pspF, []byte(`{"pack":"voice_pspen","clips":[]}`), 0o644); err != nil {
		t.Fatal(err)
	}

	gotJP, gotPSP, auto := ResolveVoiceManifests(exeDir, "", "", "")
	if !auto || gotJP != jpF || gotPSP != pspF {
		t.Fatalf("auto-detect failed: auto=%v jp=%q psp=%q", auto, gotJP, gotPSP)
	}

	gotJP, gotPSP, auto = ResolveVoiceManifests(tmp, jpF, "", "")
	if auto || gotJP != jpF || gotPSP != pspF {
		t.Fatalf("file+sibling failed: auto=%v jp=%q psp=%q", auto, gotJP, gotPSP)
	}

	gotJP, gotPSP, _ = ResolveVoiceManifests(tmp, "", jpF, "")
	if gotJP != jpF || gotPSP != "" {
		t.Fatalf("explicit jp-only failed: jp=%q psp=%q", gotJP, gotPSP)
	}
}

func TestBuiltInVoiceLists(t *testing.T) {
	for set, want := range map[string]int{"jp": 183, "psp": 179} {
		clips, err := loadVoiceList(set, "")
		if err != nil {
			t.Fatal(err)
		}
		if len(clips) != want {
			t.Errorf("%s: %d clips, want %d", set, len(clips), want)
		}
		for _, c := range clips {
			if len(c.SHA256) != 64 || c.SourceFile == "" || c.Size == 0 || c.DurationMs == 0 {
				t.Errorf("%s/%s: a field is missing", set, c.IDHex)
			}
		}
	}
}

func TestPSPVoicePathLookupIgnoresOffsetAndSkipsBadClips(t *testing.T) {
	iso := os.Getenv("SOTN_PSP_ISO")
	manDir := os.Getenv("SOTN_VOICE_MANIFESTS")
	if iso == "" || manDir == "" {
		t.Skip("SOTN_PSP_ISO and SOTN_VOICE_MANIFESTS not set")
	}
	jpMan := filepath.Join(manDir, ManifestVoiceJP)
	if _, err := os.Stat(jpMan); err != nil {
		t.Skip("manifest_voice_jp.json not found in SOTN_VOICE_MANIFESTS")
	}
	ffmpeg, err := exec.LookPath("ffmpeg")
	if err != nil {
		t.Skip("ffmpeg not installed in PATH")
	}

	clips, _, err := ParseVoiceManifest(jpMan)
	if err != nil {
		t.Fatal(err)
	}
	tmp := t.TempDir()
	testMan := filepath.Join(tmp, "test_jp.json")
	c0, c1, c2 := clips[0], clips[1], clips[2]
	synth := `{
  "pack": "voice_jp",
  "clips": [
    {"ps1_us_id":"` + c0.PS1USID + `","source_file":"` + c0.SourceFile + `","offset":123,"size":0,"sha256":"` + c0.SHA256 + `","gain_db":0,"duration_ms":` + strconv.Itoa(c0.DurationMs) + `},
    {"ps1_us_id":"` + c1.PS1USID + `","source_file":"PSP_GAME/USRDIR/nonexistent_clip.at3","offset":0,"size":10,"sha256":"0000000000000000000000000000000000000000000000000000000000000000","gain_db":0,"duration_ms":1000},
    {"ps1_us_id":"` + c2.PS1USID + `","source_file":"` + c2.SourceFile + `","offset":0,"size":10,"sha256":"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff","gain_db":0,"duration_ms":1000}
  ]
}`
	if err := os.WriteFile(testMan, []byte(synth), 0o644); err != nil {
		t.Fatal(err)
	}

	info, err := OpenPSPDisc(iso)
	if err != nil {
		t.Fatal(err)
	}
	defer info.Close()

	outBase := filepath.Join(tmp, "out")
	rep, err := ExtractPSPVoices(info, outBase, testMan, "", ffmpeg, nil, nil)
	if err != nil {
		t.Fatal(err)
	}
	if len(rep.Sets) != 1 {
		t.Fatalf("expected 1 set, got %d", len(rep.Sets))
	}
	s := rep.Sets[0]
	if s.Extracted != 1 || s.SkippedMissing != 1 || s.SkippedMismatch != 1 || s.SkippedError != 0 {
		t.Fatalf("unexpected voice stats: %+v", s)
	}
	if _, err := os.Stat(filepath.Join(outBase, "voice", "jp", c0.IDHex+".pcm")); err != nil {
		t.Fatalf("expected extracted pcm for %s: %v", c0.IDHex, err)
	}
}

func buildSynthCSO(version, align uint8, corruptInvertedIdx bool) []byte {
	const sectors = 3
	sec0 := make([]byte, 2048)
	copy(sec0, "COMPRESSED_SECTOR_0")
	sec1 := make([]byte, 2048)
	copy(sec1, "UNCOMPRESSED_SECTOR_1")
	sec2 := make([]byte, 2048)
	copy(sec2, "COMPRESSED_SECTOR_2")

	deflate := func(in []byte) []byte {
		var b bytes.Buffer
		w, _ := flate.NewWriter(&b, flate.DefaultCompression)
		w.Write(in)
		w.Close()
		return b.Bytes()
	}
	c0 := deflate(sec0)
	c1 := sec1 // uncompressed
	c2 := deflate(sec2)

	var out bytes.Buffer
	head := make([]byte, 24)
	copy(head[:4], "CISO")
	binary.LittleEndian.PutUint32(head[4:8], 24)
	binary.LittleEndian.PutUint64(head[8:16], sectors*2048)
	binary.LittleEndian.PutUint32(head[16:20], 2048)
	head[20] = version
	head[21] = align
	out.Write(head)

	dataStart := 24 + (sectors+1)*4
	alignSz := 1 << align
	padToAlign := func(n int) int {
		rem := n % alignSz
		if rem == 0 {
			return n
		}
		return n + (alignSz - rem)
	}

	off0 := padToAlign(dataStart)
	off1 := padToAlign(off0 + len(c0))
	off2 := padToAlign(off1 + len(c1))
	off3 := padToAlign(off2 + len(c2))

	idx := make([]uint32, sectors+1)
	idx[0] = uint32(off0 >> align)
	idx[1] = uint32(off1>>align) | 0x80000000 // sector 1 uncompressed
	idx[2] = uint32(off2 >> align)
	idx[3] = uint32(off3 >> align)
	if corruptInvertedIdx {
		idx[0] = uint32((off1 >> align) + 2)
	}

	for _, v := range idx {
		var b [4]byte
		binary.LittleEndian.PutUint32(b[:], v)
		out.Write(b[:])
	}
	writeAt := func(off int, p []byte) {
		for out.Len() < off {
			out.WriteByte(0)
		}
		out.Write(p)
	}
	writeAt(off0, c0)
	writeAt(off1, c1)
	writeAt(off2, c2)
	writeAt(off3, nil)
	return out.Bytes()
}

func TestCSOReaderAndValidation(t *testing.T) {
	tmp := t.TempDir()
	validPath := filepath.Join(tmp, "valid.cso")
	if err := os.WriteFile(validPath, buildSynthCSO(1, 0, false), 0o644); err != nil {
		t.Fatal(err)
	}
	r, err := openPSPDisc(validPath)
	if err != nil {
		t.Fatalf("openPSPDisc valid cso: %v", err)
	}
	defer r.Close()
	s0, err := r.readSector(0)
	if err != nil || !bytes.HasPrefix(s0, []byte("COMPRESSED_SECTOR_0")) {
		t.Fatalf("sector 0 mismatch: %v", err)
	}
	s1, err := r.readSector(1)
	if err != nil || !bytes.HasPrefix(s1, []byte("UNCOMPRESSED_SECTOR_1")) {
		t.Fatalf("sector 1 mismatch: %v", err)
	}

	badVerPath := filepath.Join(tmp, "v2.cso")
	if err := os.WriteFile(badVerPath, buildSynthCSO(2, 0, false), 0o644); err != nil {
		t.Fatal(err)
	}
	if _, err := openPSPDisc(badVerPath); err == nil {
		t.Fatal("expected error for CSO v2")
	}

	badAlignPath := filepath.Join(tmp, "align.cso")
	if err := os.WriteFile(badAlignPath, buildSynthCSO(1, 20, false), 0o644); err != nil {
		t.Fatal(err)
	}
	if _, err := openPSPDisc(badAlignPath); err == nil {
		t.Fatal("expected error for align > 16")
	}

	invPath := filepath.Join(tmp, "inv.cso")
	if err := os.WriteFile(invPath, buildSynthCSO(1, 0, true), 0o644); err != nil {
		t.Fatal(err)
	}
	ir, err := openPSPDisc(invPath)
	if err != nil {
		t.Fatalf("open inv.cso: %v", err)
	}
	defer ir.Close()
	if _, err := ir.readSector(0); err == nil {
		t.Fatal("expected error for corrupt CSO index b < a")
	}
}

func TestPSPReadBytesCapsBufferSize(t *testing.T) {
	tmp := t.TempDir()
	validPath := filepath.Join(tmp, "valid.cso")
	if err := os.WriteFile(validPath, buildSynthCSO(1, 0, false), 0o644); err != nil {
		t.Fatal(err)
	}
	r, err := openPSPDisc(validPath)
	if err != nil {
		t.Fatalf("openPSPDisc: %v", err)
	}
	defer r.Close()

	if _, err := r.readBytes(0, maxISOReadBytes+1); err == nil {
		t.Fatal("expected error for read over 1 GiB cap")
	}
	if _, err := r.readBytes(0, 64*1024); err == nil {
		t.Fatal("expected error for read exceeding image size")
	}
}
