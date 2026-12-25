package main

import (
	"archive/zip"
	"os"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
	"time"
)

// fakeTools puts shell scripts for the helpers and an empty spanish.zip next to
// the test binary, where the real ones are next to sotn-datamaker.
func fakeTools(t *testing.T, python string) string {
	if runtime.GOOS == "windows" {
		t.Skip("the fake helpers are shell scripts")
	}
	calls := filepath.Join(t.TempDir(), "calls")
	dir := exeDirectory()
	put := func(name, body string) {
		p := filepath.Join(dir, name)
		if err := os.WriteFile(p, []byte("#!/bin/sh\necho \""+name+" $*\" >> "+calls+"\n"+body), 0755); err != nil {
			t.Fatal(err)
		}
		t.Cleanup(func() { os.Remove(p) })
	}
	put("sotn-assets", "")
	put("es-python", python)
	f, err := os.Create(filepath.Join(dir, "spanish.zip"))
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { os.Remove(f.Name()) })
	if err := zip.NewWriter(f).Close(); err != nil {
		t.Fatal(err)
	}
	f.Close()
	return calls
}

func TestBuildCastleMap(t *testing.T) {
	calls := fakeTools(t, `mkdir -p castle_out && echo t > castle_out/tiles_1_64.png && echo s > castle_out/save_1_0_open.png`)
	out := t.TempDir()
	// a picture of an earlier run is replaced
	old := filepath.Join(out, "data", "CASTLEMAP", "tiles_1_64.png")
	os.MkdirAll(filepath.Dir(old), 0755)
	os.WriteFile(old, []byte("old"), 0644)

	w := &workspace{ps1: &PS1DiscInfo{}}
	if _, err := w.prepare(func(string) {}); err != nil { // as the Spanish step does
		t.Fatal(err)
	}
	keep := filepath.Join(w.saturnDir(), "data", "ST") // as the Saturn step does
	if err := os.MkdirAll(keep, 0755); err != nil {
		t.Fatal(err)
	}
	dir := w.dir
	n, err := BuildCastleMap(w, out, func(string) {})
	if err != nil || n != 2 {
		t.Fatalf("got %d files, %v", n, err)
	}
	if b, _ := os.ReadFile(old); string(b) != "t\n" {
		t.Fatalf("tiles_1_64.png = %q", b)
	}
	if left, _ := filepath.Glob(filepath.Join(out, "data", "CASTLEMAP", "*.dm_tmp")); len(left) > 0 {
		t.Fatalf("temp files left: %v", left)
	}
	if _, err := os.Stat(dir); !os.IsNotExist(err) {
		t.Fatalf("workspace %s was not removed", dir)
	}
	log, _ := os.ReadFile(calls)
	want := "sotn-assets extract-assets config/assets.us.yaml\n" +
		"sotn-assets build-assets config/assets.us.yaml\n" + // once for both steps
		"es-python tools/castlemap/make.py --repo . --out castle_out --saturn saturn\n"
	if string(log) != want {
		t.Fatalf("helper calls:\n%s", log)
	}
}

func TestBuildCastleMapInterrupt(t *testing.T) {
	started := filepath.Join(t.TempDir(), "started")
	fakeTools(t, ": > "+started+"; exec sleep 60") // exec, as the es-python wrapper does
	w := &workspace{ps1: &PS1DiscInfo{}}
	dir := filepath.Dir(w.saturnDir())
	done := make(chan error, 1)
	go func() {
		_, err := BuildCastleMap(w, t.TempDir(), func(string) {})
		done <- err
	}()
	for i := 0; ; i++ {
		if _, err := os.Stat(started); err == nil {
			break
		}
		if i > 1000 {
			t.Fatal("the helper did not start")
		}
		time.Sleep(10 * time.Millisecond)
	}
	time.Sleep(100 * time.Millisecond) // run registers the kill just after the start
	removeDiscTemps()                  // what Ctrl+C and the window close call
	select {
	case err := <-done:
		if err == nil {
			t.Fatal("want an error from the killed helper")
		}
	case <-time.After(20 * time.Second):
		t.Fatal("the helper was not stopped")
	}
	if _, err := os.Stat(dir); !os.IsNotExist(err) {
		t.Fatalf("workspace %s was not removed", dir)
	}
	if _, err := w.prepare(func(string) {}); err == nil {
		t.Fatal("the next step may use the removed workspace")
	}
}

func TestBuildCastleMapFailure(t *testing.T) {
	calls := fakeTools(t, `echo progress; echo "KeyError: 'no0'" >&2; exit 1`)
	out := t.TempDir()
	w := &workspace{ps1: &PS1DiscInfo{}}
	dir := filepath.Dir(w.saturnDir()) // the folder exists, the Saturn step kept nothing
	_, err := BuildCastleMap(w, out, func(string) {})
	if err == nil || !strings.HasSuffix(err.Error(), "KeyError: 'no0'") {
		t.Fatalf("want the end of the Python error, got %v", err)
	}
	if _, err := os.Stat(filepath.Join(out, "data", "CASTLEMAP")); !os.IsNotExist(err) {
		t.Fatal("a failed run must write nothing")
	}
	if _, err := os.Stat(dir); !os.IsNotExist(err) {
		t.Fatalf("workspace %s was not removed", dir)
	}
	if log, _ := os.ReadFile(calls); strings.Contains(string(log), "--saturn") {
		t.Fatalf("no Saturn files, but: %s", log)
	}
}
