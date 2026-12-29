package main

import (
	"encoding/binary"
	"os"
	"path/filepath"
	"testing"
)

// A package whose file table is not at block 0 and whose header is not 0xB000.
func TestHodBanksInPackage(t *testing.T) {
	const base = 0xA000
	d := make([]byte, base+5*0x1000) // hash table, blocks 0-3
	copy(d, "LIVE")
	binary.BigEndian.PutUint32(d[0x340:], base-0x100)
	copy(d[0x379:], []byte{0x24, 0, 1, 1, 0, 2, 0, 0}) // read-only, 1 table block, at 2
	copy(d[base+2*0x18+0x15:], []byte{0xFF, 0xFF, 0xFF})
	copy(d[base+1*0x18+0x15:], []byte{0, 0, 3}) // the bank: blocks 1, 3
	e := d[base+0x3000:]
	name := "BGM_DLC01_10.xwb"
	copy(e, name)
	e[0x28] = byte(len(name))
	e[0x29], e[0x2F] = 2, 1
	binary.BigEndian.PutUint32(e[0x34:], 0x1002)
	copy(d[base+0x2000:], "DNBW")
	copy(d[base+0x4000:], "ok")
	dir := t.TempDir()
	if err := os.WriteFile(filepath.Join(dir, "pack"), d, 0o600); err != nil {
		t.Fatal(err)
	}
	banks, err := findHodBanks(dir, func(s string) { t.Error(s) })
	if err != nil || len(banks) != 1 {
		t.Fatalf("banks %v, %v", banks, err)
	}
	got, err := banks["bgm_dlc01_10"].read()
	if err != nil || len(got) != 0x1002 || string(got[:4]) != "DNBW" || string(got[0x1000:]) != "ok" {
		t.Fatalf("%d bytes, %v", len(got), err)
	}
	if _, _, _, _, err := xwbToXMA(got); err == nil {
		t.Fatal("an empty wave bank was accepted")
	}
}

func TestSetHodLoop(t *testing.T) {
	got := setHodLoop("30F 0 1 2 3\r\n31f 0 4 5 6\n", "31F", "0 7 8 9")
	if want := "30F 0 1 2 3\n31F 0 7 8 9\n"; got != want {
		t.Fatalf("got %q, want %q", got, want)
	}
}
