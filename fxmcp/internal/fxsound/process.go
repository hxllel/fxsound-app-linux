package fxsound

import (
	"bytes"
	"context"
	"os/exec"
	"sync"
	"time"
)

// spawnMu serializes every invocation of FxSound.exe/fxdiag.exe this
// package makes. Several code paths -- a resource read of fxsound://status,
// a write tool's own EnsureRunning/ReadStatus precondition check, and
// EnsureRunning's readiness poll -- can all want to spawn "FxSound.exe
// --status" (or send a settings change) around the same time if two MCP
// tool calls happen concurrently. Without serialization, two overlapping
// invocations could race on status.json: one call's mtime-poll could pick
// up a write caused by the OTHER call, misattributing it as its own
// command taking effect. Holding this lock for the full spawn-to-exit
// duration of each call (not just while starting the process) makes every
// interaction with the app atomic from this server's point of view.
var spawnMu sync.Mutex

// Run executes exePath with args, waiting up to timeout for it to exit, and
// returns its captured stdout.
//
// Executables in this package are expected to exit quickly: fxdiag.exe
// always returns promptly, and FxSound.exe invocations either become the
// running instance's startup (for a cold launch with no status/query
// flags) or forward their command line to an already-running instance over
// a Windows message broadcast (on Linux, FxSound's own Unix socket) and exit
// almost immediately. The timeout
// guards against a hang, not a normal slow response.
func Run(ctx context.Context, timeout time.Duration, exePath string, args ...string) (stdout string, err error) {
	if exePath == "" {
		return "", newError(ErrKindAppNotFound, nil, "executable path not resolved (see fxsound.Locate)")
	}

	spawnMu.Lock()
	defer spawnMu.Unlock()

	ctx, cancel := context.WithTimeout(ctx, timeout)
	defer cancel()

	var out, stderr bytes.Buffer
	runErr := runProcess(ctx, exePath, args, &out, &stderr)
	if runErr != nil {
		if ctx.Err() == context.DeadlineExceeded {
			return "", newError(ErrKindTimeout, nil, "%s timed out after %s", exePath, timeout)
		}
		return "", newError(ErrKindUnknown, runErr, "%s failed (stderr: %s)", exePath, stderr.String())
	}
	return out.String(), nil
}

// launch starts exePath (FxSound.exe with no arguments) without waiting
// for it to exit.
//
// Deliberately takes no context: a cold launch becomes the persistent,
// long-running FxSound instance, and must not be killed just because the
// caller's request context is later canceled (e.g. once an MCP tool call
// that triggered the launch returns). No arguments means no quoting
// concerns -- see buildRawCmdLine's doc comment for why that matters for
// Run.
func launch(exePath string) error {
	if exePath == "" {
		return newError(ErrKindAppNotFound, nil, "executable path not resolved (see fxsound.Locate)")
	}

	spawnMu.Lock()
	defer spawnMu.Unlock()

	cmd := exec.Command(exePath)
	configureLaunch(cmd)
	return cmd.Start()
}
