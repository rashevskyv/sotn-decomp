//go:build windows

package main

import (
	"os"
	"syscall"
)

func initCLIOutput() {
	k32 := syscall.NewLazyDLL("kernel32.dll")
	getFileType := k32.NewProc("GetFileType")
	attachConsole := k32.NewProc("AttachConsole")

	tOut, _, _ := getFileType.Call(os.Stdout.Fd())
	tErr, _, _ := getFileType.Call(os.Stderr.Fd())
	if tOut != 0 && tErr != 0 {
		return
	}
	const attachParentProcess = ^uintptr(0)
	r, _, _ := attachConsole.Call(attachParentProcess)
	if r == 0 {
		return
	}
	if tOut == 0 {
		if f, err := os.OpenFile("CONOUT$", os.O_WRONLY, 0); err == nil {
			os.Stdout = f
		}
	}
	if tErr == 0 {
		if f, err := os.OpenFile("CONOUT$", os.O_WRONLY, 0); err == nil {
			os.Stderr = f
		}
	}
}
