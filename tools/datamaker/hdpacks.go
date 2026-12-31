// HD picture packs: a public build of the game has no language pack inside. The
// chosen packs are downloaded from the project's repository into
// data/HD/<lang>/, where the game reads them.
package main

import (
	"context"
	"crypto/sha256"
	_ "embed"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net/http"
	"net/url"
	"os"
	"path/filepath"
	"slices"
	"strings"
	"sync"
	"time"
)

// The files the game uses of each pack, at one commit of the repository.
// Make it again after a picture changes: go test -run HDPacksList -update-hdpacks
//
//go:embed hdpacks.json
var hdPacksJSON []byte

const hdRawURL = "https://raw.githubusercontent.com/rashevskyv/sotn-decomp/"

// the language packs, in the order of the --hd list and the GUI boxes
var hdLangs = []string{"en", "uk", "es"}

var hdRetryWait = 2 * time.Second

type hdFile struct {
	Lang   string `json:"lang"`
	Name   string `json:"name"`
	Size   int64  `json:"size"`
	SHA256 string `json:"sha256"`
}

type hdList struct {
	Commit string   `json:"commit"`
	Files  []hdFile `json:"files"`
}

func loadHDList() (hdList, error) {
	var list hdList
	err := json.Unmarshal(hdPacksJSON, &list)
	return list, err
}

// ParseHDLangs reads the --hd value: a comma list of en, uk, es, or "none".
func ParseHDLangs(s string) ([]string, error) {
	if strings.EqualFold(strings.TrimSpace(s), "none") {
		return nil, nil
	}
	want := map[string]bool{}
	for _, l := range strings.Split(s, ",") {
		l = strings.ToLower(strings.TrimSpace(l))
		if !slices.Contains(hdLangs, l) {
			return nil, fmt.Errorf("unknown HD picture language %q: use en, uk, es (comma list) or none", l)
		}
		want[l] = true
	}
	var langs []string
	for _, l := range hdLangs {
		if want[l] {
			langs = append(langs, l)
		}
	}
	return langs, nil
}

// InstallHDPacks puts the chosen packs into <outBase>/data/HD/<lang>/. It
// returns the packs that are complete, and an error that names the others.
func InstallHDPacks(ctx context.Context, outBase string, langs []string, logFn func(string), progressFn func(done, total int)) ([]string, error) {
	list, err := loadHDList()
	if err != nil {
		return nil, err
	}
	return installHDPacks(ctx, hdRawURL+list.Commit+"/tools/lang/textures/", list.Files, outBase, langs, logFn, progressFn)
}

func installHDPacks(ctx context.Context, baseURL string, list []hdFile, outBase string, langs []string, logFn func(string), progressFn func(done, total int)) ([]string, error) {
	if len(langs) == 0 {
		return nil, nil
	}
	if slices.Contains(langs, "es") && !slices.Contains(langs, "en") {
		logFn("HD pictures: Spanish also uses pictures of the English pack, so en is installed too.")
		langs = append([]string{"en"}, langs...)
	}
	var files []hdFile
	var size int64
	left := map[string]int{} // files of a pack not in place yet
	for _, l := range langs {
		for _, f := range list {
			if f.Lang == l {
				files = append(files, f)
				size += f.Size
				left[l]++
			}
		}
	}
	logFn(fmt.Sprintf("HD pictures (%s): %d files, %.1f MB...", strings.Join(langs, ", "), len(files), float64(size)/1e6))

	// the first failure stops the rest: without a network each file would wait
	ctx, cancel := context.WithCancel(ctx)
	defer cancel()
	var mu sync.Mutex
	var wg sync.WaitGroup
	var failed error
	done := 0
	jobs := make(chan hdFile)
	for range 4 {
		wg.Add(1)
		go func() {
			defer wg.Done()
			for f := range jobs {
				err := ctx.Err()
				if err == nil {
					dst := filepath.Join(outBase, "data", "HD", f.Lang, f.Name)
					err = getHDFile(ctx, baseURL+f.Lang+"/"+url.PathEscape(f.Name), dst, f)
				}
				mu.Lock()
				if err == nil {
					left[f.Lang]--
					done++
					if progressFn != nil {
						progressFn(done, len(files))
					}
				} else if failed == nil && !errors.Is(err, context.Canceled) {
					failed = fmt.Errorf("%s/%s: %w", f.Lang, f.Name, err)
					cancel()
				}
				mu.Unlock()
			}
		}()
	}
	for _, f := range files {
		jobs <- f
	}
	close(jobs)
	wg.Wait()

	var installed, missing []string
	for _, l := range langs {
		if left[l] == 0 {
			installed = append(installed, l)
		} else {
			missing = append(missing, l)
		}
	}
	if len(missing) == 0 {
		logFn(fmt.Sprintf("HD pictures done: %s -> %s", strings.Join(installed, ", "), filepath.Join(outBase, "data", "HD")))
		return installed, nil
	}
	if failed == nil {
		failed = ctx.Err()
	}
	return installed, fmt.Errorf("HD pictures were not installed for %s (%w). The game shows the original pictures there. "+
		"To get them, run Data Maker again with --hd %s (or tick the same boxes)",
		strings.Join(missing, ", "), failed, strings.Join(missing, ","))
}

func hdMatches(data []byte, f hdFile) bool {
	sum := sha256.Sum256(data)
	return int64(len(data)) == f.Size && hex.EncodeToString(sum[:]) == f.SHA256
}

// getHDFile makes dst hold the file f. A network error, 429 or 5xx gets two
// more tries.
func getHDFile(ctx context.Context, address, dst string, f hdFile) error {
	if data, err := os.ReadFile(dst); err == nil && hdMatches(data, f) {
		return nil
	}
	for try := 1; ; try++ {
		data, err := readURL(ctx, address, f.Size+1)
		if err == nil {
			if !hdMatches(data, f) {
				return errors.New("the download has the wrong size or SHA-256")
			}
			if err := os.MkdirAll(filepath.Dir(dst), 0755); err != nil {
				return err
			}
			return atomicWriteBytes(dst, data)
		}
		var status statusError
		if try == 3 || errors.As(err, &status) && status.code != http.StatusTooManyRequests && status.code < 500 {
			return err
		}
		select {
		case <-ctx.Done():
			return ctx.Err()
		case <-time.After(time.Duration(try) * hdRetryWait):
		}
	}
}

// hdIntroReady: the movie is not finished, so no Data Maker path offers or
// downloads it. Set true when tools/movies/ holds it.
const hdIntroReady = false

// The new HD intro: the game shows it instead of the pictures of the Konami
// logo movie (src/pc/fmv.c). It comes from tools/movies/ of the branch switch;
// size and SHA-256 pin the content, so set both again when the movie changes.
var hdIntro = hdFile{Name: "LOGO_HD.mp4", Size: 20659639,
	SHA256: "7a1a2e663835bb5003c90b18b543b3e14f578f2d42fc4d9e7196d334aff3227c"}

// InstallHDIntro puts the intro into <outBase>/data/, next to the STR movies.
// A movie that cannot be had is not an error: the game plays the original one.
func InstallHDIntro(ctx context.Context, outBase string, logFn func(string)) {
	installHDIntro(ctx, hdRawURL+"switch/tools/movies/"+hdIntro.Name, hdIntro, outBase, logFn)
}

func installHDIntro(ctx context.Context, address string, f hdFile, outBase string, logFn func(string)) {
	if err := getHDFile(ctx, address, filepath.Join(outBase, "data", f.Name), f); err != nil {
		logFn(fmt.Sprintf("HD intro movie: not added, the game plays the original intro (%v).", err))
		return
	}
	logFn("HD intro movie: added (data/" + f.Name + ").")
}

// readURL reads at most limit bytes of address, with a time limit: two minutes,
// and more for a big file (the time of 50 KB/s).
func readURL(ctx context.Context, address string, limit int64) ([]byte, error) {
	ctx, cancel := context.WithTimeout(ctx, 2*time.Minute+time.Duration(limit/50000)*time.Second)
	defer cancel()
	body, err := fetch(ctx, address)
	if err != nil {
		return nil, err
	}
	defer body.Close()
	return io.ReadAll(io.LimitReader(body, limit))
}

// presentHDPacks lists the packs of which every file is in dataDir/HD/<lang>.
func presentHDPacks(dataDir string) []string {
	present := []string{}
	list, err := loadHDList()
	if err != nil {
		return present
	}
	for _, l := range hdLangs {
		found, all := false, true
		for _, f := range list.Files {
			if f.Lang == l {
				st, err := os.Stat(filepath.Join(dataDir, "HD", l, f.Name))
				found, all = true, all && err == nil && st.Size() == f.Size
			}
		}
		if found && all {
			present = append(present, l)
		}
	}
	return present
}
