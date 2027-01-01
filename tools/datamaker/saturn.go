package main

import (
	"crypto/sha1"
	"encoding/binary"
	"encoding/hex"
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

var ErrSaturnModified = errors.New("This Saturn image is modified (for example Dracula X Ultimate). Use the original Japanese disc T-9527G.")

var saturnRequiredHashes = map[string]string{
	"0.BIN":          "54c2e3e59f9f627bc0df6d9ab5acff4987fa4722",
	"GAME.PRG":       "f03234c4f21819d30d34b05aaa7e352702dca0dc",
	"MARIA.PRG":      "edd410154a6ff64127d9158e4fb52470b726a110",
	"MARIA.CHR":      "02c16c7b15c0aa40c0cc86b4515e2dc81359b16c",
	"WEAPON0.PRG":    "90a3f78a295622fa27c591c9a7b6c7115fe2cb4c",
	"WEAPON0.CHR":    "c59c29c2fc4b955af7206df11475a67acb881f85",
	"ALUCARD.PRG":    "8024fbf536d45ec76c94f5b7d35e8ef9c7d84f6a",
	"ALC_W.CHR":      "d765d40d49d3296b3f4df8a4f62269dcb111bc7e",
	"MAR_W.CHR":      "c72b2c2b67056d8e64e77d974bf31448d202375d",
	"RICHTER2.PRG":   "75e4856c5ef2e89e679f2ec59ff1403db979dcfd",
	"RICHTER2.CHR":   "7373ce969704a3dd2ba2984b3bc01040f451bf7b",
	"RIC_W2.CHR":     "c03a1dd232544b23b4562fafa8aa5b54c653b9f9",
	"STAGE_0X.PRG":   "82cba0b75a00284405ecd7f8483de9ba19962e9b",
	"STAGE_0X.CHR":   "688312cb9fa8d40ce153c9a47a677aa6f798b054",
	"STAGE_01.PRG":   "67b2fae5ab9e9e1660e43db3ec82a606ca14f3b3",
	"STAGE_01.MAP":   "a2af72903d5df85e7124eceb43178a41a6d4c5aa",
	"RSTAGE01.PRG":   "81ee206606c87e9766fe28a7fdb1334a23ab3e29",
	"RSTAGE01.MAP":   "2b84dff9de0a095b67a7977fb0b63a6d45f1fdb9",
	"STAGE_03.PRG":   "4369e9588f06421cace71eb6d20f54e1fb0577fa",
	"STAGE_03.MAP":   "40bf6515dd00ee2ad7f9ddf8a9c8eb08c051edf3",
	"RSTAGE03.PRG":   "db26ebbe27006cc08deabe5bee74305567825389",
	"RSTAGE03.MAP":   "e1e42b1826674fef4edc39848335f884f65bc339",
	"STAGE_09.PRG":   "19b9fcce411edd74e34d5deced6b1fcc96811500",
	"STAGE_9B.MAP":   "5edd9178bd6a1cf6821d22cd995f4eb0239ff714",
	"RSTAGE09.PRG":   "84c92427fdc34bc9cc990bfeff32845439ae1464",
	"RSTAGE9B.MAP":   "048dee788933b0acf52b96323d527df2930ba62a",
	"STAGE_15.PRG":   "2ab71ef2fbbc11436dc7ede879becb02afa6503c",
	"STAGE_15.MAP":   "d51cdec49b8a037651a32c9fd79f0a2b734e99cd",
	"STAGE_15.CHR":   "99a91b0f8b60c66ba2d1dd0000607d86c67a8de9",
	"STAGE_16.PRG":   "01b8b0ad143a9464b904242e8af09c2d90c54e65",
	"STAGE_16.MAP":   "1a4aad1705d7124cb4df0efdfc021058df205e36",
	"STAGE_16.CHR":   "5e56caf906e3002f38e283fc8b01bd7ddee49247",
	"RSTAGE15.PRG":   "199e48a49bdbde4f7da7437870f3d8007e87a930",
	"RSTAGE15.MAP":   "1dc09ed44880867b0468d0826d87a4a47fd38bd5",
	"RSTAGE15.CHR":   "9f7d271e83550bf9a4e122607b81d3df499fbf52",
	"RSTAGE16.PRG":   "f2b981b5f30ce0081b2248c7bf0fee37e30cf798",
	"RSTAGE16.MAP":   "6a8a484c12b3bc7e3d0aa0bf90d8116891083c6a",
	"RSTAGE16.CHR":   "c706a022a4a09629051ef578f5e5d4bff6f70528",
	"WARP.PRG":       "ebc09d976d67777a255c6a6015319acafb6eba47",
	"WARP.MAP":       "e07145e66d6e37db37b1bbae792b4d479a0306c9",
	"WARP.CHR":       "dd99d12d1dd83dfe5f6dea673c27fb98d5d8d551",
	"SD/SD25.PCM":    "1e0fb20db8cc7381b55b5eea0fdf1d3fa0a7a1d2",
	"SD/SD26.PCM":    "cfa87b3c6dee25e1e2ee6f2e6fe9449149a4f372",
	"SD/SD29.PCM":    "d5b6721a74f38a3de2de8e9535dbd5225452b30a",
	"SD/SD2B.PCM":    "126f0f75579328dd92a506cdc42f056e460a09bd",
	"SD/SD2C.PCM":    "c318cebf8e590e0028c8b6498f1141e4bd877682",
	"SD/SDD2.PCM":    "da962977273c867063511cc74eed51637b374f7c",
	"SD/SD_MARI.CRT": "e9ded0043bd2cbd9a6e8abbf79758975673b6e8d",
	"SD/SD_JO10.CRT": "a25b640b3bdc100d100fdf2baea40d0160a1ec4d",
	"SD/SD_TEI.CRT":  "86e702ea6aeb9868ed114fbd909b215bae0416da",
	"SD/SD_ROUG.CRT": "a4410ee5d71d2df7b8c6583671a4b3dbf3f5d871",
	"LOAD.MAP":       "34c98d20127e3fbb698993797b7a8814d2326c54",
	"RLOAD.MAP":      "7b4cab094299aff7679f27be646ada37257ea0cd",
}

type SaturnDiscInfo struct {
	DiscID string
	Files  map[string]SaturnFileEntry // upper-case slash path -> entry
	Source *DiscSource
}

type SaturnReport struct {
	DiscID          string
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
	exe, err := os.Executable()
	if err != nil {
		return ""
	}
	cand := filepath.Join(filepath.Dir(exe), exeName)
	if fileExists(cand) {
		return cand
	}
	return ""
}

// ExistingSaturnDirs returns Saturn-specific subdirectories currently present in dataDir.
func ExistingSaturnDirs(dataDir string) []string {
	checks := []string{
		"SATURN",
		filepath.Join("ST", "STAGE15"),
		filepath.Join("ST", "STAGE16"),
		filepath.Join("ST", "RSTAGE15"),
		filepath.Join("ST", "RSTAGE16"),
		filepath.Join("ST", "STAGEWARP"),
	}
	var found []string
	for _, rel := range checks {
		if st, err := os.Stat(filepath.Join(dataDir, rel)); err == nil && st.IsDir() {
			found = append(found, filepath.ToSlash(rel)+"/")
		}
	}
	return found
}

func installDirTree(srcRoot, dstRoot string) error {
	return filepath.WalkDir(srcRoot, func(path string, d os.DirEntry, err error) error {
		if err != nil {
			return err
		}
		if d.IsDir() {
			return nil
		}
		rel, err := filepath.Rel(srcRoot, path)
		if err != nil {
			return err
		}
		return atomicCopyFile(path, filepath.Join(dstRoot, rel))
	})
}

func readSaturnISOBytes(src *DiscSource, lba, length uint32) ([]byte, error) {
	if length == 0 {
		return nil, nil
	}
	if uint64(length) > maxISOReadBytes {
		return nil, fmt.Errorf("Saturn ISO read of %d bytes exceeds %d-byte limit", length, maxISOReadBytes)
	}
	sectors := (uint64(length) + 2047) / 2048
	if src == nil {
		return nil, errors.New("nil Saturn disc source")
	}
	if src.SectorSize > 0 && src.FileSize >= 0 {
		lastOff := src.BaseOffset + (int64(lba)+int64(sectors)-1)*src.SectorSize + src.DataOffset
		if lastOff < 0 || lastOff+2048 > src.FileSize {
			return nil, fmt.Errorf("Saturn ISO read of %d bytes at LBA %d exceeds image size %d", length, lba, src.FileSize)
		}
	}
	out := make([]byte, 0, int(sectors)*2048)
	for i := 0; i < int(sectors); i++ {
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

	for rel, wantSHA1 := range saturnRequiredHashes {
		entry, ok := files[strings.ToUpper(rel)]
		if !ok {
			return nil, fmt.Errorf("%w (missing %s)", ErrSaturnModified, rel)
		}
		data, err := readSaturnISOBytes(src, entry.LBA, entry.Length)
		if err != nil {
			return nil, fmt.Errorf("failed reading Saturn file %s: %w", rel, err)
		}
		sum := sha1.Sum(data)
		gotSHA1 := hex.EncodeToString(sum[:])
		if gotSHA1 != wantSHA1 {
			return nil, fmt.Errorf("%w (%s SHA-1 mismatch)", ErrSaturnModified, rel)
		}
	}

	cleanup = false
	return &SaturnDiscInfo{
		DiscID: discID,
		Files:  files,
		Source: src,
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
	return replaceFile(tmp, dst)
}

func ExtractSaturnJP(info *SaturnDiscInfo, outBase, saturnAssetsExe, saturnSfxExe, keepDir string, logFn func(string), progress func(pct int, msg string)) (*SaturnReport, error) {
	if saturnAssetsExe == "" {
		return nil, errors.New("missing helper saturn-assets.exe next to sotn-datamaker.exe (required for Saturn stages and stitches)")
	}
	dataDir := filepath.Join(outBase, "data")
	tmpRoot, err := os.MkdirTemp("", "sotn-dm-saturn-*")
	if err != nil {
		return nil, err
	}
	defer os.RemoveAll(tmpRoot)
	defer closeAtExit(func() error { return os.RemoveAll(tmpRoot) })()

	discDir := filepath.Join(tmpRoot, "disc")
	needed := make([]string, 0, len(saturnRequiredHashes))
	for rel := range saturnRequiredHashes {
		needed = append(needed, rel)
	}
	for _, stem := range saturnMusicStems() {
		rel := "SD/" + stem + ".PCM"
		if _, alreadyNeeded := saturnRequiredHashes[rel]; !alreadyNeeded {
			needed = append(needed, rel)
		}
	}
	if progress != nil {
		progress(5, "Reading Saturn disc files...")
	}
	if err := info.extractSubset(discDir, needed); err != nil {
		return nil, err
	}

	stageOutRoot := filepath.Join(tmpRoot, "stage_out")

	// 1. Copy runtime assets into the staging folder.
	mariaCopied := 0
	mariaFiles := []string{"MARIA.PRG", "MARIA.CHR", "MAR_W.CHR"}
	for i, f := range append(mariaFiles, "WEAPON0.PRG", "WEAPON0.CHR", "ALUCARD.PRG", "ALC_W.CHR",
		"RICHTER2.PRG", "RICHTER2.CHR", "RIC_W2.CHR") {
		if err := atomicCopyFile(filepath.Join(discDir, f), filepath.Join(stageOutRoot, "SATURN", f)); err != nil {
			return nil, err
		}
		if i < len(mariaFiles) {
			mariaCopied++
		}
	}

	// 2. Build HORSE.BIN into staging folder.
	if progress != nil {
		progress(15, "Building Saturn Maria HORSE.BIN...")
	}
	if err := BuildHorseBin(
		filepath.Join(discDir, "STAGE_0X.PRG"),
		filepath.Join(discDir, "STAGE_0X.CHR"),
		filepath.Join(discDir, "0.BIN"),
		filepath.Join(stageOutRoot, "SATURN", "HORSE.BIN"),
	); err != nil {
		return nil, fmt.Errorf("build HORSE.BIN: %w", err)
	}

	// 3. Convert the 5 Saturn stages into the staging folder.
	stageSpecs := []struct {
		outStage string
		srcStem  string
	}{
		{"STAGE15", "STAGE_15"},
		{"STAGE16", "STAGE_16"},
		{"RSTAGE15", "RSTAGE15"},
		{"RSTAGE16", "RSTAGE16"},
		{"STAGEWARP", "WARP"},
	}
	for idx, st := range stageSpecs {
		if progress != nil {
			progress(20+idx*8, "Converting Saturn stage "+st.outStage+"...")
		}
		stageOut := filepath.Join(stageOutRoot, "ST", st.outStage)
		if err := os.MkdirAll(stageOut, 0755); err != nil {
			return nil, err
		}
		cmd := exec.Command(saturnAssetsExe,
			"map", "convert-psx",
			filepath.Join(discDir, st.srcStem+".PRG"),
			filepath.Join(discDir, st.srcStem+".MAP"),
			stageOut,
			"--scale-model", "raster",
			// the Garden's PS1 stairs and stones
			"--ps1", dataDir,
		)
		hideCmdWindow(cmd)
		if out, err := cmd.CombinedOutput(); err != nil {
			return nil, fmt.Errorf("saturn-assets convert-psx %s failed: %w\n%s", st.outStage, err, string(out))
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
		stageStitched := filepath.Join(stageOutRoot, "ST", st.upper, "F_"+st.upper+".BIN")
		if err := atomicCopyFile(stitchedBin, stageStitched); err != nil {
			return nil, fmt.Errorf("stage stitched F_%s.BIN: %w", st.upper, err)
		}
	}

	// 5. Render Saturn SFX & music WAVs into staging folder.
	if progress != nil {
		progress(85, "Converting Saturn stage sounds and music...")
	}
	if err := BuildSaturnAudio(discDir, stageOutRoot, saturnAssetsExe, saturnSfxExe, filepath.Join(tmpRoot, "audio"), logFn); err != nil {
		return nil, fmt.Errorf("saturn audio: %w", err)
	}

	// 6. Install all completed Saturn outputs atomically after every step succeeded.
	if progress != nil {
		progress(95, "Installing Saturn data...")
	}
	if err := installDirTree(stageOutRoot, dataDir); err != nil {
		return nil, fmt.Errorf("install Saturn data: %w", err)
	}

	// The castle map pictures need the stitched stages and the converted ones
	// (tools/castlemap/make.py --saturn). Without them only the PS1 rooms are drawn.
	if keepDir != "" {
		err := os.MkdirAll(filepath.Join(keepDir, "data"), 0755)
		if err == nil {
			err = replaceFile(stitchRoot, filepath.Join(keepDir, "saturn_stitches"))
		}
		if err == nil {
			err = replaceFile(filepath.Join(stageOutRoot, "ST"), filepath.Join(keepDir, "data", "ST"))
		}
		if err != nil {
			logFn(fmt.Sprintf("Warning: the map pictures will have no Saturn rooms: %v", err))
		}
	}

	if progress != nil {
		progress(100, "Saturn data complete.")
	}
	return &SaturnReport{
		DiscID:          info.DiscID,
		StitchesWritten: len(stitchSpecs),
		StagesConverted: len(stageSpecs),
		MariaCopied:     mariaCopied,
		HorseWritten:    true,
	}, nil
}
