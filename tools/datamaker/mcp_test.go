package main

import (
	"archive/zip"
	"bytes"
	"context"
	"crypto/sha256"
	"encoding/json"
	"fmt"
	"io"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestMCPProtocol(t *testing.T) {
	in := strings.Join([]string{
		`{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-03-26"}}`,
		`{"jsonrpc":"2.0","method":"notifications/initialized"}`,
		`{"jsonrpc":"2.0","id":2,"method":"tools/list"}`,
		`{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"start_instructions","arguments":{"platform":"linux"}}}`,
		`{"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"build_game","arguments":{"ps1":"rel.cue","out":"x","target":"linux"}}}`,
		`{"jsonrpc":"2.0","id":5,"method":"nope"}`,
		`not json`,
	}, "\n") + "\n"
	var out bytes.Buffer
	stdout := os.Stdout
	err := serveMCP(strings.NewReader(in), &out)
	os.Stdout = stdout
	if err != nil {
		t.Fatal(err)
	}
	byID := map[string]map[string]any{}
	for _, line := range strings.Split(strings.TrimSpace(out.String()), "\n") {
		var m map[string]any
		if err := json.Unmarshal([]byte(line), &m); err != nil {
			t.Fatalf("not a JSON line: %q", line)
		}
		byID[fmt.Sprint(m["id"])] = m
	}
	text := func(id string) string {
		b, _ := json.Marshal(byID[id])
		return string(b)
	}
	for id, want := range map[string]string{
		"1":     `"protocolVersion":"2025-03-26"`,
		"2":     `"name":"build_to_switch_ftp"`,
		"3":     "sotn.ini",
		"4":     "absolute path",
		"5":     "-32601",
		"<nil>": "-32700",
	} {
		if !strings.Contains(text(id), want) {
			t.Errorf("reply %s: want %s in %s", id, want, text(id))
		}
	}
}

func TestDownloadGame(t *testing.T) {
	var z bytes.Buffer
	w := zip.NewWriter(&z)
	for _, name := range []string{"sotn-reborn-" + PortVersion + "-switch1.nro", "LICENSE"} {
		f, _ := w.Create(name)
		io.WriteString(f, name)
	}
	w.Close()
	asset := "sotn-reborn-" + PortVersion + "-switch1.zip"
	sum := fmt.Sprintf("%x", sha256.Sum256(z.Bytes()))
	srv := httptest.NewServer(http.HandlerFunc(func(rw http.ResponseWriter, r *http.Request) {
		switch r.URL.Path {
		case "/SHA256SUMS":
			fmt.Fprintf(rw, "%s  %s\n", sum, asset)
		case "/" + asset:
			rw.Write(z.Bytes())
		default:
			http.NotFound(rw, r)
		}
	}))
	defer srv.Close()

	sd := t.TempDir()
	if _, err := downloadGame(context.Background(), srv.URL+"/", "switch1", sd, func(string) {}); err != nil {
		t.Fatal(err)
	}
	if _, err := os.Stat(filepath.Join(sd, "switch", "sotn-native", "sotn.nro")); err != nil {
		t.Fatal(err)
	}
	// only the binary comes out, and no temporary file stays
	if left, _ := os.ReadDir(filepath.Join(sd, "switch", "sotn-native")); len(left) != 1 {
		t.Fatalf("unpacked %v, want only sotn.nro", left)
	}
	if _, err := verifyGameFolder(sd, "switch"); err == nil || !strings.Contains(err.Error(), "data/DRA.BIN") {
		t.Fatalf("verify of a folder without data: %v", err)
	}
	sum = strings.Repeat("0", 64)
	if _, err := downloadGame(context.Background(), srv.URL+"/", "switch1", t.TempDir(), func(string) {}); err == nil || !strings.Contains(err.Error(), "checksum mismatch") {
		t.Fatalf("damaged download: %v", err)
	}
}

func TestVerifyGameFolderSwitchWarnings(t *testing.T) {
	sd := t.TempDir()
	base := filepath.Join(sd, "switch", "sotn-native")
	for _, rel := range []string{"DRA.BIN", "F_MAP.BIN", "SD/XA_STR1", "ST/NO0/NO0.BIN", "BIN/ARC_F.BIN", "BIN/F_TITLE0.BIN"} {
		p := filepath.Join(base, "data", filepath.FromSlash(rel))
		if err := os.MkdirAll(filepath.Dir(p), 0755); err != nil {
			t.Fatal(err)
		}
		if err := os.WriteFile(p, []byte("ok"), 0644); err != nil {
			t.Fatal(err)
		}
	}
	createSizedFile(t, filepath.Join(base, "sotn-0.8.266-switch1.nro"), 10<<20)
	createSizedFile(t, filepath.Join(base, "sotn-0.8.266-switch2.nro"), 52<<20)
	if err := WriteReadyMarker(base, ReadyMarkerInfo{PortVersion: "0.8.266", Files: 6}); err != nil {
		t.Fatal(err)
	}

	raw, err := verifyGameFolder(sd, "switch")
	if err != nil {
		t.Fatalf("verifyGameFolder should warn without failing: %v", err)
	}
	res := raw.(obj)
	if ready, _ := res["ready_marker"].(bool); !ready {
		t.Fatalf("ready_marker = %v, want true", res["ready_marker"])
	}
	warns, _ := res["warnings"].([]string)
	joined := strings.Join(warns, "\n")
	if !strings.Contains(joined, "both Switch 1 and Switch 2") || !strings.Contains(joined, "smaller than 50 MB") {
		t.Fatalf("expected both NRO warnings, got %v", warns)
	}
}
