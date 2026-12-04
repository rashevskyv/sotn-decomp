package main

import (
	"crypto/sha1"
	"encoding/hex"
	"errors"
	"os"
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

func TestValidatePSPDiscIDRejectsNonEU(t *testing.T) {
	iso := "/mnt/e/Emulators/RomHacking/Castlevania/Dracula X Chronicles/ISO/Castlevania The Dracula X Chronicles.iso"
	if _, err := os.Stat(iso); err != nil {
		t.Skip("PSP ISO not present")
	}
	id, err := ValidatePSPDiscID(iso)
	if id != "ULKS-46155" {
		t.Fatalf("got PSP disc ID %q, want ULKS-46155", id)
	}
	if !errors.Is(err, ErrPSPModifiedOrWrongRegion) {
		t.Fatalf("expected ErrPSPModifiedOrWrongRegion for ULKS-46155, got: %v", err)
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

func TestPSPVoicePathLookupIgnoresOffsetAndSkipsBadClips(t *testing.T) {
	iso := "/mnt/e/Emulators/RomHacking/Castlevania/Dracula X Chronicles/ISO/Castlevania The Dracula X Chronicles.iso"
	jpMan := "/mnt/d/git/dev/sotn-native/voice_manifests/manifest_voice_jp.json"
	if _, err := os.Stat(iso); err != nil {
		t.Skip("PSP ISO not present")
	}
	if _, err := os.Stat(jpMan); err != nil {
		t.Skip("voice manifest not present")
	}
	ffmpeg := FindHelperBinary("ffmpeg")
	if ffmpeg == "" {
		t.Skip("ffmpeg not installed")
	}

	clips, _, err := ParseVoiceManifest(jpMan)
	if err != nil {
		t.Fatal(err)
	}
	// Build a 3-clip synthetic manifest:
	// 1) valid clip with intentionally bogus offset (must still succeed via path lookup!)
	// 2) missing path (must skip as missing)
	// 3) real path with wrong sha256 (must skip as mismatch)
	tmp := t.TempDir()
	testMan := filepath.Join(tmp, "test_jp.json")
	c0 := clips[0]
	c1 := clips[1]
	c2 := clips[2]
	synth := `{
  "pack": "voice_jp",
  "clips": [
    {"ps1_us_id":"` + c0.PS1USID + `","source_file":"` + c0.SourceFile + `","offset":123,"size":` + "0" + `,"sha256":"` + c0.SHA256 + `","gain_db":0,"duration_ms":` + strconv.Itoa(c0.DurationMs) + `},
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
