# fxmcp, Linux build (the Windows build uses build.ps1).
#   make          -> dist/fxmcp
#   make install  -> copies it next to the FxSound build (FXSOUND_BIN_DIR)
#   make test     -> unit tests (integration tests skip unless FxSound is running)
GO ?= go
FXSOUND_BIN_DIR ?= ../build/all/fxsound/FxSound_artefacts/Release

.PHONY: all build debug test install clean

all: build

build:
	$(GO) build -trimpath -ldflags="-s -w" -o dist/fxmcp ./cmd/fxmcp

debug:
	$(GO) build -o dist/fxmcp ./cmd/fxmcp

# The integration tests start fxmcp from a temp folder, where it cannot find the tools by itself:
# point it at the ones in this repository (tests that need a running FxSound skip without one).
test:
	FXDIAG_EXE="$(abspath ../fxdiag/linux/fxdiag)" FXSOUND_EXE="$(abspath $(FXSOUND_BIN_DIR)/FxSound)" $(GO) test ./...

install: build
	install -m 0755 dist/fxmcp "$(FXSOUND_BIN_DIR)/fxmcp"
	install -m 0755 ../fxdiag/linux/fxdiag "$(FXSOUND_BIN_DIR)/fxdiag"

clean:
	rm -rf dist
