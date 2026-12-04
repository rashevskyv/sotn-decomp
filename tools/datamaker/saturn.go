package main

import (
	"encoding/binary"
	"errors"
	"fmt"
	"os"
	"os/exec"
	"path"
	"path/filepath"
	"runtime"
	"strings"

	"github.com/xeeynamo/sotn-decomp/tools/sotn-assets/assets"
	"github.com/xeeynamo/sotn-decomp/tools/sotn-assets/assets/layer"
	"github.com/xeeynamo/sotn-decomp/tools/sotn-assets/assets/layout"
	"github.com/xeeynamo/sotn-decomp/tools/sotn-assets/assets/rooms"
	"github.com/xeeynamo/sotn-decomp/tools/sotn-assets/psx"
	"github.com/xeeynamo/sotn-decomp/tools/sotn-assets/sotn"
)

type SaturnFileEntry struct {
	RelPath string
	LBA     uint32
	Length  uint32
}

type SaturnDiscInfo struct {
	DiscID    string
	IsPatched bool
	Files     map[string]SaturnFileEntry // upper-case slash path -> entry
	Source    *DiscSource
}

type SaturnReport struct {
	DiscID          string
	IsPatched       bool
	StitchesWritten int
	StagesConverted int
	MariaCopied     int
	HorseWritten    bool
}

func FindHelperBinary(baseName string) string {
	exeName := baseName
	if runtime.GOOS == "windows" && !strings.HasSuffix(strings.ToLower(exeName), ".exe") {
		exeName += ".exe"
	}
	if exe, err := os.Executable(); err == nil {
		cand := filepath.Join(filepath.Dir(exe), exeName)
		if fileExists(cand) {
			return cand
		}
	}
	if wd, err := os.Getwd(); err == nil {
		cand := filepath.Join(wd, exeName)
		if fileExists(cand) {
			return cand
		}
	}
	if p, err := exec.LookPath(exeName); err == nil {
		return p
	}
	return ""
}

func readSaturnISOBytes(src *DiscSource, lba, length uint32) ([]byte, error) {
	if length == 0 {
		return nil, nil
	}
	sectors := int((length + 2047) / 2048)
	out := make([]byte, 0, sectors*2048)
	for i := 0; i < sectors; i++ {
		sec, err := src.ReadSector2048(int64(lba) + int64(i))
		if err != nil {
			return nil, fmt.Errorf("read sector %d: %w", int64(lba)+int64(i), err)
		}
		out = append(out, sec...)
	}
	return out[:length], nil
}

func collectSaturnISOFiles(src *DiscSource, dirLBA, dirLen uint32, prefix string, out map[string]SaturnFileEntry, depth int) error {
	if depth > 16 {
		return errors.New("Saturn ISO directory tree too deep")
	}
	data, err := readSaturnISOBytes(src, dirLBA, dirLen)
	if err != nil {
		return fmt.Errorf("read directory %q: %w", prefix, err)
	}
	off := 0
	for off < len(data) {
		recLen := int(data[off])
		if recLen == 0 {
			nextSec := ((off / 2048) + 1) * 2048
			if nextSec <= off {
				break
			}
			off = nextSec
			continue
		}
		if off+recLen > len(data) || recLen < 34 {
			break
		}
		nameLen := int(data[off+32])
		if 33+nameLen > recLen {
			return errors.New("corrupt ISO 9660 directory entry")
		}
		rawName := data[off+33 : off+33+nameLen]
		lba := binary.LittleEndian.Uint32(data[off+2 : off+6])
		length := binary.LittleEndian.Uint32(data[off+10 : off+14])
		flags := data[off+25]
		isDir := (flags & 2) != 0
		off += recLen

		if len(rawName) == 1 && (rawName[0] == 0 || rawName[0] == 1) {
			continue
		}
		clean, err := cleanISOEntryName(string(rawName), isDir)
		if err != nil {
			return err
		}
		rel := clean
		if prefix != "" {
			rel = path.Join(prefix, clean)
		}
		if isDir {
			if err := collectSaturnISOFiles(src, lba, length, rel, out, depth+1); err != nil {
				return err
			}
		} else {
			sectors := (int64(length) + 2047) / 2048
			if sectors > 0 {
				needEnd := src.BaseOffset + (int64(lba)+sectors-1)*src.SectorSize + src.DataOffset + (int64(length) - (sectors-1)*2048)
				if needEnd > src.FileSize {
					return fmt.Errorf("truncated Saturn image: %s extends past end of file", rel)
				}
			}
			out[strings.ToUpper(rel)] = SaturnFileEntry{
				RelPath: rel,
				LBA:     lba,
				Length:  length,
			}
		}
	}
	return nil
}

func OpenAndValidateSaturnJP(inputPath string) (*SaturnDiscInfo, error) {
	src, err := OpenDiscSource(inputPath, false)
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
	if err != nil || len(sec0) < 0x30 {
		return nil, errors.New("cannot read Saturn disc header (is this an audio track instead of Track 1 or the .cue file?)")
	}

	sec16, err := src.ReadSector2048(16)
	if err != nil || len(sec16) < 170 || string(sec16[1:6]) != "CD001" {
		return nil, errors.New("not a valid ISO 9660 Sega Saturn disc image (missing CD001 descriptor)")
	}

	rootLBA := binary.LittleEndian.Uint32(sec16[158:162])
	rootLen := binary.LittleEndian.Uint32(sec16[166:170])

	if string(sec0[:15]) != "SEGA SEGASATURN" {
		files := make(map[string]SaturnFileEntry)
		_ = collectSaturnISOFiles(src, rootLBA, rootLen, "", files, 0)
		if _, ok := files["SYSTEM.CNF"]; ok {
			return nil, errors.New("this is a PlayStation 1 disc image; select it in field 1 (PlayStation 1), not Sega Saturn")
		}
		if _, ok := files["UMD_DATA.BIN"]; ok {
			return nil, errors.New("this is a PSP disc image; select it in field 3 (PSP), not Sega Saturn")
		}
		return nil, errors.New("not a Sega Saturn disc image (missing SEGA SEGASATURN header)")
	}

	discID := strings.TrimSpace(string(sec0[0x20:0x2A]))
	if discID != ExpectedSaturnID {
		return nil, fmt.Errorf("wrong Sega Saturn disc: found %q; required: Akumajou Dracula X: Gekka no Yasoukyoku Japan (%s)", discID, ExpectedSaturnID)
	}

	files := make(map[string]SaturnFileEntry)
	if err := collectSaturnISOFiles(src, rootLBA, rootLen, "", files, 0); err != nil {
		return nil, err
	}

	required := []string{
		"0.BIN", "GAME.PRG",
		"MARIA.PRG", "MARIA.CHR", "MAR_W.CHR",
		"STAGE_0X.PRG", "STAGE_0X.CHR",
		"STAGE_01.PRG", "STAGE_01.MAP", "RSTAGE01.PRG", "RSTAGE01.MAP",
		"STAGE_03.PRG", "STAGE_03.MAP", "RSTAGE03.PRG", "RSTAGE03.MAP",
		"STAGE_09.PRG", "STAGE_9B.MAP", "RSTAGE09.PRG", "RSTAGE9B.MAP",
		"STAGE_15.PRG", "STAGE_15.MAP", "STAGE_15.CHR",
		"STAGE_16.PRG", "STAGE_16.MAP", "STAGE_16.CHR",
		"RSTAGE15.PRG", "RSTAGE15.MAP", "RSTAGE15.CHR",
		"RSTAGE16.PRG", "RSTAGE16.MAP", "RSTAGE16.CHR",
		"WARP.PRG", "WARP.MAP", "WARP.CHR",
	}
	for _, req := range required {
		if _, ok := files[req]; !ok {
			return nil, fmt.Errorf("incomplete Sega Saturn disc: missing %s", req)
		}
	}

	_, hasKanji := files["KANJI.FON"]
	_, hasItem := files["ITEM.CHR"]
	isPatched := !hasKanji || !hasItem

	cleanup = false
	return &SaturnDiscInfo{
		DiscID:    discID,
		IsPatched: isPatched,
		Files:     files,
		Source:    src,
	}, nil
}

func (info *SaturnDiscInfo) extractSubset(destDir string, relPaths []string) error {
	for _, rel := range relPaths {
		entry, ok := info.Files[strings.ToUpper(rel)]
		if !ok {
			continue
		}
		data, err := readSaturnISOBytes(info.Source, entry.LBA, entry.Length)
		if err != nil {
			return fmt.Errorf("extract %s: %w", rel, err)
		}
		dst := filepath.Join(destDir, filepath.FromSlash(rel))
		if err := os.MkdirAll(filepath.Dir(dst), 0755); err != nil {
			return err
		}
		if err := os.WriteFile(dst, data, 0644); err != nil {
			return err
		}
	}
	return nil
}

func extractPS1StitchAssets(ps1BinPath, assetOutDir, stageName string, specs []struct {
	start, end int
	kind, name string
}) error {
	data, err := os.ReadFile(ps1BinPath)
	if err != nil {
		return err
	}
	if err := os.MkdirAll(assetOutDir, 0755); err != nil {
		return err
	}
	ramBase := psx.Addr(0x80180000)
	for _, sp := range specs {
		if sp.end > len(data) || sp.start >= sp.end {
			return fmt.Errorf("%s (%s): offset range 0x%x..0x%x out of bounds (%d bytes)", stageName, sp.name, sp.start, sp.end, len(data))
		}
		eargs := assets.ExtractArgs{
			Data:       data,
			Start:      sp.start,
			End:        sp.end,
			AssetDir:   assetOutDir,
			RamBase:    ramBase,
			Boundaries: ramBase.Boundaries(),
			Name:       sp.name,
			OvlName:    stageName,
			Version:    sotn.VersionUS,
		}
		var err error
		switch sp.kind {
		case "layers":
			err = layer.Handler.Extract(eargs)
		case "layout":
			err = layout.Handler.Extract(eargs)
		case "rooms":
			err = rooms.Handler.Extract(eargs)
		default:
			err = fmt.Errorf("unknown handler %s", sp.kind)
		}
		if err != nil {
			return fmt.Errorf("extract %s %s: %w", stageName, sp.name, err)
		}
	}
	return nil
}

func atomicCopyFile(src, dst string) error {
	data, err := os.ReadFile(src)
	if err != nil {
		return err
	}
	if err := os.MkdirAll(filepath.Dir(dst), 0755); err != nil {
		return err
	}
	tmp := dst + ".dm_tmp"
	if err := os.WriteFile(tmp, data, 0644); err != nil {
		_ = os.Remove(tmp)
		return err
	}
	return os.Rename(tmp, dst)
}

func ExtractSaturnJP(info *SaturnDiscInfo, outBase, saturnAssetsExe, saturnSfxExe string, logFn func(string), progress func(pct int, msg string)) (*SaturnReport, error) {
	if saturnAssetsExe == "" {
		return nil, errors.New("missing helper saturn-assets.exe next to sotn-datamaker.exe (required for Saturn stages and stitches)")
	}
	dataDir := filepath.Join(outBase, "data")
	tmpRoot, err := os.MkdirTemp("", "sotn-dm-saturn-*")
	if err != nil {
		return nil, err
	}
	defer os.RemoveAll(tmpRoot)

	discDir := filepath.Join(tmpRoot, "disc")
	needed := []string{
		"0.BIN", "GAME.PRG",
		"MARIA.PRG", "MARIA.CHR", "MAR_W.CHR",
		"STAGE_0X.PRG", "STAGE_0X.CHR",
		"STAGE_01.PRG", "STAGE_01.MAP", "RSTAGE01.PRG", "RSTAGE01.MAP",
		"STAGE_03.PRG", "STAGE_03.MAP", "RSTAGE03.PRG", "RSTAGE03.MAP",
		"STAGE_09.PRG", "STAGE_9B.MAP", "RSTAGE09.PRG", "RSTAGE9B.MAP",
		"STAGE_15.PRG", "STAGE_15.MAP", "STAGE_15.CHR",
		"STAGE_16.PRG", "STAGE_16.MAP", "STAGE_16.CHR",
		"RSTAGE15.PRG", "RSTAGE15.MAP", "RSTAGE15.CHR",
		"RSTAGE16.PRG", "RSTAGE16.MAP", "RSTAGE16.CHR",
		"WARP.PRG", "WARP.MAP", "WARP.CHR",
		"SD/SD25.PCM", "SD/SD26.PCM", "SD/SD29.PCM", "SD/SD2B.PCM", "SD/SD2C.PCM",
		"SD/SDD2.PCM", "SD/SD_MARI.CRT", "SD/SD_JO10.CRT",
	}
	if progress != nil {
		progress(5, "Reading Saturn disc files...")
	}
	if err := info.extractSubset(discDir, needed); err != nil {
		return nil, err
	}

	// 1. Copy Maria files.
	mariaCopied := 0
	for _, f := range []string{"MARIA.PRG", "MARIA.CHR", "MAR_W.CHR"} {
		if err := atomicCopyFile(filepath.Join(discDir, f), filepath.Join(dataDir, "SATURN", f)); err != nil {
			return nil, err
		}
		mariaCopied++
	}

	// 2. Build HORSE.BIN.
	if progress != nil {
		progress(15, "Building Saturn Maria HORSE.BIN...")
	}
	if err := BuildHorseBin(
		filepath.Join(discDir, "STAGE_0X.PRG"),
		filepath.Join(discDir, "STAGE_0X.CHR"),
		filepath.Join(discDir, "0.BIN"),
		filepath.Join(dataDir, "SATURN", "HORSE.BIN"),
	); err != nil {
		return nil, fmt.Errorf("build HORSE.BIN: %w", err)
	}

	// 3. Convert the 5 Saturn stages + 4 music XA tracks.
	stageSpecs := []struct {
		outStage string
		srcStem  string
		pcm      string
	}{
		{"STAGE15", "STAGE_15", "SD25"},
		{"STAGE16", "STAGE_16", "SD26"},
		{"RSTAGE15", "RSTAGE15", "SD29"},
		{"RSTAGE16", "RSTAGE16", "SD2C"},
		{"STAGEWARP", "WARP", ""},
	}
	for idx, st := range stageSpecs {
		if progress != nil {
			progress(20+idx*8, "Converting Saturn stage "+st.outStage+"...")
		}
		stageOut := filepath.Join(dataDir, "ST", st.outStage)
		if err := os.MkdirAll(stageOut, 0755); err != nil {
			return nil, err
		}
		cmd := exec.Command(saturnAssetsExe,
			"map", "convert-psx",
			filepath.Join(discDir, st.srcStem+".PRG"),
			filepath.Join(discDir, st.srcStem+".MAP"),
			stageOut,
			"--scale-model", "raster",
		)
		hideCmdWindow(cmd)
		if out, err := cmd.CombinedOutput(); err != nil {
			return nil, fmt.Errorf("saturn-assets convert-psx %s failed: %w\n%s", st.outStage, err, string(out))
		}
		if st.pcm != "" {
			musicOut := filepath.Join(stageOut, "music")
			xaCmd := exec.Command(saturnAssetsExe,
				"audio", "export-xa",
				filepath.Join(discDir, "SD", st.pcm+".PCM"),
				musicOut,
				"--file-number", "25",
				"--channel", "0",
			)
			hideCmdWindow(xaCmd)
			if out, err := xaCmd.CombinedOutput(); err != nil {
				return nil, fmt.Errorf("saturn-assets export-xa %s failed: %w\n%s", st.outStage, err, string(out))
			}
		}
	}

	// 4. Generate the 6 F_<STAGE>.BIN stitches over PS1 files.
	type assetRange struct {
		start, end int
		kind, name string
	}
	stitchSpecs := []struct {
		stage   string
		upper   string
		cmdName string
		prg     string
		mapFile string
		ranges  []assetRange
	}{
		{
			"no0", "NO0", "stitch-no0", "STAGE_03.PRG", "STAGE_03.MAP",
			[]assetRange{
				{0x150, 0x5b8, "layers", "layers"},
				{0x778, 0x27e0, "layout", "entity_layouts"},
				{0x27e0, 0x291c, "rooms", "rooms"},
			},
		},
		{
			"no4", "NO4", "stitch-no4", "STAGE_09.PRG", "STAGE_9B.MAP",
			[]assetRange{
				{0x128, 0x668, "layers", "layers"},
				{0x864, 0x30f0, "layout", "entity_layouts"},
				{0x30f0, 0x3244, "rooms", "rooms"},
			},
		},
		{
			"np3", "NP3", "stitch-np3", "STAGE_01.PRG", "STAGE_01.MAP",
			[]assetRange{
				{0x1d0, 0x558, "layers", "layers"},
				{0x728, 0x8d0, "layout", "us/entity_layouts"},
				{0x3a7c, 0x3b68, "rooms", "rooms"},
			},
		},
		{
			"rno0", "RNO0", "stitch-rno0", "RSTAGE03.PRG", "RSTAGE03.MAP",
			[]assetRange{
				{0x134, 0x59c, "layers", "layers"},
				{0x754, 0x8f8, "layout", "entity_layouts"},
				{0x343c, 0x3578, "rooms", "rooms"},
			},
		},
		{
			"rno3", "RNO3", "stitch-rno3", "RSTAGE01.PRG", "RSTAGE01.MAP",
			[]assetRange{
				{0xec, 0x4cc, "layers", "us/layers"},
				{0x5ec, 0x794, "layout", "entity_layouts"},
				{0x2b20, 0x2c24, "rooms", "us/rooms"},
			},
		},
		{
			"rno4", "RNO4", "stitch-rno4", "RSTAGE09.PRG", "RSTAGE9B.MAP",
			[]assetRange{
				{0x124, 0x664, "layers", "layers"},
				{0x7b8, 0x960, "layout", "entity_layouts"},
				{0x2c00, 0x2d58, "rooms", "rooms"},
			},
		},
	}

	stitchRoot := filepath.Join(tmpRoot, "stitches")
	for idx, st := range stitchSpecs {
		if progress != nil {
			progress(60+idx*4, "Stitching Saturn rooms into "+st.upper+"...")
		}
		ps1AssetDir := filepath.Join(tmpRoot, "ps1_assets", st.stage)
		ps1Bin := filepath.Join(dataDir, "ST", st.upper, st.upper+".BIN")
		ranges := make([]struct {
			start, end int
			kind, name string
		}, len(st.ranges))
		for i, r := range st.ranges {
			ranges[i] = struct {
				start, end int
				kind, name string
			}(r)
		}
		if err := extractPS1StitchAssets(ps1Bin, ps1AssetDir, st.stage, ranges); err != nil {
			return nil, err
		}

		// Copy stock PS1 F_<STAGE>.BIN to temp input so stitch reads untouched stock tileset.
		ps1FStage := filepath.Join(dataDir, "ST", st.upper, "F_"+st.upper+".BIN")
		tmpFStage := filepath.Join(tmpRoot, "ps1_f", "F_"+st.upper+".BIN")
		if err := atomicCopyFile(ps1FStage, tmpFStage); err != nil {
			return nil, fmt.Errorf("read PS1 %s: %w", ps1FStage, err)
		}

		stampPath := filepath.Join(stitchRoot, st.stage+".stamp")
		if err := os.MkdirAll(filepath.Dir(stampPath), 0755); err != nil {
			return nil, err
		}
		cmd := exec.Command(saturnAssetsExe,
			"map", st.cmdName,
			filepath.Join(discDir, st.prg),
			filepath.Join(discDir, st.mapFile),
			ps1AssetDir,
			tmpFStage,
			stampPath,
		)
		hideCmdWindow(cmd)
		if out, err := cmd.CombinedOutput(); err != nil {
			return nil, fmt.Errorf("saturn-assets %s failed: %w\n%s", st.cmdName, err, string(out))
		}
		stitchedBin := filepath.Join(stitchRoot, "disks", "us", "ST", st.upper, "F_"+st.upper+".BIN")
		if err := atomicCopyFile(stitchedBin, ps1FStage); err != nil {
			return nil, fmt.Errorf("install stitched F_%s.BIN: %w", st.upper, err)
		}
	}

	// 5. Render Saturn SFX & music WAVs.
	if progress != nil {
		progress(85, "Converting Saturn stage sounds and music...")
	}
	if err := BuildSaturnAudio(discDir, dataDir, saturnAssetsExe, saturnSfxExe, filepath.Join(tmpRoot, "audio"), logFn); err != nil {
		return nil, fmt.Errorf("saturn audio: %w", err)
	}

	if progress != nil {
		progress(100, "Saturn data complete.")
	}
	return &SaturnReport{
		DiscID:          info.DiscID,
		IsPatched:       info.IsPatched,
		StitchesWritten: len(stitchSpecs),
		StagesConverted: len(stageSpecs),
		MariaCopied:     mariaCopied,
		HorseWritten:    true,
	}, nil
}
