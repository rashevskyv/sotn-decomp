package main

import (
	"bufio"
	"fmt"
	"io"
	"net"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"testing"
)

// fakeFTP is a small strict FTP server on 127.0.0.1: MKD on an existing
// folder fails, RNTO onto an existing file fails, the first STOR fails once
// and SIZE can be turned off (then LIST is used).
type fakeFTP struct {
	root     string
	noSize   bool
	mu       sync.Mutex
	failNext bool
	ln       net.Listener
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
			fail := s.failNext
			s.failNext = false
			s.mu.Unlock()
			say("150 go")
			d, _ := pasv.Accept()
			pasv.Close()
			if fail {
				d.Close()
				say("451 failed once")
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
			if os.Remove(s.local(arg)) != nil {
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
			fmt.Fprintf(d, "-rw-r--r-- 1 user group %d Jan 1 00:00 %s\r\n", fi.Size(), fi.Name())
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
