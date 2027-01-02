package main

import (
	"bufio"
	"context"
	"errors"
	"flag"
	"fmt"
	"os"
	"os/exec"
	"os/signal"
	"path/filepath"
	"runtime"
	"strings"
	"syscall"
	"time"
)

func exeDirectory() string {
	if exe, err := os.Executable(); err == nil {
		return filepath.Dir(exe)
	}
	if wd, err := os.Getwd(); err == nil {
		return wd
	}
	return "."
}

func main() {
	ps1Path := flag.String("ps1", "", "PlayStation 1 USA disc image (any accepted format, see below)")
	saturnPath := flag.String("saturn", "", "Optional Sega Saturn JP disc image (any accepted format)")
	pspPath := flag.String("psp", "", "Optional PSP Dracula X Chronicles disc image (.iso, .cso, .zso, .chd or an archive)")
	hodPath := flag.String("hod", "", hodArgHelp)
	voiceManifests := flag.String("voice-manifests", "", "Optional folder (or .json file) with your own manifest_voice_jp.json / manifest_voice_pspen.json (default: the built-in voice lists)")
	voiceJP := flag.String("voice-jp", "", "Optional path to manifest_voice_jp.json")
	voicePSP := flag.String("voice-psp", "", "Optional path to manifest_voice_pspen.json")
	outDir := flag.String("out", "", "Output folder (Switch SD root, or the folder of sotn.exe / the Linux sotn binary)")
	targetStr := flag.String("target", "switch", "Target layout: switch, windows or linux")
	ftpAddr := flag.String("ftp", "", "Optional FTP address HOST[:PORT] (default port 5000): build the switch data in a temp folder and upload it")
	ftpUser := flag.String("ftp-user", "", "FTP user (default anonymous)")
	ftpPass := flag.String("ftp-pass", "", "FTP password (never printed; or set SOTN_FTP_PASS, or use --ftp user:pass@HOST)")
	ftpRoot := flag.String("ftp-root", "/", "FTP folder of the SD card root")
	hdFlag := flag.String("hd", "en", "HD picture packs to download into data/HD: a comma list of en, uk, es, or none")
	hdIntroFlag := flag.Bool("hd-intro", false, "Not used in this release: the game plays the original intro")
	checkOnly := flag.Bool("check-only", false, "Validate disc image(s) without writing files")
	showVersion := flag.Bool("version", false, "Print version and exit")
	mcp := flag.Bool("mcp", false, "Run as an MCP server on stdin/stdout, for AI agents")
	flag.Usage = func() {
		fmt.Fprintf(flag.CommandLine.Output(), "Usage of %s:\n", os.Args[0])
		flag.PrintDefaults()
		fmt.Fprintf(flag.CommandLine.Output(), "\nAccepted disc images: %s.\n", discFormatsHelp)
	}
	flag.Parse()

	if *showVersion {
		fmt.Printf("sotn-datamaker for sotn-native %s\n", PortVersion)
		return
	}

	// before every mode: an interrupt must remove the temporary files
	sig := make(chan os.Signal, 1)
	signal.Notify(sig, os.Interrupt, syscall.SIGTERM)
	go func() {
		<-sig
		fmt.Fprintln(os.Stderr, "Interrupted.")
		exit(130)
	}()

	if *mcp { // stdout carries protocol messages only
		if err := serveMCP(os.Stdin, os.Stdout); err != nil {
			fmt.Fprintln(os.Stderr, "Error:", err)
			os.Exit(1)
		}
		return
	}

	if runtime.GOOS == "windows" && len(os.Args) == 1 {
		if err := runGUI(); err != nil {
			os.Exit(1)
		}
		return
	}
	initCLIOutput()
	discLog = func(s string) { fmt.Println(" ", s) }

	if runtime.GOOS != "windows" && len(os.Args) == 1 {
		fmt.Printf("sotn-datamaker for sotn-native %s (run with -h for flags)\n", PortVersion)
		if !askPaths(ps1Path, saturnPath, pspPath, hodPath, voiceManifests, hdFlag, targetStr, outDir, ftpAddr, ftpUser, ftpPass, hdIntroFlag) {
			flag.Usage()
			os.Exit(2)
		}
	}

	// --hod alone adds the music to an existing game folder
	if strings.TrimSpace(*ps1Path) == "" && *hodPath != "" && *outDir != "" && *ftpAddr == "" {
		mode, err := ParseTarget(*targetStr)
		if err == nil {
			var outBase string
			if outBase, err = ResolveOutputBase(*outDir, mode); err == nil {
				_, err = ExtractHoD(*hodPath, outBase, "", func(s string) { fmt.Println(" ", s) })
			}
		}
		if err != nil {
			fmt.Fprintf(os.Stderr, "Error: %v\n", err)
			os.Exit(1)
		}
		return
	}

	if strings.TrimSpace(*ps1Path) == "" {
		fmt.Fprintln(os.Stderr, "Error: --ps1 is required in CLI mode")
		flag.Usage()
		os.Exit(2)
	}

	mode, err := ParseTarget(*targetStr)
	if err != nil {
		fmt.Fprintf(os.Stderr, "Error: --target: %v\n", err)
		os.Exit(2)
	}
	hd, err := ParseHDLangs(*hdFlag)
	if err != nil {
		fmt.Fprintf(os.Stderr, "Error: --hd: %v\n", err)
		os.Exit(2)
	}

	var ftp FTPTarget
	useFTP := strings.TrimSpace(*ftpAddr) != "" && !*checkOnly
	if useFTP {
		// Upload only a tree built fresh in this run: an existing folder
		// may hold saves or sotn.ini that must not overwrite the console's.
		if mode != TargetSwitch || strings.TrimSpace(*outDir) != "" {
			fmt.Fprintln(os.Stderr, "Error: --ftp builds the switch data in a temp folder: use it with --target switch and without --out")
			os.Exit(2)
		}
		if ftp, err = ParseFTPAddr(*ftpAddr, *ftpUser, *ftpPass, *ftpRoot); err != nil {
			fmt.Fprintf(os.Stderr, "Error: --ftp: %v\n", err)
			os.Exit(2)
		}
		if err = CheckFTP(ftp); err != nil { // fail before the long build
			fmt.Fprintf(os.Stderr, "Error: %v\n", err)
			os.Exit(1)
		}
		if strings.TrimSpace(*saturnPath) == "" {
			fmt.Fprintln(os.Stderr, ftpNoSaturnWarning)
		}
		tmp, err := os.MkdirTemp("", "sotn-datamaker-")
		if err != nil {
			fmt.Fprintf(os.Stderr, "Error: %v\n", err)
			os.Exit(1)
		}
		tempOut = tmp
		*outDir = tmp
	}

	if !*checkOnly && strings.TrimSpace(*outDir) == "" {
		fmt.Fprintln(os.Stderr, "Error: --out (or --ftp) is required unless --check-only is set")
		os.Exit(2)
	}

	fmt.Printf("sotn-datamaker for sotn-native %s\n", PortVersion)
	fmt.Printf("Checking PS1 US disc: %s\n", *ps1Path)

	info, err := OpenAndValidatePS1US(*ps1Path)
	if err != nil {
		fmt.Fprintf(os.Stderr, "Error: %v\n", err)
		exit(1)
	}
	defer info.Image.Close()
	fmt.Printf("Verified PS1 US (%s): %d files\n", info.DiscID, len(info.Entries))

	var satInfo *SaturnDiscInfo
	if strings.TrimSpace(*saturnPath) != "" {
		fmt.Printf("Checking Saturn JP disc: %s\n", *saturnPath)
		satInfo, err = OpenAndValidateSaturnJP(*saturnPath)
		if err != nil {
			if *checkOnly || !errors.Is(err, ErrSaturnModified) {
				fmt.Fprintf(os.Stderr, "Error: %v\n", err)
				exit(1)
			}
			fmt.Fprintf(os.Stderr, "Warning: %v\n", err)
			fmt.Fprintln(os.Stderr, "Stopping Saturn part; continuing with PlayStation 1 data.")
			satInfo = nil
		} else {
			defer satInfo.Source.Close()
			fmt.Printf("Verified Saturn JP (%s): %d files (all required SHA-1 hashes match)\n", satInfo.DiscID, len(satInfo.Files))
		}
	}

	var pspInfo *PSPDiscInfo
	jpMan, pspMan, autoMan := ResolveVoiceManifests(exeDirectory(), *voiceManifests, *voiceJP, *voicePSP)
	if strings.TrimSpace(*pspPath) != "" {
		fmt.Printf("Checking PSP disc: %s\n", *pspPath)
		pspInfo, err = OpenPSPDisc(*pspPath)
		if err != nil {
			fmt.Fprintf(os.Stderr, "Warning: PSP image check failed (%v); skipping PSP voices.\n", err)
		} else {
			defer pspInfo.Close()
			if pspInfo.EUAssetsMatch {
				fmt.Printf("Verified PSP EU disc (%s): Maria/familiar hashes match.\n", pspInfo.DiscID)
			} else {
				fmt.Printf("Note: PSP disc is %s (%s); checking voice clips by path + SHA-256.\n", pspInfo.DiscID, pspInfo.EUMismatch)
			}
			if autoMan {
				fmt.Printf("Auto-detected voice manifests next to executable (jp=%v, psp=%v).\n", jpMan != "", pspMan != "")
			}
		}
	}

	if *checkOnly {
		return
	}

	outBase, err := ResolveOutputBase(*outDir, mode)
	if err != nil {
		fmt.Fprintf(os.Stderr, "Error: %v\n", err)
		exit(1)
	}

	var report *ExtractReport
	saturnBuilt := false
	voicesBuilt := false
	spanishBuilt := false
	var hdBuilt []string
	mapPictures := 0
	work := &workspace{ps1: info}

	steps := []func() error{
		func() error {
			lastPct := -1
			var err error
			report, err = ExtractPS1US(info, *outDir, mode, func(done, total int, _ string) {
				pct := (done * 100) / total
				if pct != lastPct && (pct%20 == 0 || done == total) {
					fmt.Printf("  [PS1 %3d%%] %d / %d files\n", pct, done, total)
					lastPct = pct
				}
			})
			if err != nil {
				return err
			}
			if report.CueWritten {
				fmt.Printf("Wrote %s/sotn-xa.cue\n", report.OutputBase)
			} else if report.CueExisted {
				fmt.Printf("Kept existing %s/sotn-xa.cue\n", report.OutputBase)
			}
			fmt.Printf("PS1 done: wrote %d files to %s\n", report.FilesCount, report.DataDir)
			if satInfo == nil {
				if stale := ExistingSaturnDirs(report.DataDir); len(stale) > 0 {
					fmt.Fprintf(os.Stderr, "Warning: existing Saturn files remain in %s (%s) while running PS1-only; stitched F_*.BIN files were reset to PS1 stock. Re-run with your Saturn JP disc or remove those folders manually if you want a clean PS1-only install.\n",
						report.DataDir, strings.Join(stale, ", "))
				}
			}
			return nil
		},
	}

	if satInfo != nil {
		steps = append(steps, func() error {
			assetsExe := FindHelperBinary("saturn-assets")
			sfxExe := FindHelperBinary("saturn-sfx")
			satReport, err := ExtractSaturnJP(satInfo, report.OutputBase, assetsExe, sfxExe, work.saturnDir(), func(msg string) {
				fmt.Println(" ", msg)
			}, func(pct int, msg string) {
				fmt.Printf("  [Saturn %3d%%] %s\n", pct, msg)
			})
			if err != nil {
				return err
			}
			saturnBuilt = true
			fmt.Printf("Saturn done: %d stages, %d stitches, %d Maria files, HORSE.BIN\n",
				satReport.StagesConverted, satReport.StitchesWritten, satReport.MariaCopied)
			return nil
		})
	}

	if strings.TrimSpace(*hodPath) != "" {
		steps = append(steps, func() error {
			if _, err := ExtractHoD(*hodPath, report.OutputBase, "", func(s string) { fmt.Println(" ", s) }); err != nil {
				fmt.Fprintln(os.Stderr, "Warning: Harmony of Despair music was not added:", err)
			}
			return nil
		})
	}

	if pspInfo != nil {
		steps = append(steps, func() error {
			ffmpegExe := FindHelperBinary("ffmpeg")
			lastVPct := -1
			vRep, err := ExtractPSPVoices(pspInfo, report.OutputBase, jpMan, pspMan, ffmpegExe, func(msg string) {
				fmt.Println(" ", msg)
			}, func(done, total int) {
				pct := (done * 100) / total
				if pct != lastVPct && (pct%20 == 0 || done == total) {
					fmt.Printf("  [Voices %3d%%] %d / %d clips\n", pct, done, total)
					lastVPct = pct
				}
			})
			if err != nil {
				return err
			}
			voicesBuilt = vRep.TotalExtracted() > 0
			for _, s := range vRep.Sets {
				fmt.Printf("Voices done (%s): %d/%d clips -> %s/voice/%s\n",
					s.SetName, s.Extracted, s.TotalClips, report.OutputBase, s.SetName)
			}
			return nil
		})
	}

	if pspInfo != nil {
		steps = append(steps, func() error {
			if err := BuildEnglishPSP(work, pspInfo.Reader.path, report.OutputBase, func(s string) { fmt.Println(" ", s) }); err != nil {
				fmt.Fprintf(os.Stderr, "Warning: the English PSP subtitles were not made: %v\n", err)
			}
			return nil
		})
	}
	steps = append(steps, func() error {
		if pspInfo != nil && pspInfo.EUAssetsMatch {
			if err := BuildSpanish(work, pspInfo.Reader.path, report.OutputBase, func(s string) { fmt.Println(" ", s) }); err != nil {
				fmt.Fprintf(os.Stderr, "Warning: Spanish was not made: %v\n", err)
			} else {
				spanishBuilt = true
			}
		} else {
			fmt.Println(spanishNeedsDisc)
		}
		return nil
	})
	steps = append(steps, func() error {
		if err := BuildArmourLight(work, report.OutputBase, func(s string) { fmt.Println(" ", s) }); err != nil {
			fmt.Fprintf(os.Stderr, "Warning: the armour light was not made: %v\n", err)
		}
		return nil
	})
	steps = append(steps, func() error {
		var err error
		mapPictures, err = BuildCastleMap(work, report.OutputBase, func(s string) { fmt.Println(" ", s) })
		if err != nil {
			fmt.Fprintf(os.Stderr, "Warning: the map pictures were not made: %v\n", err)
		}
		return nil
	})
	steps = append(steps, func() error {
		lastPct := 0
		var err error
		hdBuilt, err = InstallHDPacks(context.Background(), report.OutputBase, hd, func(s string) { fmt.Println(" ", s) }, func(done, total int) {
			if pct := done * 5 / total * 20; pct != lastPct {
				fmt.Printf("  [HD %3d%%] %d / %d files\n", pct, done, total)
				lastPct = pct
			}
		})
		if err != nil {
			fmt.Fprintf(os.Stderr, "Warning: %v\n", err)
		}
		return nil
	})
	if hdIntroReady && *hdIntroFlag {
		steps = append(steps, func() error {
			InstallHDIntro(context.Background(), report.OutputBase, func(s string) { fmt.Println(" ", s) })
			return nil
		})
	}

	err = runBuild(outBase, mode, steps, func() ReadyMarkerInfo {
		return ReadyMarkerInfo{
			PortVersion: PortVersion,
			Files:       countFilesInDir(filepath.Join(outBase, "data")),
			Saturn:      saturnBuilt,
			Spanish:     spanishBuilt,
			PSPVoices:   voicesBuilt,
			HD:          hdBuilt,
			MapPictures: mapPictures,
			Made:        time.Now().UTC(),
		}
	})
	if err != nil {
		fmt.Fprintf(os.Stderr, "Error: %v\n", err)
		exit(1)
	}

	if useFTP {
		if satInfo == nil && strings.TrimSpace(*saturnPath) != "" { // Saturn disc given but rejected
			fmt.Fprintln(os.Stderr, ftpNoSaturnWarning)
		}
		var localNRODirs []string
		if d := exeDirectory(); d != "" {
			localNRODirs = append(localNRODirs, d)
		}
		if wd, werr := os.Getwd(); werr == nil && wd != "" {
			localNRODirs = append(localNRODirs, wd)
		}
		n, warns, err := UploadFTPWithChecks(ftp, report.OutputBase, localNRODirs, func(s string) { fmt.Println(s) })
		if err != nil {
			fmt.Fprintf(os.Stderr, "Error: %v\n", err)
			exit(1)
		}
		for _, w := range warns {
			fmt.Fprintln(os.Stderr, w)
		}
		fmt.Printf("FTP done: uploaded %d files to %s. %s\n", n, ftp.Addr, switchDoneInstructions)
	} else if mode == TargetSwitch {
		for _, w := range checkSwitchFolder(report.OutputBase) {
			fmt.Fprintln(os.Stderr, w)
		}
		fmt.Printf("Done! %s\n", switchDoneInstructions)
	}
	exit(0)
}

// tempOut is the --ftp build folder; exit removes it and the unpacked disc
// images on every exit path.
var tempOut string

func exit(code int) {
	if tempOut != "" {
		_ = os.RemoveAll(tempOut)
	}
	removeDiscTemps()
	os.Exit(code)
}

// askPaths asks for the inputs step by step (Linux/macOS with no flags).
// It returns false when stdin ends before the PS1 path is given.
func askPaths(ps1, saturn, psp, hod, manifests, hd, target, out, ftpAddr, ftpUser, ftpPass *string, hdIntro *bool) bool {
	in := bufio.NewReader(os.Stdin)
	ask := func(prompt string) (string, bool) {
		fmt.Print(prompt)
		line, err := in.ReadString('\n')
		line = strings.TrimSpace(line)
		// drag-and-drop into a terminal quotes the path
		if len(line) >= 2 && (line[0] == '\'' || line[0] == '"') && line[len(line)-1] == line[0] {
			line = line[1 : len(line)-1]
		}
		if strings.HasPrefix(line, "~/") {
			if home, herr := os.UserHomeDir(); herr == nil {
				line = filepath.Join(home, line[2:])
			}
		}
		return line, err == nil || line != ""
	}
	var ok bool
	if *ps1, ok = ask("1. PlayStation 1 USA disc image (.cue, .bin, .chd, .zip ...) [required]: "); !ok || *ps1 == "" {
		return false
	}
	*saturn, _ = ask("2. Sega Saturn Japan disc image (.cue, .bin, .chd, .zip ...) [Enter = skip]: ")
	*psp, _ = ask("3. PSP Dracula X Chronicles image (.iso, .cso, .chd, .zip ...) [Enter = skip]: ")
	if *psp != "" {
		*manifests, _ = ask("   Your own voice manifests (.json or folder) [Enter = built-in]: ")
	}
	*hod, _ = ask("   Castlevania: Harmony of Despair (Xbox 360) folder, for its music [Enter = skip]: ")
	for {
		h, _ := ask("   HD pictures to download: en, uk, es (comma list) or none [en]: ")
		if h == "" {
			h = "en"
		}
		if _, err := ParseHDLangs(h); err == nil {
			*hd = h
			break
		} else if _, eof := in.Peek(1); eof != nil {
			return false
		}
		fmt.Println("   Please type en, uk, es or none.")
	}
	if hdIntroReady {
		intro, _ := ask("   Download the new HD intro movie: y or n [y]: ")
		*hdIntro = !strings.HasPrefix(strings.ToLower(intro), "n")
	}
	for {
		t, _ := ask("4. Target: switch, windows or linux [linux]: ")
		if t == "" {
			t = "linux"
		}
		if _, err := ParseTarget(t); err == nil {
			*target = t
			break
		} else if _, eof := in.Peek(1); eof != nil {
			return false
		}
		fmt.Println("   Please type switch, windows or linux.")
	}
	if mode, _ := ParseTarget(*target); mode == TargetSwitch {
		*ftpAddr, _ = ask("5. Switch FTP address HOST[:PORT] to upload to [Enter = write to a folder]: ")
		if *ftpAddr != "" {
			if !strings.Contains(*ftpAddr, "@") {
				*ftpUser, _ = ask("   FTP user [Enter = anonymous]: ")
				if *ftpUser != "" && os.Getenv("SOTN_FTP_PASS") == "" {
					// stty hides the typed password; without a terminal it stays visible
					echoOff := exec.Command("stty", "-echo")
					echoOff.Stdin = os.Stdin
					hidden := echoOff.Run() == nil
					if !hidden {
						fmt.Print("   (the password will be visible) ")
					}
					fmt.Print("   FTP password: ")
					p, _ := in.ReadString('\n')
					*ftpPass = strings.TrimRight(p, "\r\n")
					if hidden {
						echoOn := exec.Command("stty", "echo")
						echoOn.Stdin = os.Stdin
						_ = echoOn.Run()
						fmt.Println()
					}
				}
			}
			return true
		}
		*out, _ = ask("6. SD card folder (its root, or switch/sotn-native): ")
	} else {
		*out, _ = ask("5. Game folder (where sotn / sotn.exe is): ")
	}
	return *out != ""
}
