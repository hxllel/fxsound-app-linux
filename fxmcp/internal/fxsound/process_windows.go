package fxsound

import (
	"bytes"
	"context"
	"os/exec"
	"strings"
	"syscall"
)

// runProcess actually starts and waits for a process; it's a package
// variable so tests can substitute a counting stub to verify how many
// times a real spawn would occur, without launching one.
var runProcess = func(ctx context.Context, exePath string, args []string, stdout, stderr *bytes.Buffer) error {
	cmd := exec.CommandContext(ctx, exePath)
	cmd.SysProcAttr = &syscall.SysProcAttr{CmdLine: buildRawCmdLine(exePath, args)}
	cmd.Stdout = stdout
	cmd.Stderr = stderr
	return cmd.Run()
}

// buildRawCmdLine assembles the exact literal command-line string the
// child process will see via GetCommandLineW(), bypassing Go's normal
// per-argument escaping.
//
// This matters because FxController.cpp's applyConfig (and initConfig, on
// a cold start) doesn't receive its command line as parsed argv -- JUCE's
// JUCEApplicationBase::getCommandLineParameters() (juce_ApplicationBase.cpp)
// re-derives it from the raw, unprocessed tail of GetCommandLineW() via
// CharacterFunctions::findEndOfToken, and FxController re-tokenizes that
// raw string itself via StringArray::fromTokens. That tokenizer
// (findEndOfToken, juce_CharacterFunctions.h) is a simple quote-toggling
// state machine with NO backslash-escape awareness: a `"` always flips in
// or out of a quoted region, full stop. Go's default argv-to-command-line
// escaping (syscall.escapeArg) assumes the opposite -- standard MSVCRT
// argv-splitting semantics, where `\"` is an escaped literal quote -- so
// letting Go auto-escape an argument already containing our own quote
// characters (from BuildCommandLine) corrupts it: e.g. a value like
// `"Speakers (2- Realtek(R) Audio)"` arrives at FxSound with a stray
// literal backslash and gets truncated at the first space, because JUCE's
// tokenizer sees `\` as an ordinary character and `"` as a real
// quote-region toggle it didn't expect there.
//
// The fix is to never go through Go's per-argument escaping for this
// executable: build the whole command line ourselves, with a single,
// unescaped pair of quotes around any token containing whitespace
// (matching what BuildCommandLine already produces for flag values, and
// applied here to the executable path too, since an install path like
// "C:\Program Files\FxSound LLC\FxSound\FxSound.exe" contains a space and
// JUCE's tokenizer must also see it quoted to skip over it correctly as
// argument 0).
func buildRawCmdLine(exePath string, args []string) string {
	head := exePath
	if strings.ContainsAny(head, " \t") {
		head = `"` + head + `"`
	}
	parts := append([]string{head}, args...)
	return strings.Join(parts, " ")
}

// configureLaunch: nothing to do on Windows (the child already outlives this process).
func configureLaunch(cmd *exec.Cmd) {}
