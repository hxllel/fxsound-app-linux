#!/usr/bin/env bash
# Removes what packaging/linux/install.sh installed.
#
#   packaging/linux/uninstall.sh [--prefix DIR] [--purge]
#
#   --prefix DIR  same prefix used to install (default: ~/.local)
#   --purge       also delete settings and user presets (~/.config/FxSound)
#
# The autostart entry (~/.config/autostart/fxsound.desktop) is removed only if it points to the
# installed copy, since it would fail at login once the executable is gone.
set -euo pipefail

prefix="$HOME/.local"
purge=0

while [[ $# -gt 0 ]]; do
	case "$1" in
		--prefix) prefix="$(realpath -m "$2")"; shift 2 ;;
		--purge)  purge=1; shift ;;
		-h|--help) sed -n '2,11p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
		*) echo "Opción desconocida: $1 (usa --help)" >&2; exit 2 ;;
	esac
done

lib_dir="$prefix/lib/fxsound"
config_dir="${XDG_CONFIG_HOME:-$HOME/.config}"

if pgrep -x FxSound >/dev/null; then
	echo "FxSound está abierto. Ciérralo (menú de la bandeja > Salir) y vuelve a ejecutar esto." >&2
	exit 1
fi

removed=0
remove() {
	if [[ -e "$1" || -L "$1" ]]; then
		rm -rf -- "$1"
		echo "    borrado $1"
		removed=1
	fi
}

echo "==> Desinstalando FxSound de $prefix"
# Only remove the link if it is ours.
if [[ -L "$prefix/bin/FxSound" && "$(readlink "$prefix/bin/FxSound")" == "$lib_dir/FxSound" ]]; then
	remove "$prefix/bin/FxSound"
fi
remove "$lib_dir"
remove "$prefix/share/applications/fxsound.desktop"
remove "$prefix/share/icons/hicolor/256x256/apps/fxsound.png"

autostart="$config_dir/autostart/fxsound.desktop"
if [[ -f "$autostart" ]] && grep -qF "Exec=\"$lib_dir/FxSound\"" "$autostart"; then
	remove "$autostart"
fi

if [[ $purge -eq 1 ]]; then
	remove "$config_dir/FxSound"
fi

# Menus pick up new .desktop files and icons by themselves. Only refresh an icon cache that already
# exists: creating one would hide icons other programs install there later.
if [[ -f "$prefix/share/icons/hicolor/icon-theme.cache" ]] && command -v gtk-update-icon-cache >/dev/null; then
	gtk-update-icon-cache -q -t "$prefix/share/icons/hicolor" 2>/dev/null || true
fi

if [[ $removed -eq 0 ]]; then
	echo "==> No había nada instalado en $prefix."
else
	echo "==> Listo."
fi
if [[ $purge -eq 0 && -d "$config_dir/FxSound" ]]; then
	echo "    Tus ajustes y presets siguen en $config_dir/FxSound (bórralos con --purge)."
fi
