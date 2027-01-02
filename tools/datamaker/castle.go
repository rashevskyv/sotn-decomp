package main

import (
	"errors"
	"fmt"
	"os"
	"path/filepath"
)

// BuildCastleMap writes <outBase>/data/CASTLEMAP: the pictures of the castle map
// that come from the player's own discs, drawn by tools/castlemap/make.py. It
// removes the workspace: it is the last step that reads it (after the armour light).
func BuildCastleMap(w *workspace, outBase string, logFn func(string)) (int, error) {
	defer w.remove()
	tmp, err := w.prepare(logFn)
	if err != nil {
		return 0, err
	}
	args := []string{"tools/castlemap/make.py", "--repo", ".", "--out", "castle_out"}
	// there only when the Saturn step of this run kept its files
	if _, err := os.Stat(filepath.Join(tmp, "saturn", "data", "ST")); err == nil {
		args = append(args, "--saturn", "saturn")
	}
	logFn("Map pictures: drawing them from your discs (a few minutes)...")
	if err := w.run("es-python", args...); err != nil {
		return 0, err
	}

	made := filepath.Join(tmp, "castle_out")
	files, err := os.ReadDir(made)
	if err != nil || len(files) == 0 {
		return 0, errors.New("make.py wrote no files")
	}
	dest := filepath.Join(outBase, "data", "CASTLEMAP")
	for _, f := range files {
		if err := atomicCopyFile(filepath.Join(made, f.Name()), filepath.Join(dest, f.Name())); err != nil {
			return 0, err
		}
	}
	logFn(fmt.Sprintf("Map pictures done: %d files -> %s", len(files), dest))
	return len(files), nil
}
