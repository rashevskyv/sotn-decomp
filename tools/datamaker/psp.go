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
	"PSP_GAME/USRDIR/res/ps/PSPBIN/cen.bin":       "5e2584e90e876ac2c35c6e5a18e5760015b13fcb",
	"PSP_GAME/USRDIR/res/ps/PSPBIN/dra.bin":       "2ba697c152e240ee0d69619f4a460d145fae04c0",
	"PSP_GAME/USRDIR/res/ps/PSPBIN/maria.bin":     "d50f2c928f7a01fb489628658f4c72a029befbd4",
	"PSP_GAME/USRDIR/res/ps/snd_e/SE/sd_mar2.spk": "9c8f2de887a41a893515b1142f532f2998ea211f",
}

type pspISOEntry struct {
	rel    string
	lba    uint32
	length uint32
}

type PSPDiscInfo struct {
	Reader        *pspDiscReader
	DiscID        string
	RootLBA       uint32
	RootLen       uint32
	EUAssetsMatch bool
	EUMismatch    string
	Files         map[string]pspISOEntry
}

func (p *PSPDiscInfo) Close() error {
	if p != nil && p.Reader != nil {
		return p.Reader.Close()
	}
	return nil
}

func (p *PSPDiscInfo) EnsureFileIndex() error {
	if p.Files != nil {
		return nil
	}
	files := make(map[string]pspISOEntry)
	if err := p.Reader.collectFiles(p.RootLBA, p.RootLen, "", files, 0); err != nil {
		return err
	}
	p.Files = files
	return nil
}

type pspDiscReader struct {
	f         *os.File
	isCSO     bool
	csoIndex  []uint32
	csoAlign  uint8
	blockSize int64
	imageSize int64
	path      string // the .iso or .cso being read, for the Python tools
	cleanup   func() // removes the temporary image, if one was made
}

func openPSPDisc(path string) (*pspDiscReader, error) {
	f, err := os.Open(path)
	if err != nil {
		return nil, err
	}
	head := make([]byte, 24)
	if _, err := f.ReadAt(head, 0); err != nil {
		f.Close()
		return nil, err
	}
	st, err := f.Stat()
	if err != nil {
		f.Close()
		return nil, err
	}
	if string(head[:4]) == "CISO" {
		version := head[20]
		if version > 1 {
			f.Close()
			return nil, fmt.Errorf("unsupported CSO version %d (expected <= 1)", version)
		}
		total := binary.LittleEndian.Uint64(head[8:16])
		block := binary.LittleEndian.Uint32(head[16:20])
		if block != 2048 {
			f.Close()
			return nil, fmt.Errorf("unsupported CSO block size %d (expected 2048)", block)
		}
		align := head[21]
		if align > 16 {
			f.Close()
			return nil, fmt.Errorf("unsupported CSO index alignment shift %d", align)
		}
		if total == 0 || total > 4*1024*1024*1024 {
			f.Close()
			return nil, fmt.Errorf("invalid CSO uncompressed size %d", total)
		}
		n := int((total + uint64(block) - 1) / uint64(block))
		idxTableBytes := int64(4) * int64(n+1)
		if 24+idxTableBytes > st.Size() {
			f.Close()
			return nil, errors.New("truncated CSO sector index table")
		}
		idxBytes := make([]byte, idxTableBytes)
		if _, err := io.ReadFull(io.NewSectionReader(f, 24, idxTableBytes), idxBytes); err != nil {
			f.Close()
			return nil, err
		}
		idx := make([]uint32, n+1)
		for i := range idx {
			idx[i] = binary.LittleEndian.Uint32(idxBytes[i*4 : i*4+4])
		}
		return &pspDiscReader{f: f, isCSO: true, csoIndex: idx, csoAlign: align, blockSize: 2048, imageSize: int64(total)}, nil
	}
	return &pspDiscReader{f: f, blockSize: 2048, imageSize: st.Size()}, nil
}

func (p *pspDiscReader) Close() error {
	if p.f != nil {
		err := p.f.Close()
		p.f = nil
		if p.cleanup != nil {
			p.cleanup()
		}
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
	if b < a {
		return nil, fmt.Errorf("corrupt CSO index at sector %d (%d < %d)", lba, b, a)
	}
	rawOff := int64(a) << p.csoAlign
	rawLen := int64(b-a) << p.csoAlign
	if rawLen <= 0 {
		return nil, io.EOF
	}
	if rawLen > 64*1024 {
		return nil, fmt.Errorf("corrupt CSO sector %d compressed length %d exceeds cap", lba, rawLen)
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
	if uint64(length) > maxISOReadBytes {
		return nil, fmt.Errorf("PSP ISO read of %d bytes exceeds %d-byte limit", length, maxISOReadBytes)
	}
	if p.imageSize >= 0 {
		startOff := int64(lba) * 2048
		if startOff >= p.imageSize || int64(length) > p.imageSize-startOff {
			return nil, fmt.Errorf("PSP ISO read of %d bytes at LBA %d exceeds image size %d", length, lba, p.imageSize)
		}
	}
	sectors := int((uint64(length) + 2047) / 2048)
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
							return &pspISOEntry{rel: targetRel, lba: lba, length: size}, nil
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

func (p *pspDiscReader) collectFiles(dirLBA, dirLen uint32, prefix string, out map[string]pspISOEntry, depth int) error {
	if depth > 16 {
		return errors.New("PSP ISO directory tree too deep")
	}
	dirBytes, err := p.readBytes(dirLBA, dirLen)
	if err != nil {
		return fmt.Errorf("read PSP directory %q: %w", prefix, err)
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
			rawName := dirBytes[off+33 : off+33+nameLen]
			if !(len(rawName) == 1 && (rawName[0] == 0 || rawName[0] == 1)) {
				clean := strings.TrimRight(strings.Split(string(rawName), ";")[0], ".")
				if clean != "" {
					lba := binary.LittleEndian.Uint32(dirBytes[off+2 : off+6])
					size := binary.LittleEndian.Uint32(dirBytes[off+10 : off+14])
					isDir := (dirBytes[off+25] & 2) != 0
					rel := clean
					if prefix != "" {
						rel = prefix + "/" + clean
					}
					if isDir {
						if err := p.collectFiles(lba, size, rel, out, depth+1); err != nil {
							return err
						}
					} else {
						out[strings.ToLower(rel)] = pspISOEntry{rel: rel, lba: lba, length: size}
					}
				}
			}
		}
		off += recLen
	}
	return nil
}

func OpenPSPDisc(isoPath string) (*PSPDiscInfo, error) {
	if strings.TrimSpace(isoPath) == "" {
		return nil, errors.New("no PSP image path")
	}
	plain, cleanup, err := prepareDisc(isoPath, true)
	if err != nil {
		return nil, err
	}
	r, err := openPSPDisc(plain)
	if err != nil {
		cleanup()
		return nil, err
	}
	r.path = plain
	forget := closeAtExit(r.Close)
	r.cleanup = func() { cleanup(); forget() }

	sec16, err := r.readSector(16)
	if err != nil || len(sec16) < 170 || string(sec16[1:6]) != "CD001" {
		r.Close()
		return nil, fmt.Errorf("%s is not a valid PSP ISO/CSO image", filepath.Base(isoPath))
	}
	rootLBA := binary.LittleEndian.Uint32(sec16[158:162])
	rootLen := binary.LittleEndian.Uint32(sec16[166:170])

	umdEntry, err := r.findEntry(rootLBA, rootLen, "UMD_DATA.BIN")
	if err != nil {
		r.Close()
		return nil, err
	}
	if umdEntry == nil {
		r.Close()
		return nil, fmt.Errorf("%s is not a PSP UMD image (UMD_DATA.BIN missing)", filepath.Base(isoPath))
	}
	size := umdEntry.length
	if size > 256 {
		size = 256
	}
	umd, err := r.readBytes(umdEntry.lba, size)
	if err != nil {
		r.Close()
		return nil, err
	}
	id := strings.TrimSpace(strings.SplitN(string(umd), "|", 2)[0])

	info := &PSPDiscInfo{
		Reader:        r,
		DiscID:        id,
		RootLBA:       rootLBA,
		RootLen:       rootLen,
		EUAssetsMatch: true,
	}

	for rel, wantSHA1 := range pspRequiredHashes {
		e, err := r.findEntry(rootLBA, rootLen, path.Clean(rel))
		if err != nil {
			r.Close()
			return nil, fmt.Errorf("read PSP %s: %w", rel, err)
		}
		if e == nil {
			info.EUAssetsMatch = false
			info.EUMismatch = fmt.Sprintf("missing %s", rel)
			break
		}
		data, err := r.readBytes(e.lba, e.length)
		if err != nil {
			r.Close()
			return nil, fmt.Errorf("read PSP %s: %w", rel, err)
		}
		sum := sha1.Sum(data)
		gotSHA1 := hex.EncodeToString(sum[:])
		if gotSHA1 != wantSHA1 {
			info.EUAssetsMatch = false
			info.EUMismatch = fmt.Sprintf("%s SHA-1 mismatch", rel)
			break
		}
	}

	return info, nil
}
