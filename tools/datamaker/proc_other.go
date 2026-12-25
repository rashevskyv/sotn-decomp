//go:build !windows

package main

import (
	"os"
	"os/exec"
	"syscall"
)

func hideCmdWindow(_ *exec.Cmd) {}

// stopTree ends p. A Data Maker child then stops its own helper (main.go).
func stopTree(p *os.Process) error { return p.Signal(syscall.SIGTERM) }
