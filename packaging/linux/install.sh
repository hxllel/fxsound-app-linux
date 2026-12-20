#!/usr/bin/env bash
# Installs FxSound for the current user (no root needed).
#
#   packaging/linux/install.sh [--build-dir DIR] [--prefix DIR] [--no-build]
#
#   --build-dir DIR  CMake build directory (default: build/all in the repository)
#   --prefix DIR     where to install (default: ~/.local)
#   --no-build       don't run "cmake --build" first, install what is already built
#
# Layout (with the default prefix):
#   ~/.local/lib/fxsound/          FxSound, Factsoft/ (factory presets), fxdiag
#   ~/.local/bin/FxSound           link to the executable (so it is in PATH, and fxmcp finds it)
#   ~/.local/share/applications/fxsound.desktop
#   ~/.local/share/icons/hicolor/256x256/apps/fxsound.png
#
# Settings and user presets stay in ~/.config/FxSound. Run it again after every build to update.
set -euo pipefail

repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
build_dir="$repo/build/all"
prefix="$HOME/.local"
do_build=1

while [[ $# -gt 0 ]]; do
	case "$1" in
		--build-dir) build_dir="$(realpath -m "$2")"; shift 2 ;;
		--prefix)    prefix="$(realpath -m "$2")"; shift 2 ;;
		--no-build)  do_build=0; shift ;;
		-h|--help)   sed -n '2,18p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
		*) echo "Opción desconocida: $1 (usa --help)" >&2; exit 2 ;;
	esac
done

if [[ $do_build -eq 1 ]]; then
	if [[ ! -f "$build_dir/CMakeCache.txt" ]]; then
		echo "==> Configurando $build_dir"
		cmake -S "$repo" -B "$build_dir" -DCMAKE_BUILD_TYPE=Release -DFXSOUND_BUILD_GUI=ON
	fi
	echo "==> Compilando"
	cmake --build "$build_dir" -j"$(nproc)"
fi

artefacts="$(find "$build_dir/fxsound/FxSound_artefacts" -maxdepth 2 -type f -name FxSound -perm -u+x 2>/dev/null | head -n1 || true)"
if [[ -z "$artefacts" ]]; then
	echo "No encuentro el ejecutable FxSound en $build_dir (¿está compilado?)" >&2
	exit 1
fi
src_dir="$(dirname "$artefacts")"
for f in Factsoft fxdiag; do
	if [[ ! -e "$src_dir/$f" ]]; then
		echo "Falta $src_dir/$f (se copia al compilar; vuelve a compilar)" >&2
		exit 1
	fi
done

lib_dir="$prefix/lib/fxsound"
bin_dir="$prefix/bin"
apps_dir="$prefix/share/applications"
icon_dir="$prefix/share/icons/hicolor/256x256/apps"

echo "==> Instalando en $lib_dir"
mkdir -p "$lib_dir" "$bin_dir" "$apps_dir" "$icon_dir"

# Copy to a temporary name and rename: replacing a running executable in place fails
# ("text file busy"); a rename leaves the running copy alone until it exits.
install_file() { # src dst mode
	cp "$1" "$2.new.$$"
	chmod "$3" "$2.new.$$"
	mv -f "$2.new.$$" "$2"
}
install_file "$src_dir/FxSound" "$lib_dir/FxSound" 0755
install_file "$src_dir/fxdiag" "$lib_dir/fxdiag" 0755
rm -rf "$lib_dir/Factsoft.new.$$"
cp -r "$src_dir/Factsoft" "$lib_dir/Factsoft.new.$$"
rm -rf "$lib_dir/Factsoft"
mv "$lib_dir/Factsoft.new.$$" "$lib_dir/Factsoft"

ln -sfn "$lib_dir/FxSound" "$bin_dir/FxSound"

# Icon: the 256x256 PNG inside the Windows installer icon.
python3 - "$repo/Installer/Resources/fxsound.ico" "$icon_dir/fxsound.png" <<'EOF'
import struct, sys
data = open(sys.argv[1], 'rb').read()
best = None
for i in range(struct.unpack_from('<H', data, 4)[0]):
    w, h, _, _, _, _, size, off = struct.unpack_from('<BBBBHHII', data, 6 + 16 * i)
    if data[off:off + 8] == b'\x89PNG\r\n\x1a\n' and (best is None or (w or 256) > best[0]):
        best = (w or 256, data[off:off + size])
if best is None:
    sys.exit("fxsound.ico has no PNG image")
open(sys.argv[2], 'wb').write(best[1])
EOF

cat > "$apps_dir/fxsound.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=FxSound
GenericName=Audio enhancer
Comment=Mejora el audio del sistema: volumen, ecualizador y efectos
Exec="$lib_dir/FxSound"
Icon=fxsound
Terminal=false
Categories=AudioVideo;Audio;Mixer;
Keywords=audio;equalizer;ecualizador;sound;volume;
StartupWMClass=FxSound
EOF

# "Start with the system" stores the executable path it was enabled from (maybe the build dir):
# point it at the installed copy.
autostart="${XDG_CONFIG_HOME:-$HOME/.config}/autostart/fxsound.desktop"
if [[ -f "$autostart" ]]; then
	sed -i "s|^Exec=.*|Exec=\"$lib_dir/FxSound\"|" "$autostart"
	grep -q '^Icon=' "$autostart" || sed -i "/^Exec=/a Icon=fxsound" "$autostart"
	echo "==> Inicio automático actualizado: $autostart"
fi

# Menus pick up new .desktop files and icons by themselves. Only refresh an icon cache that already
# exists: creating one would hide icons other programs install there later.
if [[ -f "$prefix/share/icons/hicolor/icon-theme.cache" ]] && command -v gtk-update-icon-cache >/dev/null; then
	gtk-update-icon-cache -q -t "$prefix/share/icons/hicolor" 2>/dev/null || true
fi

echo "==> Listo."
echo "    Ejecutable: $lib_dir/FxSound (enlace en $bin_dir/FxSound)"
echo "    Aparece en el menú de aplicaciones como \"FxSound\"."
case ":$PATH:" in
	*":$bin_dir:"*) ;;
	*) echo "    Aviso: $bin_dir no está en tu PATH." ;;
esac
if pgrep -x FxSound >/dev/null; then
	echo "    FxSound está abierto: ciérralo y ábrelo de nuevo para usar la versión instalada."
fi
