package main

import (
	"bufio"
	"fmt"
	"io"
	"net"
	"os"
	"path/filepath"
	"sort"
	"strings"
	"sync"
	"testing"
)

// fakeFTP is a small strict FTP server on 127.0.0.1: MKD on an existing
// folder fails, RNTO onto an existing file fails, the first STOR fails once
// and SIZE can be turned off (then LIST is used).
type fakeFTP struct {
	root       string
	noSize     bool
	mu         sync.Mutex
	failNext   bool
	failOn     string
	refuseDele string // DELE of a name containing this fails with 550 although the file stays
	events     []string
	ln         net.Listener
}

func (s *fakeFTP) serve(t *testing.T) string {
	ln, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Skipf("cannot listen on localhost: %v", err)
	}
	s.ln = ln
	go func() {
		for {
			c, err := ln.Accept()
			if err != nil {
				return
			}
			go s.session(c)
		}
	}()
	t.Cleanup(func() { ln.Close() })
	return ln.Addr().String()
}

func (s *fakeFTP) local(p string) string {
	return filepath.Join(s.root, filepath.FromSlash(strings.TrimPrefix(p, "/")))
}

func (s *fakeFTP) session(c net.Conn) {
	defer c.Close()
	r := bufio.NewReader(c)
	say := func(f string, a ...any) { fmt.Fprintf(c, f+"\r\n", a...) }
	say("220 fake")
	var pasv net.Listener
	var from string
	for {
		line, err := r.ReadString('\n')
		if err != nil {
			return
		}
		cmd, arg, _ := strings.Cut(strings.TrimRight(line, "\r\n"), " ")
		switch strings.ToUpper(cmd) {
		case "USER":
			say("331 pass")
		case "PASS":
			say("230 ok")
		case "TYPE":
			say("200 ok")
		case "PASV":
			pasv, _ = net.Listen("tcp", "127.0.0.1:0")
			port := pasv.Addr().(*net.TCPAddr).Port
			if s.noSize { // some servers omit the parentheses
				say("227 =10,9,8,7,%d,%d", port/256, port%256)
			} else {
				say("227 Entering Passive Mode (10,9,8,7,%d,%d).", port/256, port%256) // wrong IP on purpose
			}
		case "MKD":
			if err := os.Mkdir(s.local(arg), 0755); err != nil {
				say("550 exists")
			} else {
				say("257 made")
			}
		case "STOR":
			s.mu.Lock()
			fail := s.failNext || (s.failOn != "" && strings.Contains(arg, s.failOn))
			if s.failNext {
				s.failNext = false
			}
			s.mu.Unlock()
			say("150 go")
			d, _ := pasv.Accept()
			pasv.Close()
			if fail {
				d.Close()
				say("451 failed")
				return // drop the control connection too
			}
			f, err := os.Create(s.local(arg))
			if err != nil {
				d.Close()
				say("553 %v", err)
				continue
			}
			io.Copy(f, d)
			f.Close()
			d.Close()
			say("226 done")
		case "DELE":
			s.mu.Lock()
			s.events = append(s.events, "DELE "+arg)
			s.mu.Unlock()
			if s.refuseDele != "" && strings.Contains(arg, s.refuseDele) {
				say("550 permission denied")
			} else if os.Remove(s.local(arg)) != nil {
				say("550 no")
			} else {
				say("250 ok")
			}
		case "RNFR":
			from = arg
			say("350 ok")
		case "RNTO":
			if _, err := os.Stat(s.local(arg)); err == nil {
				say("550 target exists")
				continue
			}
			if os.Rename(s.local(from), s.local(arg)) != nil {
				say("550 no")
			} else {
				s.mu.Lock()
				s.events = append(s.events, "RNTO "+arg)
				s.mu.Unlock()
				say("250 ok")
			}
		case "SIZE":
			fi, err := os.Stat(s.local(arg))
			if s.noSize {
				say("502 not implemented")
			} else if err != nil {
				say("550 no")
			} else {
				say("213 %d", fi.Size())
			}
		case "LIST":
			fi, err := os.Stat(s.local(arg))
			if err != nil {
				say("550 no")
				continue
			}
			say("150 list")
			d, _ := pasv.Accept()
			pasv.Close()
			if fi.IsDir() {
				entries, _ := os.ReadDir(s.local(arg))
				sort.Slice(entries, func(i, j int) bool { return entries[i].Name() < entries[j].Name() })
				for _, e := range entries {
					info, err := e.Info()
					if err != nil {
						continue
					}
					perm := "-rw-r--r--"
					if e.IsDir() {
						perm = "drwxr-xr-x"
					}
					fmt.Fprintf(d, "%s 1 user group %d Jan 1 00:00 %s\r\n", perm, info.Size(), e.Name())
				}
			} else {
				fmt.Fprintf(d, "-rw-r--r-- 1 user group %d Jan 1 00:00 %s\r\n", fi.Size(), fi.Name())
			}
			d.Close()
			say("226 done")
		case "QUIT":
			say("221 bye")
			return
		default:
			say("502 %s", cmd)
		}
	}
}

func TestUploadFTP(t *testing.T) {
	local := filepath.Join(t.TempDir(), "switch", "sotn-native")
	files := map[string]string{
		"sotn-xa.cue":           XACueContent,
		"data/BIN/F_TITLE0.BIN": strings.Repeat("x", 70000),
		"data/ST/NO0/NO0.BIN":   "stage",
	}
	for rel, body := range files {
		p := filepath.Join(local, filepath.FromSlash(rel))
		os.MkdirAll(filepath.Dir(p), 0755)
		if err := os.WriteFile(p, []byte(body), 0644); err != nil {
			t.Fatal(err)
		}
	}
	for _, noSize := range []bool{false, true} {
		srv := &fakeFTP{root: t.TempDir(), noSize: noSize, failNext: true}
		os.MkdirAll(filepath.Join(srv.root, "switch"), 0755) // MKD of an existing folder must not stop the upload
		addr := srv.serve(t)
		// a second run over existing files must replace them (RNTO onto a file fails here)
		for run := 0; run < 2; run++ {
			tgt, err := ParseFTPAddr("user:secret@"+addr, "", "", "")
			if err != nil {
				t.Fatal(err)
			}
			var logs []string
			n, err := UploadFTP(tgt, local, func(s string) { logs = append(logs, s) })
			if err != nil || n != len(files) {
				t.Fatalf("noSize=%v run %d: n=%d err=%v", noSize, run, n, err)
			}
			if strings.Contains(strings.Join(logs, "\n"), "secret") {
				t.Fatal("password printed in the log")
			}
		}
		for rel, body := range files {
			got, err := os.ReadFile(filepath.Join(srv.root, "switch", "sotn-native", filepath.FromSlash(rel)))
			if err != nil || string(got) != body {
				t.Fatalf("noSize=%v: %s not uploaded right: %v", noSize, rel, err)
			}
		}
		if left, _ := filepath.Glob(filepath.Join(srv.root, "switch", "sotn-native", "*.dm_tmp")); len(left) > 0 {
			t.Fatalf("temp files left: %v", left)
		}
	}
}

// Real PS1 data over FTP; set SOTN_PS1_CUE to run it.
func TestUploadFTPPS1(t *testing.T) {
	cue := os.Getenv("SOTN_PS1_CUE")
	if cue == "" {
		t.Skip("SOTN_PS1_CUE not set")
	}
	info, err := OpenAndValidatePS1US(cue)
	if err != nil {
		t.Fatal(err)
	}
	defer info.Image.Close()
	rep, err := ExtractPS1US(info, t.TempDir(), TargetSwitch, nil)
	if err != nil {
		t.Fatal(err)
	}
	srv := &fakeFTP{root: t.TempDir(), noSize: true}
	tgt, _ := ParseFTPAddr(srv.serve(t), "", "", "")
	n, err := UploadFTP(tgt, rep.OutputBase, func(string) {})
	if err != nil || n != rep.FilesCount+1 { // + sotn-xa.cue
		t.Fatalf("n=%d files=%d err=%v", n, rep.FilesCount, err)
	}
	if _, err := os.Stat(filepath.Join(srv.root, "switch", "sotn-native", "data", "BIN", "F_TITLE0.BIN")); err != nil {
		t.Fatal(err)
	}
}

func TestParseFTPAddr(t *testing.T) {
	cases := []struct{ in, addr, user string }{
		{"192.0.2.10", "192.0.2.10:5000", "anonymous"},
		{"ftp://192.0.2.10:21/", "192.0.2.10:21", "anonymous"},
		{"me:pw@192.0.2.10", "192.0.2.10:5000", "me"},
		{"FTP://192.0.2.10", "192.0.2.10:5000", "anonymous"},
	}
	for _, c := range cases {
		got, err := ParseFTPAddr(c.in, "", "", "")
		if err != nil || got.Addr != c.addr || got.User != c.user || got.Root != "/" {
			t.Fatalf("ParseFTPAddr(%q) = %+v, %v", c.in, got, err)
		}
	}
}

func TestUploadFTPMarkerOrderAndFailure(t *testing.T) {
	local := filepath.Join(t.TempDir(), "switch", "sotn-native")
	files := map[string]string{
		"data/DRA.BIN":     "dra",
		ReadyMarkerName:    "port_version=0.8.266\nfiles=1\nsaturn=0\nspanish=0\npsp_voices=0\nhd=none\nmap_pictures=0\nmade=2026-12-15T00:00:00Z\n",
		"lang/es/pack.bin": "es",
		"sotn-xa.cue":      XACueContent,
		"voice/jp/358.pcm": "v",
	}
	for rel, body := range files {
		p := filepath.Join(local, filepath.FromSlash(rel))
		if err := os.MkdirAll(filepath.Dir(p), 0755); err != nil {
			t.Fatal(err)
		}
		if err := os.WriteFile(p, []byte(body), 0644); err != nil {
			t.Fatal(err)
		}
	}

	t.Run("deletes remote marker first and uploads marker last", func(t *testing.T) {
		srv := &fakeFTP{root: t.TempDir()}
		remoteMarker := filepath.Join(srv.root, "switch", "sotn-native", ReadyMarkerName)
		if err := os.MkdirAll(filepath.Dir(remoteMarker), 0755); err != nil {
			t.Fatal(err)
		}
		if err := os.WriteFile(remoteMarker, []byte("stale=1\n"), 0644); err != nil {
			t.Fatal(err)
		}
		tgt, err := ParseFTPAddr(srv.serve(t), "", "", "")
		if err != nil {
			t.Fatal(err)
		}
		n, _, err := UploadFTPWithChecks(tgt, local, nil, func(string) {})
		if err != nil || n != len(files) {
			t.Fatalf("UploadFTPWithChecks: n=%d err=%v", n, err)
		}

		srv.mu.Lock()
		events := append([]string(nil), srv.events...)
		srv.mu.Unlock()
		if len(events) == 0 || events[0] != "DELE /switch/sotn-native/"+ReadyMarkerName {
			t.Fatalf("first event = %q, want DELE marker first; events=%v", events[0], events)
		}
		var rntos []string
		for _, e := range events {
			if strings.HasPrefix(e, "RNTO ") {
				rntos = append(rntos, e)
			}
		}
		if len(rntos) != len(files) {
			t.Fatalf("got %d RNTO events, want %d: %v", len(rntos), len(files), rntos)
		}
		if wantLast := "RNTO /switch/sotn-native/" + ReadyMarkerName; rntos[len(rntos)-1] != wantLast {
			t.Fatalf("last RNTO = %q, want %q (all=%v)", rntos[len(rntos)-1], wantLast, rntos)
		}
	})

	t.Run("failed upload leaves no remote marker", func(t *testing.T) {
		srv := &fakeFTP{root: t.TempDir(), failOn: "sotn-xa.cue"}
		remoteMarker := filepath.Join(srv.root, "switch", "sotn-native", ReadyMarkerName)
		if err := os.MkdirAll(filepath.Dir(remoteMarker), 0755); err != nil {
			t.Fatal(err)
		}
		if err := os.WriteFile(remoteMarker, []byte("stale=1\n"), 0644); err != nil {
			t.Fatal(err)
		}
		tgt, err := ParseFTPAddr(srv.serve(t), "", "", "")
		if err != nil {
			t.Fatal(err)
		}
		if _, _, err := UploadFTPWithChecks(tgt, local, nil, func(string) {}); err == nil {
			t.Fatal("expected upload failure")
		}
		if _, err := os.Stat(remoteMarker); !os.IsNotExist(err) {
			t.Fatalf("remote marker must be absent after failed upload, err=%v", err)
		}
	})
}

func TestUploadFTPMarkerDeleteRefused(t *testing.T) {
	local := filepath.Join(t.TempDir(), "switch", "sotn-native")
	if err := os.MkdirAll(filepath.Join(local, "data"), 0755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(local, "data", "DRA.BIN"), []byte("dra"), 0644); err != nil {
		t.Fatal(err)
	}
	if err := WriteReadyMarker(local, ReadyMarkerInfo{PortVersion: "0.8.266", Files: 1}); err != nil {
		t.Fatal(err)
	}

	t.Run("refused delete with the marker present stops the upload", func(t *testing.T) {
		srv := &fakeFTP{root: t.TempDir(), refuseDele: ReadyMarkerName}
		remoteDir := filepath.Join(srv.root, "switch", "sotn-native")
		if err := os.MkdirAll(remoteDir, 0755); err != nil {
			t.Fatal(err)
		}
		if err := os.WriteFile(filepath.Join(remoteDir, ReadyMarkerName), []byte("stale=1\n"), 0644); err != nil {
			t.Fatal(err)
		}
		tgt, _ := ParseFTPAddr(srv.serve(t), "", "", "")
		n, _, err := UploadFTPWithChecks(tgt, local, nil, func(string) {})
		if err == nil || n != 0 || !strings.Contains(err.Error(), "cannot delete the old") {
			t.Fatalf("want a clear delete error and no files, got n=%d err=%v", n, err)
		}
		if _, err := os.Stat(filepath.Join(remoteDir, "data", "DRA.BIN")); err == nil {
			t.Fatal("files were uploaded after the delete was refused")
		}
	})

	t.Run("file not found on delete is fine", func(t *testing.T) {
		srv := &fakeFTP{root: t.TempDir()}
		tgt, _ := ParseFTPAddr(srv.serve(t), "", "", "")
		if _, _, err := UploadFTPWithChecks(tgt, local, nil, func(string) {}); err != nil {
			t.Fatal(err)
		}
	})

	t.Run("marker size is checked before the final rename", func(t *testing.T) {
		srv := &fakeFTP{root: t.TempDir()}
		tgt, _ := ParseFTPAddr(srv.serve(t), "", "", "")
		if _, _, err := UploadFTPWithChecks(tgt, local, nil, func(string) {}); err != nil {
			t.Fatal(err)
		}
		// unit-level: a wrong expected size must fail before RNTO and leave no marker
		c, err := ftpDial(tgt)
		if err != nil {
			t.Fatal(err)
		}
		defer c.close()
		remote := "/switch/sotn-native/" + ReadyMarkerName
		if _, _, err := c.cmd(0, "DELE %s", remote); err != nil {
			t.Fatal(err)
		}
		warned := false
		err = c.putFile(filepath.Join(local, ReadyMarkerName), remote, 1, &warned, func(string) {})
		if err == nil || !strings.Contains(err.Error(), "size after upload") {
			t.Fatalf("want a size error, got %v", err)
		}
		if _, err := os.Stat(filepath.Join(srv.root, "switch", "sotn-native", ReadyMarkerName)); !os.IsNotExist(err) {
			t.Fatalf("marker must not exist after a failed size check, err=%v", err)
		}
		if left, _ := filepath.Glob(filepath.Join(srv.root, "switch", "sotn-native", "*.dm_tmp")); len(left) > 0 {
			t.Fatalf("temp files left: %v", left)
		}
	})
}

func TestUploadFTPFolderWarnings(t *testing.T) {
	local := filepath.Join(t.TempDir(), "switch", "sotn-native")
	if err := os.MkdirAll(filepath.Join(local, "data"), 0755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(local, "data", "DRA.BIN"), []byte("dra"), 0644); err != nil {
		t.Fatal(err)
	}
	if err := WriteReadyMarker(local, ReadyMarkerInfo{PortVersion: "0.8.266", Files: 1}); err != nil {
		t.Fatal(err)
	}

	run := func(t *testing.T, setupRemote func(remoteDir string), localNRODir string) []string {
		t.Helper()
		srv := &fakeFTP{root: t.TempDir()}
		remoteDir := filepath.Join(srv.root, "switch", "sotn-native")
		if err := os.MkdirAll(remoteDir, 0755); err != nil {
			t.Fatal(err)
		}
		setupRemote(remoteDir)
		tgt, err := ParseFTPAddr(srv.serve(t), "", "", "")
		if err != nil {
			t.Fatal(err)
		}
		var dirs []string
		if localNRODir != "" {
			dirs = append(dirs, localNRODir)
		}
		_, warns, err := UploadFTPWithChecks(tgt, local, dirs, func(string) {})
		if err != nil {
			t.Fatalf("UploadFTPWithChecks failed: %v", err)
		}
		return warns
	}

	t.Run("no remote nro", func(t *testing.T) {
		warns := run(t, func(string) {}, "")
		if len(warns) != 1 || !strings.Contains(warns[0], "no .nro") {
			t.Fatalf("got %v", warns)
		}
	})

	t.Run("both switch1 and switch2 remote nro", func(t *testing.T) {
		warns := run(t, func(dir string) {
			createSizedFile(t, filepath.Join(dir, "sotn-0.8.266-switch1.nro"), minNROSizeBytes)
			createSizedFile(t, filepath.Join(dir, "sotn-0.8.266-switch2.nro"), minNROSizeBytes)
		}, "")
		if len(warns) != 1 || !strings.Contains(warns[0], "both Switch 1 and Switch 2") {
			t.Fatalf("got %v", warns)
		}
	})

	t.Run("remote nro smaller than 50 MB", func(t *testing.T) {
		warns := run(t, func(dir string) {
			createSizedFile(t, filepath.Join(dir, "sotn.nro"), 12<<20)
		}, "")
		if len(warns) != 1 || !strings.Contains(warns[0], "smaller than 50 MB") {
			t.Fatalf("got %v", warns)
		}
	})

	t.Run("remote nro size differs from local nro", func(t *testing.T) {
		localNROs := t.TempDir()
		createSizedFile(t, filepath.Join(localNROs, "sotn-0.8.266-switch1.nro"), 56<<20)
		warns := run(t, func(dir string) {
			createSizedFile(t, filepath.Join(dir, "sotn-0.8.266-switch1.nro"), 52<<20)
		}, localNROs)
		if len(warns) != 1 || !strings.Contains(warns[0], "differs from local") {
			t.Fatalf("got %v", warns)
		}
	})

	t.Run("matching valid nro gives no warnings", func(t *testing.T) {
		localNROs := t.TempDir()
		createSizedFile(t, filepath.Join(localNROs, "sotn-0.8.266-switch1.nro"), 55<<20)
		warns := run(t, func(dir string) {
			createSizedFile(t, filepath.Join(dir, "sotn-0.8.266-switch1.nro"), 55<<20)
		}, localNROs)
		if len(warns) != 0 {
			t.Fatalf("expected 0 warnings, got %v", warns)
		}
	})
}
