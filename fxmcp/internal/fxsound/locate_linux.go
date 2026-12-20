package fxsound

import (
	"os"
	"os/exec"
	"path/filepath"
)

// Paths holds the resolved locations of the FxSound executables this
// server drives.
type Paths struct {
	FxSoundExe string
	FxDiagExe  string
}

// Locate resolves FxSound and fxdiag on Linux: next to this executable
// first (a build or install tree keeps them together), then the usual
// install prefixes, then PATH. $FXSOUND_EXE and $FXDIAG_EXE override.
func Locate() (*Paths, error) {
	p := &Paths{
		FxSoundExe: os.Getenv("FXSOUND_EXE"),
		FxDiagExe:  os.Getenv("FXDIAG_EXE"),
	}

	for _, dir := range candidateDirs() {
		if p.FxSoundExe == "" {
			if exe := filepath.Join(dir, "FxSound"); isExecutable(exe) {
				p.FxSoundExe = exe
			}
		}
		if p.FxDiagExe == "" {
			if exe := filepath.Join(dir, "fxdiag"); isExecutable(exe) {
				p.FxDiagExe = exe
			}
		}
	}

	for _, name := range []string{"FxSound", "fxsound"} {
		if p.FxSoundExe != "" {
			break
		}
		if exe, err := exec.LookPath(name); err == nil {
			p.FxSoundExe = exe
		}
	}
	if p.FxDiagExe == "" {
		if exe, err := exec.LookPath("fxdiag"); err == nil {
			p.FxDiagExe = exe
		}
	}

	return p, validate(p)
}

func validate(p *Paths) error {
	var missing []string
	if p.FxSoundExe == "" {
		missing = append(missing, "FxSound")
	}
	if p.FxDiagExe == "" {
		missing = append(missing, "fxdiag")
	}
	if len(missing) > 0 {
		return newError(ErrKindAppNotFound, nil, "could not locate %v next to fxmcp, under /usr, /usr/local, /opt/fxsound, or in PATH (set FXSOUND_EXE / FXDIAG_EXE)", missing)
	}
	return nil
}

func isExecutable(path string) bool {
	info, err := os.Stat(path)
	return err == nil && !info.IsDir() && info.Mode()&0o111 != 0
}

func candidateDirs() []string {
	var dirs []string
	if self, err := os.Executable(); err == nil {
		dirs = append(dirs, filepath.Dir(self))
	}
	return append(dirs,
		"/opt/fxsound",
		"/usr/local/bin",
		"/usr/bin",
		"/usr/local/lib/fxsound",
		"/usr/lib/fxsound",
	)
}

// fxsoundDataDir is where FxSound keeps status.json: JUCE's
// userApplicationDataDirectory on Linux is $XDG_CONFIG_HOME (~/.config).
func fxsoundDataDir() (string, error) {
	if config := os.Getenv("XDG_CONFIG_HOME"); config != "" {
		return filepath.Join(config, "FxSound"), nil
	}
	home, err := os.UserHomeDir()
	if err != nil {
		return "", newError(ErrKindUnknown, err, "home directory not found")
	}
	return filepath.Join(home, ".config", "FxSound"), nil
}
