#!/usr/bin/env bash
# khy: start any program of Khymera Engine by name (docs/WHERE_IS_WHAT.md). "khymera" beside it is the same script.
# The build copies this file to bin/khy; downloads have it at the top.
#
#   ./khy                       what there is, and how to start it
#   ./khy editor                the start screen: recent projects, every game and demo, Open folder, New game
#   ./khy editor climb_race     that project, with the editor open around it (a name or any game's folder)
#   ./khy game racing           a game          (bin/games/)
#   ./khy demo cloth            a feature demo  (bin/demos/; "_demo" may be left out)
#   ./khy tool khy_cook ...     a helper program (bin/tools/)
#   ./khy gen dungeon --seed 42 make a world: dungeon, wfc, city (./khy gen list)
#   ./khy kit report POLYGON_Dungeon   a pack's kit tags: roles, hit rate (docs/KITS.md)
#   ./khy dep check FILE.json   can a game's dependency graph be finished? (samples/)
#   ./khy tests                 the unit tests  (bin/tests/khy_tests)
#   ./khy benchmark             play every demo and write a report
#   ./khy list                  every program, by kind
#   ./khy projects              every demo and game as a project (built or not, title)
#   ./khy project NAME          one project: its manifest, notes and files by kind
#   ./khy project sync NAME     set VS Code up for one project: opening its folder shows no
#                               false errors (tools/project/khy_project.py)
#
# For people and AI agents alike (docs/AGENT_TOOLS.md; add --json for JSON):
#   ./khy new NAME | build [NAME] | bake NAME | run NAME | shot NAME | log NAME | refs NAME
#   ./khy test [FILTER] | check [WHAT] | files [NAME] | read PATH | write PATH TEXT
#   ./khy get FILE KEY | set FILE KEY VALUE | assets [PATTERN] | docs WORDS | lessons WORDS
#   ./khy find TEXT | edit PATH OLD NEW | record NAME | export NAME | ...   (./khy commands: all of them)
#   ./khy open NAME             the project in the editor, with the live link on
#   ./khy live ping|lua|command|shot|problems|log|quit   talk to the open project
#   ./khy verify NAME | verify scenarios   check a body's motion frame by frame (khy/MotionVerifier.h)
#   ./khy mcp                   all of the above as an MCP server (Claude, a local model)
#   ./khy install-icon          add the Khymera icon to your desktop's
#                               taskbar and menu (Linux; no sudo)
#   ./khy remove-icon           take it out again
#
# Everything after the name goes to the program, environment variables
# too: KHY_ASSETS_DIR=... ./khy editor
set -euo pipefail

here="$(cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")" && pwd)"
# Started from the source folder (tools/launcher/khy.sh, not the copy in bin/ or play/): use the build's programs.
if [ ! -d "$here/editor" ]; then
	for b in "${KHY_BUILD:-$here/../../build}" "$here/../../build-release" "$here"/../../build-*; do
		if [ -f "$b/CMakeCache.txt" ] && [ -d "$b/bin/editor" ]; then
			here="$(cd "$b/bin" && pwd)"
			break
		fi
	done
fi
# The Python the engine's tools run on: the one a download carries beside the programs, else this PC's.
py="$here/python/bin/python3"
[ -x "$py" ] || py=python3
# Desktop identifier: kAppIdentifier in engine/include/khy/Window.h.
app_id=com.kreativekompas.khy

die() {
	echo "khy: $*" >&2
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
	sed -n '2,34p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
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

# The folder with games/, demos/, docs/ and the agent tools: KHY_REPO, else the engine's source folder above this one (bin/.. in a
# build, play/.. in the play folder), else an unpacked download's own install/ (as the editor finds it, ProjectList.cpp findRepo).
repo() {
	local r="${KHY_REPO:-}"
	if [ -z "$r" ]; then
		r="$here"
		while [ "$r" != / ] && ! { [ -d "$r/engine/include/khy" ] && [ -d "$r/games" ] && [ -d "$r/demos" ]; }; do r="$(dirname "$r")"; done
		# G485 r2: a play folder copied out of the tree (refresh-playable.sh) has no source above it; the build wrote the
		# folder it was built from into .source-dir, the same one its games read their scripts and models from.
		if [ "$r" = / ] && [ -f "$here/.source-dir" ]; then
			r="$(head -n1 "$here/.source-dir")"
			[ -d "$r/engine/include/khy" ] || r=/
		fi
		if [ "$r" = / ] && [ -d "$here/install/games" ] && [ -f "$here/install/AGENT-RULES.md" ]; then r="$here/install"; fi
		[ "$r" != / ] || die "no install/ folder beside $here/khy (unpack the download again), and no source folder above it: set KHY_REPO to one"
	fi
	printf '%s\n' "$r"
}

# agent OP ARGS...: tools/agent/khy_agent.py (the commands for people and AI agents), on these programs.
agent() {
	local r
	r="$(repo)"
	[ -f "$r/tools/agent/khy_agent.py" ] || die "$r/tools/agent/khy_agent.py not found (set KHY_REPO to the engine's source folder)"
	KHY_REPO="$r" KHY_BIN="${KHY_BIN:-$here}" exec "$py" -X utf8 "$r/tools/agent/khy_agent.py" "$@"
}

install_icon() {
	[ "$(uname -s)" = Linux ] || die "install-icon is for Linux desktops; Windows and macOS show the icon from the program itself"
	local data="${XDG_DATA_HOME:-$HOME/.local/share}"
	local icon_src="$here/runtime/assets/branding/app-512.png"
	[ -f "$icon_src" ] || icon_src="$here/assets/branding/generated/app-512.png"
	[ -f "$icon_src" ] || die "the icon (runtime/assets/branding/app-512.png) is missing: build the engine first"
	local editor="$here/editor/khy_editor"
	[ -x "$editor" ] || die "the editor ($editor) is missing: build the engine first"
	mkdir -p "$data/icons/hicolor/512x512/apps" "$data/applications"
	cp "$icon_src" "$data/icons/hicolor/512x512/apps/$app_id.png"
	# Exec starts the editor; every engine program shares this identifier,
	# so the games and demos get the same icon in the taskbar.
	cat > "$data/applications/$app_id.desktop" << EOF
[Desktop Entry]
Type=Application
Name=Khymera Engine
GenericName=Game engine editor
Comment=Khymera Engine: fuse your ideas. A product of Kreative Kompas.
Exec=env KHY_EDITOR_PAGE=projects "$editor"
Path=$here
Icon=$app_id
Terminal=false
Categories=Development;Game;
StartupWMClass=$app_id
EOF
	command -v update-desktop-database > /dev/null && update-desktop-database "$data/applications" > /dev/null 2>&1 || true
	command -v gtk-update-icon-cache > /dev/null && gtk-update-icon-cache -q -t "$data/icons/hicolor" > /dev/null 2>&1 || true
	echo "khy: icon added ($data/applications/$app_id.desktop)."
	echo "     Start the editor again: its window and taskbar entry now show the Khymera icon."
}

remove_icon() {
	local data="${XDG_DATA_HOME:-$HOME/.local/share}"
	rm -f "$data/applications/$app_id.desktop" "$data/icons/hicolor/512x512/apps/$app_id.png"
	echo "khy: icon removed."
}

[ $# -gt 0 ] || {
	usage
	exit 0
}
cmd="$1"
shift

# Stale-build guard (Kees 15 Dec: both editors ran the 9 Dec install, so fixes looked lost): a program that opens for a person
# (editor, game, demo, open, run) refuses to start when this folder's build is not the newest integration head in the source
# folder. The test is refresh-playable.sh's: the build's stamp against claude/integration over engine, games, demos.
# KHY_ALLOW_STALE=1 starts it anyway (a build of another branch on purpose).
stale_guard() {
	[ -z "${KHY_ALLOW_STALE:-}" ] || return 0
	local r stamp
	r="$(repo 2>/dev/null)" || return 0
	[ -e "$r/.git" ] || return 0
	git -C "$r" rev-parse --verify -q claude/integration >/dev/null 2>&1 || return 0
	stamp="$(awk 'NR==1{print $1}' "$here/build-stamp.txt" 2>/dev/null || true)"
	[ -n "$stamp" ] || die "no build-stamp.txt in $here: this is not a build of the newest head (KHY_ALLOW_STALE=1 starts it anyway)"
	git -C "$r" cat-file -e "$stamp^{commit}" 2>/dev/null || die "the build $stamp is not in $r's history (KHY_ALLOW_STALE=1 starts it anyway)"
	git -C "$r" diff --quiet "$stamp" claude/integration -- engine games demos plugins cmake CMakeLists.txt ||
		die "REFUSED: this build is $stamp, the newest head claude/integration is $(git -C "$r" rev-parse --short claude/integration): open the newest install (KHY_ALLOW_STALE=1 starts it anyway)"
}
case "$cmd" in editor | game | demo | open | run) stale_guard ;; esac

case "$cmd" in
editor)
	# ./khy editor: the start screen (recent projects, every game and demo, Open folder, New game).
	# ./khy editor <folder or name>: that game, straight away (the start screen opens it and closes).
	if [ $# -gt 0 ] && [ "${1#-}" = "$1" ]; then
		target="$1" asked="$1"
		shift
		if [ ! -d "$target" ]; then
			r="$(repo)"
			if [ -d "$r/games/$target" ]; then target="$r/games/$target"; elif [ -d "$r/demos/$target" ]; then target="$r/demos/$target"; fi
		fi
		[ -e "$target" ] || die "no game folder or game named '$asked' (./khy projects lists them)"
		export KHY_OPEN="$(cd "$(dirname "$target")" && pwd)/$(basename "$target")"
	fi
	KHY_EDITOR_PAGE="${KHY_EDITOR_PAGE-projects}" KHY_LIVE="${KHY_LIVE-1}" run editor khy_editor "$@" ;;
game | games) [ $# -gt 0 ] || die "which game? $(programs games | tr '\n' ' ')"; n="$1"; shift; run games "$n" "$@" ;;
demo | demos) [ $# -gt 0 ] || die "which demo? $(programs demos | tr '\n' ' ')"; n="$1"; shift; run demos "$n" "$@" ;;
tool | tools) [ $# -gt 0 ] || die "which tool? $(programs tools | tr '\n' ' ')"; n="$1"; shift; run tools "$n" "$@" ;;
project)
	if [ "${1-}" = sync ]; then
		tool="$(repo)/tools/project/khy_project.py"
		[ -f "$tool" ] || die "khy_project.py not found (set KHY_REPO to the engine's source folder)"
		exec "$py" -X utf8 "$tool" --root "$(repo)" "$@"
	fi
	agent project "$@" ;;
# Every operation of tools/agent/khy_agent.py (OPS); test_khy_agent.py fails when one is missing here.
projects | new | bake | build | verify | run | shot | record | log | refs | check | files | read | find | symbols | \
	write | edit | insert | append | replace_lines | get | set | import_asset | assets | docs | design | lessons | analyze | \
	ids | history | open | live | goto | manual | highlight | pulse | suggest | suggestions | accept | reject | add | \
	component | export | play | point | mcp)
	agent "$cmd" "$@" ;;
gen) run tools khy_gen "$@" ;;
kit) run tools khy_kit "$@" ;;
dep) run tools khy_dep "$@" ;;
tests) run tests khy_tests "$@" ;;
test) agent test "$@" ;;
benchmark) run benchmark khy_benchmark "$@" ;;
list) list ;;
commands) agent --help ;;
install-icon) install_icon ;;
remove-icon) remove_icon ;;
help | -h | --help) usage ;;
*)
	# A bare name: look in every folder.
	for kind in editor games demos tools benchmark tests; do
		if [ -x "$here/$kind/$cmd" ]; then exec "$here/$kind/$cmd" "$@"; fi
		if [ "$kind" = demos ] && [ -x "$here/demos/${cmd}_demo" ]; then exec "$here/demos/${cmd}_demo" "$@"; fi
	done
	die "no program '$cmd' (./khy list shows them all)"
	;;
esac
