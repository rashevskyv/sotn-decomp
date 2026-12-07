package main

// PortVersion is overridden at link time via -ldflags "-X main.PortVersion=..."
// to match SOTN_VERSION in CMakeLists.txt.
var PortVersion = "0.8.237"

const (
	ExpectedPS1ID    = "SLUS-00067"
	ExpectedSaturnID = "T-9527G"
	ExpectedPSPID    = "ULES-00841"
)

// XACueContent matches XA_CUE in build.py (LF line endings).
const XACueContent = "FILE \"data/SD/XA_STR1\" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n"
