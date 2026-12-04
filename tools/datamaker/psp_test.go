package main

import (
	"os"
	"testing"
)

func TestValidatePSPDiscID(t *testing.T) {
	iso := "/mnt/e/Emulators/RomHacking/Castlevania/Dracula X Chronicles/ISO/Castlevania The Dracula X Chronicles.iso"
	if _, err := os.Stat(iso); err != nil {
		t.Skip("PSP ISO not present")
	}
	id, err := ValidatePSPDiscID(iso)
	if err != nil {
		t.Fatalf("ValidatePSPDiscID: %v", err)
	}
	if id != "ULKS-46155" {
		t.Fatalf("got PSP disc ID %q, want ULKS-46155", id)
	}
}
