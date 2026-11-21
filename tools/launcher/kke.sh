#!/usr/bin/env bash
# kke: start any program of the engine by name (docs/WHERE_IS_WHAT.md).
# The build copies this file to bin/kke; downloads have it at the top.
#
#   ./kke                       what there is, and how to start it
#   ./kke editor                the editor (the showcase with the editor open)
#   ./kke game racing           a game          (bin/games/)
#   ./kke demo cloth            a feature demo  (bin/demos/; "_demo" may be left out)
#   ./kke tool kke_cook ...     a helper program (bin/tools/)
#   ./kke gen dungeon --seed 42 make a world: dungeon, wfc, city (./kke gen list)
#   ./kke kit report POLYGON_Dungeon   a pack's kit tags: roles, hit rate (docs/KITS.md)
#   ./kke dep check FILE.json   can a game's dependency graph be finished? (samples/)
#   ./kke tests                 the unit tests  (bin/tests/kke_tests)
#   ./kke benchmark             play every demo and write a report
#   ./kke list                  every program, by kind
#   ./kke projects              every demo and game as a project (title, files)
#   ./kke project sync NAME     set VS Code up for one project: opening its folder shows no
#                               false errors (tools/project/kke_project.py)
#   ./kke install-icon          add the Kreative Kompas icon to your desktop's
#                               taskbar and menu (Linux; no sudo)
#   ./kke remove-icon           take it out again
#
# Everything after the name goes to the program, environment variables
# too: KKE_ASSETS_DIR=... ./kke editor
set -euo pipefail

here="$(cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")" && pwd)"
# Desktop identifier: kAppIdentifier in engine/include/kke/Window.h.
app_id=com.kreativekompas.kke

die() {
	echo "kke: $*" >&2
	exit 1
}

# Programs of one kind: the executable files in that folder, sorted.
programs() {
	local dir="$here/$1" f
	[ -d "$dir" ] || return 0
	for f in "$dir"/*; do
		if [ -f "$f" ] && [ -x "$f" ]; then basename "$f"; fi
	done | sort
}

list() {
	local kind
	for kind in editor games demos tools benchmark tests; do
		local names
		names="$(programs "$kind" | tr '\n' ' ')"
		[ -n "$names" ] && printf '%-10s %s\n' "$kind" "$names"
	done
	return 0
}

usage() {
	sed -n '2,23p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
	echo
	list
}

# run KIND NAME [ARGS...]: the program from that folder, or a helpful error.
run() {
	local kind="$1" name="$2"
	shift 2
	local exe="$here/$kind/$name"
	if [ ! -x "$exe" ] && [ "$kind" = demos ] && [ -x "$here/demos/${name}_demo" ]; then
		exe="$here/demos/${name}_demo"
	fi
	[ -x "$exe" ] || die "no $kind program '$name' (here: $(programs "$kind" | tr '\n' ' '))"
	exec "$exe" "$@"
}

install_icon() {
	[ "$(uname -s)" = Linux ] || die "install-icon is for Linux desktops; Windows and macOS show the icon from the program itself"
	local data="${XDG_DATA_HOME:-$HOME/.local/share}"
	local icon_src="$here/runtime/assets/branding/logo-512.png"
	[ -f "$icon_src" ] || icon_src="$here/assets/branding/logo-512.png"
	[ -f "$icon_src" ] || die "the icon (runtime/assets/branding/logo-512.png) is missing: build the engine first"
	local editor="$here/editor/kke_editor"
	[ -x "$editor" ] || die "the editor ($editor) is missing: build the engine first"
	mkdir -p "$data/icons/hicolor/512x512/apps" "$data/applications"
	cp "$icon_src" "$data/icons/hicolor/512x512/apps/$app_id.png"
	# Exec starts the editor; every engine program shares this identifier,
	# so the games and demos get the same icon in the taskbar.
	cat > "$data/applications/$app_id.desktop" << EOF
[Desktop Entry]
Type=Application
Name=Kreative Kompas Engine
GenericName=Game engine editor
Comment=The Kreative Kompas Engine editor and showcase
Exec="$editor"
Path=$here
Icon=$app_id
Terminal=false
Categories=Development;Game;
StartupWMClass=$app_id
EOF
	command -v update-desktop-database > /dev/null && update-desktop-database "$data/applications" > /dev/null 2>&1 || true
	command -v gtk-update-icon-cache > /dev/null && gtk-update-icon-cache -q -t "$data/icons/hicolor" > /dev/null 2>&1 || true
	echo "kke: icon added ($data/applications/$app_id.desktop)."
	echo "     Start the editor again: its window and taskbar entry now show the Kreative Kompas icon."
}

remove_icon() {
	local data="${XDG_DATA_HOME:-$HOME/.local/share}"
	rm -f "$data/applications/$app_id.desktop" "$data/icons/hicolor/512x512/apps/$app_id.png"
	echo "kke: icon removed."
}

[ $# -gt 0 ] || {
	usage
	exit 0
}
cmd="$1"
shift
case "$cmd" in
editor) run editor kke_editor "$@" ;;
game | games) [ $# -gt 0 ] || die "which game? $(programs games | tr '\n' ' ')"; n="$1"; shift; run games "$n" "$@" ;;
demo | demos) [ $# -gt 0 ] || die "which demo? $(programs demos | tr '\n' ' ')"; n="$1"; shift; run demos "$n" "$@" ;;
tool | tools) [ $# -gt 0 ] || die "which tool? $(programs tools | tr '\n' ' ')"; n="$1"; shift; run tools "$n" "$@" ;;
projects | project)
	tool="${KKE_REPO:-$here/..}/tools/project/kke_project.py"
	[ -f "$tool" ] || die "kke_project.py not found (set KKE_REPO to the engine's source folder)"
	[ "$cmd" = projects ] && set -- list "$@"
	exec python3 "$tool" --root "${KKE_REPO:-$here/..}" "$@" ;;
gen) run tools kke_gen "$@" ;;
kit) run tools kke_kit "$@" ;;
dep) run tools kke_dep "$@" ;;
tests | test) run tests kke_tests "$@" ;;
benchmark) run benchmark kke_benchmark "$@" ;;
list) list ;;
install-icon) install_icon ;;
remove-icon) remove_icon ;;
help | -h | --help) usage ;;
*)
	# A bare name: look in every folder.
	for kind in editor games demos tools benchmark tests; do
		if [ -x "$here/$kind/$cmd" ]; then exec "$here/$kind/$cmd" "$@"; fi
		if [ "$kind" = demos ] && [ -x "$here/demos/${cmd}_demo" ]; then exec "$here/demos/${cmd}_demo" "$@"; fi
	done
	die "no program '$cmd' (./kke list shows them all)"
	;;
esac
