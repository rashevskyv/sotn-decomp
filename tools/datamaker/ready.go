package main

import (
	"errors"
	"fmt"
	"io/fs"
	"os"
	"path/filepath"
	"sort"
	"strings"
	"time"
)

// ReadyMarkerName is written at the very end of a successful Switch build.
const ReadyMarkerName = "datamaker.ok"

const minNROSizeBytes int64 = 50 << 20

const switchDoneInstructions = "Copy data/ and the NRO to /switch/sotn-native/. Start the Homebrew Menu in FULL memory mode (hold R while you open any game), not from the Album. For Switch 2, use the Switch 2 NRO."

// ReadyMarkerInfo holds the metadata recorded in datamaker.ok.
type ReadyMarkerInfo struct {
	PortVersion string
	Files       int
	Saturn      bool
	Spanish     bool
	PSPVoices   bool
	Made        time.Time
}

func boolFlag(b bool) string {
	if b {
		return "1"
	}
	return "0"
}

// FormatReadyMarker formats datamaker.ok as plain key=value lines.
func FormatReadyMarker(info ReadyMarkerInfo) string {
	ver := info.PortVersion
	if ver == "" {
		ver = PortVersion
	}
	made := info.Made
	if made.IsZero() {
		made = time.Now().UTC()
	} else {
		made = made.UTC()
	}
	return fmt.Sprintf(
		"port_version=%s\nfiles=%d\nsaturn=%s\nspanish=%s\npsp_voices=%s\nmade=%s\n",
		ver,
		info.Files,
		boolFlag(info.Saturn),
		boolFlag(info.Spanish),
		boolFlag(info.PSPVoices),
		made.Format(time.RFC3339),
	)
}

func countFilesInDir(dir string) int {
	count := 0
	_ = filepath.WalkDir(dir, func(_ string, d fs.DirEntry, err error) error {
		if err != nil {
			return err
		}
		if !d.IsDir() {
			count++
		}
		return nil
	})
	return count
}

// RemoveReadyMarker removes datamaker.ok from outBase if it exists.
func RemoveReadyMarker(outBase string) error {
	err := os.Remove(filepath.Join(outBase, ReadyMarkerName))
	if errors.Is(err, fs.ErrNotExist) {
		return nil
	}
	return err
}

// WriteReadyMarker atomically writes datamaker.ok inside outBase via replaceFile.
func WriteReadyMarker(outBase string, info ReadyMarkerInfo) error {
	if err := os.MkdirAll(outBase, 0755); err != nil {
		return fmt.Errorf("cannot create output folder %s: %w", outBase, err)
	}
	dst := filepath.Join(outBase, ReadyMarkerName)
	tmp := dst + ".dm_tmp"
	if err := os.WriteFile(tmp, []byte(FormatReadyMarker(info)), 0644); err != nil {
		_ = os.Remove(tmp)
		return fmt.Errorf("cannot write %s: %w", dst, err)
	}
	return replaceFile(tmp, dst)
}

// runBuild removes any existing Switch ready marker before step 1, runs all
// non-nil steps in order, and writes datamaker.ok as the final step on success.
func runBuild(outBase string, mode TargetMode, steps []func() error, markerFn func() ReadyMarkerInfo) error {
	if mode == TargetSwitch {
		if err := RemoveReadyMarker(outBase); err != nil {
			return fmt.Errorf("cannot remove old %s: %w", ReadyMarkerName, err)
		}
	}
	for _, step := range steps {
		if step == nil {
			continue
		}
		if err := step(); err != nil {
			return err
		}
	}
	if mode == TargetSwitch {
		var info ReadyMarkerInfo
		if markerFn != nil {
			info = markerFn()
		} else {
			info = ReadyMarkerInfo{
				Files: countFilesInDir(filepath.Join(outBase, "data")),
			}
		}
		if err := WriteReadyMarker(outBase, info); err != nil {
			return err
		}
	}
	return nil
}

type nroFile struct {
	Name string
	Size int64
}

func listNROFiles(dir string) []nroFile {
	entries, err := os.ReadDir(dir)
	if err != nil {
		return nil
	}
	var out []nroFile
	for _, e := range entries {
		if e.IsDir() {
			continue
		}
		if !strings.HasSuffix(strings.ToLower(e.Name()), ".nro") {
			continue
		}
		size := int64(-1)
		if info, err := e.Info(); err == nil {
			size = info.Size()
		}
		out = append(out, nroFile{Name: e.Name(), Size: size})
	}
	sort.Slice(out, func(i, j int) bool {
		return out[i].Name < out[j].Name
	})
	return out
}

func findLocalNROs(dirs ...string) []nroFile {
	seen := make(map[string]bool, len(dirs))
	for _, d := range dirs {
		d = strings.TrimSpace(d)
		if d == "" {
			continue
		}
		clean := filepath.Clean(d)
		if seen[clean] {
			continue
		}
		seen[clean] = true
		if nros := listNROFiles(clean); len(nros) > 0 {
			return nros
		}
	}
	return nil
}

func nroVariant(name string) string {
	low := strings.ToLower(name)
	if strings.Contains(low, "switch1") {
		return "switch1"
	}
	if strings.Contains(low, "switch2") {
		return "switch2"
	}
	return ""
}

func checkNROList(nros []nroFile, location string) []string {
	if len(nros) == 0 {
		return []string{fmt.Sprintf("Warning: no .nro file found in %s; copy the Switch 1 or Switch 2 .nro into /switch/sotn-native/ before starting the game.", location)}
	}
	var warnings []string
	var hasSwitch1, hasSwitch2 bool
	for _, f := range nros {
		switch nroVariant(f.Name) {
		case "switch1":
			hasSwitch1 = true
		case "switch2":
			hasSwitch2 = true
		}
	}
	if hasSwitch1 && hasSwitch2 {
		warnings = append(warnings, fmt.Sprintf("Warning: both Switch 1 and Switch 2 .nro files found in %s; keep only the .nro for your console.", location))
	}
	for _, f := range nros {
		if f.Size >= 0 && f.Size < minNROSizeBytes {
			warnings = append(warnings, fmt.Sprintf("Warning: %s in %s is only %.1f MB (smaller than 50 MB; copy may have stopped) — re-copy the .nro.", f.Name, location, float64(f.Size)/(1<<20)))
		}
	}
	return warnings
}

func checkSwitchFolder(outBase string) []string {
	return checkNROList(listNROFiles(outBase), outBase)
}

func checkRemoteNROSizeMismatch(remoteNROs, localNROs []nroFile) []string {
	if len(remoteNROs) == 0 || len(localNROs) == 0 {
		return nil
	}
	var warnings []string
	for _, rem := range remoteNROs {
		if rem.Size < 0 {
			continue
		}
		var exact *nroFile
		for i := range localNROs {
			if strings.EqualFold(rem.Name, localNROs[i].Name) {
				exact = &localNROs[i]
				break
			}
		}
		if exact != nil {
			if exact.Size >= 0 && rem.Size != exact.Size {
				warnings = append(warnings, fmt.Sprintf("Warning: remote %s size (%d bytes) differs from local %s (%d bytes); re-copy the .nro.", rem.Name, rem.Size, exact.Name, exact.Size))
			}
			continue
		}
		if remVar := nroVariant(rem.Name); remVar != "" {
			var matches []nroFile
			for _, loc := range localNROs {
				if nroVariant(loc.Name) == remVar {
					matches = append(matches, loc)
				}
			}
			if len(matches) == 1 && matches[0].Size >= 0 && rem.Size != matches[0].Size {
				warnings = append(warnings, fmt.Sprintf("Warning: remote %s size (%d bytes) differs from local %s (%d bytes); re-copy the .nro.", rem.Name, rem.Size, matches[0].Name, matches[0].Size))
			}
			continue
		}
		if len(localNROs) == 1 {
			if localNROs[0].Size >= 0 && rem.Size != localNROs[0].Size {
				warnings = append(warnings, fmt.Sprintf("Warning: remote %s size (%d bytes) differs from local %s (%d bytes); re-copy the .nro.", rem.Name, rem.Size, localNROs[0].Name, localNROs[0].Size))
			}
			continue
		}
		matched := false
		for _, loc := range localNROs {
			if loc.Size >= 0 && rem.Size == loc.Size {
				matched = true
				break
			}
		}
		if !matched {
			warnings = append(warnings, fmt.Sprintf("Warning: remote %s size (%d bytes) differs from local .nro files; re-copy the .nro.", rem.Name, rem.Size))
		}
	}
	return warnings
}
