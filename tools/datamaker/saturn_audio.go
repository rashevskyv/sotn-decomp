package main

import (
	"bytes"
	_ "embed"
	"encoding/binary"
	"encoding/json"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
)

const (
	satLoadAddr       = 0x06004080
	satSoundFilesOff  = 0x3D20C
	satSoundFileCount = 57
	satSoundFileSize  = 17
	satSfxConfigsOff  = 0x3D5D5
	satSfxFirst       = 0x600
	satStageFilesOff  = 0x43798
	satStageFileCount = 100
	satStageFileSize  = 24
	satStageBank      = 2

	satHorseTableAddr = 0x0603AA24
	satAudioQuiet     = 8
	satAudioTail      = 441
)

func floorDiv(a, b int) int {
	q := a / b
	r := a % b
	if r != 0 && (r < 0) != (b < 0) {
		q--
	}
	return q
}

func satSoundFiles(game []byte) []string {
	out := make([]string, 0, satSoundFileCount)
	for i := 0; i < satSoundFileCount; i++ {
		off := satSoundFilesOff + i*satSoundFileSize
		if off+16 > len(game) {
			break
		}
		rec := game[off : off+16]
		if idx := bytes.IndexByte(rec, 0); idx >= 0 {
			rec = rec[:idx]
		}
		out = append(out, string(rec))
	}
	return out
}

func satStagePackage(game []byte, overlay string) string {
	files := satSoundFiles(game)
	for i := 0; i < satStageFileCount; i++ {
		rec := satStageFilesOff + i*satStageFileSize
		if rec+0x10 > len(game) {
			continue
		}
		nameAt := int(binary.BigEndian.Uint32(game[rec:rec+4])) - satLoadAddr
		cmd := int(binary.BigEndian.Uint32(game[rec+0x0C : rec+0x10]))
		if nameAt < 0 || nameAt >= len(game) || cmd < 0xB00 || cmd >= 0xB00+len(files) {
			continue
		}
		end := bytes.IndexByte(game[nameAt:], 0)
		if end < 0 {
			continue
		}
		if string(game[nameAt:nameAt+end]) == overlay {
			return files[cmd-0xB00]
		}
	}
	return ""
}

func satSfxBank(game []byte, sfx int) byte {
	off := satSfxConfigsOff + (sfx-satSfxFirst)*5
	if off < 0 || off >= len(game) {
		return 0xFF
	}
	return game[off]
}

func writeWAVAtomic(outPath string, frames []byte, channels, rate int) error {
	if err := os.MkdirAll(filepath.Dir(outPath), 0755); err != nil {
		return err
	}
	var buf bytes.Buffer
	dataSize := uint32(len(frames))
	buf.WriteString("RIFF")
	_ = binary.Write(&buf, binary.LittleEndian, uint32(36+dataSize))
	buf.WriteString("WAVE")
	buf.WriteString("fmt ")
	_ = binary.Write(&buf, binary.LittleEndian, uint32(16))
	_ = binary.Write(&buf, binary.LittleEndian, uint16(1))
	_ = binary.Write(&buf, binary.LittleEndian, uint16(channels))
	_ = binary.Write(&buf, binary.LittleEndian, uint32(rate))
	_ = binary.Write(&buf, binary.LittleEndian, uint32(rate*channels*2))
	_ = binary.Write(&buf, binary.LittleEndian, uint16(channels*2))
	_ = binary.Write(&buf, binary.LittleEndian, uint16(16))
	buf.WriteString("data")
	_ = binary.Write(&buf, binary.LittleEndian, dataSize)
	buf.Write(frames)

	tmp := outPath + ".dm_tmp"
	if err := os.WriteFile(tmp, buf.Bytes(), 0644); err != nil {
		_ = os.Remove(tmp)
		return err
	}
	return os.Rename(tmp, outPath)
}

func readWAV(path string) (channels, rate int, frames []byte, err error) {
	raw, err := os.ReadFile(path)
	if err != nil {
		return 0, 0, nil, err
	}
	if len(raw) < 12 || string(raw[0:4]) != "RIFF" || string(raw[8:12]) != "WAVE" {
		return 0, 0, nil, fmt.Errorf("not a WAV file: %s", path)
	}
	off := 12
	var gotFmt, gotData bool
	for off+8 <= len(raw) {
		id := string(raw[off : off+4])
		size := int(binary.LittleEndian.Uint32(raw[off+4 : off+8]))
		off += 8
		if off+size > len(raw) {
			return 0, 0, nil, fmt.Errorf("truncated WAV chunk %q in %s", id, path)
		}
		chunk := raw[off : off+size]
		switch id {
		case "fmt ":
			if len(chunk) < 16 {
				return 0, 0, nil, fmt.Errorf("short fmt chunk in %s", path)
			}
			channels = int(binary.LittleEndian.Uint16(chunk[2:4]))
			rate = int(binary.LittleEndian.Uint32(chunk[4:8]))
			gotFmt = true
		case "data":
			frames = chunk
			gotData = true
		}
		off += size
		if size%2 == 1 {
			off++
		}
	}
	if !gotFmt || !gotData || channels <= 0 {
		return 0, 0, nil, fmt.Errorf("incomplete WAV chunks in %s", path)
	}
	return channels, rate, frames, nil
}

func trimWAVSilence(frames []byte, channels int) []byte {
	nSamples := len(frames) / 2
	last := -1
	for i := nSamples - 1; i >= 0; i-- {
		s := int(int16(binary.LittleEndian.Uint16(frames[i*2 : i*2+2])))
		if s < 0 {
			s = -s
		}
		if s > satAudioQuiet {
			last = i / channels
			break
		}
	}
	if last < 0 {
		return nil
	}
	totalFrames := nSamples / channels
	end := last + 1 + satAudioTail
	if end > totalFrames {
		end = totalFrames
	}
	return frames[:end*channels*2]
}

func pcm8ToStereo44100(data []byte, rate int) []byte {
	nOut := (len(data) * 44100) / rate
	out := make([]byte, nOut*4)
	for i := 0; i < nOut; i++ {
		j := (i * rate) / 44100
		fr := (i * rate) % 44100
		a := int(int8(data[j]))
		nextIdx := j + 1
		if nextIdx >= len(data) {
			nextIdx = len(data) - 1
		}
		b := int(int8(data[nextIdx]))
		v := int16(floorDiv(a*(44100-fr)+b*fr, 44100) * 256)
		binary.LittleEndian.PutUint16(out[i*4:i*4+2], uint16(v))
		binary.LittleEndian.PutUint16(out[i*4+2:i*4+4], uint16(v))
	}
	return out
}

func convertHorseAudio(discDir, dataDir string, game []byte, logFn func(string)) error {
	srcPath := filepath.Join(discDir, "SD", "SDD2.PCM")
	pcm, err := os.ReadFile(srcPath)
	if err != nil {
		if os.IsNotExist(err) {
			if logFn != nil {
				logFn("Saturn audio: SD/SDD2.PCM missing, horse ride SFX skipped")
			}
			return nil
		}
		return err
	}
	clips := []struct {
		sfx, clip int
	}{
		{0x5DB, 1},
		{0x5DC, 2},
	}
	for _, c := range clips {
		rec := satHorseTableAddr - satLoadAddr + (c.clip-1)*12
		if rec+12 > len(game) {
			continue
		}
		start := int(binary.BigEndian.Uint32(game[rec : rec+4]))
		length := int(binary.BigEndian.Uint32(game[rec+4 : rec+8]))
		rate := int(binary.BigEndian.Uint16(game[rec+8 : rec+10]))
		if rate < 4000 || rate > 44100 || length <= 0 || start+length > len(pcm) {
			if logFn != nil {
				logFn(fmt.Sprintf("Saturn audio: odd horse clip %03X record, skipped", c.sfx))
			}
			continue
		}
		frames := pcm8ToStereo44100(pcm[start:start+length], rate)
		outPath := filepath.Join(dataDir, "SATURN", "sfx", fmt.Sprintf("%03X.wav", c.sfx))
		if err := writeWAVAtomic(outPath, frames, 2, 44100); err != nil {
			return err
		}
	}
	return nil
}

func convertCrtSfx(discDir, zeroBin, crtName string, bank byte, ids []int, outDir, playerExe, tmpDir, stageLabel string, logFn func(string)) (int, error) {
	crtPath := filepath.Join(discDir, "SD", crtName)
	commonPath := filepath.Join(discDir, "SD", "SD_JO10.CRT")
	if _, err := os.Stat(crtPath); err != nil {
		if logFn != nil {
			logFn(fmt.Sprintf("Saturn audio: %s missing, %s SFX skipped", crtName, stageLabel))
		}
		return 0, nil
	}
	if _, err := os.Stat(commonPath); err != nil {
		if logFn != nil {
			logFn(fmt.Sprintf("Saturn audio: SD_JO10.CRT missing, %s SFX skipped", stageLabel))
		}
		return 0, nil
	}
	game, err := os.ReadFile(zeroBin)
	if err != nil {
		return 0, err
	}
	done := 0
	for _, sfx := range ids {
		if satSfxBank(game, sfx) != bank {
			continue
		}
		rawWav := filepath.Join(tmpDir, fmt.Sprintf("%s_%03X.wav", stageLabel, sfx))
		cmd := exec.Command(playerExe,
			"render",
			"--game-bin", zeroBin,
			"--crt", crtPath,
			"--sfx", fmt.Sprintf("0x%x", sfx),
			"--seconds", "4.0",
			"--output", rawWav,
		)
		hideCmdWindow(cmd)
		outBytes, runErr := cmd.CombinedOutput()
		exitCode := 0
		if runErr != nil {
			if ee, ok := runErr.(*exec.ExitError); ok {
				exitCode = ee.ExitCode()
			} else {
				return done, fmt.Errorf("saturn-sfx failed on %03X: %w", sfx, runErr)
			}
		}
		if (exitCode != 0 && exitCode != 3) || !fileExists(rawWav) {
			if logFn != nil {
				logFn(fmt.Sprintf("Saturn audio: saturn-sfx failed on %s %03X (%d): %s", stageLabel, sfx, exitCode, strings.TrimSpace(string(outBytes))))
			}
			continue
		}
		ch, rate, frames, err := readWAV(rawWav)
		_ = os.Remove(rawWav)
		if err != nil {
			if logFn != nil {
				logFn(fmt.Sprintf("Saturn audio: bad WAV for %s %03X: %v", stageLabel, sfx, err))
			}
			continue
		}
		trimmed := trimWAVSilence(frames, ch)
		if trimmed == nil {
			continue
		}
		dst := filepath.Join(outDir, fmt.Sprintf("%03X.wav", sfx))
		if err := writeWAVAtomic(dst, trimmed, ch, rate); err != nil {
			return done, err
		}
		done++
	}
	return done, nil
}

func convertMusicTrack(discDir, outDir, sourcePCM string, musicID int, assetsExe, tmpDir string, writeLoop bool, logFn func(string)) (int, error) {
	src := filepath.Join(discDir, "SD", sourcePCM)
	if !fileExists(src) {
		if logFn != nil {
			logFn(fmt.Sprintf("Saturn audio: %s missing, music %03X skipped", sourcePCM, musicID))
		}
		return 0, nil
	}
	work := filepath.Join(tmpDir, "music_"+sourcePCM)
	defer os.RemoveAll(work)
	cmd := exec.Command(assetsExe, "audio", "extract", "stereo", src, work)
	hideCmdWindow(cmd)
	if out, err := cmd.CombinedOutput(); err != nil {
		if logFn != nil {
			logFn(fmt.Sprintf("Saturn audio: %s decode failed: %v (%s)", sourcePCM, err, strings.TrimSpace(string(out))))
		}
		return 0, nil
	}
	manifestBytes, err := os.ReadFile(filepath.Join(work, "manifest.json"))
	if err != nil {
		return 0, err
	}
	var manifest struct {
		Samples int `json:"samples"`
		Header  *struct {
			LoopPoint *int `json:"loop_point"`
		} `json:"header"`
	}
	if err := json.Unmarshal(manifestBytes, &manifest); err != nil {
		return 0, err
	}
	frames := manifest.Samples / 2
	if err := os.MkdirAll(outDir, 0755); err != nil {
		return 0, err
	}
	name := fmt.Sprintf("%d.wav", musicID)
	if writeLoop {
		name = fmt.Sprintf("%03X.wav", musicID)
	}
	dstWav := filepath.Join(outDir, name)
	tmpWav := dstWav + ".dm_tmp"
	wavData, err := os.ReadFile(filepath.Join(work, "audio.wav"))
	if err != nil {
		return 0, err
	}
	if err := os.WriteFile(tmpWav, wavData, 0644); err != nil {
		_ = os.Remove(tmpWav)
		return 0, err
	}
	if err := os.Rename(tmpWav, dstWav); err != nil {
		_ = os.Remove(tmpWav)
		return 0, err
	}
	if !writeLoop {
		return 1, nil
	}
	var loopsText string
	if manifest.Header != nil && manifest.Header.LoopPoint != nil && *manifest.Header.LoopPoint < frames {
		loopsText = fmt.Sprintf("%03X 0 %d %d\n", musicID, *manifest.Header.LoopPoint, frames)
	}
	loopsPath := filepath.Join(outDir, "loops.txt")
	tmpLoops := loopsPath + ".dm_tmp"
	if err := os.WriteFile(tmpLoops, []byte(loopsText), 0644); err != nil {
		_ = os.Remove(tmpLoops)
		return 0, err
	}
	if err := os.Rename(tmpLoops, loopsPath); err != nil {
		_ = os.Remove(tmpLoops)
		return 0, err
	}
	return 1, nil
}

//go:embed music_hall_tracks.inc
var musicHallTable string

type musicHallTrack struct {
	number int
	pcm    string
}

func musicHallTracks() []musicHallTrack {
	var tracks []musicHallTrack
	for _, line := range strings.Split(musicHallTable, "\n") {
		var track musicHallTrack
		if _, err := fmt.Sscanf(line, "MUSIC_HALL_TRACK(%d, %q,", &track.number, &track.pcm); err == nil {
			tracks = append(tracks, track)
		}
	}
	return tracks
}

func BuildSaturnAudio(discDir, dataDir, assetsExe, playerExe, tmpDir string, logFn func(string)) error {
	zeroBin := filepath.Join(discDir, "0.BIN")
	game, err := os.ReadFile(zeroBin)
	if err != nil {
		if logFn != nil {
			logFn("Saturn audio: 0.BIN missing, audio skipped")
		}
		return nil
	}
	if err := convertHorseAudio(discDir, dataDir, game, logFn); err != nil {
		return err
	}

	if assetsExe != "" {
		if _, err := convertMusicTrack(discDir, filepath.Join(dataDir, "ST", "STAGE15", "music"), "SD2B.PCM", 0x535, assetsExe, tmpDir, true, logFn); err != nil {
			return err
		}
		if _, err := convertMusicTrack(discDir, filepath.Join(dataDir, "SATURN", "music"), "SD2C.PCM", 0x537, assetsExe, tmpDir, true, logFn); err != nil {
			return err
		}
		tracks := musicHallTracks()
		dir := filepath.Join(dataDir, "SATURN", "music_hall")
		count := 0
		for _, track := range tracks {
			n, err := convertMusicTrack(discDir, dir, track.pcm, track.number, assetsExe, tmpDir, false, logFn)
			if err != nil {
				return err
			}
			count += n
		}
		if logFn != nil {
			logFn(fmt.Sprintf("Saturn audio: rendered %d/%d Music Hall WAVs.", count, len(tracks)))
		}
	}

	if playerExe == "" {
		if logFn != nil {
			logFn("Note: saturn-sfx not found; sequenced Saturn SFX skipped (PS1 stand-ins will play).")
		}
		return nil
	}

	stageSpecs := []struct {
		stage   string
		overlay string
		ids     []int
	}{
		{"STAGE15", "STAGE_15.PRG", []int{0x8F7, 0x8F8, 0x8FA, 0x8FB, 0x8FC, 0x8FD, 0x8FE, 0x8FF, 0x90B, 0x90C, 0x90D, 0x90E, 0x90F, 0x911, 0x912, 0x913}},
		{"STAGE16", "STAGE_16.PRG", []int{0x8FE, 0x8FF, 0x900, 0x901, 0x903}},
	}
	totalSfx := 0
	for _, st := range stageSpecs {
		crt := satStagePackage(game, st.overlay)
		if crt == "" {
			if logFn != nil {
				logFn(fmt.Sprintf("Saturn audio: %s not in 0.BIN stage table, skipped", st.overlay))
			}
			continue
		}
		n, err := convertCrtSfx(discDir, zeroBin, crt, satStageBank, st.ids, filepath.Join(dataDir, "ST", st.stage, "sfx"), playerExe, tmpDir, st.stage, logFn)
		if err != nil {
			return err
		}
		totalSfx += n
	}

	var mariaIDs []int
	for id := 0x700; id < 0x730; id++ {
		if satSfxBank(game, id) == 1 {
			mariaIDs = append(mariaIDs, id)
		}
	}
	nMaria, err := convertCrtSfx(discDir, zeroBin, "SD_MARI.CRT", 1, mariaIDs, filepath.Join(dataDir, "SATURN", "sfx"), playerExe, tmpDir, "Maria", logFn)
	if err != nil {
		return err
	}
	totalSfx += nMaria
	if logFn != nil {
		logFn(fmt.Sprintf("Saturn audio: rendered %d sequenced SFX WAVs + horse & music tracks.", totalSfx))
	}
	return nil
}

func fileExists(p string) bool {
	st, err := os.Stat(p)
	return err == nil && !st.IsDir()
}
