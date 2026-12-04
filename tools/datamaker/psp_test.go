package main

import (
	"crypto/sha1"
	"encoding/hex"
	"errors"
	"os"
	"path/filepath"
	"testing"
)

func TestPSPRequiredHashesMatchDisksPSPEU(t *testing.T) {
	home, err := os.UserHomeDir()
	if err != nil {
		t.Fatal(err)
	}
	pspDir := filepath.Join(home, "sotn", "sotn-decomp", "disks", "pspeu")
	if _, err := os.Stat(pspDir); err != nil {
		t.Skip("disks/pspeu not present")
	}
	for rel, want := range pspRequiredHashes {
		data, err := os.ReadFile(filepath.Join(pspDir, filepath.FromSlash(rel)))
		if err != nil {
			t.Fatalf("missing %s: %v", rel, err)
		}
		sum := sha1.Sum(data)
		got := hex.EncodeToString(sum[:])
		if got != want {
			t.Fatalf("SHA-1 mismatch for %s: got %s, want %s", rel, got, want)
		}
	}
}

func TestValidatePSPDiscIDRejectsNonEU(t *testing.T) {
	iso := "/mnt/e/Emulators/RomHacking/Castlevania/Dracula X Chronicles/ISO/Castlevania The Dracula X Chronicles.iso"
	if _, err := os.Stat(iso); err != nil {
		t.Skip("PSP ISO not present")
	}
	id, err := ValidatePSPDiscID(iso)
	if id != "ULKS-46155" {
		t.Fatalf("got PSP disc ID %q, want ULKS-46155", id)
	}
	if !errors.Is(err, ErrPSPModifiedOrWrongRegion) {
		t.Fatalf("expected ErrPSPModifiedOrWrongRegion for ULKS-46155, got: %v", err)
	}
}
