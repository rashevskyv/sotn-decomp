package main

import (
	"errors"
	"flag"
	"fmt"
	"os"
	"path/filepath"
	"runtime"
	"strings"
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
	ps1Path := flag.String("ps1", "", "Path to PlayStation 1 USA disc image (.cue or .bin)")
	saturnPath := flag.String("saturn", "", "Optional path to Sega Saturn JP disc image (.cue or .bin)")
	pspPath := flag.String("psp", "", "Optional path to PSP Dracula X Chronicles disc image (.iso or .cso)")
	voiceManifests := flag.String("voice-manifests", "", "Optional folder (or .json file) with manifest_voice_jp.json / manifest_voice_pspen.json")
	voiceJP := flag.String("voice-jp", "", "Optional path to manifest_voice_jp.json")
	voicePSP := flag.String("voice-psp", "", "Optional path to manifest_voice_pspen.json")
	outDir := flag.String("out", "", "Output folder (Switch SD root or Windows sotn.exe folder)")
	targetStr := flag.String("target", "switch", "Target layout: switch or windows")
	checkOnly := flag.Bool("check-only", false, "Validate disc image(s) without writing files")
	showVersion := flag.Bool("version", false, "Print version and exit")
	flag.Parse()

	if *showVersion {
		fmt.Printf("sotn-datamaker for sotn-native %s\n", PortVersion)
		return
	}

	if runtime.GOOS == "windows" && len(os.Args) == 1 {
		if err := runGUI(); err != nil {
			os.Exit(1)
		}
		return
	}
	initCLIOutput()

	if strings.TrimSpace(*ps1Path) == "" {
		if runtime.GOOS != "windows" && len(os.Args) == 1 {
			fmt.Fprintf(os.Stderr, "sotn-datamaker (for sotn-native %s)\n", PortVersion)
			flag.Usage()
			os.Exit(2)
		}
		fmt.Fprintln(os.Stderr, "Error: --ps1 is required in CLI mode")
		flag.Usage()
		os.Exit(2)
	}

	var mode TargetMode
	switch strings.ToLower(strings.TrimSpace(*targetStr)) {
	case "switch", "sd":
		mode = TargetSwitch
	case "windows", "win", "pc":
		mode = TargetWindows
	default:
		fmt.Fprintf(os.Stderr, "Error: invalid --target %q (expected switch or windows)\n", *targetStr)
		os.Exit(2)
	}

	if !*checkOnly && strings.TrimSpace(*outDir) == "" {
		fmt.Fprintln(os.Stderr, "Error: --out is required unless --check-only is set")
		os.Exit(2)
	}

	fmt.Printf("sotn-datamaker for sotn-native %s\n", PortVersion)
	fmt.Printf("Checking PS1 US disc: %s\n", *ps1Path)

	info, err := OpenAndValidatePS1US(*ps1Path)
	if err != nil {
		fmt.Fprintf(os.Stderr, "Error: %v\n", err)
		os.Exit(1)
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
				os.Exit(1)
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
			if jpMan == "" && pspMan == "" {
				fmt.Println("Note: no voice manifests given or found next to sotn-datamaker; voice/jp/ and voice/psp/ will be skipped.")
			} else if autoMan {
				fmt.Printf("Auto-detected voice manifests next to executable (jp=%v, psp=%v).\n", jpMan != "", pspMan != "")
			}
		}
	}

	if *checkOnly {
		return
	}

	lastPct := -1
	report, err := ExtractPS1US(info, *outDir, mode, func(done, total int, _ string) {
		pct := (done * 100) / total
		if pct != lastPct && (pct%20 == 0 || done == total) {
			fmt.Printf("  [PS1 %3d%%] %d / %d files\n", pct, done, total)
			lastPct = pct
		}
	})
	if err != nil {
		fmt.Fprintf(os.Stderr, "Error: %v\n", err)
		os.Exit(1)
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

	if satInfo != nil {
		assetsExe := FindHelperBinary("saturn-assets")
		sfxExe := FindHelperBinary("saturn-sfx")
		satReport, err := ExtractSaturnJP(satInfo, report.OutputBase, assetsExe, sfxExe, func(msg string) {
			fmt.Println(" ", msg)
		}, func(pct int, msg string) {
			fmt.Printf("  [Saturn %3d%%] %s\n", pct, msg)
		})
		if err != nil {
			fmt.Fprintf(os.Stderr, "Error: %v\n", err)
			os.Exit(1)
		}
		fmt.Printf("Saturn done: %d stages, %d stitches, %d Maria files, HORSE.BIN\n",
			satReport.StagesConverted, satReport.StitchesWritten, satReport.MariaCopied)
	}

	if pspInfo != nil && (jpMan != "" || pspMan != "") {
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
			fmt.Fprintf(os.Stderr, "Error: %v\n", err)
			os.Exit(1)
		}
		for _, s := range vRep.Sets {
			fmt.Printf("Voices done (%s): %d/%d clips -> %s/voice/%s\n",
				s.SetName, s.Extracted, s.TotalClips, report.OutputBase, s.SetName)
		}
	}
}
