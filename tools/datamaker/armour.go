package main

import "path/filepath"

// BuildArmourLight writes <outBase>/data/ARMOUR_LIGHT.BIN: the Axe Knight's
// armour lit from 16 sides, drawn by tools/armourlight/make.py from the player's
// PS1 disc. Without the file the game only moves the painted glints. It reads
// the workspace, so it runs before the castle map step, which removes it.
func BuildArmourLight(w *workspace, outBase string, logFn func(string)) error {
	tmp, err := w.prepare(logFn)
	if err != nil {
		return err
	}
	logFn("Armour light: drawing it from your disc...")
	if err := w.run("es-python", "tools/armourlight/make.py", "armour_light.bin"); err != nil {
		return err
	}
	dest := filepath.Join(outBase, "data", "ARMOUR_LIGHT.BIN")
	if err := atomicCopyFile(filepath.Join(tmp, "armour_light.bin"), dest); err != nil {
		return err
	}
	logFn("Armour light done: " + dest)
	return nil
}
