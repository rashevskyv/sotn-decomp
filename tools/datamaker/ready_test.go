package main

import (
	"errors"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

func createSizedFile(t *testing.T, path string, size int64) {
	t.Helper()
	if err := os.MkdirAll(filepath.Dir(path), 0755); err != nil {
		t.Fatal(err)
	}
	f, err := os.Create(path)
	if err != nil {
		t.Fatal(err)
	}
	if err := f.Truncate(size); err != nil {
		f.Close()
		t.Fatal(err)
	}
	if err := f.Close(); err != nil {
		t.Fatal(err)
	}
}

func TestReadyMarkerContentKeys(t *testing.T) {
	dir := t.TempDir()
	dst := filepath.Join(dir, ReadyMarkerName)
	if err := os.WriteFile(dst, []byte("stale=1\n"), 0444); err != nil {
		t.Fatal(err)
	}

	made := time.Date(2026, 12, 15, 10, 30, 0, 0, time.FixedZone("UTC+2", 2*3600))
	err := WriteReadyMarker(dir, ReadyMarkerInfo{
		PortVersion: "0.8.266",
		Files:       296,
		Saturn:      true,
		Spanish:     false,
		PSPVoices:   true,
		HD:          []string{"en", "uk"},
		MapPictures: 380,
		Made:        made,
	})
	if err != nil {
		t.Fatalf("WriteReadyMarker failed: %v", err)
	}

	raw, err := os.ReadFile(dst)
	if err != nil {
		t.Fatal(err)
	}
	text := string(raw)
	if strings.Contains(text, "\r") {
		t.Fatalf("marker contains CR: %q", text)
	}
	kv := map[string]string{}
	for _, line := range strings.Split(strings.TrimSpace(text), "\n") {
		k, v, ok := strings.Cut(line, "=")
		if !ok {
			t.Fatalf("bad line %q", line)
		}
		kv[k] = v
	}
	want := map[string]string{
		"port_version": "0.8.266",
		"files":        "296",
		"saturn":       "1",
		"spanish":      "0",
		"psp_voices":   "1",
		"hd":           "en,uk",
		"map_pictures": "380",
		"made":         "2026-12-15T08:30:00Z",
	}
	for k, w := range want {
		if kv[k] != w {
			t.Errorf("key %q = %q, want %q", k, kv[k], w)
		}
	}
	if none := FormatReadyMarker(ReadyMarkerInfo{}); !strings.Contains(none, "\nhd=none\n") {
		t.Errorf("marker without HD packs: %q", none)
	}
	if left, _ := filepath.Glob(filepath.Join(dir, "*.dm_tmp")); len(left) > 0 {
		t.Fatalf("temp files left behind: %v", left)
	}
}

func TestRunBuildMarkerLifecycle(t *testing.T) {
	t.Run("switch success writes marker last and deletes old first", func(t *testing.T) {
		outBase := filepath.Join(t.TempDir(), "switch", "sotn-native")
		if err := os.MkdirAll(outBase, 0755); err != nil {
			t.Fatal(err)
		}
		markerPath := filepath.Join(outBase, ReadyMarkerName)
		if err := os.WriteFile(markerPath, []byte("old=1\n"), 0644); err != nil {
			t.Fatal(err)
		}

		var order []string
		err := runBuild(outBase, TargetSwitch, []func() error{
			func() error {
				if _, err := os.Stat(markerPath); !os.IsNotExist(err) {
					t.Fatalf("stale marker must be removed before step 1, stat err=%v", err)
				}
				order = append(order, "step1")
				createSizedFile(t, filepath.Join(outBase, "data", "DRA.BIN"), 10)
				createSizedFile(t, filepath.Join(outBase, "data", "BIN", "F_TITLE0.BIN"), 20)
				return nil
			},
			func() error {
				if _, err := os.Stat(markerPath); !os.IsNotExist(err) {
					t.Fatalf("marker must not exist during intermediate step, stat err=%v", err)
				}
				order = append(order, "step2")
				return nil
			},
		}, func() ReadyMarkerInfo {
			order = append(order, "marker")
			return ReadyMarkerInfo{
				PortVersion: "0.8.266",
				Files:       countFilesInDir(filepath.Join(outBase, "data")),
				Saturn:      true,
				PSPVoices:   true,
			}
		})
		if err != nil {
			t.Fatalf("runBuild failed: %v", err)
		}
		if strings.Join(order, ",") != "step1,step2,marker" {
			t.Fatalf("unexpected execution order: %v", order)
		}
		raw, err := os.ReadFile(markerPath)
		if err != nil {
			t.Fatalf("marker missing after success: %v", err)
		}
		if !strings.Contains(string(raw), "files=2\n") || !strings.Contains(string(raw), "saturn=1\n") || !strings.Contains(string(raw), "psp_voices=1\n") {
			t.Fatalf("unexpected marker contents:\n%s", raw)
		}
	})

	t.Run("switch failure leaves no marker", func(t *testing.T) {
		outBase := filepath.Join(t.TempDir(), "switch", "sotn-native")
		if err := os.MkdirAll(outBase, 0755); err != nil {
			t.Fatal(err)
		}
		markerPath := filepath.Join(outBase, ReadyMarkerName)
		if err := os.WriteFile(markerPath, []byte("old=1\n"), 0644); err != nil {
			t.Fatal(err)
		}

		ranStep3 := false
		sentinelErr := errors.New("injected step failure")
		err := runBuild(outBase, TargetSwitch, []func() error{
			func() error {
				if _, err := os.Stat(markerPath); !os.IsNotExist(err) {
					t.Fatalf("stale marker must be removed before step 1")
				}
				return nil
			},
			func() error {
				return sentinelErr
			},
			func() error {
				ranStep3 = true
				return nil
			},
		}, func() ReadyMarkerInfo {
			t.Fatal("markerFn must not run on failure")
			return ReadyMarkerInfo{}
		})
		if !errors.Is(err, sentinelErr) {
			t.Fatalf("got err=%v, want %v", err, sentinelErr)
		}
		if ranStep3 {
			t.Fatal("step 3 ran after failure")
		}
		if _, err := os.Stat(markerPath); !os.IsNotExist(err) {
			t.Fatalf("marker must be absent after failure, stat err=%v", err)
		}
	})

	t.Run("non-switch targets do not create marker", func(t *testing.T) {
		for _, mode := range []TargetMode{TargetWindows, TargetLinux} {
			outBase := t.TempDir()
			if err := runBuild(outBase, mode, []func() error{func() error { return nil }}, nil); err != nil {
				t.Fatal(err)
			}
			if _, err := os.Stat(filepath.Join(outBase, ReadyMarkerName)); !os.IsNotExist(err) {
				t.Fatalf("mode %v created marker unexpectedly", mode)
			}
		}
	})
}

func TestCheckSwitchFolderWarnings(t *testing.T) {
	t.Run("missing nro", func(t *testing.T) {
		dir := t.TempDir()
		warns := checkSwitchFolder(dir)
		if len(warns) != 1 || !strings.Contains(warns[0], "no .nro") {
			t.Fatalf("got warnings %v", warns)
		}
	})

	t.Run("both switch1 and switch2 nro", func(t *testing.T) {
		dir := t.TempDir()
		createSizedFile(t, filepath.Join(dir, "sotn-0.8.266-switch1.nro"), minNROSizeBytes)
		createSizedFile(t, filepath.Join(dir, "sotn-0.8.266-switch2.nro"), minNROSizeBytes)
		warns := checkSwitchFolder(dir)
		if len(warns) != 1 || !strings.Contains(warns[0], "both Switch 1 and Switch 2") {
			t.Fatalf("got warnings %v", warns)
		}
	})

	t.Run("nro smaller than 50 MB", func(t *testing.T) {
		dir := t.TempDir()
		createSizedFile(t, filepath.Join(dir, "sotn.nro"), 10<<20)
		warns := checkSwitchFolder(dir)
		if len(warns) != 1 || !strings.Contains(warns[0], "smaller than 50 MB") {
			t.Fatalf("got warnings %v", warns)
		}
	})

	t.Run("single valid nro produces no warnings", func(t *testing.T) {
		dir := t.TempDir()
		createSizedFile(t, filepath.Join(dir, "sotn-0.8.266-switch1.nro"), 55<<20)
		warns := checkSwitchFolder(dir)
		if len(warns) != 0 {
			t.Fatalf("expected no warnings, got %v", warns)
		}
	})

	t.Run("remote vs local size mismatch", func(t *testing.T) {
		w := checkRemoteNROSizeMismatch(
			[]nroFile{{Name: "sotn-0.8.266-switch1.nro", Size: 52 << 20}},
			[]nroFile{{Name: "sotn-0.8.266-switch1.nro", Size: 55 << 20}},
		)
		if len(w) != 1 || !strings.Contains(w[0], "differs from local") {
			t.Fatalf("expected mismatch warning, got %v", w)
		}

		// Same name, same size: no warning.
		w = checkRemoteNROSizeMismatch(
			[]nroFile{{Name: "sotn-0.8.266-switch1.nro", Size: 55 << 20}},
			[]nroFile{{Name: "sotn-0.8.266-switch1.nro", Size: 55 << 20}},
		)
		if len(w) != 0 {
			t.Fatalf("expected no warning on equal size, got %v", w)
		}

		// A different file name is never compared, even with a different size.
		w = checkRemoteNROSizeMismatch(
			[]nroFile{{Name: "sotn.nro", Size: 52 << 20}},
			[]nroFile{{Name: "sotn-0.8.266-switch1.nro", Size: 55 << 20}},
		)
		if len(w) != 0 {
			t.Fatalf("expected no warning for a different file name, got %v", w)
		}

		// Opposite variants do not falsely compare against each other.
		w = checkRemoteNROSizeMismatch(
			[]nroFile{{Name: "sotn-0.8.266-switch2.nro", Size: 56 << 20}},
			[]nroFile{{Name: "sotn-0.8.266-switch1.nro", Size: 55 << 20}},
		)
		if len(w) != 0 {
			t.Fatalf("expected no warning across switch1 vs switch2 variants, got %v", w)
		}
	})
}

func TestSwitchDoneText(t *testing.T) {
	for _, want := range []string{
		"data/",
		"/switch/sotn-native/",
		"FULL memory mode",
		"hold R",
		"not from the Album",
		"Switch 1: start",
		"Switch 2: use the Switch 2 NRO",
	} {
		if !strings.Contains(switchDoneInstructions, want) {
			t.Errorf("switchDoneInstructions missing %q: %s", want, switchDoneInstructions)
		}
	}

	s1 := strings.Join(startText["switch1"], " ")
	for _, want := range []string{"/switch/sotn-native/", "FULL memory mode", "hold R", "not from the Album"} {
		if !strings.Contains(s1, want) {
			t.Errorf("startText[switch1] missing %q: %s", want, s1)
		}
	}

	s2 := strings.Join(startText["switch2"], " ")
	if !strings.Contains(s2, "use the Switch 2 NRO") {
		t.Errorf("startText[switch2] missing Switch 2 NRO instruction: %s", s2)
	}
	if strings.Contains(strings.ToLower(s2), "memory mode") || strings.Contains(strings.ToLower(s2), "album") {
		t.Errorf("startText[switch2] should not claim Switch 2 launch mode: %s", s2)
	}
}
