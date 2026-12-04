package main

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestResolveOutputBase(t *testing.T) {
	cases := []struct {
		dir  string
		mode TargetMode
		want string
	}{
		{"/tmp/sd", TargetSwitch, filepath.Join("/tmp/sd", "switch", "sotn-native")},
		{"/tmp/sd/switch", TargetSwitch, filepath.Join("/tmp/sd", "switch", "sotn-native")},
		{"/tmp/sd/switch/sotn-native", TargetSwitch, filepath.Join("/tmp/sd", "switch", "sotn-native")},
		{"/tmp/win", TargetWindows, "/tmp/win"},
		{"/tmp/linux", TargetLinux, "/tmp/linux"},
	}
	for _, tc := range cases {
		got, err := ResolveOutputBase(tc.dir, tc.mode)
		if err != nil {
			t.Fatalf("ResolveOutputBase(%q) error: %v", tc.dir, err)
		}
		if got != tc.want {
			t.Fatalf("ResolveOutputBase(%q, %v) = %q, want %q", tc.dir, tc.mode, got, tc.want)
		}
	}
}

func TestParseCueAndMissingBin(t *testing.T) {
	dir := t.TempDir()
	cue := filepath.Join(dir, "test.cue")
	content := "\xef\xbb\xbfFILE \"Missing Disc (Track 1).bin\" BINARY\r\n  TRACK 01 MODE2/2352\r\n    INDEX 01 00:00:00\r\n"
	if err := os.WriteFile(cue, []byte(content), 0644); err != nil {
		t.Fatal(err)
	}
	tracks, err := ParseCue(cue)
	if err != nil {
		t.Fatalf("ParseCue failed: %v", err)
	}
	if len(tracks) != 1 || tracks[0].File != "Missing Disc (Track 1).bin" || tracks[0].Mode != "MODE2/2352" || !tracks[0].HasIndex01 || tracks[0].Index01LBA != 0 {
		t.Fatalf("unexpected tracks: %+v", tracks)
	}

	_, err = OpenAndValidatePS1US(cue)
	if err == nil || !strings.Contains(err.Error(), "missing .bin file") {
		t.Fatalf("expected missing .bin error, got: %v", err)
	}
}

func TestParseCueIndex01Pregap(t *testing.T) {
	dir := t.TempDir()
	cue := filepath.Join(dir, "pregap.cue")
	content := "FILE \"disc.bin\" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 00 00:00:00\n    INDEX 01 00:02:00\n"
	if err := os.WriteFile(cue, []byte(content), 0644); err != nil {
		t.Fatal(err)
	}
	tracks, err := ParseCue(cue)
	if err != nil {
		t.Fatal(err)
	}
	if tracks[0].Index01LBA != 150 {
		t.Fatalf("Index01LBA = %d, want 150", tracks[0].Index01LBA)
	}
}

func TestCleanISOEntryName(t *testing.T) {
	if got, err := cleanISOEntryName("XA_STR1.;1", false); err != nil || got != "XA_STR1" {
		t.Fatalf("got %q, %v", got, err)
	}
	if got, err := cleanISOEntryName("DRA.BIN;1", false); err != nil || got != "DRA.BIN" {
		t.Fatalf("got %q, %v", got, err)
	}
	for _, bad := range []string{"../evil;1", "a/b;1", "..", ".", "CON", "CONIN$", "conout$.bin", "nul.txt", "COM0", "COM1", "LPT0.DAT", "LPT9.BIN", "TRAILING ;1"} {
		if _, err := cleanISOEntryName(bad, false); err == nil {
			t.Fatalf("expected error for %q", bad)
		}
	}
	if _, err := cleanISOEntryName("BADDIR.", true); err == nil {
		t.Fatal("expected error for trailing dot on directory")
	}
}

func TestProtectedFilesAndByteComparePS1US(t *testing.T) {
	cue := os.Getenv("SOTN_PS1_CUE")
	if cue == "" {
		t.Skip("SOTN_PS1_CUE not set")
	}
	home, err := os.UserHomeDir()
	if err != nil {
		t.Fatal(err)
	}
	refDir := filepath.Join(home, "sotn", "sotn-decomp", "disks", "us")
	if _, err := os.Stat(refDir); err != nil {
		t.Skip("reference disks/us not present")
	}

	outRoot := t.TempDir()
	sdBase := filepath.Join(outRoot, "switch", "sotn-native")
	for _, sub := range []string{"bu00", "bu10", "music", "voice/jp"} {
		if err := os.MkdirAll(filepath.Join(sdBase, sub), 0755); err != nil {
			t.Fatal(err)
		}
	}
	protected := map[string]string{
		filepath.Join(sdBase, "sotn.ini"):               "custom=1\n",
		filepath.Join(sdBase, "bu00", "save.bin"):       "save0",
		filepath.Join(sdBase, "bu10", "save.bin"):       "save1",
		filepath.Join(sdBase, "music", "track.ogg"):     "music",
		filepath.Join(sdBase, "voice", "jp", "358.pcm"): "voice",
	}
	for p, c := range protected {
		if err := os.WriteFile(p, []byte(c), 0644); err != nil {
			t.Fatal(err)
		}
	}

	info, err := OpenAndValidatePS1US(cue)
	if err != nil {
		t.Fatalf("OpenAndValidatePS1US: %v", err)
	}
	defer info.Image.Close()

	report, err := ExtractPS1US(info, outRoot, TargetSwitch, nil)
	if err != nil {
		t.Fatalf("ExtractPS1US: %v", err)
	}
	if report.FilesCount != 296 {
		t.Fatalf("FilesCount = %d, want 296", report.FilesCount)
	}
	if !report.CueWritten || report.CueExisted {
		t.Fatalf("unexpected cue flags: %+v", report)
	}

	cueBytes, err := os.ReadFile(filepath.Join(sdBase, "sotn-xa.cue"))
	if err != nil {
		t.Fatal(err)
	}
	if string(cueBytes) != XACueContent {
		t.Fatalf("sotn-xa.cue mismatch: %q", string(cueBytes))
	}

	// Verify protected files untouched.
	for p, want := range protected {
		got, err := os.ReadFile(p)
		if err != nil || string(got) != want {
			t.Fatalf("protected file %s altered: got %q, err=%v", p, string(got), err)
		}
	}

	// Verify re-run keeps custom sotn-xa.cue.
	customCue := "FILE \"custom.bin\" BINARY\n"
	if err := os.WriteFile(filepath.Join(sdBase, "sotn-xa.cue"), []byte(customCue), 0644); err != nil {
		t.Fatal(err)
	}
	report2, err := ExtractPS1US(info, outRoot, TargetSwitch, nil)
	if err != nil {
		t.Fatal(err)
	}
	if !report2.CueExisted || report2.CueWritten {
		t.Fatalf("expected CueExisted=true on second run: %+v", report2)
	}
	gotCue2, _ := os.ReadFile(filepath.Join(sdBase, "sotn-xa.cue"))
	if string(gotCue2) != customCue {
		t.Fatalf("custom sotn-xa.cue was overwritten!")
	}

	// Byte-compare all 296 files against disks/us.
	var refFiles []string
	err = filepath.Walk(refDir, func(p string, fi os.FileInfo, walkErr error) error {
		if walkErr != nil || fi.IsDir() {
			return walkErr
		}
		rel, _ := filepath.Rel(refDir, p)
		refFiles = append(refFiles, rel)
		return nil
	})
	if err != nil {
		t.Fatal(err)
	}
	if len(refFiles) != 296 {
		t.Fatalf("ref count = %d, want 296", len(refFiles))
	}
	for _, rel := range refFiles {
		b1, err := os.ReadFile(filepath.Join(refDir, rel))
		if err != nil {
			t.Fatal(err)
		}
		b2, err := os.ReadFile(filepath.Join(report.DataDir, rel))
		if err != nil {
			t.Fatalf("missing extracted file %s: %v", rel, err)
		}
		if len(b1) != len(b2) {
			t.Fatalf("size mismatch for %s: got %d, want %d", rel, len(b2), len(b1))
		}
		for i := range b1 {
			if b1[i] != b2[i] {
				t.Fatalf("byte mismatch in %s at offset %d", rel, i)
			}
		}
	}
}

func TestParseCueUnquotedSpaces(t *testing.T) {
	dir := t.TempDir()
	cue := filepath.Join(dir, "spaces.cue")
	content := "FILE My Game (USA) Track 1.bin BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n"
	if err := os.WriteFile(cue, []byte(content), 0644); err != nil {
		t.Fatal(err)
	}
	tracks, err := ParseCue(cue)
	if err != nil {
		t.Fatalf("ParseCue failed: %v", err)
	}
	if len(tracks) != 1 || tracks[0].File != "My Game (USA) Track 1.bin" {
		t.Fatalf("got tracks %+v", tracks)
	}
}

func TestReject2048BytePS1ISO(t *testing.T) {
	iso := filepath.Join(t.TempDir(), "cooked.iso")
	buf := make([]byte, 18*2048)
	copy(buf[16*2048+1:16*2048+6], "CD001")
	if err := os.WriteFile(iso, buf, 0644); err != nil {
		t.Fatal(err)
	}
	_, err := OpenAndValidatePS1US(iso)
	if err == nil || !strings.Contains(err.Error(), "2048-byte") {
		t.Fatalf("expected 2048-byte cooked sector error, got: %v", err)
	}
}
