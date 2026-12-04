package main

import (
	"bytes"
	"compress/flate"
	"encoding/binary"
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"strings"
)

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

func ValidatePSPDiscID(path string) (string, error) {
	if strings.TrimSpace(path) == "" {
		return "", errors.New("no PSP image path")
	}
	r, err := openPSPDisc(path)
	if err != nil {
		return "", err
	}
	defer r.Close()

	sec16, err := r.readSector(16)
	if err != nil || len(sec16) < 170 || string(sec16[1:6]) != "CD001" {
		return "", fmt.Errorf("%s is not a valid PSP ISO/CSO image", filepath.Base(path))
	}
	rootLBA := binary.LittleEndian.Uint32(sec16[158:162])
	rootLen := binary.LittleEndian.Uint32(sec16[166:170])
	dirBytes, err := r.readBytes(rootLBA, rootLen)
	if err != nil {
		return "", err
	}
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
			name := string(dirBytes[off+33 : off+33+nameLen])
			clean := strings.ToUpper(strings.TrimRight(strings.Split(name, ";")[0], "."))
			if clean == "UMD_DATA.BIN" {
				lba := binary.LittleEndian.Uint32(dirBytes[off+2 : off+6])
				size := binary.LittleEndian.Uint32(dirBytes[off+10 : off+14])
				if size > 256 {
					size = 256
				}
				umd, err := r.readBytes(lba, size)
				if err != nil {
					return "", err
				}
				id := strings.SplitN(string(umd), "|", 2)[0]
				return strings.TrimSpace(id), nil
			}
		}
		off += recLen
	}
	return "", fmt.Errorf("%s is not a PSP UMD image (UMD_DATA.BIN missing)", filepath.Base(path))
}
