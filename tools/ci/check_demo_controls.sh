#!/usr/bin/env bash
# Runs every demo for a few frames and checks its controls (task 131,
# docs/INPUT.md "Demo controls"): each demo writes the controls report
# (KHY_CONTROLS_REPORT, khy::DemoControlsModule) with all its bindings and
# the audit's findings. Fails when a demo has a PROBLEM line (two actions
# on one button, a basic action with no key or no controller button, a
# touch button nothing reads: task 131b; a touch button whose words are
# not its shown prompt's: task 131c) or
# writes no report at all (it does not use the shared controls).
#
#   tools/ci/check_demo_controls.sh [BIN_DIR] [OUT_DIR]
#
# BIN_DIR is the build's bin folder (default build/bin), OUT_DIR keeps the
# reports (default a temporary folder, printed at the end). Without a
# screen it runs under xvfb-run; without a GPU set
# VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json (lavapipe).
set -uo pipefail

bin="${1:-build/bin}"
out="${2:-$(mktemp -d -t khy-controls-XXXXXX)}"
mkdir -p "$out"

# Demos with no game controls: they show the UI libraries themselves
# (rmlui_demo's bindings screen is the Controls page every demo opens).
skip=" imgui_demo rmlui_demo "

run() {
	if [ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] || ! command -v xvfb-run >/dev/null; then
		"$@"
	else
		xvfb-run -a -s "-screen 0 1280x720x24" "$@"
	fi
}

failed=0
checked=0
for exe in "$bin"/demos/*_demo; do
	[ -x "$exe" ] || continue
	demo="$(basename "$exe")"
	case "$skip" in *" $demo "*) continue ;; esac
	report="$out/$demo.txt"
	rm -f "$report"
	(cd "$(dirname "$exe")" &&
		KHY_CONTROLS_REPORT="$report" KHY_QUIT_AT_FRAME="${KHY_QUIT_AT_FRAME:-20}" KHY_MAIN_MENU=0 KHY_SKIP_INTRO=1 \
			timeout "${KHY_DEMO_TIMEOUT:-180}" bash -c "$(declare -f run); run ./$demo" >"$out/$demo.log" 2>&1)
	checked=$((checked + 1))
	if [ ! -s "$report" ]; then
		echo "FAIL $demo: no controls report (does it add khy::DemoControlsModule? log: $out/$demo.log)"
		failed=1
		continue
	fi
	problems="$(grep -c '^  PROBLEM' "$report" || true)"
	if [ "$problems" -gt 0 ]; then
		echo "FAIL $demo: $problems control problem(s)"
		grep '^  PROBLEM' "$report" | sed 's/^  /    /'
		failed=1
	else
		echo "ok   $demo ($(grep -c '^  [a-z]' "$report") bindings; $(grep '^touch buttons:' "$report" || echo 'touch buttons: ?'))"
		grep '^touch labels:' "$report" | sed 's/^/       /'
	fi
done
[ "$checked" -gt 0 ] || {
	echo "check_demo_controls.sh: no demos in $bin/demos" >&2
	exit 2
}
echo "reports: $out"
exit "$failed"
