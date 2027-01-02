//go:build windows

package main

import (
	"context"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"runtime"
	"strings"
	"sync"
	"syscall"
	"time"
	"unsafe"
)

const (
	wsOverlapped   = 0x00000000
	wsCaption      = 0x00C00000
	wsSysMenu      = 0x00080000
	wsMinimizeBox  = 0x00020000
	wsVisible      = 0x10000000
	wsChild        = 0x40000000
	wsTabStop      = 0x00010000
	wsBorder       = 0x00800000
	wsVScroll      = 0x00200000
	wsExClientEdge = 0x00000200

	bsPushButton    = 0x00000000
	bsDefPushButton = 0x00000001
	bsAutoRadioBtn  = 0x00000009
	bsAutoCheckBox  = 0x00000003
	bmGetCheck      = 0x00F0
	bmSetCheck      = 0x00F1
	bstChecked      = 1

	esAutoHScroll = 0x0080
	esAutoVScroll = 0x0040
	esMultiline   = 0x0004
	esReadOnly    = 0x0800
	emReplaceSel  = 0x00C2
	emSetSel      = 0x00B1
	emScrollCaret = 0x00B7

	enChange = 0x0300

	wmCreate         = 0x0001
	wmDestroy        = 0x0002
	wmClose          = 0x0010
	wmSetFont        = 0x0030
	wmCommand        = 0x0111
	wmCtlColorStatic = 0x0138
	wmApp            = 0x8000

	msgAppLog      = wmApp + 1
	msgAppProgress = wmApp + 2
	msgAppDone     = wmApp + 3

	pbmSetRange32 = 0x0406
	pbmSetPos     = 0x0402

	swShow      = 5
	colorBtnFce = 15

	ofnFileMustExist = 0x00001000
	ofnPathMustExist = 0x00000800
	ofnNoChangeDir   = 0x00000008

	bifReturnOnlyFSDirs = 0x00000001
	bifNewDialogStyle   = 0x00000040

	mbOK          = 0x00000000
	mbIconError   = 0x00000010
	mbIconInfo    = 0x00000040
	mbIconWarning = 0x00000030
	mbYesNo       = 0x00000004
	idYes         = 6
)

const (
	idcPS1Edit    = 101
	idcPS1Browse  = 102
	idcSatEdit    = 103
	idcSatBrowse  = 104
	idcSatClear   = 105
	idcPSPEdit    = 106
	idcPSPBrowse  = 107
	idcPSPClear   = 108
	idcRadSwitch  = 109
	idcRadWindows = 110
	idcOutEdit    = 111
	idcOutBrowse  = 112
	idcOutPreview = 113
	idcStartBtn   = 114
	idcProgress   = 115
	idcStatus     = 116
	idcLogEdit    = 117
	idcHDCheck    = 118 // 118..120, in the order of hdLangs
	idcFTPEdit    = 122
	idcHODEdit    = 123
	idcHODBrowse  = 124
	idcHODClear   = 125
	idcIntroCheck = 121
)

type point struct{ X, Y int32 }

type msgStruct struct {
	Hwnd    uintptr
	Message uint32
	WParam  uintptr
	LParam  uintptr
	Time    uint32
	Pt      point
}

type wndClassExW struct {
	CbSize        uint32
	Style         uint32
	LpfnWndProc   uintptr
	CbClsExtra    int32
	CbWndExtra    int32
	HInstance     uintptr
	HIcon         uintptr
	HCursor       uintptr
	HbrBackground uintptr
	LpszMenuName  *uint16
	LpszClassName *uint16
	HIconSm       uintptr
}

type openFileNameW struct {
	LStructSize       uint32
	HwndOwner         uintptr
	HInstance         uintptr
	LpstrFilter       *uint16
	LpstrCustomFilter *uint16
	NMaxCustFilter    uint32
	NFilterIndex      uint32
	LpstrFile         *uint16
	NMaxFile          uint32
	LpstrFileTitle    *uint16
	NMaxFileTitle     uint32
	LpstrInitialDir   *uint16
	LpstrTitle        *uint16
	Flags             uint32
	NFileOffset       uint16
	NFileExtension    uint16
	LpstrDefExt       *uint16
	LCustData         uintptr
	LpfnHook          uintptr
	LpTemplateName    *uint16
	PvReserved        uintptr
	DwReserved        uint32
	FlagsEx           uint32
}

type browseInfoW struct {
	HwndOwner      uintptr
	PidlRoot       uintptr
	PszDisplayName *uint16
	LpszTitle      *uint16
	UlFlags        uint32
	Lpfn           uintptr
	LParam         uintptr
	IImage         int32
}

type initCommonControlsEx struct {
	DwSize uint32
	DwICC  uint32
}

var (
	user32   = syscall.NewLazyDLL("user32.dll")
	kernel32 = syscall.NewLazyDLL("kernel32.dll")
	gdi32    = syscall.NewLazyDLL("gdi32.dll")
	comctl32 = syscall.NewLazyDLL("comctl32.dll")
	comdlg32 = syscall.NewLazyDLL("comdlg32.dll")
	shell32  = syscall.NewLazyDLL("shell32.dll")
	ole32    = syscall.NewLazyDLL("ole32.dll")

	pSetProcessDPIAware   = user32.NewProc("SetProcessDPIAware")
	pRegisterClassExW     = user32.NewProc("RegisterClassExW")
	pCreateWindowExW      = user32.NewProc("CreateWindowExW")
	pDefWindowProcW       = user32.NewProc("DefWindowProcW")
	pShowWindow           = user32.NewProc("ShowWindow")
	pUpdateWindow         = user32.NewProc("UpdateWindow")
	pGetMessageW          = user32.NewProc("GetMessageW")
	pTranslateMessage     = user32.NewProc("TranslateMessage")
	pDispatchMessageW     = user32.NewProc("DispatchMessageW")
	pIsDialogMessageW     = user32.NewProc("IsDialogMessageW")
	pPostQuitMessage      = user32.NewProc("PostQuitMessage")
	pSendMessageW         = user32.NewProc("SendMessageW")
	pPostMessageW         = user32.NewProc("PostMessageW")
	pSetWindowTextW       = user32.NewProc("SetWindowTextW")
	pGetWindowTextLengthW = user32.NewProc("GetWindowTextLengthW")
	pGetWindowTextW       = user32.NewProc("GetWindowTextW")
	pEnableWindow         = user32.NewProc("EnableWindow")
	pLoadCursorW          = user32.NewProc("LoadCursorW")
	pGetSysColorBrush     = user32.NewProc("GetSysColorBrush")
	pMessageBoxW          = user32.NewProc("MessageBoxW")
	pDestroyWindow        = user32.NewProc("DestroyWindow")

	pGetModuleHandleW = kernel32.NewProc("GetModuleHandleW")
	pCreateFontW      = gdi32.NewProc("CreateFontW")
	pDeleteObject     = gdi32.NewProc("DeleteObject")
	pSetBkMode        = gdi32.NewProc("SetBkMode")

	pInitCommonControlsEx = comctl32.NewProc("InitCommonControlsEx")
	pGetOpenFileNameW     = comdlg32.NewProc("GetOpenFileNameW")
	pSHBrowseForFolderW   = shell32.NewProc("SHBrowseForFolderW")
	pSHGetPathFromIDListW = shell32.NewProc("SHGetPathFromIDListW")
	pCoInitializeEx       = ole32.NewProc("CoInitializeEx")
	pCoTaskMemFree        = ole32.NewProc("CoTaskMemFree")
)

type guiApp struct {
	hwnd       uintptr
	hInst      uintptr
	hFont      uintptr
	hBoldFont  uintptr
	ps1Edit    uintptr
	satEdit    uintptr
	pspEdit    uintptr
	hodEdit    uintptr
	hdBoxes    []uintptr // in the order of hdLangs
	introBox   uintptr
	radSwitch  uintptr
	radWindows uintptr
	outEdit    uintptr
	ftpEdit    uintptr
	tempOut    string // the FTP build folder; finishWork removes it
	outPreview uintptr
	startBtn   uintptr
	progress   uintptr
	statusLbl  uintptr
	logEdit    uintptr
	controls   []uintptr

	mu      sync.Mutex
	running bool
	msgLock sync.Mutex
	logQ    []string
	doneErr error
	doneMsg string
}

var appInstance *guiApp

func u16(s string) *uint16 {
	p, _ := syscall.UTF16PtrFromString(s)
	return p
}

func getControlText(hwnd uintptr) string {
	n, _, _ := pGetWindowTextLengthW.Call(hwnd)
	if n == 0 {
		return ""
	}
	buf := make([]uint16, n+1)
	pGetWindowTextW.Call(hwnd, uintptr(unsafe.Pointer(&buf[0])), n+1)
	return syscall.UTF16ToString(buf)
}

func setControlText(hwnd uintptr, s string) {
	pSetWindowTextW.Call(hwnd, uintptr(unsafe.Pointer(u16(s))))
}

func (a *guiApp) createCtrl(class, text string, style, exStyle uint32, x, y, w, h, id int) uintptr {
	hwnd, _, _ := pCreateWindowExW.Call(
		uintptr(exStyle),
		uintptr(unsafe.Pointer(u16(class))),
		uintptr(unsafe.Pointer(u16(text))),
		uintptr(style),
		uintptr(x), uintptr(y), uintptr(w), uintptr(h),
		a.hwnd,
		uintptr(id),
		a.hInst,
		0,
	)
	if hwnd != 0 && a.hFont != 0 {
		pSendMessageW.Call(hwnd, wmSetFont, a.hFont, 1)
	}
	return hwnd
}

func (a *guiApp) targetMode() TargetMode {
	r, _, _ := pSendMessageW.Call(a.radWindows, bmGetCheck, 0, 0)
	if r == bstChecked {
		return TargetWindows
	}
	return TargetSwitch
}

func (a *guiApp) updateOutPreview() {
	outDir := strings.TrimSpace(getControlText(a.outEdit))
	mode := a.targetMode()
	if a.ftpEdit != 0 {
		if ftpText := strings.TrimSpace(getControlText(a.ftpEdit)); ftpText != "" {
			if t, err := ParseFTPAddr(ftpText, "", "", ""); err == nil {
				setControlText(a.outPreview, "Will upload to: ftp://"+t.Addr+"/switch/sotn-native/")
				return
			}
		}
	}
	if outDir == "" {
		if mode == TargetSwitch {
			setControlText(a.outPreview, "Will write to: <SD card>\\switch\\sotn-native\\data\\")
		} else {
			setControlText(a.outPreview, "Will write to: <sotn.exe folder>\\data\\")
		}
		return
	}
	base, err := ResolveOutputBase(outDir, mode)
	if err != nil {
		setControlText(a.outPreview, "Will write to: (invalid folder)")
		return
	}
	hint := filepath.Join(base, "data") + "\\"
	if mode == TargetWindows {
		if _, err := os.Stat(filepath.Join(base, "sotn.exe")); os.IsNotExist(err) {
			hint += "  (note: sotn.exe not in this folder)"
		}
	}
	setControlText(a.outPreview, "Will write to: "+hint)
}

func (a *guiApp) appendLog(line string) {
	a.msgLock.Lock()
	a.logQ = append(a.logQ, line)
	a.msgLock.Unlock()
	pPostMessageW.Call(a.hwnd, msgAppLog, 0, 0)
}

func (a *guiApp) drainLogs() {
	a.msgLock.Lock()
	lines := a.logQ
	a.logQ = nil
	a.msgLock.Unlock()
	if len(lines) == 0 {
		return
	}
	text := strings.Join(lines, "\r\n") + "\r\n"
	curLen, _, _ := pGetWindowTextLengthW.Call(a.logEdit)
	pSendMessageW.Call(a.logEdit, emSetSel, curLen, curLen)
	pSendMessageW.Call(a.logEdit, emReplaceSel, 0, uintptr(unsafe.Pointer(u16(text))))
	pSendMessageW.Call(a.logEdit, emScrollCaret, 0, 0)
}

func (a *guiApp) setBusy(busy bool) {
	a.mu.Lock()
	a.running = busy
	a.mu.Unlock()
	en := uintptr(1)
	if busy {
		en = 0
	}
	for _, h := range a.controls {
		pEnableWindow.Call(h, en)
	}
}

func (a *guiApp) browseFile(title string, filterPairs []string, editHwnd uintptr) {
	// Filter string uses embedded NULs terminated by double NUL.
	var filterU16 []uint16
	for _, s := range filterPairs {
		u, _ := syscall.UTF16FromString(s)
		filterU16 = append(filterU16, u...)
	}
	filterU16 = append(filterU16, 0)

	buf := make([]uint16, 1024)
	cur := strings.TrimSpace(getControlText(editHwnd))
	if cur != "" {
		if u, err := syscall.UTF16FromString(cur); err == nil && len(u) < len(buf) {
			copy(buf, u)
		}
	}

	ofn := openFileNameW{
		LStructSize: uint32(unsafe.Sizeof(openFileNameW{})),
		HwndOwner:   a.hwnd,
		LpstrFilter: &filterU16[0],
		LpstrFile:   &buf[0],
		NMaxFile:    uint32(len(buf)),
		LpstrTitle:  u16(title),
		Flags:       ofnFileMustExist | ofnPathMustExist | ofnNoChangeDir,
	}
	ret, _, _ := pGetOpenFileNameW.Call(uintptr(unsafe.Pointer(&ofn)))
	if ret != 0 {
		setControlText(editHwnd, syscall.UTF16ToString(buf))
	}
}

func (a *guiApp) browseFolderFor(editHwnd uintptr, title string, onUpdate func()) {
	disp := make([]uint16, 1024)
	bi := browseInfoW{
		HwndOwner:      a.hwnd,
		PszDisplayName: &disp[0],
		LpszTitle:      u16(title),
		UlFlags:        bifReturnOnlyFSDirs | bifNewDialogStyle,
	}
	pidl, _, _ := pSHBrowseForFolderW.Call(uintptr(unsafe.Pointer(&bi)))
	if pidl == 0 {
		return
	}
	defer pCoTaskMemFree.Call(pidl)
	pathBuf := make([]uint16, 1024)
	ok, _, _ := pSHGetPathFromIDListW.Call(pidl, uintptr(unsafe.Pointer(&pathBuf[0])))
	if ok != 0 {
		setControlText(editHwnd, syscall.UTF16ToString(pathBuf))
		if onUpdate != nil {
			onUpdate()
		}
	}
}

func (a *guiApp) browseFolder() {
	a.browseFolderFor(a.outEdit, "Select your Switch SD card drive/folder, or the folder containing sotn.exe:", a.updateOutPreview)
}

func (a *guiApp) startWork() {
	a.mu.Lock()
	if a.running {
		a.mu.Unlock()
		return
	}
	a.mu.Unlock()

	ps1 := strings.TrimSpace(getControlText(a.ps1Edit))
	saturn := strings.TrimSpace(getControlText(a.satEdit))
	psp := strings.TrimSpace(getControlText(a.pspEdit))
	hod := strings.TrimSpace(getControlText(a.hodEdit))
	var hd []string
	for i, box := range a.hdBoxes {
		if r, _, _ := pSendMessageW.Call(box, bmGetCheck, 0, 0); r == bstChecked {
			hd = append(hd, hdLangs[i])
		}
	}
	intro, _, _ := pSendMessageW.Call(a.introBox, bmGetCheck, 0, 0)
	outDir := strings.TrimSpace(getControlText(a.outEdit))
	mode := a.targetMode()

	if ps1 == "" {
		pMessageBoxW.Call(a.hwnd, uintptr(unsafe.Pointer(u16("Please select your PlayStation 1 USA disc image (.cue, .bin, .chd, .zip and more)."))),
			uintptr(unsafe.Pointer(u16("Missing PS1 Disc"))), mbOK|mbIconWarning)
		return
	}
	rawOutDir := outDir
	ftpText := strings.TrimSpace(getControlText(a.ftpEdit))
	var ftp FTPTarget
	if ftpText != "" {
		var err error
		if mode != TargetSwitch {
			err = errors.New("FTP upload sends the Switch data: please select the Switch SD card target.")
		} else {
			ftp, err = ParseFTPAddr(ftpText, "", "", "")
		}
		if err != nil {
			pMessageBoxW.Call(a.hwnd, uintptr(unsafe.Pointer(u16(err.Error()))),
				uintptr(unsafe.Pointer(u16("FTP"))), mbOK|mbIconWarning)
			return
		}
		if saturn == "" {
			r, _, _ := pMessageBoxW.Call(a.hwnd, uintptr(unsafe.Pointer(u16(ftpNoSaturnWarning+"\n\nUpload without Saturn anyway?"))),
				uintptr(unsafe.Pointer(u16("No Saturn disc"))), mbYesNo|mbIconWarning)
			if r != idYes {
				return
			}
		}
		// build in a fresh temp folder: never upload saves or sotn.ini from a local folder
		if outDir, err = os.MkdirTemp("", "sotn-datamaker-"); err != nil {
			pMessageBoxW.Call(a.hwnd, uintptr(unsafe.Pointer(u16(err.Error()))),
				uintptr(unsafe.Pointer(u16("FTP"))), mbOK|mbIconWarning)
			return
		}
		a.tempOut = outDir
	}
	if outDir == "" {
		pMessageBoxW.Call(a.hwnd, uintptr(unsafe.Pointer(u16("Please select where to write the game data (Switch SD card or Windows folder), or type a Switch FTP address."))),
			uintptr(unsafe.Pointer(u16("Missing Output Folder"))), mbOK|mbIconWarning)
		return
	}

	setControlText(a.logEdit, "")
	pSendMessageW.Call(a.progress, pbmSetRange32, 0, 100)
	pSendMessageW.Call(a.progress, pbmSetPos, 0, 0)
	setControlText(a.statusLbl, "Checking disc image...")
	a.setBusy(true)

	discLog = a.appendLog
	go func() {
		a.appendLog(fmt.Sprintf("sotn-native Data Maker (for port version %s)", PortVersion))
		if ftpText != "" {
			a.appendLog("Checking FTP " + ftp.Addr + " ...")
			if err := CheckFTP(ftp); err != nil {
				a.finishWork(err, "")
				return
			}
		}
		a.appendLog("Checking PlayStation 1 USA disc: " + ps1)

		var pspInfo *PSPDiscInfo
		jpMan, pspMan, autoMan := ResolveVoiceManifests(exeDirectory(), "", "", "")
		if psp != "" {
			a.appendLog("Checking PSP disc: " + psp)
			var pspErr error
			pspInfo, pspErr = OpenPSPDisc(psp)
			if pspErr != nil {
				a.appendLog(fmt.Sprintf("Warning: PSP check failed (%v); skipping voice sets.", pspErr))
			} else {
				defer pspInfo.Close()
				if pspInfo.EUAssetsMatch {
					a.appendLog(fmt.Sprintf("Verified PSP EU disc (%s): Maria/familiar hashes match.", pspInfo.DiscID))
				} else {
					a.appendLog(fmt.Sprintf("Note: PSP disc is %s (%s); voice clips will be verified by path + SHA-256.", pspInfo.DiscID, pspInfo.EUMismatch))
				}
				if autoMan {
					a.appendLog(fmt.Sprintf("Auto-detected voice manifests next to exe (jp=%v, psp=%v).", jpMan != "", pspMan != ""))
				}
			}
		}

		info, err := OpenAndValidatePS1US(ps1)
		if err != nil {
			a.finishWork(err, "")
			return
		}
		defer info.Image.Close()
		a.appendLog(fmt.Sprintf("Verified PS1 USA disc (%s): %d files found.", info.DiscID, len(info.Entries)))

		var satInfo *SaturnDiscInfo
		var satWarning string
		if saturn != "" {
			a.appendLog("Checking Sega Saturn Japan disc: " + saturn)
			satInfo, err = OpenAndValidateSaturnJP(saturn)
			if err != nil {
				if errors.Is(err, ErrSaturnModified) {
					satWarning = ErrSaturnModified.Error()
					a.appendLog("WARNING: " + err.Error())
					a.appendLog("Saturn data skipped; finishing PlayStation 1 data normally.")
					satInfo = nil
				} else {
					a.finishWork(err, "")
					return
				}
			} else {
				defer satInfo.Source.Close()
				a.appendLog(fmt.Sprintf("Verified Sega Saturn disc (%s): all required SHA-1 hashes match.", satInfo.DiscID))
			}
		}

		hasSat := satInfo != nil
		hasVoices := pspInfo != nil
		if hasVoices {
			a.appendLog("Extracting files (never touches sotn.ini, bu00/, bu10/, your music files, or existing sotn-xa.cue)...")
		} else {
			a.appendLog("Extracting files (never touches sotn.ini, bu00/, bu10/, your music files, or existing voice/)...")
		}
		phases := 1
		if hasSat {
			phases++
		}
		if hasVoices {
			phases++
		}
		ps1MaxPct := 100 / phases
		satStartPct := ps1MaxPct
		satSpanPct := 100 / phases
		voiceStartPct := ps1MaxPct
		if hasSat {
			voiceStartPct = satStartPct + satSpanPct
		}
		voiceSpanPct := 100 - voiceStartPct

		outBase, err := ResolveOutputBase(outDir, mode)
		if err != nil {
			a.finishWork(err, "")
			return
		}

		var report *ExtractReport
		var voiceRep *VoiceExtractReport
		saturnBuilt := false
		spanishBuilt := false
		spanishLine := spanishNeedsDisc
		var hdBuilt []string
		hdLine := "HD pictures: none."
		mapPictures := 0
		mapLine := "Map pictures: not made (see the log)."
		work := &workspace{ps1: info}

		steps := []func() error{
			func() error {
				lastPct := -1
				var err error
				report, err = ExtractPS1US(info, outDir, mode, func(done, total int, rel string) {
					pct := 0
					if total > 0 {
						pct = (done * ps1MaxPct) / total
					}
					if pct != lastPct || done == total {
						lastPct = pct
						pPostMessageW.Call(a.hwnd, msgAppProgress, uintptr(pct), uintptr(done))
					}
				})
				if err != nil {
					return err
				}
				if report.CueWritten {
					a.appendLog("Created " + filepath.Join(report.OutputBase, "sotn-xa.cue"))
				} else if report.CueExisted {
					a.appendLog("Kept existing " + filepath.Join(report.OutputBase, "sotn-xa.cue"))
				}
				a.appendLog(fmt.Sprintf("PS1 done: wrote %d files to %s", report.FilesCount, report.DataDir))
				if !hasSat {
					if stale := ExistingSaturnDirs(report.DataDir); len(stale) > 0 {
						msg := fmt.Sprintf("Warning: existing Saturn files remain in data/ (%s) while running PS1-only; stitched F_*.BIN files were reset to PS1 stock. Re-run with your Saturn JP disc or remove them manually.", strings.Join(stale, ", "))
						a.appendLog("WARNING: " + msg)
						if satWarning == "" {
							satWarning = msg
						}
					}
				}
				return nil
			},
		}

		if hasSat {
			steps = append(steps, func() error {
				assetsExe := FindHelperBinary("saturn-assets")
				sfxExe := FindHelperBinary("saturn-sfx")
				satRep, err := ExtractSaturnJP(satInfo, report.OutputBase, assetsExe, sfxExe, work.saturnDir(), a.appendLog, func(pct int, msg string) {
					pPostMessageW.Call(a.hwnd, msgAppProgress, uintptr(satStartPct+(pct*satSpanPct)/100), 0)
					a.appendLog(msg)
				})
				if err != nil {
					return err
				}
				saturnBuilt = true
				a.appendLog(fmt.Sprintf("Saturn done: %d stages, %d stitches, %d Maria files, HORSE.BIN.",
					satRep.StagesConverted, satRep.StitchesWritten, satRep.MariaCopied))
				return nil
			})
		}

		if hod != "" {
			steps = append(steps, func() error {
				setControlText(a.statusLbl, "Adding the Harmony of Despair music...")
				if _, err := ExtractHoD(hod, report.OutputBase, "", a.appendLog); err != nil {
					a.appendLog("WARNING: Harmony of Despair music was not added: " + err.Error())
				}
				return nil
			})
		}

		if hasVoices {
			steps = append(steps, func() error {
				ffmpegExe := FindHelperBinary("ffmpeg")
				a.appendLog("Extracting PSP voice packs (JP/PSP)...")
				lastVPct := -1
				var err error
				voiceRep, err = ExtractPSPVoices(pspInfo, report.OutputBase, jpMan, pspMan, ffmpegExe, a.appendLog, func(done, total int) {
					if total <= 0 {
						return
					}
					pct := voiceStartPct + (done*voiceSpanPct)/total
					if pct != lastVPct || done == total {
						lastVPct = pct
						pPostMessageW.Call(a.hwnd, msgAppProgress, uintptr(pct), uintptr(done))
					}
				})
				return err
			})
		}

		if pspInfo != nil {
			steps = append(steps, func() error {
				if err := BuildEnglishPSP(work, pspInfo.Reader.path, report.OutputBase, a.appendLog); err != nil {
					a.appendLog(fmt.Sprintf("Warning: the English PSP subtitles were not made: %v", err))
				}
				return nil
			})
		}
		steps = append(steps, func() error {
			if pspInfo != nil && pspInfo.EUAssetsMatch {
				spanishLine = "Spanish: added (lang/es)."
				if err := BuildSpanish(work, pspInfo.Reader.path, report.OutputBase, a.appendLog); err != nil {
					a.appendLog("WARNING: Spanish was not made: " + err.Error())
					spanishLine = "Warning: Spanish was not made (see the log)."
				} else {
					spanishBuilt = true
				}
			} else {
				a.appendLog(spanishNeedsDisc)
			}
			return nil
		})
		steps = append(steps, func() error {
			setControlText(a.statusLbl, "Drawing the armour light...")
			if err := BuildArmourLight(work, report.OutputBase, a.appendLog); err != nil {
				a.appendLog("WARNING: the armour light was not made: " + err.Error())
			}
			return nil
		})
		steps = append(steps, func() error {
			var err error
			setControlText(a.statusLbl, "Drawing the map pictures (a few minutes)...")
			mapPictures, err = BuildCastleMap(work, report.OutputBase, a.appendLog)
			if err != nil {
				a.appendLog("WARNING: the map pictures were not made: " + err.Error())
			} else {
				mapLine = fmt.Sprintf("Map pictures: %d files.", mapPictures)
			}
			return nil
		})
		steps = append(steps, func() error {
			lastPct := 0
			var err error
			setControlText(a.statusLbl, "Adding the HD pictures...")
			hdBuilt, err = InstallHDPacks(context.Background(), report.OutputBase, hd, a.appendLog, func(done, total int) {
				if pct := done * 5 / total * 20; pct != lastPct {
					a.appendLog(fmt.Sprintf("HD pictures: %d%% (%d / %d files)", pct, done, total))
					lastPct = pct
				}
			})
			if len(hdBuilt) > 0 {
				hdLine = "HD pictures: " + strings.Join(hdBuilt, ", ") + "."
			}
			if err != nil {
				a.appendLog("WARNING: " + err.Error())
				hdLine = "Warning: some HD pictures were not installed (see the log)."
			}
			return nil
		})
		if hdIntroReady && intro == bstChecked {
			steps = append(steps, func() error {
				setControlText(a.statusLbl, "Adding the HD intro movie...")
				InstallHDIntro(context.Background(), report.OutputBase, a.appendLog)
				return nil
			})
		}

		err = runBuild(outBase, mode, steps, func() ReadyMarkerInfo {
			return ReadyMarkerInfo{
				PortVersion: PortVersion,
				Files:       countFilesInDir(filepath.Join(outBase, "data")),
				Saturn:      saturnBuilt,
				Spanish:     spanishBuilt,
				PSPVoices:   voiceRep != nil && voiceRep.TotalExtracted() > 0,
				HD:          hdBuilt,
				MapPictures: mapPictures,
				Made:        time.Now().UTC(),
			}
		})
		if err != nil {
			a.finishWork(err, "")
			return
		}

		var summary string
		if satWarning != "" {
			summary = satWarning + "\n\n"
		}
		summary += spanishLine + "\n" + mapLine + "\n" + hdLine + "\n\n"
		voiceSummary := ""
		if voiceRep != nil && len(voiceRep.Sets) > 0 {
			var parts []string
			for _, s := range voiceRep.Sets {
				parts = append(parts, fmt.Sprintf("voice/%s: %d/%d", s.SetName, s.Extracted, s.TotalClips))
			}
			voiceSummary = "\nVoices: " + strings.Join(parts, ", ")
		}
		if ftpText != "" {
			if !hasSat && saturn != "" { // Saturn disc given but rejected
				a.appendLog(ftpNoSaturnWarning)
			}
			var localNRODirs []string
			if rawOutDir != "" {
				if base, berr := ResolveOutputBase(rawOutDir, TargetSwitch); berr == nil {
					localNRODirs = append(localNRODirs, base)
				}
				localNRODirs = append(localNRODirs, rawOutDir)
			}
			if d := exeDirectory(); d != "" {
				localNRODirs = append(localNRODirs, d)
			}
			if wd, werr := os.Getwd(); werr == nil && wd != "" {
				localNRODirs = append(localNRODirs, wd)
			}
			setControlText(a.statusLbl, "Uploading over FTP...")
			n, warns, err := UploadFTPWithChecks(ftp, report.OutputBase, localNRODirs, a.appendLog)
			if err != nil {
				a.finishWork(err, "")
				return
			}
			for _, w := range warns {
				a.appendLog(w)
				summary += w + "\n\n"
			}
			summary += fmt.Sprintf("Done! Uploaded %d files to ftp://%s (switch/sotn-native/)%s\n\n%s",
				n, ftp.Addr, voiceSummary, switchDoneInstructions)
		} else if mode == TargetSwitch {
			for _, w := range checkSwitchFolder(report.OutputBase) {
				a.appendLog(w)
				summary += w + "\n\n"
			}
			summary += fmt.Sprintf("Done! Wrote %d files to:\n%s%s\n\n%s",
				report.FilesCount, report.DataDir, voiceSummary, switchDoneInstructions)
		} else {
			summary += fmt.Sprintf("Done! Wrote %d files to:\n%s%s\n\nStart sotn.exe to play.",
				report.FilesCount, report.DataDir, voiceSummary)
		}
		a.appendLog(strings.ReplaceAll(summary, "\n", " "))
		a.finishWork(nil, summary)
	}()
}

// discFilter: the file dialog of the PlayStation and Saturn fields.
var discFilter = []string{"Disc images and archives", "*.cue;*.bin;*.iso;*.img;*.ccd;*.mdf;*.mds;*.nrg;*.cdi;*.chd;*.ecm;*.pbp;*.cso;*.zso;*.zip;*.7z;*.rar", "All files (*.*)", "*.*"}

func (a *guiApp) finishWork(err error, msg string) {
	removeDiscTemps()
	if a.tempOut != "" {
		_ = os.RemoveAll(a.tempOut)
		a.tempOut = ""
	}
	a.msgLock.Lock()
	a.doneErr = err
	a.doneMsg = msg
	a.msgLock.Unlock()
	pPostMessageW.Call(a.hwnd, msgAppDone, 0, 0)
}

func (a *guiApp) wndProc(hwnd uintptr, msg uint32, wParam, lParam uintptr) uintptr {
	switch msg {
	case wmCreate:
		a.hwnd = hwnd
		a.buildControls()
		return 0
	case wmCtlColorStatic:
		pSetBkMode.Call(wParam, 1) // TRANSPARENT
		brush, _, _ := pGetSysColorBrush.Call(colorBtnFce)
		return brush
	case wmCommand:
		id := int(wParam & 0xFFFF)
		code := int((wParam >> 16) & 0xFFFF)
		switch id {
		case idcPS1Browse:
			a.browseFile("Select PlayStation 1 USA disc",
				discFilter, a.ps1Edit)
		case idcSatBrowse:
			a.browseFile("Select Sega Saturn Japan disc",
				discFilter, a.satEdit)
		case idcSatClear:
			setControlText(a.satEdit, "")
		case idcPSPBrowse:
			a.browseFile("Select PSP Dracula X Chronicles disc",
				[]string{"PSP images", "*.iso;*.cso;*.zso;*.chd;*.ecm;*.zip;*.7z;*.rar", "All files (*.*)", "*.*"}, a.pspEdit)
		case idcPSPClear:
			setControlText(a.pspEdit, "")
		case idcHODBrowse:
			a.browseFolderFor(a.hodEdit, "Select your Castlevania: Harmony of Despair folder (Xbox 360 game and DLC packages):", nil)
		case idcHODClear:
			setControlText(a.hodEdit, "")
		case idcOutBrowse:
			a.browseFolder()
		case idcRadSwitch, idcRadWindows:
			a.updateOutPreview()
		case idcOutEdit, idcFTPEdit:
			if code == enChange {
				a.updateOutPreview()
			}
		case idcStartBtn:
			a.startWork()
		}
		return 0
	case msgAppLog:
		a.drainLogs()
		return 0
	case msgAppProgress:
		pSendMessageW.Call(a.progress, pbmSetPos, wParam, 0)
		setControlText(a.statusLbl, fmt.Sprintf("Extracting... %d%% (%d files)", int(wParam), int(lParam)))
		return 0
	case msgAppDone:
		a.drainLogs()
		a.setBusy(false)
		a.msgLock.Lock()
		err := a.doneErr
		doneMsg := a.doneMsg
		a.msgLock.Unlock()
		if err != nil {
			pSendMessageW.Call(a.progress, pbmSetPos, 0, 0)
			setControlText(a.statusLbl, "Failed: "+err.Error())
			a.appendLog("ERROR: " + err.Error())
			a.drainLogs()
			pMessageBoxW.Call(a.hwnd, uintptr(unsafe.Pointer(u16(err.Error()))),
				uintptr(unsafe.Pointer(u16("Data Maker Error"))), mbOK|mbIconError)
		} else {
			pSendMessageW.Call(a.progress, pbmSetPos, 100, 0)
			setControlText(a.statusLbl, "Done!")
			pMessageBoxW.Call(a.hwnd, uintptr(unsafe.Pointer(u16(doneMsg))),
				uintptr(unsafe.Pointer(u16("Data Maker Complete"))), mbOK|mbIconInfo)
		}
		return 0
	case wmClose:
		a.mu.Lock()
		busy := a.running
		a.mu.Unlock()
		if busy {
			pMessageBoxW.Call(a.hwnd, uintptr(unsafe.Pointer(u16("Extraction is still in progress. Please wait for it to finish."))),
				uintptr(unsafe.Pointer(u16("Busy"))), mbOK|mbIconWarning)
			return 0
		}
		pDestroyWindow.Call(hwnd)
		return 0
	case wmDestroy:
		if a.hFont != 0 {
			pDeleteObject.Call(a.hFont)
		}
		if a.hBoldFont != 0 {
			pDeleteObject.Call(a.hBoldFont)
		}
		pPostQuitMessage.Call(0)
		return 0
	}
	ret, _, _ := pDefWindowProcW.Call(hwnd, uintptr(msg), wParam, lParam)
	return ret
}

func (a *guiApp) buildControls() {
	a.hFont, _, _ = pCreateFontW.Call(^uintptr(14)+1, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 5, 0, uintptr(unsafe.Pointer(u16("Segoe UI"))))
	a.hBoldFont, _, _ = pCreateFontW.Call(^uintptr(15)+1, 0, 0, 0, 700, 0, 0, 0, 1, 0, 0, 5, 0, uintptr(unsafe.Pointer(u16("Segoe UI"))))

	y := 14
	hdr := a.createCtrl("STATIC", fmt.Sprintf("sotn-native Data Maker  (port version %s)", PortVersion), wsChild|wsVisible, 0, 16, y, 620, 22, 0)
	if a.hBoldFont != 0 {
		pSendMessageW.Call(hdr, wmSetFont, a.hBoldFont, 1)
	}
	y += 24
	a.createCtrl("STATIC", "Builds game data from your own disc images. Contains no copyrighted game files.", wsChild|wsVisible, 0, 16, y, 620, 18, 0)
	y += 28

	a.createCtrl("STATIC", "1. PlayStation 1 USA disc (SLUS-00067; .cue, .bin, .chd, .zip and more) [Required]:", wsChild|wsVisible, 0, 16, y, 620, 18, 0)
	y += 20
	a.ps1Edit = a.createCtrl("EDIT", "", wsChild|wsVisible|wsTabStop|esAutoHScroll, wsExClientEdge, 16, y, 520, 24, idcPS1Edit)
	ps1Btn := a.createCtrl("BUTTON", "Browse...", wsChild|wsVisible|wsTabStop|bsPushButton, 0, 544, y, 92, 24, idcPS1Browse)
	y += 32

	a.createCtrl("STATIC", "2. Sega Saturn Japan disc (T-9527G; .cue, .bin, .chd, .zip and more) [Optional - Saturn stages]:", wsChild|wsVisible, 0, 16, y, 620, 18, 0)
	y += 20
	a.satEdit = a.createCtrl("EDIT", "", wsChild|wsVisible|wsTabStop|esAutoHScroll, wsExClientEdge, 16, y, 452, 24, idcSatEdit)
	satBtn := a.createCtrl("BUTTON", "Browse...", wsChild|wsVisible|wsTabStop|bsPushButton, 0, 476, y, 86, 24, idcSatBrowse)
	satClr := a.createCtrl("BUTTON", "Clear", wsChild|wsVisible|wsTabStop|bsPushButton, 0, 568, y, 68, 24, idcSatClear)
	y += 32

	a.createCtrl("STATIC", "3. PSP Dracula X Chronicles (.iso, .cso, .chd, .zip) [Optional - voices; Europe disc: Spanish]:", wsChild|wsVisible, 0, 16, y, 620, 18, 0)
	y += 20
	a.pspEdit = a.createCtrl("EDIT", "", wsChild|wsVisible|wsTabStop|esAutoHScroll, wsExClientEdge, 16, y, 452, 24, idcPSPEdit)
	pspBtn := a.createCtrl("BUTTON", "Browse...", wsChild|wsVisible|wsTabStop|bsPushButton, 0, 476, y, 86, 24, idcPSPBrowse)
	pspClr := a.createCtrl("BUTTON", "Clear", wsChild|wsVisible|wsTabStop|bsPushButton, 0, 568, y, 68, 24, idcPSPClear)
	y += 28

	a.createCtrl("STATIC", "Castlevania: Harmony of Despair (Xbox 360) folder [Optional - its SOTN music]:", wsChild|wsVisible, 0, 16, y, 620, 18, 0)
	y += 20
	a.hodEdit = a.createCtrl("EDIT", "", wsChild|wsVisible|wsTabStop|esAutoHScroll, wsExClientEdge, 16, y, 452, 24, idcHODEdit)
	hodBtn := a.createCtrl("BUTTON", "Browse...", wsChild|wsVisible|wsTabStop|bsPushButton, 0, 476, y, 86, 24, idcHODBrowse)
	hodClr := a.createCtrl("BUTTON", "Clear", wsChild|wsVisible|wsTabStop|bsPushButton, 0, 568, y, 68, 24, idcHODClear)
	y += 28

	a.createCtrl("STATIC", "HD downloads, pictures:", wsChild|wsVisible, 0, 16, y+1, 160, 18, 0)
	a.hdBoxes = nil
	for i, name := range []string{"English", "Українська", "Español"} {
		a.hdBoxes = append(a.hdBoxes, a.createCtrl("BUTTON", name, wsChild|wsVisible|wsTabStop|bsAutoCheckBox, 0, 184+i*112, y, 108, 20, idcHDCheck+i))
	}
	pSendMessageW.Call(a.hdBoxes[0], bmSetCheck, bstChecked, 0)
	if hdIntroReady {
		a.introBox = a.createCtrl("BUTTON", "New intro", wsChild|wsVisible|wsTabStop|bsAutoCheckBox, 0, 528, y, 108, 20, idcIntroCheck)
		pSendMessageW.Call(a.introBox, bmSetCheck, bstChecked, 0)
	}
	y += 26

	a.createCtrl("STATIC", "Note: ps1vram_uk.bin is not needed here (Ukrainian labels are already inside sotn.nro / sotn.exe).", wsChild|wsVisible, 0, 16, y, 620, 18, 0)
	y += 26

	a.createCtrl("STATIC", "4. Output target:", wsChild|wsVisible, 0, 16, y, 620, 18, 0)
	y += 20
	a.radSwitch = a.createCtrl("BUTTON", "Switch SD card (writes switch\\sotn-native\\data\\)", wsChild|wsVisible|wsTabStop|bsAutoRadioBtn, 0, 16, y, 315, 20, idcRadSwitch)
	a.radWindows = a.createCtrl("BUTTON", "Windows / Linux PC (data\\ next to sotn)", wsChild|wsVisible|wsTabStop|bsAutoRadioBtn, 0, 340, y, 296, 20, idcRadWindows)
	y += 24
	a.outEdit = a.createCtrl("EDIT", "", wsChild|wsVisible|wsTabStop|esAutoHScroll, wsExClientEdge, 16, y, 520, 24, idcOutEdit)
	outBtn := a.createCtrl("BUTTON", "Browse...", wsChild|wsVisible|wsTabStop|bsPushButton, 0, 544, y, 92, 24, idcOutBrowse)
	y += 28
	a.outPreview = a.createCtrl("STATIC", "", wsChild|wsVisible, 0, 16, y, 620, 18, idcOutPreview)
	y += 26

	a.createCtrl("STATIC", "5. Switch FTP address, e.g. 192.0.2.10:5000 [Optional - uploads; no folder needed]:", wsChild|wsVisible, 0, 16, y, 620, 18, 0)
	y += 20
	a.ftpEdit = a.createCtrl("EDIT", "", wsChild|wsVisible|wsTabStop|esAutoHScroll, wsExClientEdge, 16, y, 620, 24, idcFTPEdit)
	y += 32

	a.startBtn = a.createCtrl("BUTTON", "Make Game Data", wsChild|wsVisible|wsTabStop|bsDefPushButton, 0, 16, y, 170, 32, idcStartBtn)
	a.progress = a.createCtrl("msctls_progress32", "", wsChild|wsVisible, 0, 198, y+4, 438, 24, idcProgress)
	y += 38

	a.statusLbl = a.createCtrl("STATIC", "Ready. Pick your PS1 US disc image and output folder.", wsChild|wsVisible, 0, 16, y, 620, 18, idcStatus)
	y += 22
	a.logEdit = a.createCtrl("EDIT", "", wsChild|wsVisible|wsVScroll|esMultiline|esReadOnly|esAutoVScroll, wsExClientEdge, 16, y, 620, 128, idcLogEdit)

	// Default selection: if sotn.exe is in current dir or exe dir, default to Windows mode + that dir.
	if exe, err := os.Executable(); err == nil {
		exeDir := filepath.Dir(exe)
		if _, err := os.Stat(filepath.Join(exeDir, "sotn.exe")); err == nil {
			pSendMessageW.Call(a.radWindows, bmSetCheck, bstChecked, 0)
			setControlText(a.outEdit, exeDir)
		} else {
			pSendMessageW.Call(a.radSwitch, bmSetCheck, bstChecked, 0)
		}
	} else {
		pSendMessageW.Call(a.radSwitch, bmSetCheck, bstChecked, 0)
	}
	a.updateOutPreview()

	a.controls = []uintptr{
		a.ps1Edit, ps1Btn,
		a.satEdit, satBtn, satClr,
		a.pspEdit, pspBtn, pspClr,
		a.hodEdit, hodBtn, hodClr,
		a.hdBoxes[0], a.hdBoxes[1], a.hdBoxes[2], a.introBox,
		a.radSwitch, a.radWindows,
		a.outEdit, outBtn, a.ftpEdit, a.startBtn,
	}
}

func runGUI() error {
	runtime.LockOSThread()
	pSetProcessDPIAware.Call()
	pCoInitializeEx.Call(0, 2) // COINIT_APARTMENTTHREADED
	icc := initCommonControlsEx{
		DwSize: uint32(unsafe.Sizeof(initCommonControlsEx{})),
		DwICC:  0x00000020 | 0x00004000, // ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES
	}
	pInitCommonControlsEx.Call(uintptr(unsafe.Pointer(&icc)))

	hInst, _, _ := pGetModuleHandleW.Call(0)
	app := &guiApp{hInst: hInst}
	appInstance = app

	const idcArrow = 32512
	cursor, _, _ := pLoadCursorW.Call(0, idcArrow)
	className := u16("SotnDataMakerWnd")
	cb := syscall.NewCallback(func(hwnd uintptr, msg uint32, wParam, lParam uintptr) uintptr {
		return appInstance.wndProc(hwnd, msg, wParam, lParam)
	})
	wc := wndClassExW{
		CbSize:        uint32(unsafe.Sizeof(wndClassExW{})),
		LpfnWndProc:   cb,
		HInstance:     hInst,
		HCursor:       cursor,
		HbrBackground: uintptr(colorBtnFce + 1),
		LpszClassName: className,
	}
	atom, _, _ := pRegisterClassExW.Call(uintptr(unsafe.Pointer(&wc)))
	if atom == 0 {
		return errors.New("RegisterClassExW failed")
	}

	style := uint32(wsOverlapped | wsCaption | wsSysMenu | wsMinimizeBox)
	title := u16(fmt.Sprintf("sotn-native Data Maker (v%s)", PortVersion))
	hwnd, _, _ := pCreateWindowExW.Call(
		0,
		uintptr(unsafe.Pointer(className)),
		uintptr(unsafe.Pointer(title)),
		uintptr(style),
		0x80000000, 0x80000000, 668, 716,
		0, 0, hInst, 0,
	)
	if hwnd == 0 {
		return errors.New("CreateWindowExW failed")
	}
	pShowWindow.Call(hwnd, swShow)
	pUpdateWindow.Call(hwnd)

	var m msgStruct
	for {
		ret, _, _ := pGetMessageW.Call(uintptr(unsafe.Pointer(&m)), 0, 0, 0)
		if int32(ret) <= 0 {
			break
		}
		handled, _, _ := pIsDialogMessageW.Call(hwnd, uintptr(unsafe.Pointer(&m)))
		if handled == 0 {
			pTranslateMessage.Call(uintptr(unsafe.Pointer(&m)))
			pDispatchMessageW.Call(uintptr(unsafe.Pointer(&m)))
		}
	}
	removeDiscTemps() // the window closed during a build
	return nil
}
