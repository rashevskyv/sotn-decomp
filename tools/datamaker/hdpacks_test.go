package main

import (
	"context"
	"crypto/sha1"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"flag"
	"fmt"
	"net/http"
	"net/http/httptest"
	"os"
	"os/exec"
	"path/filepath"
	"slices"
	"strings"
	"sync"
	"testing"
	"time"
)

var updateHDPacks = flag.Bool("update-hdpacks", false, "write hdpacks.json from ../lang/textures")

func TestInstallHDIntro(t *testing.T) {
	sum := sha256.Sum256([]byte("movie"))
	f := hdFile{Name: "LOGO_HD.mp4", Size: 5, SHA256: hex.EncodeToString(sum[:])}
	body, hits := "", 0
	srv := httptest.NewServer(http.HandlerFunc(func(rw http.ResponseWriter, r *http.Request) {
		hits++
		if body == "" { // not published yet
			http.NotFound(rw, r)
		}
		fmt.Fprint(rw, body)
	}))
	defer srv.Close()

	out := t.TempDir()
	dst := filepath.Join(out, "data", "LOGO_HD.mp4")
	var lines []string
	install := func() {
		lines = nil
		installHDIntro(context.Background(), srv.URL, f, out, func(s string) { lines = append(lines, s) })
	}
	for _, c := range []struct{ body, why string }{{"", "404"}, {"other", "SHA-256"}} {
		body, hits = c.body, 0
		install()
		if _, err := os.Stat(dst); err == nil || hits != 1 || len(lines) != 1 || !strings.Contains(lines[0], c.why) {
			t.Fatalf("%s: %d requests, file error %v, log %q", c.why, hits, err, lines)
		}
	}
	body, hits = "movie", 0
	install()
	install() // the file is in place: no second download
	if got, err := os.ReadFile(dst); err != nil || string(got) != "movie" || hits != 1 {
		t.Fatalf("good: %q %v, %d requests", got, err, hits)
	}
}

func TestHDPacksList(t *testing.T) {
	const textures = "../lang/textures"
	if _, err := os.Stat(textures); err != nil {
		t.Skip("no " + textures)
	}
	git := func(args ...string) (string, error) {
		out, err := exec.Command("git", append([]string{"-C", textures}, args...)...).Output()
		return strings.TrimSpace(string(out)), err
	}
	// the files the game uses: the .hdt, or a .png without one
	var want []hdFile
	blobs := map[string]string{} // git blob id of each
	for _, lang := range hdLangs {
		entries, err := os.ReadDir(filepath.Join(textures, lang))
		if err != nil {
			t.Fatal(err)
		}
		for _, e := range entries {
			name := e.Name()
			if stem, png := strings.CutSuffix(name, ".png"); png {
				if _, err := os.Stat(filepath.Join(textures, lang, stem+".hdt")); err == nil {
					continue
				}
			}
			data, err := os.ReadFile(filepath.Join(textures, lang, name))
			if err != nil {
				t.Fatal(err)
			}
			sum := sha256.Sum256(data)
			want = append(want, hdFile{lang, name, int64(len(data)), hex.EncodeToString(sum[:])})
			blob := sha1.Sum(append([]byte(fmt.Sprintf("blob %d\x00", len(data))), data...))
			blobs[lang+"/"+name] = hex.EncodeToString(blob[:])
		}
	}

	if *updateHDPacks {
		commit, err := git("log", "-1", "--format=%H", "--", ".")
		if err != nil {
			t.Fatal(err)
		}
		lines := make([]string, len(want))
		for i, f := range want {
			b, _ := json.Marshal(f)
			lines[i] = string(b)
		}
		hdPacksJSON = []byte("{\"commit\": \"" + commit + "\", \"files\": [\n" + strings.Join(lines, ",\n") + "\n]}\n")
		if err := os.WriteFile("hdpacks.json", hdPacksJSON, 0644); err != nil {
			t.Fatal(err)
		}
	}

	list, err := loadHDList()
	if err != nil {
		t.Fatal(err)
	}
	if !slices.Equal(list.Files, want) {
		t.Fatalf("hdpacks.json (%d files) is not the packs of %s (%d files): go test -run HDPacksList -update-hdpacks",
			len(list.Files), textures, len(want))
	}
	if _, err := git("rev-parse", "--git-dir"); err != nil {
		return // no git: nothing to check the commit against
	}
	tree, err := git(append([]string{"ls-tree", "-r", list.Commit, "--"}, hdLangs...)...)
	if err != nil {
		t.Fatalf("commit %s of hdpacks.json: %v", list.Commit, err)
	}
	for _, line := range strings.Split(tree, "\n") {
		meta, name, _ := strings.Cut(line, "\t")
		if f := strings.Fields(meta); len(f) == 3 && blobs[name] == f[2] {
			delete(blobs, name)
		}
	}
	if len(blobs) > 0 {
		t.Fatalf("commit %s does not hold %d of the listed files as they are now", list.Commit, len(blobs))
	}
}

func TestInstallHDPacks(t *testing.T) {
	defer func(d time.Duration) { hdRetryWait = d }(hdRetryWait)
	hdRetryWait = 0

	entry := func(lang, name, body string) hdFile {
		sum := sha256.Sum256([]byte(body))
		return hdFile{lang, name, int64(len(body)), hex.EncodeToString(sum[:])}
	}
	list := []hdFile{entry("en", "a b.hdt", "english"), entry("es", "c.hdt", "spanish"), entry("uk", "d.hdt", "ukrainian")}
	served := map[string]string{"/en/a b.hdt": "english", "/es/c.hdt": "spanish", "/uk/d.hdt": "tampered!"}
	var mu sync.Mutex
	hits, busy := 0, 1
	srv := httptest.NewServer(http.HandlerFunc(func(rw http.ResponseWriter, r *http.Request) {
		mu.Lock()
		defer mu.Unlock()
		hits++
		if r.Header.Get("User-Agent") != "sotn-datamaker" {
			t.Errorf("User-Agent %q", r.Header.Get("User-Agent"))
		}
		if busy > 0 { // the first request: the server is busy
			busy--
			http.Error(rw, "busy", http.StatusServiceUnavailable)
		} else if body, ok := served[r.URL.Path]; ok {
			fmt.Fprint(rw, body)
		} else {
			http.NotFound(rw, r)
		}
	}))
	defer srv.Close()

	out := t.TempDir()
	install := func(langs ...string) ([]string, error) {
		return installHDPacks(context.Background(), srv.URL+"/", list, out, langs, func(string) {}, nil)
	}
	got, err := install("es") // en comes with it
	if err != nil || !slices.Equal(got, []string{"en", "es"}) {
		t.Fatalf("good download: %v %v", got, err)
	}
	if b, err := os.ReadFile(filepath.Join(out, "data", "HD", "en", "a b.hdt")); err != nil || string(b) != "english" {
		t.Fatalf("installed file: %q %v", b, err)
	}
	before := hits
	if _, err := install("en", "es"); err != nil || hits != before {
		t.Fatalf("second run downloads nothing: %d requests, %v", hits-before, err)
	}
	for name, body := range map[string]string{"wrong hash": "tampered!", "too long": "ukrainian and more"} {
		served["/uk/d.hdt"] = body
		got, err = install("en", "uk")
		if err == nil || !strings.Contains(err.Error(), "SHA-256") || !slices.Equal(got, []string{"en"}) {
			t.Fatalf("%s: %v %v", name, got, err)
		}
	}
	delete(served, "/uk/d.hdt")
	before = hits
	_, err = install("uk")
	if err == nil || !strings.Contains(err.Error(), "404") || !strings.Contains(err.Error(), "--hd uk") || hits != before+1 {
		t.Fatalf("404: %d requests, %v", hits-before, err)
	}
	if left, _ := os.ReadDir(filepath.Join(out, "data", "HD", "uk")); len(left) != 0 {
		t.Fatalf("a refused file stays: %v", left)
	}

	// what verify_game_folder reports: a pack with one bad file is not there
	shipped, err := loadHDList()
	if err != nil {
		t.Fatal(err)
	}
	data := t.TempDir()
	last := ""
	for _, f := range shipped.Files {
		if f.Lang == "es" {
			last = filepath.Join(data, "HD", "es", f.Name)
			createSizedFile(t, last, f.Size)
		}
	}
	if got := presentHDPacks(data); !slices.Equal(got, []string{"es"}) {
		t.Errorf("complete es pack: %v", got)
	}
	createSizedFile(t, last, 1)
	if got := presentHDPacks(data); len(got) != 0 {
		t.Errorf("es pack with a file cut short: %v", got)
	}
	os.Remove(last)
	if got := presentHDPacks(data); len(got) != 0 {
		t.Errorf("es pack with a file missing: %v", got)
	}

	for in, want := range map[string]string{"en": "en", " ES, uk,es": "uk,es", "none": ""} {
		if got, err := ParseHDLangs(in); err != nil || strings.Join(got, ",") != want {
			t.Errorf("ParseHDLangs(%q) = %v %v", in, got, err)
		}
	}
	for _, bad := range []string{"de", "en,none", ""} {
		if _, err := ParseHDLangs(bad); err == nil {
			t.Errorf("ParseHDLangs(%q) passed", bad)
		}
	}
}
