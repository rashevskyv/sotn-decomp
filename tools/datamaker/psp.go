package main

import (
	"bytes"
	"compress/flate"
	"crypto/sha1"
	"encoding/binary"
	"encoding/hex"
	"errors"
	"fmt"
	"io"
	"os"
	"path"
	"path/filepath"
	"strings"
)

var ErrPSPModifiedOrWrongRegion = errors.New("This PSP image does not match the expected Europe release (ULES-00841).")

var pspRequiredHashes = map[string]string{
	"PSP_GAME/USRDIR/res/ps/PSPBIN/cen.bin":     "5e2584e90e876ac2c35c6e5a18e5760015b13fcb",
	"PSP_GAME/USRDIR/res/ps/PSPBIN/dra.bin":     "2ba697c152e240ee0d69619f4a460d145fae04c0",
	"PSP_GAME/USRDIR/res/ps/PSPBIN/maria.bin":   "d50f2c928f7a01fb489628658f4c72a029befbd4",
	"PSP_GAME/USRDIR/res/ps/snd_e/SE/sd_mar2.spk": "9c8f2de887a41a893515b1142f532f2998ea211f",
}

type pspISOEntry struct {
	lba    uint32
	length uint32
}

type pspDiscReader struct {
	f         *os.File
	isCSO     bool
	csoIndex  []uint32
	csoAlign  uint8
	blockSize int64
}

func openPSPDisc(path string) (*pspDiscReader, error) {
	if err := checkUnsupportedExt(path); err != nil {
		return nil, err
	}
	f, err := os.Open(path)
	if err != nil {
		return nil, err
	}
	head := make([]byte, 24)
	if _, err := f.ReadAt(head, 0); err != nil {
		f.Close()
		return nil, err
	}
	if string(head[:4]) == "CISO" {
		total := binary.LittleEndian.Uint64(head[8:16])
		block := binary.LittleEndian.Uint32(head[16:20])
		if block != 2048 {
			f.Close()
			return nil, fmt.Errorf("unsupported CSO block size %d (expected 2048)", block)
		}
		align := head[21]
		n := int((total + uint64(block) - 1) / uint64(block))
		idxBytes := make([]byte, 4*(n+1))
		if _, err := f.ReadAt(idxBytes, 24); err != nil {
			f.Close()
			return nil, err
		}
		idx := make([]uint32, n+1)
		for i := range idx {
			idx[i] = binary.LittleEndian.Uint32(idxBytes[i*4 : i*4+4])
		}
		return &pspDiscReader{f: f, isCSO: true, csoIndex: idx, csoAlign: align, blockSize: 2048}, nil
	}
	return &pspDiscReader{f: f, blockSize: 2048}, nil
}

func (p *pspDiscReader) Close() error {
	if p.f != nil {
		err := p.f.Close()
		p.f = nil
		return err
	}
	return nil
}

func (p *pspDiscReader) readSector(lba uint32) ([]byte, error) {
	if !p.isCSO {
		buf := make([]byte, 2048)
		n, err := p.f.ReadAt(buf, int64(lba)*2048)
		if err != nil && err != io.EOF {
			return nil, err
		}
		if n < 2048 {
			return nil, io.EOF
		}
		return buf, nil
	}
	if int(lba)+1 >= len(p.csoIndex) {
		return nil, io.EOF
	}
	a := p.csoIndex[lba] & 0x7FFFFFFF
	b := p.csoIndex[lba+1] & 0x7FFFFFFF
	rawOff := int64(a) << p.csoAlign
	rawLen := int64(b-a) << p.csoAlign
	if rawLen <= 0 {
		return nil, io.EOF
	}
	comp := make([]byte, rawLen)
	if _, err := p.f.ReadAt(comp, rawOff); err != nil {
		return nil, err
	}
	if p.csoIndex[lba]&0x80000000 != 0 {
		if len(comp) < 2048 {
			return nil, io.EOF
		}
		return comp[:2048], nil
	}
	r := flate.NewReader(bytes.NewReader(comp))
	defer r.Close()
	out := make([]byte, 2048)
	if _, err := io.ReadFull(r, out); err != nil {
		return nil, err
	}
	return out, nil
}

func (p *pspDiscReader) readBytes(lba, length uint32) ([]byte, error) {
	if length == 0 {
		return nil, nil
	}
	sectors := int((length + 2047) / 2048)
	out := make([]byte, 0, sectors*2048)
	for i := 0; i < sectors; i++ {
		sec, err := p.readSector(lba + uint32(i))
		if err != nil {
			return nil, err
		}
		out = append(out, sec...)
	}
	return out[:length], nil
}

func (p *pspDiscReader) findEntry(rootLBA, rootLen uint32, targetRel string) (*pspISOEntry, error) {
	parts := strings.Split(targetRel, "/")
	curLBA, curLen := rootLBA, rootLen
	for idx, want := range parts {
		wantDir := idx < len(parts)-1
		dirBytes, err := p.readBytes(curLBA, curLen)
		if err != nil {
			return nil, err
		}
		found := false
		off := 0
		for off < len(dirBytes) {
			recLen := int(dirBytes[off])
			if recLen == 0 {
				off = ((off / 2048) + 1) * 2048
				continue
			}
			if off+recLen > len(dirBytes) || recLen < 34 {
				break
			}
			nameLen := int(dirBytes[off+32])
			if 33+nameLen <= recLen {
				rawName := dirBytes[off+33 : off+33+nameLen]
				if !(len(rawName) == 1 && (rawName[0] == 0 || rawName[0] == 1)) {
					clean := strings.TrimRight(strings.Split(string(rawName), ";")[0], ".")
					isDir := (dirBytes[off+25] & 2) != 0
					if strings.EqualFold(clean, want) && isDir == wantDir {
						lba := binary.LittleEndian.Uint32(dirBytes[off+2 : off+6])
						size := binary.LittleEndian.Uint32(dirBytes[off+10 : off+14])
						if !wantDir {
							return &pspISOEntry{lba: lba, length: size}, nil
						}
						curLBA, curLen = lba, size
						found = true
						break
					}
				}
			}
			off += recLen
		}
		if !found {
			return nil, nil
		}
	}
	return nil, nil
}

func ValidatePSPDiscID(isoPath string) (string, error) {
	if strings.TrimSpace(isoPath) == "" {
		return "", errors.New("no PSP image path")
	}
	r, err := openPSPDisc(isoPath)
	if err != nil {
		return "", err
	}
	defer r.Close()

	sec16, err := r.readSector(16)
	if err != nil || len(sec16) < 170 || string(sec16[1:6]) != "CD001" {
		return "", fmt.Errorf("%s is not a valid PSP ISO/CSO image", filepath.Base(isoPath))
	}
	rootLBA := binary.LittleEndian.Uint32(sec16[158:162])
	rootLen := binary.LittleEndian.Uint32(sec16[166:170])

	umdEntry, err := r.findEntry(rootLBA, rootLen, "UMD_DATA.BIN")
	if err != nil {
		return "", err
	}
	if umdEntry == nil {
		return "", fmt.Errorf("%s is not a PSP UMD image (UMD_DATA.BIN missing)", filepath.Base(isoPath))
	}
	size := umdEntry.length
	if size > 256 {
		size = 256
	}
	umd, err := r.readBytes(umdEntry.lba, size)
	if err != nil {
		return "", err
	}
	id := strings.TrimSpace(strings.SplitN(string(umd), "|", 2)[0])
	if id != ExpectedPSPID {
		return id, fmt.Errorf("%w (found %s)", ErrPSPModifiedOrWrongRegion, id)
	}

	for rel, wantSHA1 := range pspRequiredHashes {
		e, err := r.findEntry(rootLBA, rootLen, path.Clean(rel))
		if err != nil {
			return id, fmt.Errorf("read PSP %s: %w", rel, err)
		}
		if e == nil {
			return id, fmt.Errorf("%w (missing %s)", ErrPSPModifiedOrWrongRegion, rel)
		}
		data, err := r.readBytes(e.lba, e.length)
		if err != nil {
			return id, fmt.Errorf("read PSP %s: %w", rel, err)
		}
		sum := sha1.Sum(data)
		gotSHA1 := hex.EncodeToString(sum[:])
		if gotSHA1 != wantSHA1 {
			return id, fmt.Errorf("%w (%s SHA-1 mismatch)", ErrPSPModifiedOrWrongRegion, rel)
		}
	}

	return id, nil
}
