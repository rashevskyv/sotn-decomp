package main

import (
	"bytes"
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"unicode"

	"github.com/xeeynamo/sotn-decomp/tools/sotn-disk/iso9660"
)

const maxISOReadBytes = 1 << 30 // 1 GiB cap for single ISO/CSO entry reads

var syncPattern = []byte{
	0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
	0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00,
}

type CueTrack struct {
	File       string
	ID         string
	Mode       string
	Index01LBA int64
	HasIndex01 bool
}

type DiscSource struct {
	Path       string
	BinPath    string
	file       *os.File
	FileSize   int64
	SectorSize int64
	DataOffset int64
	BaseOffset int64
	ISOMode    iso9660.TrackMode
	cleanup    func() // removes the temporary image, if one was made
}

func (d *DiscSource) ReadAt(p []byte, off int64) (int, error) {
	if off < 0 {
		return 0, errors.New("negative read offset")
	}
	return d.file.ReadAt(p, d.BaseOffset+off)
}

func (d *DiscSource) WriteAt(_ []byte, _ int64) (int, error) {
	return 0, errors.New("disc image is opened read-only")
}

func (d *DiscSource) Close() error {
	if d.file != nil {
		err := d.file.Close()
		d.file = nil
		if d.cleanup != nil {
			d.cleanup()
		}
		return err
	}
	return nil
}

func (d *DiscSource) ReadSector2048(lba int64) ([]byte, error) {
	off := d.BaseOffset + lba*d.SectorSize + d.DataOffset
	if off < 0 || off+2048 > d.FileSize {
		return nil, io.EOF
	}
	buf := make([]byte, 2048)
	n, err := d.file.ReadAt(buf, off)
	if err != nil && err != io.EOF {
		return nil, err
	}
	if n < 2048 {
		return nil, io.EOF
	}
	return buf, nil
}

func ParseCue(cuePath string) ([]CueTrack, error) {
	raw, err := os.ReadFile(cuePath)
	if err != nil {
		return nil, fmt.Errorf("cannot open CUE file: %w", err)
	}
	raw = bytes.TrimPrefix(raw, []byte{0xEF, 0xBB, 0xBF})

	lines := strings.Split(string(raw), "\n")
	tracks := make([]CueTrack, 0)
	currentFile := ""
	var current *CueTrack

	for _, line := range lines {
		tokens := tokenizeCueLine(line)
		if len(tokens) < 2 {
			continue
		}
		kw := strings.ToUpper(tokens[0])
		switch kw {
		case "FILE":
			if len(tokens) < 3 {
				return nil, fmt.Errorf("invalid FILE line in CUE: %q", strings.TrimSpace(line))
			}
			if !strings.Contains(line, "\"") && len(tokens) > 3 {
				currentFile = strings.Join(tokens[1:len(tokens)-1], " ")
			} else {
				currentFile = tokens[1]
			}
			if strings.HasPrefix(strings.ReplaceAll(currentFile, "\\", "/"), "//") {
				return nil, fmt.Errorf("the CUE sheet points to a network path, which is not allowed: %q", currentFile)
			}
		case "TRACK":
			if len(tokens) < 3 {
				return nil, fmt.Errorf("invalid TRACK line in CUE: %q", strings.TrimSpace(line))
			}
			if currentFile == "" {
				return nil, errors.New("TRACK appears before FILE in CUE sheet")
			}
			if current != nil {
				tracks = append(tracks, *current)
			}
			current = &CueTrack{
				File: currentFile,
				ID:   tokens[1],
				Mode: strings.ToUpper(tokens[2]),
			}
		case "INDEX":
			if current != nil && len(tokens) >= 3 && (tokens[1] == "01" || tokens[1] == "1") {
				lba, err := parseCueMSF(tokens[2])
				if err != nil {
					return nil, fmt.Errorf("invalid INDEX 01 timestamp %q in CUE: %w", tokens[2], err)
				}
				current.Index01LBA = lba
				current.HasIndex01 = true
			}
		}
	}
	if current != nil {
		tracks = append(tracks, *current)
	}
	if len(tracks) == 0 {
		return nil, errors.New("CUE sheet contains no tracks")
	}
	return tracks, nil
}

func parseCueMSF(msf string) (int64, error) {
	parts := strings.Split(msf, ":")
	if len(parts) != 3 {
		return 0, fmt.Errorf("expected MM:SS:FF, got %q", msf)
	}
	m, err := strconv.ParseInt(parts[0], 10, 64)
	if err != nil || m < 0 {
		return 0, fmt.Errorf("bad minutes %q", parts[0])
	}
	s, err := strconv.ParseInt(parts[1], 10, 64)
	if err != nil || s < 0 || s >= 60 {
		return 0, fmt.Errorf("bad seconds %q", parts[1])
	}
	f, err := strconv.ParseInt(parts[2], 10, 64)
	if err != nil || f < 0 || f >= 75 {
		return 0, fmt.Errorf("bad frames %q", parts[2])
	}
	return (m*60+s)*75 + f, nil
}

func tokenizeCueLine(line string) []string {
	tokens := make([]string, 0, 4)
	var sb strings.Builder
	inQuotes := false
	hasToken := false
	for _, ch := range strings.TrimSpace(line) {
		if !inQuotes && unicode.IsSpace(ch) {
			if hasToken {
				tokens = append(tokens, sb.String())
				sb.Reset()
				hasToken = false
			}
		} else if ch == '"' {
			inQuotes = !inQuotes
			hasToken = true
		} else {
			sb.WriteRune(ch)
			hasToken = true
		}
	}
	if hasToken {
		tokens = append(tokens, sb.String())
	}
	return tokens
}

func resolveCueRef(cuePath, refFile string) string {
	norm := strings.ReplaceAll(refFile, "\\", string(filepath.Separator))
	norm = strings.ReplaceAll(norm, "/", string(filepath.Separator))
	if filepath.IsAbs(norm) {
		return norm
	}
	return filepath.Join(filepath.Dir(cuePath), norm)
}

// OpenDiscSource opens a PlayStation or Saturn image in any accepted format.
func OpenDiscSource(inputPath string, preferCueMode bool) (*DiscSource, error) {
	if strings.TrimSpace(inputPath) == "" {
		return nil, errors.New("no disc image path selected")
	}
	plain, cleanup, err := prepareDisc(inputPath, false)
	if err != nil {
		return nil, err
	}
	src, err := openPlainDisc(plain, preferCueMode)
	if err != nil {
		cleanup()
		return nil, err
	}
	src.Path = inputPath
	forget := closeAtExit(src.Close)
	src.cleanup = func() { cleanup(); forget() }
	return src, nil
}

func openPlainDisc(inputPath string, preferCueMode bool) (*DiscSource, error) {
	st, err := os.Stat(inputPath)
	if err != nil {
		if os.IsNotExist(err) {
			return nil, fmt.Errorf("file does not exist: %s", inputPath)
		}
		return nil, err
	}
	if st.IsDir() {
		return nil, fmt.Errorf("expected a disc image file, got folder: %s", inputPath)
	}

	ext := strings.ToLower(filepath.Ext(inputPath))
	if ext == ".cue" || (st.Size() < 65536 && ext != ".bin" && ext != ".iso") {
		tracks, err := ParseCue(inputPath)
		if err != nil {
			return nil, err
		}
		track := tracks[0]
		for _, t := range tracks {
			if t.ID == "01" || t.ID == "1" {
				track = t
				break
			}
		}
		if track.ID != "01" && track.ID != "1" {
			return nil, fmt.Errorf("CUE sheet is missing TRACK 01 (first track is %s)", track.ID)
		}

		binPath := resolveCueRef(inputPath, track.File)
		binStat, err := os.Stat(binPath)
		if err != nil {
			if os.IsNotExist(err) {
				return nil, fmt.Errorf("missing .bin file %q next to %s", track.File, filepath.Base(inputPath))
			}
			return nil, fmt.Errorf("cannot open %q: %w", track.File, err)
		}

		var sectorSize, dataOffset int64
		var isoMode iso9660.TrackMode
		switch track.Mode {
		case "MODE2/2352":
			sectorSize, dataOffset, isoMode = 2352, 24, iso9660.TrackMode2_2352
		case "MODE1/2352":
			sectorSize, dataOffset, isoMode = 2352, 16, iso9660.TrackMode1_2048
		case "MODE1/2048":
			sectorSize, dataOffset, isoMode = 2048, 0, iso9660.TrackMode1_2048
		default:
			return nil, fmt.Errorf("TRACK 01 has unsupported mode %q (expected MODE2/2352 or MODE1/2352)", track.Mode)
		}

		var baseOffset int64
		if track.HasIndex01 {
			baseOffset = track.Index01LBA * sectorSize
		}
		if baseOffset+17*sectorSize > binStat.Size() {
			return nil, fmt.Errorf("disc binary %q is too small (%d bytes) or truncated", track.File, binStat.Size())
		}

		f, err := os.Open(binPath)
		if err != nil {
			return nil, fmt.Errorf("cannot open %q for reading: %w", binPath, err)
		}
		return &DiscSource{
			Path:       inputPath,
			BinPath:    binPath,
			file:       f,
			FileSize:   binStat.Size(),
			SectorSize: sectorSize,
			DataOffset: dataOffset,
			BaseOffset: baseOffset,
			ISOMode:    isoMode,
		}, nil
	}

	if st.Size() < 17*2048 {
		return nil, fmt.Errorf("disc image %s is too small (%d bytes)", filepath.Base(inputPath), st.Size())
	}
	f, err := os.Open(inputPath)
	if err != nil {
		return nil, fmt.Errorf("cannot open %s for reading: %w", filepath.Base(inputPath), err)
	}
	head := make([]byte, 24)
	if _, err := f.ReadAt(head, 0); err != nil {
		f.Close()
		return nil, fmt.Errorf("cannot read header of %s: %w", filepath.Base(inputPath), err)
	}

	sectorSize, dataOffset, isoMode := int64(2048), int64(0), iso9660.TrackMode1_2048
	if bytes.Equal(head[:12], syncPattern) {
		sectorSize = 2352
		if head[15] == 2 {
			dataOffset = 24
			isoMode = iso9660.TrackMode2_2352
		} else {
			dataOffset = 16
			isoMode = iso9660.TrackMode1_2048
		}
	} else if preferCueMode {
		sec16 := make([]byte, 2048)
		if _, err := f.ReadAt(sec16, 16*2048); err != nil || string(sec16[1:6]) != "CD001" {
			f.Close()
			return nil, fmt.Errorf("%s has no CD-ROM data track (if this is Track 2 audio, pick the .cue file or Track 1)", filepath.Base(inputPath))
		}
	}

	return &DiscSource{
		Path:       inputPath,
		BinPath:    inputPath,
		file:       f,
		FileSize:   st.Size(),
		SectorSize: sectorSize,
		DataOffset: dataOffset,
		BaseOffset: 0,
		ISOMode:    isoMode,
	}, nil
}
