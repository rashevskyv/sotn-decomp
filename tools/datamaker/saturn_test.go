package main

import (
	"bytes"
	"crypto/sha1"
	"encoding/hex"
	"errors"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"testing"
)

func TestBuildHorseBinMatchesReference(t *testing.T) {
	home, err := os.UserHomeDir()
	if err != nil {
		t.Fatal(err)
	}
	satDisc := filepath.Join(home, "sotn", "sotn-decomp", "disks", "saturn")
	refHorse := filepath.Join(home, "sotn", "sotn-decomp", "build", "switch2", "data", "SATURN", "HORSE.BIN")
	if _, err := os.Stat(refHorse); err != nil {
		t.Skip("reference HORSE.BIN not present")
	}

	out := filepath.Join(t.TempDir(), "HORSE.BIN")
	err = BuildHorseBin(
		filepath.Join(satDisc, "STAGE_0X.PRG"),
		filepath.Join(satDisc, "STAGE_0X.CHR"),
		filepath.Join(satDisc, "0.BIN"),
		out,
	)
	if err != nil {
		t.Fatalf("BuildHorseBin: %v", err)
	}
	got, err := os.ReadFile(out)
	if err != nil {
		t.Fatal(err)
	}
	want, err := os.ReadFile(refHorse)
	if err != nil {
		t.Fatal(err)
	}
	if !bytes.Equal(got, want) {
		t.Fatalf("HORSE.BIN differs from reference (got %d bytes, want %d bytes)", len(got), len(want))
	}
}

func TestConvertHorseAudioMatchesReference(t *testing.T) {
	home, err := os.UserHomeDir()
	if err != nil {
		t.Fatal(err)
	}
	satDisc := filepath.Join(home, "sotn", "sotn-decomp", "disks", "saturn")
	refDir := filepath.Join(home, "sotn", "sotn-decomp", "build", "switch2", "data", "SATURN", "sfx")
	if _, err := os.Stat(filepath.Join(refDir, "5DB.wav")); err != nil {
		t.Skip("reference Saturn horse WAVs not present")
	}

	game, err := os.ReadFile(filepath.Join(satDisc, "0.BIN"))
	if err != nil {
		t.Fatal(err)
	}
	outData := filepath.Join(t.TempDir(), "data")
	if err := convertHorseAudio(satDisc, outData, game, nil); err != nil {
		t.Fatalf("convertHorseAudio: %v", err)
	}
	for _, name := range []string{"5DB.wav", "5DC.wav"} {
		got, err := os.ReadFile(filepath.Join(outData, "SATURN", "sfx", name))
		if err != nil {
			t.Fatal(err)
		}
		want, err := os.ReadFile(filepath.Join(refDir, name))
		if err != nil {
			t.Fatal(err)
		}
		if !bytes.Equal(got, want) {
			t.Fatalf("%s differs from reference (got %d, want %d)", name, len(got), len(want))
		}
	}
}

func TestExtractPS1StitchAssetsAndStitchMatchesReference(t *testing.T) {
	home, err := os.UserHomeDir()
	if err != nil {
		t.Fatal(err)
	}
	usDisc := filepath.Join(home, "sotn", "sotn-decomp", "disks", "us")
	satDisc := filepath.Join(home, "sotn", "sotn-decomp", "disks", "saturn")
	refStitches := filepath.Join(home, "sotn", "sotn-decomp", "build", "switch2", "saturn_stitches", "disks", "us", "ST")
	saturnAssets := filepath.Join(home, "sotn", "sotn-decomp", "build", "switch2", "saturn_assets", "release", "saturn-assets")
	if _, err := os.Stat(saturnAssets); err != nil {
		t.Skip("pre-built saturn-assets binary not present")
	}
	if _, err := os.Stat(refStitches); err != nil {
		t.Skip("reference saturn_stitches not present")
	}

	tmp := t.TempDir()
	specs := []struct {
		stage, upper, cmd, prg, mapFile string
		ranges                          []struct {
			start, end int
			kind, name string
		}
	}{
		{"no0", "NO0", "stitch-no0", "STAGE_03.PRG", "STAGE_03.MAP", []struct {
			start, end int
			kind, name string
		}{{0x150, 0x5b8, "layers", "layers"}, {0x778, 0x27e0, "layout", "entity_layouts"}, {0x27e0, 0x291c, "rooms", "rooms"}}},
		{"no4", "NO4", "stitch-no4", "STAGE_09.PRG", "STAGE_9B.MAP", []struct {
			start, end int
			kind, name string
		}{{0x128, 0x668, "layers", "layers"}, {0x864, 0x30f0, "layout", "entity_layouts"}, {0x30f0, 0x3244, "rooms", "rooms"}}},
		{"np3", "NP3", "stitch-np3", "STAGE_01.PRG", "STAGE_01.MAP", []struct {
			start, end int
			kind, name string
		}{{0x1d0, 0x558, "layers", "layers"}, {0x728, 0x8d0, "layout", "us/entity_layouts"}, {0x3a7c, 0x3b68, "rooms", "rooms"}}},
		{"rno0", "RNO0", "stitch-rno0", "RSTAGE03.PRG", "RSTAGE03.MAP", []struct {
			start, end int
			kind, name string
		}{{0x134, 0x59c, "layers", "layers"}, {0x754, 0x8f8, "layout", "entity_layouts"}, {0x343c, 0x3578, "rooms", "rooms"}}},
		{"rno3", "RNO3", "stitch-rno3", "RSTAGE01.PRG", "RSTAGE01.MAP", []struct {
			start, end int
			kind, name string
		}{{0xec, 0x4cc, "layers", "us/layers"}, {0x5ec, 0x794, "layout", "entity_layouts"}, {0x2b20, 0x2c24, "rooms", "us/rooms"}}},
		{"rno4", "RNO4", "stitch-rno4", "RSTAGE09.PRG", "RSTAGE9B.MAP", []struct {
			start, end int
			kind, name string
		}{{0x124, 0x664, "layers", "layers"}, {0x7b8, 0x960, "layout", "entity_layouts"}, {0x2c00, 0x2d58, "rooms", "rooms"}}},
	}

	for _, st := range specs {
		assetDir := filepath.Join(tmp, "assets", st.stage)
		if err := extractPS1StitchAssets(filepath.Join(usDisc, "ST", st.upper, st.upper+".BIN"), assetDir, st.stage, st.ranges); err != nil {
			t.Fatalf("%s extractPS1StitchAssets: %v", st.stage, err)
		}
		stamp := filepath.Join(tmp, "stitches", st.stage+".stamp")
		_ = os.MkdirAll(filepath.Dir(stamp), 0755)
		cmd := exec.Command(saturnAssets,
			"map", st.cmd,
			filepath.Join(satDisc, st.prg),
			filepath.Join(satDisc, st.mapFile),
			assetDir,
			filepath.Join(usDisc, "ST", st.upper, "F_"+st.upper+".BIN"),
			stamp,
		)
		if out, err := cmd.CombinedOutput(); err != nil {
			t.Fatalf("%s %s: %v\n%s", st.stage, st.cmd, err, string(out))
		}
		got, err := os.ReadFile(filepath.Join(tmp, "stitches", "disks", "us", "ST", st.upper, "F_"+st.upper+".BIN"))
		if err != nil {
			t.Fatal(err)
		}
		want, err := os.ReadFile(filepath.Join(refStitches, st.upper, "F_"+st.upper+".BIN"))
		if err != nil {
			t.Fatal(err)
		}
		if !bytes.Equal(got, want) {
			t.Fatalf("stitched F_%s.BIN differs from reference", st.upper)
		}
	}
}

func TestSaturnHashTableMatchesDisksSaturn(t *testing.T) {
	home, err := os.UserHomeDir()
	if err != nil {
		t.Fatal(err)
	}
	satDisc := filepath.Join(home, "sotn", "sotn-decomp", "disks", "saturn")
	if _, err := os.Stat(satDisc); err != nil {
		t.Skip("disks/saturn not present")
	}
	for rel, want := range saturnRequiredHashes {
		data, err := os.ReadFile(filepath.Join(satDisc, filepath.FromSlash(rel)))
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

func TestValidateCleanAndRejectPatchedSaturnImages(t *testing.T) {
	cleanCue := os.Getenv("SOTN_SATURN_CUE")
	patchedCue := os.Getenv("SOTN_SATURN_PATCHED_CUE")
	if cleanCue == "" && patchedCue == "" {
		t.Skip("SOTN_SATURN_CUE and SOTN_SATURN_PATCHED_CUE not set")
	}
	if cleanCue != "" {
		info, err := OpenAndValidateSaturnJP(cleanCue)
		if err != nil {
			t.Fatalf("clean Saturn cue should pass, got: %v", err)
		}
		info.Source.Close()
	}
	if patchedCue != "" {
		_, err := OpenAndValidateSaturnJP(patchedCue)
		if !errors.Is(err, ErrSaturnModified) {
			t.Fatalf("expected ErrSaturnModified for patched image, got: %v", err)
		}
	}
}

func TestExistingSaturnDirsAndHelperLookup(t *testing.T) {
	tmp := t.TempDir()
	if got := ExistingSaturnDirs(tmp); len(got) != 0 {
		t.Fatalf("expected no Saturn dirs, got %v", got)
	}
	for _, rel := range []string{"SATURN", "ST/STAGE15", "ST/STAGEWARP"} {
		if err := os.MkdirAll(filepath.Join(tmp, rel), 0o755); err != nil {
			t.Fatal(err)
		}
	}
	got := ExistingSaturnDirs(tmp)
	if len(got) != 3 {
		t.Fatalf("expected 3 Saturn dirs, got %v", got)
	}
	if p := FindHelperBinary("sh"); p != "" {
		t.Fatalf("FindHelperBinary must not search PATH/CWD, got %q", p)
	}
}

func TestBuildSaturnAudioMatchesReference(t *testing.T) {
	home, err := os.UserHomeDir()
	if err != nil {
		t.Fatal(err)
	}
	satDisc := filepath.Join(home, "sotn", "sotn-decomp", "disks", "saturn")
	refData := filepath.Join(home, "sotn", "sotn-decomp", "build", "switch2", "data")
	assetsBin := filepath.Join(home, "sotn", "sotn-decomp", "build", "switch2", "saturn_assets", "release", "saturn-assets")
	sfxBin := filepath.Join(home, "sotn", "sotn-decomp", "build", "switch2", "saturn-sound-player", "saturn-sfx")
	if _, err := os.Stat(assetsBin); err != nil {
		t.Skip("pre-built saturn-assets not present")
	}
	if _, err := os.Stat(sfxBin); err != nil {
		t.Skip("pre-built saturn-sfx not present")
	}
	if _, err := os.Stat(filepath.Join(refData, "ST", "STAGE15", "sfx")); err != nil {
		t.Skip("reference Saturn audio not present")
	}

	outData := filepath.Join(t.TempDir(), "data")
	tmpDir := t.TempDir()
	if err := BuildSaturnAudio(satDisc, outData, assetsBin, sfxBin, tmpDir, nil); err != nil {
		t.Fatalf("BuildSaturnAudio: %v", err)
	}

	hall := filepath.Join(outData, "SATURN", "music_hall")
	entries, err := os.ReadDir(hall)
	if err != nil || len(entries) != 43 {
		t.Fatalf("Music Hall: want 43 WAVs, got %d: %v", len(entries), err)
	}
	for number := 1; number <= 43; number++ {
		file, err := os.Stat(filepath.Join(hall, fmt.Sprintf("%d.wav", number)))
		if err != nil || file.Size() <= 44 {
			t.Fatalf("Music Hall track %d is missing or empty: %v", number, err)
		}
	}

	checkDirs := []string{
		filepath.Join("SATURN", "sfx"),
		filepath.Join("SATURN", "music"),
		filepath.Join("ST", "STAGE15", "sfx"),
		filepath.Join("ST", "STAGE16", "sfx"),
	}
	for _, relDir := range checkDirs {
		entries, err := os.ReadDir(filepath.Join(refData, relDir))
		if err != nil {
			t.Fatal(err)
		}
		for _, e := range entries {
			if e.IsDir() {
				continue
			}
			relFile := filepath.Join(relDir, e.Name())
			want, err := os.ReadFile(filepath.Join(refData, relFile))
			if err != nil {
				t.Fatal(err)
			}
			got, err := os.ReadFile(filepath.Join(outData, relFile))
			if err != nil {
				t.Fatalf("missing generated %s: %v", relFile, err)
			}
			if !bytes.Equal(got, want) {
				t.Fatalf("%s differs from reference (got %d, want %d)", relFile, len(got), len(want))
			}
		}
	}
	for _, relFile := range []string{
		filepath.Join("ST", "STAGE15", "music", "535.wav"),
		filepath.Join("ST", "STAGE15", "music", "loops.txt"),
	} {
		want, err := os.ReadFile(filepath.Join(refData, relFile))
		if err != nil {
			t.Fatal(err)
		}
		got, err := os.ReadFile(filepath.Join(outData, relFile))
		if err != nil {
			t.Fatalf("missing generated %s: %v", relFile, err)
		}
		if !bytes.Equal(got, want) {
			t.Fatalf("%s differs from reference", relFile)
		}
	}
}

func TestSaturnReadISOBytesCapsBufferSize(t *testing.T) {
	src := &DiscSource{
		FileSize:   32 * 2048,
		SectorSize: 2048,
		DataOffset: 0,
		BaseOffset: 0,
	}
	if _, err := readSaturnISOBytes(src, 0, maxISOReadBytes+1); err == nil {
		t.Fatal("expected error for read over 1 GiB cap")
	}
	if _, err := readSaturnISOBytes(src, 0, 64*2048); err == nil {
		t.Fatal("expected error for read exceeding image size")
	}
}
