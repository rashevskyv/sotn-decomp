package main

// MCP server over stdio (--mcp): JSON-RPC 2.0, one message per line. Builds run
// this same program as a child process with the command-line flags, so an agent
// gets exactly the command-line behaviour, and stdout carries only the protocol.

import (
	"archive/tar"
	"archive/zip"
	"bufio"
	"compress/gzip"
	"context"
	"crypto/sha256"
	"encoding/binary"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"io/fs"
	"net/http"
	"os"
	"os/exec"
	"path"
	"path/filepath"
	"sort"
	"strings"
	"sync"
	"time"
)

const releaseBaseURL = "https://github.com/rashevskyv/sotn-reborn/releases/download/v"

type obj = map[string]any

type mcpServer struct {
	mu      sync.Mutex // out
	out     io.Writer
	calls   sync.WaitGroup
	cancel  sync.Map // request id (string) -> context.CancelFunc
	baseCtx context.Context
	disc    sync.Mutex // check_disc and find_discs take turns and own discCtx
}

func (s *mcpServer) send(v obj) {
	v["jsonrpc"] = "2.0"
	b, err := json.Marshal(v)
	if err != nil {
		return
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	_, _ = s.out.Write(append(b, '\n'))
}

func serveMCP(in io.Reader, out io.Writer) error {
	os.Stdout = os.Stderr // nothing else may write to the protocol stream
	ctx, stop := context.WithCancel(context.Background())
	s := &mcpServer{out: out, baseCtx: ctx}
	defer func() {
		stop() // the client is gone: stop running builds
		s.calls.Wait()
		removeDiscTemps()
	}()
	sc := bufio.NewScanner(in)
	sc.Buffer(make([]byte, 64<<10), 8<<20)
	for sc.Scan() {
		line := strings.TrimSpace(sc.Text())
		if line == "" {
			continue
		}
		var m struct {
			ID     json.RawMessage `json:"id"`
			Method string          `json:"method"`
			Params json.RawMessage `json:"params"`
		}
		if err := json.Unmarshal([]byte(line), &m); err != nil {
			s.send(obj{"id": nil, "error": obj{"code": -32700, "message": "parse error"}})
			continue
		}
		reply := func(result obj) {
			if len(m.ID) > 0 {
				s.send(obj{"id": m.ID, "result": result})
			}
		}
		switch m.Method {
		case "initialize":
			var p struct {
				ProtocolVersion string `json:"protocolVersion"`
			}
			_ = json.Unmarshal(m.Params, &p)
			if p.ProtocolVersion == "" {
				p.ProtocolVersion = "2025-06-18"
			}
			reply(obj{
				"protocolVersion": p.ProtocolVersion,
				"capabilities":    obj{"tools": obj{}},
				"serverInfo":      obj{"name": "sotn-datamaker", "version": PortVersion},
				"instructions":    mcpInstructions,
			})
		case "ping":
			reply(obj{})
		case "tools/list":
			reply(obj{"tools": mcpTools()})
		case "tools/call":
			var p struct {
				Name      string          `json:"name"`
				Arguments json.RawMessage `json:"arguments"`
				Meta      struct {
					ProgressToken json.RawMessage `json:"progressToken"`
				} `json:"_meta"`
			}
			if err := json.Unmarshal(m.Params, &p); err != nil {
				s.send(obj{"id": m.ID, "error": obj{"code": -32602, "message": "bad parameters"}})
				continue
			}
			ctx, cancel := context.WithCancel(s.baseCtx)
			id := string(m.ID)
			s.cancel.Store(id, cancel)
			progress := func(string) {}
			if len(p.Meta.ProgressToken) > 0 {
				var n int
				progress = func(msg string) {
					n++
					s.send(obj{"method": "notifications/progress",
						"params": obj{"progressToken": p.Meta.ProgressToken, "progress": n, "message": msg}})
				}
			}
			rid := m.ID
			s.calls.Add(1)
			go func() {
				defer s.calls.Done()
				defer s.cancel.Delete(id)
				defer cancel()
				defer func() { // a bad file must not take the server down
					if r := recover(); r != nil {
						s.send(obj{"id": rid, "result": obj{"content": []obj{{"type": "text", "text": fmt.Sprintf("Error: internal failure: %v", r)}}, "isError": true}})
					}
				}()
				result, err := s.call(ctx, p.Name, p.Arguments, progress)
				text := ""
				if result != nil {
					b, _ := json.MarshalIndent(result, "", "  ")
					text = string(b)
				}
				if err != nil {
					text = strings.TrimSpace("Error: " + err.Error() + "\n" + text)
				}
				s.send(obj{"id": rid, "result": obj{"content": []obj{{"type": "text", "text": text}}, "isError": err != nil}})
			}()
		case "notifications/cancelled":
			var p struct {
				RequestID json.RawMessage `json:"requestId"`
			}
			_ = json.Unmarshal(m.Params, &p)
			if c, ok := s.cancel.Load(string(p.RequestID)); ok {
				c.(context.CancelFunc)()
			}
		default:
			if len(m.ID) > 0 {
				s.send(obj{"id": m.ID, "error": obj{"code": -32601, "message": "unknown method " + m.Method}})
			}
		}
	}
	return sc.Err()
}

var mcpInstructions = "sotn-datamaker " + PortVersion + " makes the game data of the sotn-native port from the user's own disc images. " +
	"Usual order: find_discs, check_disc, download_game (only if the user asked for the game binary), build_game, verify_game_folder, start_instructions. " +
	"A PlayStation USA disc (SLUS-00067) is required; a Saturn Japan disc (T-9527G) and a PSP disc (ULES-00841) are optional. " +
	"Use absolute paths. The server touches only the paths you give and its own temporary folders. " +
	"The port contains no game data and this server does not fetch disc images; do not look for them online."

func mcpTools() []obj {
	str := func(d string) obj { return obj{"type": "string", "description": d} }
	enum := func(d string, v ...string) obj { return obj{"type": "string", "description": d, "enum": v} }
	boolean := func(d string) obj { return obj{"type": "boolean", "description": d} }
	tool := func(name, desc string, props obj, required ...string) obj {
		schema := obj{"type": "object", "properties": props}
		if len(required) > 0 {
			schema["required"] = required
		}
		return obj{"name": name, "description": desc, "inputSchema": schema}
	}
	discs := func(extra obj) obj {
		p := obj{
			"ps1":    str("PlayStation USA disc image or archive (absolute path)"),
			"saturn": str("Sega Saturn Japan disc image or archive (absolute path), optional"),
			"psp":    str("PSP The Dracula X Chronicles image or archive (absolute path), optional"),
			"hod":    str(hodArgHelp + " (absolute path), optional"),
		}
		for k, v := range extra {
			p[k] = v
		}
		return p
	}
	target := enum("platform the folder is for", "switch", "windows", "linux")
	return []obj{
		tool("find_discs", "List disc images in a folder and identify which disc each one is. Accepted formats: "+discFormatsHelp+".",
			obj{"folder": str("folder to look in (absolute path)"),
				"subfolders":   boolean("also look in subfolders (default false)"),
				"identify_all": boolean("also unpack and identify archives and converted formats whose name does not look like this game (slow; default false)")},
			"folder"),
		tool("check_disc", "Validate disc images without writing anything: disc ID, region, whether it is required or optional, and what is wrong.",
			discs(nil)),
		tool("build_game", "Build the game data folder from the discs (several minutes). Never touches saves, sotn.ini, music/ or voice/ you already have.",
			discs(obj{"out": str("output folder (absolute): the SD card root for switch, or the folder of the game binary for windows/linux"),
				"hd": str(hdArgHelp), "target": target, "voice_manifests": str("folder or .json with your own voice manifests, optional: the lists are built in")}),
			"ps1", "out", "target"),
		tool("download_game", "Download the matching game binary from the project's GitHub release, verify its SHA-256 and put the game program (only that file) into the folder. Call only when the user asks for it.",
			obj{"platform": enum("which binary", "windows", "linux", "switch1", "switch2"),
				"folder": str("same folder as build_game 'out' (absolute)")},
			"platform", "folder"),
		tool("verify_game_folder", "Check that a finished folder has the data the game needs and report the optional parts present.",
			obj{"folder": str("the 'out' folder of build_game (absolute)"), "target": target}, "folder", "target"),
		tool("build_to_switch_ftp", "Build the Switch data in a temporary folder and upload it to a Switch over FTP. Saves and sotn.ini are never sent.",
			discs(obj{"address": str("HOST or HOST:PORT of the Switch FTP server (default port 5000)"),
				"hd":   str(hdArgHelp),
				"user": str("FTP user, optional"), "password": str("FTP password, optional"), "root": str("FTP folder of the SD card root (default /)"),
				"allow_without_saturn": boolean("set true only after the user agreed: without the Saturn disc the upload replaces Saturn rooms on the console with PS1 rooms")}),
			"ps1", "address"),
		tool("start_instructions", "How to start the game on a platform.",
			obj{"platform": enum("platform", "windows", "linux", "switch1", "switch2")}, "platform"),
	}
}

const hodArgHelp = "Folder of your Castlevania: Harmony of Despair (Xbox 360) game and DLC packages: adds its SOTN arrangements to music/hd"

const hdArgHelp = "HD picture packs to download from the project's repository: a comma list of en, uk, es, or none (default en)"

type mcpArgs struct {
	PS1, Saturn, PSP, Out, Target, Folder, Platform, Address, User, Password, Root string
	VoiceManifests                                                                 string `json:"voice_manifests"`
	HD                                                                             string
	HoD                                                                            string
	Subfolders                                                                     bool
	IdentifyAll                                                                    bool `json:"identify_all"`
	AllowWithoutSaturn                                                             bool `json:"allow_without_saturn"`
}

func (s *mcpServer) call(ctx context.Context, name string, raw json.RawMessage, progress func(string)) (any, error) {
	var a mcpArgs
	if len(raw) > 0 {
		if err := json.Unmarshal(raw, &a); err != nil {
			return nil, fmt.Errorf("bad arguments: %w", err)
		}
	}
	for label, p := range map[string]string{"ps1": a.PS1, "saturn": a.Saturn, "psp": a.PSP, "out": a.Out, "hod": a.HoD, "folder": a.Folder, "voice_manifests": a.VoiceManifests} {
		if p != "" && !filepath.IsAbs(p) {
			return nil, fmt.Errorf("%q must be an absolute path, got %q", label, p)
		}
	}
	need := func(pairs ...string) error {
		for i := 0; i < len(pairs); i += 2 {
			if pairs[i+1] == "" {
				return fmt.Errorf("argument %q is required", pairs[i])
			}
		}
		return nil
	}
	if name == "find_discs" || name == "check_disc" {
		s.disc.Lock()
		discCtx = ctx
		defer func() {
			discCtx = context.Background()
			s.disc.Unlock()
		}()
	}
	switch name {
	case "find_discs":
		if err := need("folder", a.Folder); err != nil {
			return nil, err
		}
		return findDiscs(ctx, a.Folder, a.Subfolders, a.IdentifyAll, progress)
	case "check_disc":
		return checkDiscs(a, progress)
	case "build_game":
		if err := need("ps1", a.PS1, "out", a.Out, "target", a.Target); err != nil {
			return nil, err
		}
		args := []string{"--ps1", a.PS1, "--out", a.Out, "--target", a.Target}
		return runSelf(ctx, append(args, optionalDiscArgs(a)...), nil, progress)
	case "build_to_switch_ftp":
		if err := need("ps1", a.PS1, "address", a.Address); err != nil {
			return nil, err
		}
		if a.Saturn == "" && !a.AllowWithoutSaturn {
			return nil, errors.New(ftpNoSaturnWarning + " Ask the user; then call again with allow_without_saturn=true, or give the saturn disc")
		}
		t, err := ParseFTPAddr(a.Address, a.User, a.Password, a.Root)
		if err != nil {
			return nil, err
		}
		args := []string{"--ps1", a.PS1, "--target", "switch", "--ftp", t.Addr, "--ftp-user", t.User, "--ftp-root", t.Root}
		// the password goes through the environment, never the command line
		return runSelf(ctx, append(args, optionalDiscArgs(a)...), []string{"SOTN_FTP_PASS=" + t.Pass}, progress)
	case "download_game":
		if err := need("platform", a.Platform, "folder", a.Folder); err != nil {
			return nil, err
		}
		return downloadGame(ctx, releaseBaseURL+PortVersion+"/", a.Platform, a.Folder, progress)
	case "verify_game_folder":
		if err := need("folder", a.Folder, "target", a.Target); err != nil {
			return nil, err
		}
		return verifyGameFolder(a.Folder, a.Target)
	case "start_instructions":
		if text, ok := startText[a.Platform]; ok {
			return obj{"platform": a.Platform, "steps": text}, nil
		}
		return nil, errors.New("platform must be windows, linux, switch1 or switch2")
	}
	return nil, fmt.Errorf("unknown tool %q", name)
}

func optionalDiscArgs(a mcpArgs) []string {
	var args []string
	for _, o := range [][2]string{{"--saturn", a.Saturn}, {"--psp", a.PSP}, {"--voice-manifests", a.VoiceManifests}, {"--hd", a.HD}, {"--hod", a.HoD}} {
		if o[1] != "" {
			args = append(args, o[0], o[1])
		}
	}
	return args
}

// runSelf runs this program with command-line flags and returns its log.
func runSelf(ctx context.Context, args, env []string, progress func(string)) (any, error) {
	exe, err := os.Executable()
	if err != nil {
		return nil, err
	}
	// a private temp folder: whatever the child leaves (cancel, crash) goes with it
	tmp, err := os.MkdirTemp("", "sotn-mcp-")
	if err != nil {
		return nil, err
	}
	defer os.RemoveAll(tmp)
	cmd := exec.CommandContext(ctx, exe, args...)
	hideCmdWindow(cmd)
	cmd.Env = append(os.Environ(), append(env, "TMP="+tmp, "TEMP="+tmp, "TMPDIR="+tmp)...)
	cmd.Cancel = func() error { return stopTree(cmd.Process) }
	cmd.WaitDelay = 10 * time.Second
	defer closeAtExit(func() error { // interrupted: stop the child, drop its files
		if cmd.Process != nil {
			_ = stopTree(cmd.Process)
			_, _ = cmd.Process.Wait()
		}
		return os.RemoveAll(tmp)
	})()
	pr, pw := io.Pipe()
	cmd.Stdout, cmd.Stderr = pw, pw
	var lines, warnings []string
	done := make(chan struct{})
	go func() {
		defer close(done)
		sc := bufio.NewScanner(pr)
		sc.Buffer(make([]byte, 64<<10), 1<<20)
		for sc.Scan() {
			line := strings.TrimSpace(sc.Text())
			if line == "" {
				continue
			}
			progress(line)
			if strings.HasPrefix(line, "Warning:") || strings.HasPrefix(line, "Error:") {
				warnings = append(warnings, line)
			}
			lines = append(lines, line)
		}
		_, _ = io.Copy(io.Discard, pr)
	}()
	err = cmd.Run()
	pw.Close()
	<-done
	if len(lines) > 80 {
		lines = lines[len(lines)-80:]
	}
	res := obj{"success": err == nil, "warnings": warnings, "log": lines}
	if ctx.Err() != nil {
		return res, errors.New("the build was cancelled; the output folder is incomplete")
	}
	if err != nil {
		reason := err.Error()
		if len(warnings) > 0 {
			reason = warnings[len(warnings)-1]
		}
		return res, fmt.Errorf("the build failed: %s", reason)
	}
	return res, nil
}

// ---- disc identification ----

type discInfoJSON struct {
	Path     string `json:"path"`
	Platform string `json:"platform,omitempty"` // ps1, saturn, psp
	DiscID   string `json:"disc_id,omitempty"`
	Role     string `json:"role,omitempty"`
	Note     string `json:"note,omitempty"`
}

var gameNameHints = []string{"castlevania", "dracula", "symphony", "akumajou", "akumajo", "nocturne", "gekka", "sotn", "slus-00067", "slus_000.67", "t-9527", "ules-00841", "ules00841"}

func identifyDisc(p string) (platform, id string, err error) {
	plain, cleanup, err := prepareDisc(p, true)
	if err != nil {
		return "", "", err
	}
	defer cleanup()
	if r, err := openPSPDisc(plain); err == nil { // reads CSO too
		defer r.Close()
		if sec, err := r.readSector(16); err == nil && string(sec[1:6]) == "CD001" {
			if e, err := r.findEntry(binary.LittleEndian.Uint32(sec[158:]), binary.LittleEndian.Uint32(sec[166:]), "UMD_DATA.BIN"); err == nil && e != nil {
				b, err := r.readBytes(e.lba, min(e.length, 256))
				if err != nil {
					return "", "", err
				}
				return "psp", strings.TrimSpace(strings.SplitN(string(b), "|", 2)[0]), nil
			}
		}
	}
	src, err := openPlainDisc(plain, false)
	if err != nil {
		return "", "", err
	}
	defer src.Close()
	sec0, err := src.ReadSector2048(0)
	if err == nil && string(sec0[:15]) == "SEGA SEGASATURN" {
		return "saturn", strings.TrimSpace(string(sec0[0x20:0x2A])), nil
	}
	sec16, err := src.ReadSector2048(16)
	if err != nil || string(sec16[1:6]) != "CD001" {
		return "", "", errors.New("no CD file system (an audio track, or not a disc image)")
	}
	files := map[string]SaturnFileEntry{}
	_ = collectSaturnISOFiles(src, binary.LittleEndian.Uint32(sec16[158:]), binary.LittleEndian.Uint32(sec16[166:]), "", files, 0)
	if e, ok := files["SYSTEM.CNF"]; ok && e.Length < 65536 {
		data, err := readSaturnISOBytes(src, e.LBA, e.Length)
		if err != nil {
			return "", "", err
		}
		if m := ps1IDRe.FindStringSubmatch(string(data)); m != nil {
			return "ps1", m[1] + "-" + m[2] + m[3], nil
		}
	}
	return "", "", errors.New("a disc image, but not a PlayStation, Saturn or PSP game disc")
}

func describeDisc(platform, id string) (role, note string) {
	switch {
	case platform == "ps1" && id == ExpectedPS1ID:
		return "required", "Castlevania: Symphony of the Night, USA"
	case platform == "ps1":
		return "", "another PlayStation disc or region; required is " + ExpectedPS1ID + " (USA)"
	case platform == "saturn" && id == ExpectedSaturnID:
		return "optional", "Akumajou Dracula X: Gekka no Yasoukyoku, Japan (Saturn rooms and Maria)"
	case platform == "psp" && id == ExpectedPSPID:
		return "optional", "The Dracula X Chronicles, Europe (PSP Maria, Spanish, voices)"
	case platform == "psp" && (id == "ULUS-10277" || id == "ULKS-46155"):
		return "optional", "The Dracula X Chronicles (voices only)"
	}
	return "", "not a disc this port uses"
}

func findDiscs(ctx context.Context, folder string, sub, all bool, progress func(string)) (any, error) {
	var candidates []string
	err := filepath.WalkDir(folder, func(p string, d fs.DirEntry, err error) error {
		if err != nil {
			if p == folder {
				return err
			}
			return nil
		}
		if d.IsDir() {
			if p != folder && !sub {
				return filepath.SkipDir
			}
			return nil
		}
		if imageRank(p) >= 0 {
			candidates = append(candidates, p)
		}
		return nil
	})
	if err != nil {
		return nil, fmt.Errorf("cannot read the folder: %w", err)
	}
	if len(candidates) > 500 {
		return nil, fmt.Errorf("%d disc-like files here; give a smaller folder", len(candidates))
	}
	// files that a .cue or a descriptor already stands for
	used := map[string]bool{}
	for _, p := range candidates {
		switch strings.ToLower(filepath.Ext(p)) {
		case ".cue":
			if tracks, err := ParseCue(p); err == nil {
				for _, t := range tracks {
					used[strings.ToLower(resolveCueRef(p, t.File))] = true
				}
			}
		case ".ccd", ".mds":
			stem := strings.ToLower(strings.TrimSuffix(p, filepath.Ext(p)))
			used[stem+".img"], used[stem+".mdf"] = true, true
		}
	}
	sort.Strings(candidates)
	found := []discInfoJSON{}
	for _, p := range candidates {
		if ctx.Err() != nil {
			return nil, ctx.Err()
		}
		if used[strings.ToLower(p)] {
			continue
		}
		info := discInfoJSON{Path: p}
		ext := strings.ToLower(filepath.Ext(p))
		cheap := ext == ".cue" || ext == ".bin" || ext == ".iso" || ext == ".cso" || ext == ".img" || ext == ".ccd" || ext == ".mds" || ext == ".mdf"
		named := false
		for _, h := range gameNameHints {
			named = named || strings.Contains(strings.ToLower(filepath.Base(p)), h)
		}
		if !cheap && !named && !all {
			info.Note = "not identified: it must be unpacked first; call again with identify_all=true"
		} else {
			progress("Identifying " + filepath.Base(p))
			platform, id, err := identifyDisc(p)
			if err != nil {
				info.Note = err.Error()
			} else {
				info.Platform, info.DiscID = platform, id
				info.Role, info.Note = describeDisc(platform, id)
			}
		}
		found = append(found, info)
	}
	return obj{"folder": folder, "discs": found}, nil
}

func checkDiscs(a mcpArgs, progress func(string)) (any, error) {
	if a.PS1 == "" && a.Saturn == "" && a.PSP == "" {
		return nil, errors.New("give at least one of ps1, saturn, psp")
	}
	res := obj{}
	bad := 0
	slot := func(name, p, role string, check func() (obj, error)) {
		if p == "" || discCtx.Err() != nil {
			return
		}
		progress("Checking " + filepath.Base(p))
		r, err := check()
		if err != nil {
			bad++
			r = obj{"ok": false, "problem": err.Error()}
		}
		r["path"], r["role"] = p, role
		res[name] = r
	}
	slot("ps1", a.PS1, "required", func() (obj, error) {
		i, err := OpenAndValidatePS1US(a.PS1)
		if err != nil {
			return nil, err
		}
		defer i.Source.Close()
		return obj{"ok": true, "disc_id": i.DiscID, "region": "USA", "files": len(i.Entries)}, nil
	})
	slot("saturn", a.Saturn, "optional", func() (obj, error) {
		i, err := OpenAndValidateSaturnJP(a.Saturn)
		if err != nil {
			return nil, err
		}
		defer i.Source.Close()
		return obj{"ok": true, "disc_id": i.DiscID, "region": "Japan", "files": len(i.Files)}, nil
	})
	slot("psp", a.PSP, "optional", func() (obj, error) {
		i, err := OpenPSPDisc(a.PSP)
		if err != nil {
			return nil, err
		}
		defer i.Close()
		r := obj{"ok": true, "disc_id": i.DiscID, "europe_assets_match": i.EUAssetsMatch}
		if !i.EUAssetsMatch {
			r["note"] = "not the expected Europe disc (" + i.EUMismatch + "): no Spanish; voices are checked clip by clip"
		}
		return r, nil
	})
	if err := discCtx.Err(); err != nil {
		return res, errors.New("the check was cancelled")
	}
	if bad > 0 {
		return res, fmt.Errorf("%d disc image(s) did not pass", bad)
	}
	return res, nil
}

// ---- finished folder ----

func gameBinaryName(mode TargetMode) string {
	switch mode {
	case TargetWindows:
		return "sotn.exe"
	case TargetLinux:
		return "sotn"
	}
	return "sotn.nro"
}

func verifyGameFolder(folder, target string) (any, error) {
	mode, err := ParseTarget(target)
	if err != nil {
		return nil, err
	}
	base, err := ResolveOutputBase(folder, mode)
	if err != nil {
		return nil, err
	}
	data := filepath.Join(base, "data")
	var missing []string
	for _, f := range []string{"DRA.BIN", "F_MAP.BIN", "SD/XA_STR1", "ST/NO0/NO0.BIN", "BIN/ARC_F.BIN", "BIN/F_TITLE0.BIN"} {
		p := filepath.Join(data, filepath.FromSlash(f))
		if _, err := os.Stat(p); err != nil {
			if _, err := os.Stat(p + "."); err != nil {
				missing = append(missing, "data/"+f)
			}
		}
	}
	files := 0
	_ = filepath.WalkDir(data, func(_ string, d fs.DirEntry, err error) error {
		if err == nil && !d.IsDir() {
			files++
		}
		return nil
	})
	exists := func(p ...string) bool {
		_, err := os.Stat(filepath.Join(append([]string{base}, p...)...))
		return err == nil
	}
	binary := []string{}
	names := []string{gameBinaryName(mode)}
	if mode == TargetSwitch {
		nros, _ := filepath.Glob(filepath.Join(base, "*.nro"))
		names = nil
		for _, n := range nros {
			names = append(names, filepath.Base(n))
		}
	}
	for _, n := range names {
		if exists(n) {
			binary = append(binary, n)
		}
	}
	res := obj{"game_folder": base, "data_files": files, "game_binary": binary,
		"saturn": ExistingSaturnDirs(data), "spanish": exists("lang", "es"),
		"voice_jp": exists("voice", "jp"), "voice_psp": exists("voice", "psp"),
		"hd":           presentHDPacks(data),
		"map_pictures": countFilesInDir(filepath.Join(data, "CASTLEMAP")),
		"note":         "presence check only; file contents are not compared"}
	if mode == TargetSwitch {
		res["ready_marker"] = exists(ReadyMarkerName)
		if warns := checkSwitchFolder(base); len(warns) > 0 {
			res["warnings"] = warns
		}
	}
	if len(missing) > 0 {
		return res, fmt.Errorf("the folder is not complete, missing %s; run build_game", strings.Join(missing, ", "))
	}
	if len(binary) == 0 {
		return res, errors.New("the data is there but the game binary is not; download_game can fetch it if the user wants")
	}
	return res, nil
}

// ---- game download ----

// statusError is an HTTP reply other than 200.
type statusError struct {
	code int
	text string
}

func (e statusError) Error() string { return e.text }

func fetch(ctx context.Context, url string) (io.ReadCloser, error) {
	req, err := http.NewRequestWithContext(ctx, http.MethodGet, url, nil)
	if err != nil {
		return nil, err
	}
	req.Header.Set("User-Agent", "sotn-datamaker")
	resp, err := http.DefaultClient.Do(req)
	if err != nil {
		return nil, fmt.Errorf("download failed: %w", err)
	}
	if resp.StatusCode != http.StatusOK {
		resp.Body.Close()
		return nil, statusError{resp.StatusCode, fmt.Sprintf("download failed: %s for %s", resp.Status, url)}
	}
	return resp.Body, nil
}

func downloadGame(ctx context.Context, baseURL, platform, folder string, progress func(string)) (any, error) {
	var asset string
	mode := TargetSwitch
	switch platform {
	case "windows":
		asset, mode = "win64.zip", TargetWindows
	case "linux":
		asset, mode = "linux-x86_64.tar.gz", TargetLinux
	case "switch1", "switch2":
		asset = platform + ".zip"
	default:
		return nil, errors.New("platform must be windows, linux, switch1 or switch2")
	}
	asset = "sotn-reborn-" + PortVersion + "-" + asset
	dest, err := ResolveOutputBase(folder, mode)
	if err != nil {
		return nil, err
	}

	body, err := fetch(ctx, baseURL+"SHA256SUMS")
	if err != nil {
		return nil, err
	}
	sums, err := io.ReadAll(io.LimitReader(body, 1<<16))
	body.Close()
	if err != nil {
		return nil, err
	}
	want := ""
	for _, line := range strings.Split(string(sums), "\n") {
		if f := strings.Fields(line); len(f) == 2 && strings.TrimPrefix(f[1], "*") == asset {
			want = f[0]
		}
	}
	if want == "" {
		return nil, fmt.Errorf("the release has no checksum for %s", asset)
	}

	progress("Downloading " + asset)
	body, err = fetch(ctx, baseURL+asset)
	if err != nil {
		return nil, err
	}
	defer body.Close()
	tmp, err := os.CreateTemp("", "sotn-download-")
	if err != nil {
		return nil, err
	}
	defer os.Remove(tmp.Name())
	defer tmp.Close()
	defer closeAtExit(func() error { tmp.Close(); return os.Remove(tmp.Name()) })()
	h := sha256.New()
	size, err := io.Copy(io.MultiWriter(tmp, h), io.LimitReader(body, 1<<30))
	if err != nil {
		return nil, fmt.Errorf("download failed: %w", err)
	}
	if got := hex.EncodeToString(h.Sum(nil)); got != want {
		return nil, fmt.Errorf("checksum mismatch for %s: the download is damaged, try again", asset)
	}

	if err := os.MkdirAll(dest, 0755); err != nil {
		return nil, err
	}
	// only the game binary: nothing else in the archive may replace a file of the
	// user or of Data Maker (licences, when both share a folder)
	var written []string
	put := func(name string, r io.Reader) error {
		name = path.Base(name)
		if strings.HasSuffix(name, ".nro") {
			name = "sotn.nro"
		}
		if name != gameBinaryName(mode) {
			return nil
		}
		f, err := os.CreateTemp(dest, ".sotn-*.dm_tmp")
		if err != nil {
			return err
		}
		defer closeAtExit(func() error { f.Close(); return os.Remove(f.Name()) })()
		_, err = io.Copy(f, io.LimitReader(r, 1<<30))
		if err == nil {
			err = f.Chmod(0755)
		}
		if cerr := f.Close(); err == nil {
			err = cerr
		}
		if err != nil {
			_ = os.Remove(f.Name())
			return err
		}
		if err := replaceFile(f.Name(), filepath.Join(dest, name)); err != nil {
			return err
		}
		written = append(written, name)
		return nil
	}
	if _, err := tmp.Seek(0, io.SeekStart); err != nil {
		return nil, err
	}
	if strings.HasSuffix(asset, ".zip") {
		z, err := zip.NewReader(tmp, size)
		if err != nil {
			return nil, err
		}
		for _, f := range z.File {
			if f.FileInfo().IsDir() {
				continue
			}
			rc, err := f.Open()
			if err != nil {
				return nil, err
			}
			err = put(f.Name, rc)
			rc.Close()
			if err != nil {
				return nil, err
			}
		}
	} else {
		gz, err := gzip.NewReader(tmp)
		if err != nil {
			return nil, err
		}
		t := tar.NewReader(gz)
		for {
			th, err := t.Next()
			if err == io.EOF {
				break
			}
			if err != nil {
				return nil, err
			}
			if th.Typeflag == tar.TypeReg {
				if err := put(th.Name, t); err != nil {
					return nil, err
				}
			}
		}
	}
	if len(written) == 0 {
		return nil, fmt.Errorf("%s holds no %s", asset, gameBinaryName(mode))
	}
	return obj{"asset": asset, "sha256": want, "folder": dest, "files": written}, nil
}

var startText = map[string][]string{
	"windows": {"Open the game folder.", "Run sotn.exe (the data folder must be next to it).", "The game creates sotn.ini at the first start.", "L3 + R3 (keyboard 1 + 2) opens the port menu."},
	"linux":   {"Open a terminal in the game folder.", "Run: ./sotn --disk sotn-xa.cue --ini sotn.ini", "If it is not executable: chmod +x sotn"},
	"switch1": {"Copy data/ and the NRO to /switch/sotn-native/ on the SD card (Switch 1 binary: sotn-reborn-" + PortVersion + "-switch1.nro).", "Put the card in the console and start Atmosphere.", "Start the Homebrew Menu in FULL memory mode (hold R while you open any game), not from the Album.", "Start Castlevania: SOTN."},
	"switch2": {"Copy data/ and the NRO to /switch/sotn-native/ on the SD card. For Switch 2, use the Switch 2 NRO (sotn-reborn-" + PortVersion + "-switch2.nro).", "Start Castlevania: SOTN."},
}
