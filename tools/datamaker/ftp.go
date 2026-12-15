package main

import (
	"errors"
	"fmt"
	"io"
	"net"
	"net/textproto"
	"os"
	"path"
	"path/filepath"
	"regexp"
	"sort"
	"strconv"
	"strings"
	"time"
)

// FTPTarget is where UploadFTP sends the switch layout. Pass is never logged.
type FTPTarget struct {
	Addr string // host:port
	User string
	Pass string
	Root string // remote SD root, "/" by default
}

const ftpTimeout = 60 * time.Second

var pasvNumRe = regexp.MustCompile(`\d+`)

// A PS1-only upload replaces the stitched Saturn F_*.BIN rooms on the console
// with PS1 stock files; the Saturn folders there stay.
const ftpNoSaturnWarning = "Warning: no Saturn disc in this run. The upload replaces the Saturn-stitched rooms on the Switch with PS1 files. Add your Saturn JP disc to keep the Saturn rooms."

// ParseFTPAddr accepts HOST, HOST:PORT, [user[:pass]@]HOST[:PORT] and an
// optional ftp:// prefix. The default port 5000 is the Switch FTP server.
func ParseFTPAddr(s, user, pass, root string) (FTPTarget, error) {
	s = strings.TrimSpace(s)
	if len(s) >= 6 && strings.EqualFold(s[:6], "ftp://") {
		s = s[6:]
	}
	s = strings.TrimSuffix(s, "/")
	if at := strings.LastIndexByte(s, '@'); at >= 0 {
		u, p, hasPass := strings.Cut(s[:at], ":")
		if user == "" {
			user = u
		}
		if pass == "" && hasPass {
			pass = p
		}
		s = s[at+1:]
	}
	if s == "" {
		return FTPTarget{}, errors.New("empty FTP address")
	}
	if _, _, err := net.SplitHostPort(s); err != nil {
		s = net.JoinHostPort(strings.Trim(s, "[]"), "5000")
	}
	if pass == "" {
		pass = os.Getenv("SOTN_FTP_PASS")
	}
	if user == "" {
		user = "anonymous"
		if pass == "" {
			pass = "anonymous@"
		}
	}
	if strings.TrimSpace(root) == "" {
		root = "/"
	}
	return FTPTarget{Addr: s, User: user, Pass: pass, Root: root}, nil
}

type ftpClient struct {
	conn net.Conn
	tp   *textproto.Conn
	host string
}

func ftpDial(t FTPTarget) (*ftpClient, error) {
	conn, err := net.DialTimeout("tcp", t.Addr, ftpTimeout)
	if err != nil {
		return nil, fmt.Errorf("cannot connect to FTP %s: %w", t.Addr, err)
	}
	host, _, _ := net.SplitHostPort(t.Addr)
	c := &ftpClient{conn: conn, tp: textproto.NewConn(conn), host: host}
	if _, _, err := c.read(220); err != nil {
		c.close()
		return nil, fmt.Errorf("FTP %s greeting: %w", t.Addr, err)
	}
	code, _, err := c.cmd(0, "USER %s", t.User)
	if err == nil && code == 331 {
		_, _, err = c.cmd(230, "PASS %s", t.Pass)
	} else if err == nil && code != 230 {
		err = fmt.Errorf("USER: unexpected reply %d", code)
	}
	if err == nil {
		_, _, err = c.cmd(200, "TYPE I")
	}
	if err != nil {
		c.close()
		return nil, fmt.Errorf("FTP %s login as %s failed: %w", t.Addr, t.User, err)
	}
	return c, nil
}

func (c *ftpClient) close() {
	_ = c.conn.SetDeadline(time.Now().Add(5 * time.Second))
	_, _ = c.tp.Cmd("QUIT")
	_ = c.tp.Close()
}

func (c *ftpClient) read(expect int) (int, string, error) {
	_ = c.conn.SetDeadline(time.Now().Add(ftpTimeout))
	return c.tp.ReadResponse(expect)
}

// cmd sends one command; expect 0 accepts any reply code.
func (c *ftpClient) cmd(expect int, format string, args ...any) (int, string, error) {
	_ = c.conn.SetDeadline(time.Now().Add(ftpTimeout))
	if _, err := c.tp.Cmd(format, args...); err != nil {
		return 0, "", err
	}
	return c.read(expect)
}

// pasv opens a passive data connection. It dials the control host and only
// takes the port from the 227 reply (servers behind NAT report a wrong IP).
func (c *ftpClient) pasv() (net.Conn, error) {
	_, msg, err := c.cmd(227, "PASV")
	if err != nil {
		return nil, err
	}
	// the last six numbers, with or without parentheses
	f := pasvNumRe.FindAllString(msg, -1)
	if len(f) < 6 {
		return nil, fmt.Errorf("bad PASV reply %q", msg)
	}
	p1, _ := strconv.Atoi(f[len(f)-2])
	p2, _ := strconv.Atoi(f[len(f)-1])
	return net.DialTimeout("tcp", net.JoinHostPort(c.host, strconv.Itoa(p1*256+p2)), ftpTimeout)
}

// deadlineWriter renews the deadline per chunk: a big file on a slow Wi-Fi
// link may take minutes, but one stalled write fails in ftpTimeout.
type deadlineWriter struct{ c net.Conn }

func (w deadlineWriter) Write(p []byte) (int, error) {
	_ = w.c.SetDeadline(time.Now().Add(ftpTimeout))
	return w.c.Write(p)
}

func (c *ftpClient) store(local, remote string) error {
	f, err := os.Open(local)
	if err != nil {
		return err
	}
	defer f.Close()
	data, err := c.pasv()
	if err != nil {
		return err
	}
	if code, msg, err := c.cmd(0, "STOR %s", remote); err != nil || (code != 125 && code != 150) {
		data.Close()
		if err == nil {
			err = fmt.Errorf("STOR: %d %s", code, msg)
		}
		return err
	}
	_, copyErr := io.Copy(deadlineWriter{data}, f)
	closeErr := data.Close()
	if _, _, err := c.read(2); err != nil { // 226 or 250
		return err
	}
	if copyErr != nil {
		return copyErr
	}
	return closeErr
}

// remoteSize returns -1 when the server has neither SIZE nor LIST.
func (c *ftpClient) remoteSize(remote string) (int64, error) {
	code, msg, err := c.cmd(0, "SIZE %s", remote)
	if err != nil {
		return 0, err
	}
	if code == 213 {
		return strconv.ParseInt(strings.TrimSpace(msg), 10, 64)
	}
	data, err := c.pasv()
	if err != nil {
		return 0, err
	}
	code, _, err = c.cmd(0, "LIST %s", remote)
	if err != nil {
		data.Close()
		return 0, err
	}
	if code != 125 && code != 150 {
		data.Close()
		return -1, nil
	}
	_ = data.SetDeadline(time.Now().Add(ftpTimeout))
	listing, _ := io.ReadAll(data)
	data.Close()
	if _, _, err := c.read(2); err != nil {
		return 0, err
	}
	base := path.Base(remote)
	for _, line := range strings.Split(string(listing), "\n") {
		fs := strings.Fields(line)
		if len(fs) < 9 {
			continue
		}
		if last := fs[len(fs)-1]; last == base || last == remote {
			if n, err := strconv.ParseInt(fs[4], 10, 64); err == nil {
				return n, nil
			}
		}
	}
	return -1, nil // names only or an unknown format: sizes not checked
}

// putFile uploads to a temp name, renames it and checks the size.
func (c *ftpClient) putFile(local, remote string, size int64, sizeWarned *bool, log func(string)) error {
	tmp := remote + ".dm_tmp"
	isMarker := path.Base(remote) == ReadyMarkerName
	err := c.store(local, tmp)
	if err == nil && isMarker {
		// The marker must never exist remotely with a wrong size: verify the temp file first.
		err = c.checkSize(tmp, size, sizeWarned, log)
	}
	if err == nil {
		_, _, _ = c.cmd(0, "DELE %s", remote) // some servers cannot rename onto a file
		_, _, err = c.cmd(350, "RNFR %s", tmp)
	}
	if err == nil {
		_, _, err = c.cmd(250, "RNTO %s", remote)
	}
	if err != nil {
		_, _, _ = c.cmd(0, "DELE %s", tmp) // best effort: no half file left
		return err
	}
	if isMarker {
		return nil // already verified before the rename
	}
	return c.checkSize(remote, size, sizeWarned, log)
}

// checkSize compares the remote size of name with the expected size.
func (c *ftpClient) checkSize(name string, size int64, sizeWarned *bool, log func(string)) error {
	got, err := c.remoteSize(name)
	if err != nil {
		return err
	}
	if got < 0 {
		if !*sizeWarned {
			log("Note: the FTP server has neither SIZE nor LIST; file sizes are not checked.")
			*sizeWarned = true
		}
		return nil
	}
	if got != size {
		return fmt.Errorf("size after upload is %d, expected %d", got, size)
	}
	return nil
}

// listRemoteNROs lists *.nro files in remoteDir via FTP LIST.
// Returns (nil, false) if the server does not support LIST on the directory.
func (c *ftpClient) listRemoteNROs(remoteDir string) ([]nroFile, bool) {
	data, err := c.pasv()
	if err != nil {
		return nil, false
	}
	code, _, err := c.cmd(0, "LIST %s", remoteDir)
	if err != nil {
		data.Close()
		return nil, false
	}
	if code != 125 && code != 150 {
		data.Close()
		return nil, false
	}
	_ = data.SetDeadline(time.Now().Add(ftpTimeout))
	listing, readErr := io.ReadAll(data)
	data.Close()
	if _, _, err := c.read(2); err != nil || readErr != nil {
		return nil, false
	}
	var nros []nroFile
	for _, raw := range strings.Split(string(listing), "\n") {
		line := strings.TrimSpace(strings.TrimRight(raw, "\r"))
		if line == "" || strings.HasPrefix(strings.ToLower(line), "total ") {
			continue
		}
		fields := strings.Fields(line)
		if len(fields) == 0 || strings.HasPrefix(fields[0], "d") {
			continue
		}
		var name string
		size := int64(-1)
		if len(fields) >= 9 && (strings.HasPrefix(fields[0], "-") || strings.HasPrefix(fields[0], "l")) {
			name = path.Base(strings.Join(fields[8:], " "))
			if n, err := strconv.ParseInt(fields[4], 10, 64); err == nil {
				size = n
			}
		} else {
			name = path.Base(fields[len(fields)-1])
		}
		if strings.HasSuffix(strings.ToLower(name), ".nro") {
			nros = append(nros, nroFile{Name: name, Size: size})
		}
	}
	for i := range nros {
		if nros[i].Size < 0 {
			if sz, err := c.remoteSize(path.Join(remoteDir, nros[i].Name)); err == nil && sz >= 0 {
				nros[i].Size = sz
			}
		}
	}
	sort.Slice(nros, func(i, j int) bool {
		return nros[i].Name < nros[j].Name
	})
	return nros, true
}

// deleteOldMarker removes a stale ready marker. 250 is fine; a 550 is fine
// only when the file is really absent. Any other refusal (permission, busy)
// stops the upload, because the stale marker would then stay on the console.
func (c *ftpClient) deleteOldMarker(remote string) error {
	code, msg, err := c.cmd(0, "DELE %s", remote)
	if err != nil {
		return err
	}
	if code == 250 {
		return nil
	}
	if code == 550 {
		if got, err := c.remoteSize(remote); err == nil && got < 0 {
			return nil // file not found
		}
	}
	return fmt.Errorf("cannot delete the old %s on the console (FTP reply %d %s); stopping so no stale marker stays", ReadyMarkerName, code, strings.TrimSpace(msg))
}

// CheckFTP connects and logs in once, so a wrong address fails before the build.
func CheckFTP(t FTPTarget) error {
	c, err := ftpDial(t)
	if err == nil {
		c.close()
	}
	return err
}

// UploadFTP uploads the local switch-layout folder (switch/sotn-native) to
// <root>/switch/sotn-native on the server. A failed file is retried once on
// a new connection; a second failure stops the upload.
func UploadFTP(t FTPTarget, localBase string, log func(string)) (int, error) {
	n, _, err := uploadFTP(t, localBase, nil, false, log)
	return n, err
}

// UploadFTPWithChecks uploads the local switch-layout folder like UploadFTP
// and then checks remote .nro files, returning any non-fatal warnings.
func UploadFTPWithChecks(t FTPTarget, localBase string, localNRODirs []string, log func(string)) (int, []string, error) {
	return uploadFTP(t, localBase, localNRODirs, true, log)
}

func uploadFTP(t FTPTarget, localBase string, localNRODirs []string, checkRemote bool, log func(string)) (int, []string, error) {
	type item struct {
		local, rel string
		size       int64
	}
	var files []item
	var marker *item
	err := filepath.Walk(localBase, func(p string, fi os.FileInfo, err error) error {
		if err != nil || fi.IsDir() {
			return err
		}
		rel, err := filepath.Rel(localBase, p)
		if err != nil {
			return err
		}
		slashRel := filepath.ToSlash(rel)
		it := item{p, slashRel, fi.Size()}
		if slashRel == ReadyMarkerName {
			marker = &it
			return nil
		}
		files = append(files, it)
		return nil
	})
	if err != nil {
		return 0, nil, err
	}
	if marker != nil {
		files = append(files, *marker)
	}
	remoteBase := path.Join("/", t.Root, "switch", "sotn-native")
	log(fmt.Sprintf("Uploading %d files to ftp://%s%s ...", len(files), t.Addr, remoteBase))

	c, err := ftpDial(t)
	if err != nil {
		return 0, nil, err
	}
	defer func() {
		if c != nil {
			c.close()
		}
	}()
	// Delete any previous ready marker before uploading files so an aborted
	// upload leaves no stale marker on the console.
	if err := c.deleteOldMarker(path.Join(remoteBase, ReadyMarkerName)); err != nil {
		return 0, nil, err
	}
	made := map[string]bool{}
	mkdirs := func(dir string) {
		var parts []string
		for d := dir; d != "/" && d != "." && !made[d]; d = path.Dir(d) {
			parts = append(parts, d)
		}
		for i := len(parts) - 1; i >= 0; i-- {
			_, _, _ = c.cmd(0, "MKD %s", parts[i]) // 550 = already there
			made[parts[i]] = true
		}
	}
	sizeWarned := false
	for i, f := range files {
		remote := path.Join(remoteBase, f.rel)
		mkdirs(path.Dir(remote))
		err := c.putFile(f.local, remote, f.size, &sizeWarned, log)
		if err != nil {
			log(fmt.Sprintf("FTP: %s failed (%v); retrying once.", f.rel, err))
			c.close()
			nc, err := ftpDial(t)
			if err != nil {
				c = nil
				return i, nil, err
			}
			c = nc
			if err = c.putFile(f.local, remote, f.size, &sizeWarned, log); err != nil {
				return i, nil, fmt.Errorf("FTP upload of %s failed twice: %w", f.rel, err)
			}
		}
		if (i+1)%100 == 0 || i+1 == len(files) {
			log(fmt.Sprintf("  [FTP] %d / %d files", i+1, len(files)))
		}
	}
	var warns []string
	if checkRemote {
		if remoteNROs, ok := c.listRemoteNROs(remoteBase); ok {
			warns = append(warns, checkNROList(remoteNROs, "ftp://"+t.Addr+remoteBase)...)
			warns = append(warns, checkRemoteNROSizeMismatch(remoteNROs, findLocalNROs(localNRODirs...))...)
		}
	}
	return len(files), warns, nil
}
