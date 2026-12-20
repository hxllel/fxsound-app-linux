package fxsound

import (
	"fmt"
	"os"
	"path/filepath"
	"strings"
)

// IsProcessRunning reports whether a process named exeName (matched
// case-insensitively against /proc/<pid>/comm) is running for any user.
// comm holds at most 15 characters, which is enough for "FxSound".
func IsProcessRunning(exeName string) (bool, error) {
	entries, err := os.ReadDir("/proc")
	if err != nil {
		return false, fmt.Errorf("read /proc: %w", err)
	}
	want := exeName
	if len(want) > 15 {
		want = want[:15]
	}
	for _, e := range entries {
		if !e.IsDir() || !isAllDigits(e.Name()) {
			continue
		}
		comm, err := os.ReadFile(filepath.Join("/proc", e.Name(), "comm"))
		if err != nil {
			continue // the process exited meanwhile
		}
		if strings.EqualFold(strings.TrimSpace(string(comm)), want) {
			return true, nil
		}
	}
	return false, nil
}

func isAllDigits(s string) bool {
	for _, r := range s {
		if r < '0' || r > '9' {
			return false
		}
	}
	return s != ""
}

// IsFxSoundRunning reports whether FxSound is currently running.
func IsFxSoundRunning() (bool, error) {
	return IsProcessRunning("FxSound")
}
