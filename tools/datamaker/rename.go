package main

import (
	"errors"
	"fmt"
	"io/fs"
	"os"
	"runtime"
	"time"
)

// replaceFile is os.Rename for the final step of an atomic write. On Windows the
// rename fails while another program holds the target or the new file (antivirus,
// indexer, media player, running game), so it clears a read-only target and tries
// again for about six seconds. On failure it removes src.
func replaceFile(src, dst string) error {
	var err error
	for delay := 50 * time.Millisecond; ; delay *= 2 {
		if err = os.Rename(src, dst); err == nil {
			return nil
		}
		if runtime.GOOS != "windows" || errors.Is(err, fs.ErrNotExist) || delay > 3200*time.Millisecond {
			break
		}
		if st, e := os.Lstat(dst); e == nil && st.Mode().IsRegular() && st.Mode().Perm()&0200 == 0 {
			_ = os.Chmod(dst, 0644)
		}
		time.Sleep(delay)
	}
	_ = os.Remove(src)
	return fmt.Errorf("cannot replace %s: %w\nClose the game and any media player that uses this folder, "+
		"check your antivirus and Windows Controlled folder access, or choose a short folder such as C:\\sotn. "+
		"Then run Data Maker again", dst, err)
}
