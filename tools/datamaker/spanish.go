package main

import (
	"archive/zip"
	"bytes"
	"errors"
	"fmt"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"sync/atomic"
	"time"
)

const spanishNeedsDisc = "Note: Spanish (lang/es/) needs the European PSP disc (ULES-00841). Without that disc the game has no Spanish."

// spanishSteps is the order of build.py (disc_text, then spanish_pack). {psp} is the PSP image.
var spanishSteps = [][]string{
	{"es-python", "tools/lang/disc_text.py", "--psp", "{psp}", "--out", "disks/text/disc_text.json"},
	{"es-python", "tools/lang/es_extract.py", "--psp", "{psp}"},
	{"es-python", "tools/lang/es/fonts.py"},
	{"es-python", "tools/lang/es_build.py"},
	{"es-python", "tools/lang/sotn_lang.py", "pack"},
}

// workspace is a temporary folder with what the repository's tools read:
// spanish.zip unpacked, a clean PS1 copy in disks/us and the extracted assets.
// The Spanish pack and the castle map pictures share it.
type workspace struct {
	discWork // the folder; removeDiscTemps removes it on every exit
	ps1      *PS1DiscInfo
	helpers  map[string]string
	done     bool
	err      error
	stopped  atomic.Bool // an interrupt: start no helper in a folder that goes away
}

// saturnDir is where ExtractSaturnJP keeps what make.py --saturn reads.
func (w *workspace) saturnDir() string {
	dir, err := w.temp()
	if err != nil {
		return "" // prepare reports it
	}
	return filepath.Join(dir, "saturn")
}

// prepare fills the folder at the first call; a later call gets the same result.
func (w *workspace) prepare(logFn func(string)) (string, error) {
	if w.stopped.Load() {
		return "", errors.New("interrupted")
	}
	if !w.done {
		w.done, w.err = true, w.fill(logFn)
	}
	return w.dir, w.err
}

func (w *workspace) fill(logFn func(string)) error {
	w.helpers = map[string]string{}
	for _, name := range []string{"sotn-assets", "es-python"} {
		w.helpers[name] = FindHelperBinary(name)
		if _, err := os.Stat(w.helpers[name]); err != nil {
			return fmt.Errorf("missing helper %s next to sotn-datamaker (unpack the whole archive)", name)
		}
	}
	tmp, err := w.temp()
	if err != nil {
		return err
	}

	logFn("Preparing files from the PS1 disc for the repository tools (a few minutes)...")
	if err := unzipTo(filepath.Join(exeDirectory(), "spanish.zip"), tmp); err != nil {
		return fmt.Errorf("cannot unpack spanish.zip: %w", err)
	}
	// a clean PS1 copy (data/ may hold Saturn-stitched files), without video and audio
	stock := *w.ps1
	stock.Entries = nil
	for _, e := range w.ps1.Entries {
		if !strings.HasPrefix(e.RelPath, "XA/") && !strings.HasPrefix(e.RelPath, "SD/") && !strings.HasSuffix(e.RelPath, ".STR") {
			stock.Entries = append(stock.Entries, e)
		}
	}
	if _, err := ExtractPS1US(&stock, tmp, TargetLinux, nil); err != nil {
		return err
	}
	if err := os.MkdirAll(filepath.Join(tmp, "disks"), 0755); err != nil {
		return err
	}
	if err := replaceFile(filepath.Join(tmp, "data"), filepath.Join(tmp, "disks", "us")); err != nil {
		return err
	}
	if err := w.run("sotn-assets", "extract-assets", "config/assets.us.yaml"); err != nil {
		return err
	}
	return w.run("sotn-assets", "build-assets", "config/assets.us.yaml") // src/**/gen/: more strings
}

// run runs a helper in the folder. A failure returns the end of its output.
func (w *workspace) run(helper string, args ...string) error {
	cmd := exec.Command(w.helpers[helper], args...)
	hideCmdWindow(cmd)
	cmd.Dir = w.dir
	cmd.Env = append(os.Environ(),
		"TMP="+w.dir, "TEMP="+w.dir, "TMPDIR="+w.dir, // a stopped es-python.exe leaves its unpacked files
		"SOTN_CPP_DIR="+filepath.Join(w.dir, "cpp"), // the headers of spanish.zip that went through cpp
		"SOTN_LANG=es", "SOTN_LANG_OUT="+filepath.Join(w.dir, "es_pack"), "SOTN_DATA_ROOT="+w.dir,
		"SOTN_LANG_DISC=", "SOTN_LANG_XBLA=", "SOTN_LANG_PICORIPI=", "SOTN_LANG_MEDIA=")
	// stderr goes last: the Python traceback must survive the cut below
	var stdout, stderr bytes.Buffer
	cmd.Stdout, cmd.Stderr = &stdout, &stderr
	err := cmd.Start()
	if err == nil {
		ended := make(chan struct{})
		forget := closeAtExit(func() error { // an interrupt must free the folder
			w.stopped.Store(true)
			err := stopTree(cmd.Process)
			select {
			case <-ended:
			case <-time.After(5 * time.Second):
			}
			return err
		})
		err = cmd.Wait()
		close(ended)
		forget()
	}
	if err != nil {
		text := strings.TrimSpace(stdout.String() + "\n" + stderr.String())
		if len(text) > 1500 {
			text = text[len(text)-1500:]
		}
		return fmt.Errorf("%s failed: %v\n%s", args[0], err, text)
	}
	return nil
}

// BuildSpanish writes <outBase>/lang/es from the PS1 disc and the European PSP
// image with the repository's own Python tools, run by the bundled es-python.
func BuildSpanish(w *workspace, pspPath, outBase string, logFn func(string)) error {
	psp, err := filepath.Abs(pspPath)
	if err != nil {
		return err
	}
	tmp, err := w.prepare(logFn)
	if err != nil {
		return err
	}
	for i, step := range spanishSteps {
		logFn(fmt.Sprintf("Spanish: step %d of %d (%s)...", i+1, len(spanishSteps), step[1]))
		args := make([]string, 0, len(step)-1)
		for _, a := range step[1:] {
			args = append(args, strings.ReplaceAll(a, "{psp}", psp))
		}
		if err := w.run(step[0], args...); err != nil {
			return err
		}
	}

	packed := filepath.Join(tmp, "es_pack")
	files, err := os.ReadDir(packed)
	if err != nil || len(files) == 0 {
		return errors.New("the Spanish tools wrote no files")
	}
	dest := filepath.Join(outBase, "lang", "es")
	if err := os.MkdirAll(dest, 0755); err != nil {
		return err
	}
	// file by file: a menu.json of the player in lang/es/ stays
	for _, f := range files {
		if err := atomicCopyFile(filepath.Join(packed, f.Name()), filepath.Join(dest, f.Name())); err != nil {
			return err
		}
	}
	logFn(fmt.Sprintf("Spanish done: %d files -> %s", len(files), dest))
	return nil
}

// englishPSPSteps make lang/en/script_psp_en.bin; {out} is its path in the work folder.
var englishPSPSteps = [][]string{
	{"es-python", "tools/lang/disc_text.py", "--psp", "{psp}", "--out", "disks/text/disc_text.json"},
	{"es-python", "tools/lang/sotn_lang.py", "en_psp", "{out}"},
}

// BuildEnglishPSP writes <outBase>/lang/en/script_psp_en.bin, the English PSP
// subtitles of the PSP voices, from the player's PSP image (any region).
func BuildEnglishPSP(w *workspace, pspPath, outBase string, logFn func(string)) error {
	psp, err := filepath.Abs(pspPath)
	if err != nil {
		return err
	}
	tmp, err := w.prepare(logFn)
	if err != nil {
		return err
	}
	const name = "script_psp_en.bin"
	made := filepath.Join(tmp, name)
	logFn("English PSP subtitles (lang/en/)...")
	for _, step := range englishPSPSteps {
		args := make([]string, 0, len(step)-1)
		for _, a := range step[1:] {
			args = append(args, strings.NewReplacer("{psp}", psp, "{out}", made).Replace(a))
		}
		if err := w.run(step[0], args...); err != nil {
			return err
		}
	}
	dest := filepath.Join(outBase, "lang", "en")
	if err := os.MkdirAll(dest, 0755); err != nil {
		return err
	}
	return atomicCopyFile(made, filepath.Join(dest, name))
}

func unzipTo(archive, dir string) error {
	r, err := zip.OpenReader(archive)
	if err != nil {
		return err
	}
	defer r.Close()
	for _, f := range r.File {
		if f.FileInfo().IsDir() {
			continue
		}
		if !filepath.IsLocal(f.Name) {
			return fmt.Errorf("unsafe path %q", f.Name)
		}
		dest := filepath.Join(dir, f.Name)
		if err := os.MkdirAll(filepath.Dir(dest), 0755); err != nil {
			return err
		}
		src, err := f.Open()
		if err != nil {
			return err
		}
		out, err := os.Create(dest)
		if err == nil {
			_, err = io.Copy(out, src)
			if cerr := out.Close(); err == nil {
				err = cerr
			}
		}
		src.Close()
		if err != nil {
			return err
		}
	}
	return nil
}
