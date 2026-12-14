package main

import (
	"os"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
	"time"
)

func TestReplaceFile(t *testing.T) {
	dir := t.TempDir()
	dst := filepath.Join(dir, "SD23.ogg")
	write := func(name, text string) string {
		p := filepath.Join(dir, name)
		if err := os.WriteFile(p, []byte(text), 0644); err != nil {
			t.Fatal(err)
		}
		return p
	}
	check := func(want string) {
		if got, _ := os.ReadFile(dst); string(got) != want {
			t.Fatalf("target holds %q, want %q", got, want)
		}
	}

	write("SD23.ogg", "old")
	if err := os.Chmod(dst, 0444); err != nil {
		t.Fatal(err)
	}
	if err := replaceFile(write("a.dm_tmp", "new"), dst); err != nil {
		t.Fatalf("read-only target: %v", err)
	}
	check("new")

	if runtime.GOOS != "windows" {
		return // only Windows refuses to replace an open file
	}
	held, err := os.Open(dst)
	if err != nil {
		t.Fatal(err)
	}
	time.AfterFunc(500*time.Millisecond, func() { held.Close() })
	if err := replaceFile(write("b.dm_tmp", "after release"), dst); err != nil {
		t.Fatalf("target released after 0.5 s: %v", err)
	}
	check("after release")

	held, err = os.Open(dst)
	if err != nil {
		t.Fatal(err)
	}
	defer held.Close()
	src := write("c.dm_tmp", "never")
	err = replaceFile(src, dst)
	if err == nil || !strings.Contains(err.Error(), "Close the game") {
		t.Fatalf("target held: %v", err)
	}
	if _, e := os.Stat(src); e == nil {
		t.Fatal("temporary file left behind")
	}
}
