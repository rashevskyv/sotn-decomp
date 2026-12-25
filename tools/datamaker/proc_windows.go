//go:build windows

package main

import (
	"os"
	"os/exec"
	"strconv"
	"syscall"
)

func hideCmdWindow(cmd *exec.Cmd) {
	cmd.SysProcAttr = &syscall.SysProcAttr{HideWindow: true}
}

// stopTree ends p and what it started: es-python.exe is a PyInstaller launcher,
// the Python that works is its child.
func stopTree(p *os.Process) error {
	cmd := exec.Command("taskkill", "/T", "/F", "/PID", strconv.Itoa(p.Pid))
	hideCmdWindow(cmd)
	if cmd.Run() == nil {
		return nil
	}
	return p.Kill()
}
