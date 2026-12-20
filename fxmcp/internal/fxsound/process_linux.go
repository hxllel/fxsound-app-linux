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
//
// On Linux the arguments travel as a real argv, so the quoting that
// BuildCommandLine adds for the Windows raw command line must come off:
// JUCE re-joins argv itself and quotes every argument containing a space
// (JUCEApplicationBase::getCommandLineParameters), so --output="A B" would
// arrive as "--output="A B"" and be split by FxController's tokenizer,
// while --output=A B arrives as "--output=A B", which ArgumentList unquotes
// back into the single option --output=A B.
var runProcess = func(ctx context.Context, exePath string, args []string, stdout, stderr *bytes.Buffer) error {
	argv := make([]string, len(args))
	for i, a := range args {
		argv[i] = unquoteValue(a)
	}
	cmd := exec.CommandContext(ctx, exePath, argv...)
	cmd.Stdout = stdout
	cmd.Stderr = stderr
	return cmd.Run()
}

// unquoteValue turns --flag="some value" (as built by BuildCommandLine) into
// --flag=some value. BuildCommandLine rejects values containing a quote, so
// the only quotes present are the pair it added.
func unquoteValue(arg string) string {
	if i := strings.Index(arg, `="`); i >= 0 && strings.HasSuffix(arg, `"`) && len(arg) >= i+3 {
		return arg[:i+1] + arg[i+2:len(arg)-1]
	}
	return arg
}

// configureLaunch starts FxSound in its own session, so it keeps running
// (and is not sent this server's signals) after fxmcp exits.
func configureLaunch(cmd *exec.Cmd) {
	cmd.SysProcAttr = &syscall.SysProcAttr{Setsid: true}
}
