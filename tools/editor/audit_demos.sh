#!/usr/bin/env bash
# Task 158: does every demo and game open in the editor, and what does the
# editor show of it? Runs each one with the editor open (KKE_EDITOR=1) for a
# while, writes what the scene tree lists (KKE_EDITOR_DUMP: every row by
# group, with the first values of effects, sounds, scripts and events) and a
# picture of the editor over it, and sums it up in report.md.
#
#   tools/editor/audit_demos.sh [BIN_DIR] [OUT_DIR]
#
# BIN_DIR: the build's bin folder (default build/bin). OUT_DIR: one NAME.txt
# (the dump), NAME.png (the editor) and NAME.log per program, and report.md
# (default a temporary folder, printed at the end). Frames: KKE_AUDIT_FRAMES
# (default 300) at a fixed 1/60 s step; the dump and the picture are taken
# 10 frames before the end. Window: KKE_WINDOW (default 1920x1080). Without a
# screen it runs under xvfb-run; without a GPU set
# VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json (lavapipe).
# Exit 0: every program ran and wrote its dump. 1: some did not (see report.md).
set -uo pipefail

bin="$(cd "${1:-build/bin}" && pwd)"
out="${2:-$(mktemp -d -t kke-editor-audit-XXXXXX)}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
frames="${KKE_AUDIT_FRAMES:-300}"
at=$((frames - 10))
window="${KKE_WINDOW:-1920x1080}"

run() {
	if [ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] || ! command -v xvfb-run >/dev/null; then
		"$@"
	else
		xvfb-run -a -s "-screen 0 ${window}x24" "$@"
	fi
}

report="$out/report.md"
{
	echo "# Every demo and game in the editor (task 158)"
	echo
	echo "$(date -u '+%Y-%m-%d %H:%M UTC'), $frames frames each at $window, bin: $bin"
	echo
	echo "| Program | Ran | Editor open | Lights | Models | Bodies | Effects | Pools | Sounds | Scripts | Events | Meshes | Soft | Modules |"
	echo "|---|---|---|---|---|---|---|---|---|---|---|---|---|---|"
} >"$report"

failed=0
count() { # count NAME DUMP: the number after NAME on the dump's counts line
	sed -n 's/^counts:.*'"$1"' \([0-9]*\).*/\1/p' "$2" | head -1
}
# editor/kke_editor is left out: started as the editor it shows the start screen (EditorStartUi.cpp), and its game is
# games/starter_game, in the list already.
for exe in "$bin"/demos/* "$bin"/games/*; do
	[ -x "$exe" ] && [ -f "$exe" ] || continue
	name="$(basename "$exe")"
	dump="$out/$name.txt"
	rm -f "$dump" "$out/$name.png"
	(
		cd "$(dirname "$exe")" || exit 1
		KKE_EDITOR=1 KKE_EDITOR_DUMP="$dump:$at" KKE_SHOTS="$at:$out/$name.png" KKE_QUIT_AT_FRAME="$frames" KKE_FIXED_DT=60 \
			KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1 KKE_WINDOW="$window" \
			run timeout 600 "$exe"
	) >"$out/$name.log" 2>&1
	rc=$?
	if [ -f "$dump" ]; then
		open="$(sed -n 's/^editor open: //p' "$dump")"
		row="| $name | yes (exit $rc) | $open"
		for g in Lights Models "Physics bodies" Effects "Particle pools" Sounds Scripts Events Meshes "Soft and breakable" Modules; do row="$row | $(count "$g" "$dump")"; done
		echo "$row |" >>"$report"
		[ "$rc" = 0 ] || failed=1
	else
		echo "| $name | **no** (exit $rc, no dump: see $name.log) | | | | | | | | | | |" >>"$report"
		failed=1
	fi
done
echo >>"$report"
echo "Dumps (NAME.txt), editor pictures (NAME.png) and logs (NAME.log) are next to this file." >>"$report"
cat "$report"
echo
echo "Out: $out"
exit $failed
