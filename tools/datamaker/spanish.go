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
)

const spanishNeedsDisc = "Note: Spanish (lang/es/) needs the European PSP disc (ULES-00841). Without that disc the game has no Spanish."

// spanishSteps is the order of build.py (disc_text, then spanish_pack), after
// the asset steps `make extract build_assets` of build.py. {psp} is the PSP image.
var spanishSteps = [][]string{
	{"sotn-assets", "extract-assets", "config/assets.us.yaml"},
	{"sotn-assets", "build-assets", "config/assets.us.yaml"}, // src/**/gen/: more strings
	{"es-python", "tools/lang/disc_text.py", "--psp", "{psp}", "--out", "disks/text/disc_text.json"},
	{"es-python", "tools/lang/es_extract.py", "--psp", "{psp}"},
	{"es-python", "tools/lang/es/fonts.py"},
	{"es-python", "tools/lang/es_build.py"},
	{"es-python", "tools/lang/sotn_lang.py", "pack"},
}

// BuildSpanish writes <outBase>/lang/es from the PS1 disc and the European PSP
// image with the repository's own Python tools: spanish.zip (the files they
// read) unpacked to a temp folder, run by the bundled es-python.
func BuildSpanish(ps1 *PS1DiscInfo, pspPath, outBase string, logFn func(string)) error {
	bundle := filepath.Join(exeDirectory(), "spanish.zip")
	helpers := map[string]string{}
	for _, name := range []string{"sotn-assets", "es-python"} {
		helpers[name] = FindHelperBinary(name)
		if _, err := os.Stat(helpers[name]); err != nil {
			return fmt.Errorf("missing helper %s next to sotn-datamaker (unpack the whole archive)", name)
		}
	}
	psp, err := filepath.Abs(pspPath)
	if err != nil {
		return err
	}
	tmp, err := os.MkdirTemp("", "sotn-spanish-")
	if err != nil {
		return err
	}
	defer os.RemoveAll(tmp)

	logFn("Spanish: preparing files from the PS1 disc...")
	if err := unzipTo(bundle, tmp); err != nil {
		return fmt.Errorf("cannot unpack spanish.zip: %w", err)
	}
	// a clean PS1 copy (data/ may hold Saturn-stitched files), without video and audio
	stock := *ps1
	stock.Entries = nil
	for _, e := range ps1.Entries {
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
	if err := os.Rename(filepath.Join(tmp, "data"), filepath.Join(tmp, "disks", "us")); err != nil {
		return err
	}

	packed := filepath.Join(tmp, "es_pack")
	env := append(os.Environ(),
		"SOTN_CPP_DIR="+filepath.Join(tmp, "cpp"), // the headers of spanish.zip that went through cpp
		"SOTN_LANG=es", "SOTN_LANG_OUT="+packed, "SOTN_DATA_ROOT="+tmp,
		"SOTN_LANG_DISC=", "SOTN_LANG_XBLA=", "SOTN_LANG_PICORIPI=", "SOTN_LANG_MEDIA=")
	for i, step := range spanishSteps {
		logFn(fmt.Sprintf("Spanish: step %d of %d (%s)...", i+1, len(spanishSteps), step[1]))
		args := make([]string, 0, len(step)-1)
		for _, a := range step[1:] {
			args = append(args, strings.ReplaceAll(a, "{psp}", psp))
		}
		cmd := exec.Command(helpers[step[0]], args...)
		hideCmdWindow(cmd)
		cmd.Dir = tmp
		cmd.Env = env
		// stderr goes last: the Python traceback must survive the cut below
		var stdout, stderr bytes.Buffer
		cmd.Stdout, cmd.Stderr = &stdout, &stderr
		if err := cmd.Run(); err != nil {
			text := strings.TrimSpace(stdout.String() + "\n" + stderr.String())
			if len(text) > 1500 {
				text = text[len(text)-1500:]
			}
			return fmt.Errorf("%s failed: %v\n%s", step[1], err, text)
		}
	}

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
		data, err := os.ReadFile(filepath.Join(packed, f.Name()))
		if err != nil {
			return err
		}
		if err := os.WriteFile(filepath.Join(dest, f.Name()), data, 0644); err != nil {
			return err
		}
	}
	logFn(fmt.Sprintf("Spanish done: %d files -> %s", len(files), dest))
	return nil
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
