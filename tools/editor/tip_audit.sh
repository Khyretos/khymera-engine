#!/usr/bin/env bash
# Task 158-11: every editor control says what it does. Opens programs with the
# editor (KHY_EDITOR=1), lets the editor show every view in turn while ImGui's
# item hooks list each control drawn (KHY_EDITOR_TIP_AUDIT, khy/TooltipAudit.h),
# and lists the controls that had no tooltip. Each program runs once per pick
# (nothing picked, then each KHY_EDITOR_SELECT in PICKS) so the inspector's
# sections are seen too. The program closes itself when its report is written;
# the frame limit only ends a run that never gets there.
#
#   tools/editor/tip_audit.sh [BIN_DIR] [OUT_DIR] [PROGRAM...]
#
# BIN_DIR: the build's bin folder (default build/bin). OUT_DIR: one report per
# run and gaps.md, every gap once (default a temporary folder). PROGRAM: demo or
# game names (default: dungeon_demo, the editor's audit scene). KHY_TIP_PICKS:
# what to pick, separated by ";" (default: a model, a light, a sound; set it empty for no picks). Without a
# screen it runs under xvfb-run; without a GPU set
# VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json (lavapipe).
# Exit 0: no control without a tooltip. 1: some (gaps.md lists them). 2: a run
# wrote no report.
set -uo pipefail

bin="$(cd "${1:-build/bin}" && pwd)"
out="${2:-$(mktemp -d -t khy-tip-audit-XXXXXX)}"
shift 2 2>/dev/null || shift $#
programs=("$@")
[ ${#programs[@]} -gt 0 ] || programs=(dungeon_demo)
mkdir -p "$out"
out="$(cd "$out" && pwd)"
window="${KHY_WINDOW:-1920x1080}"
IFS=";" read -r -a picks <<<"${KHY_TIP_PICKS-torch;light;sound}"
picks=("" "${picks[@]}")

run() {
	if [ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] || ! command -v xvfb-run >/dev/null; then
		"$@"
	else
		xvfb-run -a -s "-screen 0 ${window}x24" "$@"
	fi
}

missing=0
reports=()
for name in "${programs[@]}"; do
	exe="$bin/demos/$name"
	[ -x "$exe" ] || exe="$bin/games/$name"
	[ -x "$exe" ] || exe="$bin/editor/$name"
	if [ ! -x "$exe" ]; then
		echo "tip_audit: no program $name in $bin" >&2
		missing=1
		continue
	fi
	n=0
	for pick in "${picks[@]}"; do
		n=$((n + 1))
		report="$out/$name-$n.md"
		rm -f "$report"
		(
			cd "$(dirname "$exe")" || exit 1
			run env KHY_EDITOR=1 KHY_EDITOR_TIP_AUDIT="$report" ${pick:+"KHY_EDITOR_SELECT=$pick"} KHY_QUIT_AT_FRAME=3000 KHY_FIXED_DT=60 \
				KHY_MAIN_MENU=0 KHY_SKIP_INTRO=1 KHY_WINDOW="$window" timeout -k 10 900 "$exe"
		) >"$out/$name-$n.log" 2>&1
		if [ -f "$report" ]; then
			reports+=("$report")
			echo "$name ${pick:-(nothing picked)}: $(sed -n 3p "$report")"
		else
			echo "$name ${pick:-(nothing picked)}: no report (see $out/$name-$n.log)" >&2
			missing=1
		fi
	done
done

# Every gap once: the rows of the reports' last table (| panel | kind | `label` |).
gaps="$out/gaps.md"
{
	echo "# Controls without a tooltip (tools/editor/tip_audit.sh, task 158-11)"
	echo
	echo "| Panel | Kind | Label |"
	echo "|---|---|---|"
	for r in "${reports[@]}"; do grep -E '^\| .* \| .* \| `' "$r"; done | sort -u
} >"$gaps"
count=$(($(wc -l <"$gaps") - 4))
echo "tip_audit: $count control(s) without a tooltip; $gaps"
[ "$missing" -eq 0 ] || exit 2
[ "$count" -eq 0 ] || exit 1
exit 0
