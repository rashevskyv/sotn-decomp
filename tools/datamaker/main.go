package main

import (
	"flag"
	"fmt"
	"os"
	"runtime"
	"strings"
)

func main() {
	ps1Path := flag.String("ps1", "", "Path to PlayStation 1 USA disc image (.cue or .bin)")
	saturnPath := flag.String("saturn", "", "Optional path to Sega Saturn JP disc image (.cue or .bin)")
	pspPath := flag.String("psp", "", "Optional path to PSP EU disc image (.iso or .cso)")
	outDir := flag.String("out", "", "Output folder (Switch SD root or Windows sotn.exe folder)")
	targetStr := flag.String("target", "switch", "Target layout: switch or windows")
	checkOnly := flag.Bool("check-only", false, "Validate disc image(s) without writing files")
	showVersion := flag.Bool("version", false, "Print version and exit")
	flag.Parse()
	if !(runtime.GOOS == "windows" && len(os.Args) == 1) {
		initCLIOutput()
	}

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

	if strings.TrimSpace(*saturnPath) != "" {
		fmt.Fprintln(os.Stderr, "Note: --saturn support is not yet enabled in this step")
	}
	if strings.TrimSpace(*pspPath) != "" {
		fmt.Fprintln(os.Stderr, "Note: --psp support is not yet enabled in this step")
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
	if *checkOnly {
		return
	}

	lastPct := -1
	report, err := ExtractPS1US(info, *outDir, mode, func(done, total int, _ string) {
		pct := (done * 100) / total
		if pct != lastPct && (pct%20 == 0 || done == total) {
			fmt.Printf("  [%3d%%] %d / %d files\n", pct, done, total)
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
	fmt.Printf("Done: wrote %d files to %s\n", report.FilesCount, report.DataDir)
}
