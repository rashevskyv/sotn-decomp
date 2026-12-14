package main

import (
	"errors"
	"fmt"
	"os"
	"path"
	"path/filepath"
	"regexp"
	"strings"

	"github.com/xeeynamo/sotn-decomp/tools/sotn-disk/iso9660"
)

type TargetMode int

const (
	TargetSwitch TargetMode = iota
	TargetWindows
	// TargetLinux: the build.py out/pc layout (SOTN_PC_DATA_DIR=data, run.sh
	// changes to its own folder), the same files as TargetWindows.
	TargetLinux
)

// ParseTarget maps a --target value to a TargetMode.
func ParseTarget(s string) (TargetMode, error) {
	switch strings.ToLower(strings.TrimSpace(s)) {
	case "switch", "sd":
		return TargetSwitch, nil
	case "windows", "win", "pc":
		return TargetWindows, nil
	case "linux":
		return TargetLinux, nil
	}
	return 0, fmt.Errorf("invalid target %q (expected switch, windows or linux)", s)
}

type PS1Entry struct {
	RelPath string
	File    iso9660.File
}

type PS1DiscInfo struct {
	DiscID  string
	Entries []PS1Entry
	Source  *DiscSource
	Image   *iso9660.Image
}

type ExtractReport struct {
	OutputBase string
	DataDir    string
	FilesCount int
	CueWritten bool
	CueExisted bool
	DiscID     string
}

var ps1IDRe = regexp.MustCompile(`([A-Z]{4})_(\d{3})\.(\d\d)`)

func ResolveOutputBase(targetDir string, mode TargetMode) (string, error) {
	trimmed := strings.TrimSpace(targetDir)
	if trimmed == "" {
		return "", errors.New("no output folder selected")
	}
	clean := filepath.Clean(trimmed)
	if mode != TargetSwitch {
		return clean, nil
	}
	base := strings.ToLower(filepath.Base(clean))
	parentBase := strings.ToLower(filepath.Base(filepath.Dir(clean)))
	if base == "sotn-native" && parentBase == "switch" {
		return clean, nil
	}
	if base == "sotn-native" {
		return clean, nil
	}
	if base == "switch" {
		return filepath.Join(clean, "sotn-native"), nil
	}
	return filepath.Join(clean, "switch", "sotn-native"), nil
}

func isWindowsReservedName(name string) bool {
	stem := name
	if dot := strings.IndexByte(stem, '.'); dot >= 0 {
		stem = stem[:dot]
	}
	switch strings.ToUpper(stem) {
	case "CON", "CONIN$", "CONOUT$", "PRN", "AUX", "NUL",
		"COM0", "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
		"LPT0", "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9":
		return true
	}
	return false
}

func cleanISOEntryName(raw string, isDir bool) (string, error) {
	name := raw
	if !isDir {
		if idx := strings.IndexByte(name, ';'); idx >= 0 {
			name = name[:idx]
		}
		name = strings.TrimRight(name, ".")
	} else if strings.HasSuffix(name, ".") {
		return "", fmt.Errorf("unsafe ISO directory name %q", raw)
	}
	if name == "" || name == "." || name == ".." || strings.HasSuffix(name, " ") {
		return "", fmt.Errorf("unsafe ISO entry name %q", raw)
	}
	if strings.ContainsAny(name, `/\:*?"<>|`) {
		return "", fmt.Errorf("invalid character in ISO entry name %q", raw)
	}
	for i := 0; i < len(name); i++ {
		if name[i] < 0x20 {
			return "", fmt.Errorf("control character in ISO entry name %q", raw)
		}
	}
	if isWindowsReservedName(name) {
		return "", fmt.Errorf("reserved Windows device name in ISO entry %q", raw)
	}
	return name, nil
}

func ps1RegionHint(id string) string {
	switch {
	case id == "SLUS-00067":
		return "USA"
	case strings.HasPrefix(id, "SLES-"):
		return "PAL Europe"
	case strings.HasPrefix(id, "SLPM-") || strings.HasPrefix(id, "SLPS-"):
		return "Japan"
	case strings.HasPrefix(id, "SLUS-"):
		return "USA (different release)"
	default:
		return "unknown region"
	}
}

func OpenAndValidatePS1US(inputPath string) (*PS1DiscInfo, error) {
	src, err := OpenDiscSource(inputPath, true)
	if err != nil {
		return nil, err
	}
	cleanup := true
	defer func() {
		if cleanup {
			src.Close()
		}
	}()

	sec0, err := src.ReadSector2048(0)
	if err == nil && len(sec0) >= 15 && string(sec0[:15]) == "SEGA SEGASATURN" {
		return nil, errors.New("this is a Sega Saturn disc image; select it in the Sega Saturn field instead of PlayStation 1")
	}

	sec16, err := src.ReadSector2048(16)
	if err != nil || len(sec16) < 6 || string(sec16[1:6]) != "CD001" {
		return nil, errors.New("not a valid ISO 9660 PlayStation disc image (missing CD001 descriptor); make sure you selected the .cue file or Track 1 .bin, not Track 2 audio")
	}

	if len(sec16) >= 16 && string(sec16[8:16]) == "PSP GAME" {
		return nil, errors.New("this is a PSP disc image; select it in the PSP field instead of PlayStation 1")
	}
	if src.SectorSize == 2048 {
		return nil, errors.New("this PlayStation 1 image has 2048-byte sectors (a data-only .iso), so the XA audio and video of the disc are lost; use an image with raw 2352-byte sectors (.cue/.bin, .img, or a .chd made from a .cue)")
	}
	if src.SectorSize == 2352 && src.DataOffset == 16 {
		return nil, errors.New("TRACK 01 is MODE1/2352, but PlayStation 1 discs use MODE2/2352 (this looks like a non-PS1 disc)")
	}

	img, err := iso9660.OpenImage(src, src.ISOMode)
	if err != nil {
		return nil, fmt.Errorf("failed to open ISO 9660 filesystem: %w", err)
	}

	rootChildren, err := img.RootDir().GetChildren()
	if err != nil {
		return nil, fmt.Errorf("failed to read disc root directory: %w", err)
	}
	if len(rootChildren) < 2 {
		return nil, errors.New("bad disc image: root directory is empty")
	}

	var sysCnf *iso9660.File
	for _, ch := range rootChildren[2:] {
		name, err := cleanISOEntryName(ch.FileIdentifier, ch.IsDirectory())
		if err != nil {
			continue
		}
		upper := strings.ToUpper(name)
		if upper == "UMD_DATA.BIN" {
			return nil, errors.New("this is a PSP disc image; select it in the PSP field instead of PlayStation 1")
		}
		if upper == "SYSTEM.CNF" && !ch.IsDirectory() {
			fcopy := ch
			sysCnf = &fcopy
		}
	}
	if sysCnf == nil {
		return nil, errors.New("SYSTEM.CNF not found; this is not a PlayStation 1 game disc")
	}
	if sysCnf.DataLength.LSB == 0 || sysCnf.DataLength.LSB > 65536 {
		return nil, fmt.Errorf("bad SYSTEM.CNF size (%d bytes)", sysCnf.DataLength.LSB)
	}

	var cnfBuf strings.Builder
	if err := sysCnf.ReadToFile(&cnfBuf); err != nil {
		return nil, fmt.Errorf("failed to read SYSTEM.CNF (bad dump?): %w", err)
	}
	m := ps1IDRe.FindStringSubmatch(cnfBuf.String())
	if m == nil {
		return nil, errors.New("could not read PlayStation disc ID from SYSTEM.CNF")
	}
	discID := fmt.Sprintf("%s-%s%s", m[1], m[2], m[3])
	if discID != ExpectedPS1ID {
		return nil, fmt.Errorf("wrong PlayStation disc: found %s (%s); required: Castlevania: Symphony of the Night USA (%s)",
			discID, ps1RegionHint(discID), ExpectedPS1ID)
	}

	entries := make([]PS1Entry, 0, 300)
	if err := collectPS1Entries(img.RootDir(), "", src, &entries, 0); err != nil {
		return nil, err
	}

	present := make(map[string]struct{}, len(entries))
	for _, e := range entries {
		present[strings.ToUpper(e.RelPath)] = struct{}{}
	}
	required := []string{"DRA.BIN", "F_MAP.BIN", "SLUS_000.67", "SD/XA_STR1", "ST/NO0/NO0.BIN", "BIN/ARC_F.BIN"}
	for _, req := range required {
		if _, ok := present[req]; !ok {
			return nil, fmt.Errorf("bad or incomplete PS1 US dump: missing %s", req)
		}
	}

	cleanup = false
	return &PS1DiscInfo{
		DiscID:  discID,
		Entries: entries,
		Source:  src,
		Image:   img,
	}, nil
}

func collectPS1Entries(dir iso9660.File, prefix string, src *DiscSource, out *[]PS1Entry, depth int) error {
	if depth > 16 {
		return errors.New("bad disc image: directory tree too deep")
	}
	children, err := dir.GetChildren()
	if err != nil {
		return fmt.Errorf("failed to read directory %q: %w", prefix, err)
	}
	if len(children) < 2 {
		return nil
	}
	for _, ch := range children[2:] {
		name, err := cleanISOEntryName(ch.FileIdentifier, ch.IsDirectory())
		if err != nil {
			return err
		}
		rel := name
		if prefix != "" {
			rel = path.Join(prefix, name)
		}
		if ch.IsDirectory() {
			if err := collectPS1Entries(ch, rel, src, out, depth+1); err != nil {
				return err
			}
			continue
		}
		if err := checkEntryBounds(ch, rel, src); err != nil {
			return err
		}
		*out = append(*out, PS1Entry{
			RelPath: rel,
			File:    ch,
		})
	}
	return nil
}

func checkEntryBounds(f iso9660.File, rel string, src *DiscSource) error {
	if f.GetOptionalXaMode() == iso9660.XaModeAudioTrack {
		return nil
	}
	dataLen := int64(f.DataLength.LSB)
	if dataLen == 0 {
		return nil
	}
	extent := int64(f.ExtentLocation.LSB)
	sectors := (dataLen + 2047) / 2048
	var needEnd int64
	if f.IsXaStreaming() {
		if src.SectorSize != 2352 {
			return fmt.Errorf("%s uses XA streaming sectors and requires a raw 2352-byte .cue/.bin image (got %d-byte sectors)", rel, src.SectorSize)
		}
		rawLen := (dataLen/2048)*2352 + (dataLen % 2048)
		needEnd = src.BaseOffset + extent*2352 + rawLen
	} else {
		needEnd = src.BaseOffset + (extent+sectors-1)*src.SectorSize + src.DataOffset + (dataLen - (sectors-1)*2048)
	}
	if needEnd > src.FileSize {
		return fmt.Errorf("truncated or bad disc dump: %s extends past end of image (%d > %d)", rel, needEnd, src.FileSize)
	}
	return nil
}

func ExtractPS1US(info *PS1DiscInfo, targetDir string, mode TargetMode, progress func(done, total int, msg string)) (*ExtractReport, error) {
	outBase, err := ResolveOutputBase(targetDir, mode)
	if err != nil {
		return nil, err
	}
	dataDir := filepath.Join(outBase, "data")
	if err := os.MkdirAll(dataDir, 0755); err != nil {
		return nil, fmt.Errorf("cannot create output folder %s: %w", dataDir, err)
	}

	total := len(info.Entries)
	for i, entry := range info.Entries {
		destPath := filepath.Join(dataDir, filepath.FromSlash(entry.RelPath))
		if err := os.MkdirAll(filepath.Dir(destPath), 0755); err != nil {
			return nil, fmt.Errorf("cannot create folder for %s: %w", entry.RelPath, err)
		}
		tmpPath := destPath + ".dm_tmp"
		f, err := os.OpenFile(tmpPath, os.O_CREATE|os.O_WRONLY|os.O_TRUNC, 0644)
		if err != nil {
			return nil, fmt.Errorf("cannot create %s: %w", destPath, err)
		}
		readErr := entry.File.ReadToFile(f)
		closeErr := f.Close()
		if readErr != nil {
			_ = os.Remove(tmpPath)
			return nil, fmt.Errorf("failed extracting %s: %w", entry.RelPath, readErr)
		}
		if closeErr != nil {
			_ = os.Remove(tmpPath)
			return nil, fmt.Errorf("failed closing %s: %w", entry.RelPath, closeErr)
		}
		t := entry.File.RecordingDateTime.ToTime()
		_ = os.Chtimes(tmpPath, t, t)
		if err := replaceFile(tmpPath, destPath); err != nil {
			_ = os.Remove(tmpPath)
			return nil, fmt.Errorf("cannot write %s: %w", destPath, err)
		}
		if progress != nil {
			progress(i+1, total, entry.RelPath)
		}
	}

	cuePath := filepath.Join(outBase, "sotn-xa.cue")
	cueExisted := false
	cueWritten := false
	if _, err := os.Stat(cuePath); err == nil {
		cueExisted = true
	} else if os.IsNotExist(err) {
		tmpCue := cuePath + ".dm_tmp"
		if err := os.WriteFile(tmpCue, []byte(XACueContent), 0644); err != nil {
			_ = os.Remove(tmpCue)
			return nil, fmt.Errorf("cannot write %s: %w", cuePath, err)
		}
		if err := replaceFile(tmpCue, cuePath); err != nil {
			_ = os.Remove(tmpCue)
			return nil, fmt.Errorf("cannot save %s: %w", cuePath, err)
		}
		cueWritten = true
	} else {
		return nil, fmt.Errorf("cannot check %s: %w", cuePath, err)
	}

	return &ExtractReport{
		OutputBase: outBase,
		DataDir:    dataDir,
		FilesCount: len(info.Entries),
		CueWritten: cueWritten,
		CueExisted: cueExisted,
		DiscID:     info.DiscID,
	}, nil
}
