package main

import (
	"bytes"
	"crypto/sha256"
	_ "embed"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"os"
	"os/exec"
	"path"
	"path/filepath"
	"runtime"
	"sort"
	"strconv"
	"strings"
	"sync"
)

const (
	voiceSampleRate    = 37800
	voiceBytesPerSec   = voiceSampleRate * 2
	voiceDurationTolMs = 100
	ManifestVoiceJP    = "manifest_voice_jp.json"
	ManifestVoicePSPEN = "manifest_voice_pspen.json"
)

//go:embed voice_jp.json
var voiceListJP []byte

//go:embed voice_psp.json
var voiceListPSP []byte

type voiceManifestJSON struct {
	Pack  string          `json:"pack"`
	Clips []VoiceClipSpec `json:"clips"`
}

type VoiceClipSpec struct {
	PS1USID    string  `json:"ps1_us_id"`
	SourceFile string  `json:"source_file"`
	Offset     int64   `json:"offset"` // Ignored when reading ISO; retained only for JSON schema compatibility.
	Size       uint32  `json:"size"`
	SHA256     string  `json:"sha256"`
	GainDB     float64 `json:"gain_db"`
	DurationMs int     `json:"duration_ms"`
	SoundID    int     `json:"-"`
	IDHex      string  `json:"-"`
}

type VoiceSetReport struct {
	SetName         string
	TotalClips      int
	Extracted       int
	SkippedMissing  int
	SkippedMismatch int
	SkippedError    int
	TotalBytes      int64
	FirstErrors     []string
}

func (r *VoiceSetReport) DurationSeconds() float64 {
	return float64(r.TotalBytes) / float64(voiceBytesPerSec)
}

type VoiceExtractReport struct {
	Sets []VoiceSetReport
}

func (r *VoiceExtractReport) TotalExtracted() int {
	n := 0
	for _, s := range r.Sets {
		n += s.Extracted
	}
	return n
}

// loadVoiceList reads the clip list of a voice set ("jp" or "psp"): the user's file, or with no path the built-in list.
func loadVoiceList(setName, manifestPath string) ([]VoiceClipSpec, error) {
	if manifestPath != "" {
		clips, _, err := ParseVoiceManifest(manifestPath)
		return clips, err
	}
	raw := voiceListJP
	if setName == "psp" {
		raw = voiceListPSP
	}
	clips, _, err := parseVoiceManifest("(built-in "+setName+")", raw)
	return clips, err
}

func ParseVoiceManifest(manifestPath string) ([]VoiceClipSpec, string, error) {
	raw, err := os.ReadFile(manifestPath)
	if err != nil {
		return nil, "", fmt.Errorf("read voice manifest %s: %w", manifestPath, err)
	}
	return parseVoiceManifest(manifestPath, raw)
}

func parseVoiceManifest(manifestPath string, raw []byte) ([]VoiceClipSpec, string, error) {
	var doc voiceManifestJSON
	if err := json.Unmarshal(raw, &doc); err != nil {
		return nil, "", fmt.Errorf("parse voice manifest %s: %w", manifestPath, err)
	}
	if len(doc.Clips) == 0 {
		return nil, doc.Pack, fmt.Errorf("voice manifest %s has no clips", manifestPath)
	}
	seen := make(map[int]struct{}, len(doc.Clips))
	for i := range doc.Clips {
		c := &doc.Clips[i]
		idStr := strings.TrimSpace(c.PS1USID)
		idStr = strings.TrimPrefix(strings.TrimPrefix(idStr, "0x"), "0X")
		id64, err := strconv.ParseInt(idStr, 16, 32)
		if err != nil {
			return nil, doc.Pack, fmt.Errorf("%s: invalid ps1_us_id %q", manifestPath, c.PS1USID)
		}
		id := int(id64)
		if id < 0x358 || id > 0x534 {
			return nil, doc.Pack, fmt.Errorf("%s: id 0x%X is not a voice id", manifestPath, id)
		}
		if _, dup := seen[id]; dup {
			return nil, doc.Pack, fmt.Errorf("%s: duplicate ps1_us_id 0x%03X", manifestPath, id)
		}
		seen[id] = struct{}{}
		c.SoundID = id
		c.IDHex = fmt.Sprintf("%03X", id)
		c.SHA256 = strings.ToLower(strings.TrimSpace(c.SHA256))
	}
	return doc.Clips, doc.Pack, nil
}

func findManifestsInDir(dir string) (jpPath, pspPath string) {
	if dir == "" {
		return "", ""
	}
	for _, base := range []string{dir, filepath.Join(dir, "voice_manifests")} {
		if jpPath == "" {
			cand := filepath.Join(base, ManifestVoiceJP)
			if fileExists(cand) {
				jpPath = cand
			}
		}
		if pspPath == "" {
			cand := filepath.Join(base, ManifestVoicePSPEN)
			if fileExists(cand) {
				pspPath = cand
			}
		}
	}
	return jpPath, pspPath
}

// ResolveVoiceManifests locates JP and PSP-EN voice manifests from explicit inputs,
// a user-chosen manifest file or directory, or files/voice_manifests/ next to exeDir.
func ResolveVoiceManifests(exeDir, dirOrFile, jpInput, pspInput string) (jpPath, pspPath string, autoDetected bool) {
	resolveOne := func(in, expectedName string) string {
		in = strings.TrimSpace(in)
		if in == "" {
			return ""
		}
		st, err := os.Stat(in)
		if err != nil {
			return in
		}
		if st.IsDir() {
			j, p := findManifestsInDir(in)
			if expectedName == ManifestVoiceJP {
				return j
			}
			return p
		}
		return in
	}

	jpPath = resolveOne(jpInput, ManifestVoiceJP)
	pspPath = resolveOne(pspInput, ManifestVoicePSPEN)

	if dof := strings.TrimSpace(dirOrFile); dof != "" {
		if st, err := os.Stat(dof); err == nil {
			if st.IsDir() {
				j, p := findManifestsInDir(dof)
				if jpPath == "" {
					jpPath = j
				}
				if pspPath == "" {
					pspPath = p
				}
			} else {
				base := strings.ToLower(filepath.Base(dof))
				isJP := strings.Contains(base, "jp")
				isPSP := strings.Contains(base, "psp")
				if !isJP && !isPSP {
					if _, pack, err := ParseVoiceManifest(dof); err == nil {
						isJP = strings.Contains(strings.ToLower(pack), "jp")
						isPSP = strings.Contains(strings.ToLower(pack), "psp")
					}
				}
				if isJP && jpPath == "" {
					jpPath = dof
				} else if isPSP && pspPath == "" {
					pspPath = dof
				} else if jpPath == "" {
					jpPath = dof
				}
				j, p := findManifestsInDir(filepath.Dir(dof))
				if jpPath == "" {
					jpPath = j
				}
				if pspPath == "" {
					pspPath = p
				}
			}
		}
	}

	if jpPath == "" && pspPath == "" && strings.TrimSpace(jpInput) == "" && strings.TrimSpace(pspInput) == "" && strings.TrimSpace(dirOrFile) == "" {
		j, p := findManifestsInDir(exeDir)
		if j != "" || p != "" {
			return j, p, true
		}
	}
	return jpPath, pspPath, false
}

type decodedClipJob struct {
	clip VoiceClipSpec
	data []byte
}

func decodeVoiceClipFFmpeg(ffmpegExe, tmpDir string, clip VoiceClipSpec, at3 []byte) ([]byte, error) {
	inPath := filepath.Join(tmpDir, clip.IDHex+".at3")
	outPath := filepath.Join(tmpDir, clip.IDHex+".pcm")
	if err := os.WriteFile(inPath, at3, 0o644); err != nil {
		return nil, err
	}
	defer os.Remove(inPath)
	defer os.Remove(outPath)

	args := []string{
		"-nostdin",
		"-threads", "1",
		"-v", "error",
		"-y",
		"-i", inPath,
		"-ac", "1",
		"-ar", strconv.Itoa(voiceSampleRate),
	}
	if clip.GainDB != 0 {
		args = append(args, "-af", fmt.Sprintf("volume=%gdB", clip.GainDB))
	}
	args = append(args, "-f", "s16le", "-acodec", "pcm_s16le", outPath)

	cmd := exec.Command(ffmpegExe, args...)
	hideCmdWindow(cmd)
	var stderr bytes.Buffer
	cmd.Stderr = &stderr
	if err := cmd.Run(); err != nil {
		msg := strings.TrimSpace(stderr.String())
		if msg == "" {
			msg = err.Error()
		}
		if len(msg) > 200 {
			msg = msg[len(msg)-200:]
		}
		return nil, fmt.Errorf("ffmpeg: %s", msg)
	}
	pcm, err := os.ReadFile(outPath)
	if err != nil {
		return nil, err
	}
	ms := (len(pcm) * 1000) / voiceBytesPerSec
	diff := ms - clip.DurationMs
	if diff < 0 {
		diff = -diff
	}
	if len(pcm)%2 != 0 || diff > voiceDurationTolMs {
		return nil, fmt.Errorf("decoded length %d ms, manifest %d ms", ms, clip.DurationMs)
	}
	return pcm, nil
}

func ExtractPSPVoiceSet(disc *PSPDiscInfo, setName, manifestPath, outBase, ffmpegExe string, logFn func(string), progressFn func(done, total int)) (*VoiceSetReport, error) {
	clips, err := loadVoiceList(setName, manifestPath)
	if err != nil {
		return nil, err
	}
	if err := disc.EnsureFileIndex(); err != nil {
		return nil, err
	}

	rep := &VoiceSetReport{
		SetName:    setName,
		TotalClips: len(clips),
	}

	jobs := make([]decodedClipJob, 0, len(clips))
	for _, c := range clips {
		norm := strings.ToLower(path.Clean(strings.ReplaceAll(c.SourceFile, "\\", "/")))
		entry, ok := disc.Files[norm]
		if !ok {
			rep.SkippedMissing++
			continue
		}
		at3, err := disc.Reader.readBytes(entry.lba, entry.length)
		if err != nil {
			rep.SkippedError++
			if len(rep.FirstErrors) < 5 {
				rep.FirstErrors = append(rep.FirstErrors, fmt.Sprintf("%s/%s: read %s: %v", setName, c.IDHex, c.SourceFile, err))
			}
			continue
		}
		sum := sha256.Sum256(at3)
		gotSHA := hex.EncodeToString(sum[:])
		if gotSHA != c.SHA256 {
			rep.SkippedMismatch++
			continue
		}
		jobs = append(jobs, decodedClipJob{clip: c, data: at3})
	}

	if len(jobs) == 0 {
		if progressFn != nil {
			progressFn(len(clips), len(clips))
		}
		return rep, nil
	}

	if ffmpegExe == "" {
		ffmpegExe, _ = exec.LookPath("ffmpeg")
	}
	if ffmpegExe == "" {
		return nil, fmt.Errorf("ffmpeg is required to decode PSP ATRAC3+ audio for voice/%s/ (not found next to sotn-datamaker.exe or in PATH)", setName)
	}

	voiceDir := filepath.Join(outBase, "voice", setName)
	if err := os.MkdirAll(voiceDir, 0o755); err != nil {
		return nil, err
	}
	tmpDir, err := os.MkdirTemp("", "sotn-voice-*")
	if err != nil {
		return nil, err
	}
	defer os.RemoveAll(tmpDir)
	defer closeAtExit(func() error { return os.RemoveAll(tmpDir) })()

	workers := runtime.NumCPU()
	if workers > 4 {
		workers = 4
	}
	if workers < 1 {
		workers = 1
	}

	type clipResult struct {
		idHex string
		n     int64
		err   error
	}

	jobCh := make(chan decodedClipJob)
	resCh := make(chan clipResult, len(jobs))
	var wg sync.WaitGroup
	for w := 0; w < workers; w++ {
		wg.Add(1)
		go func() {
			defer wg.Done()
			for job := range jobCh {
				pcm, err := decodeVoiceClipFFmpeg(ffmpegExe, tmpDir, job.clip, job.data)
				if err != nil {
					resCh <- clipResult{idHex: job.clip.IDHex, err: err}
					continue
				}
				dst := filepath.Join(voiceDir, job.clip.IDHex+".pcm")
				if err := atomicWriteBytes(dst, pcm); err != nil {
					resCh <- clipResult{idHex: job.clip.IDHex, err: err}
					continue
				}
				resCh <- clipResult{idHex: job.clip.IDHex, n: int64(len(pcm))}
			}
		}()
	}

	go func() {
		for _, job := range jobs {
			jobCh <- job
		}
		close(jobCh)
		wg.Wait()
		close(resCh)
	}()

	done := rep.SkippedMissing + rep.SkippedMismatch + rep.SkippedError
	var errs []string
	for r := range resCh {
		done++
		if r.err != nil {
			rep.SkippedError++
			errs = append(errs, fmt.Sprintf("%s/%s.pcm: %v", setName, r.idHex, r.err))
		} else {
			rep.Extracted++
			rep.TotalBytes += r.n
		}
		if progressFn != nil {
			progressFn(done, len(clips))
		}
	}
	sort.Strings(errs)
	if len(errs) > 5 {
		rep.FirstErrors = append(rep.FirstErrors, errs[:5]...)
	} else {
		rep.FirstErrors = append(rep.FirstErrors, errs...)
	}
	if logFn != nil {
		logFn(fmt.Sprintf("voice/%s: %d of %d clips extracted, %.1f s (%d bytes); skipped: %d missing, %d hash mismatch, %d decode error",
			setName, rep.Extracted, rep.TotalClips, rep.DurationSeconds(), rep.TotalBytes,
			rep.SkippedMissing, rep.SkippedMismatch, rep.SkippedError))
		for _, e := range rep.FirstErrors {
			logFn("  " + e)
		}
	}
	return rep, nil
}

func ExtractPSPVoices(disc *PSPDiscInfo, outBase, jpManifestPath, pspManifestPath, ffmpegExe string, logFn func(string), progressFn func(done, total int)) (*VoiceExtractReport, error) {
	type manifestSpec struct {
		name string
		path string
	}
	sets := []manifestSpec{{"jp", strings.TrimSpace(jpManifestPath)}, {"psp", strings.TrimSpace(pspManifestPath)}}
	out := &VoiceExtractReport{}

	totalExpected := 0
	for _, s := range sets {
		if clips, err := loadVoiceList(s.name, s.path); err == nil {
			totalExpected += len(clips)
		}
	}
	completed := 0
	for _, s := range sets {
		baseDone := completed
		rep, err := ExtractPSPVoiceSet(disc, s.name, s.path, outBase, ffmpegExe, logFn, func(done, total int) {
			if progressFn != nil && totalExpected > 0 {
				progressFn(baseDone+done, totalExpected)
			}
		})
		if err != nil {
			return out, err
		}
		out.Sets = append(out.Sets, *rep)
		completed += rep.TotalClips
	}
	return out, nil
}

func atomicWriteBytes(dst string, data []byte) error {
	dir := filepath.Dir(dst)
	f, err := os.CreateTemp(dir, "."+filepath.Base(dst)+".*.tmp")
	if err != nil {
		return err
	}
	tmpPath := f.Name()
	cleanup := true
	defer func() {
		if cleanup {
			os.Remove(tmpPath)
		}
	}()
	if _, err := f.Write(data); err != nil {
		f.Close()
		return err
	}
	if err := f.Close(); err != nil {
		return err
	}
	if err := replaceFile(tmpPath, dst); err != nil {
		return err
	}
	cleanup = false
	return nil
}
