#!/usr/bin/env bash
# Task 124, shader safety: runs every demo (and, with --games, every game)
# for a while under GPU-assisted validation (KKE_GPU_AV=1, kke::VulkanDevice):
# the Khronos validation layer adds a bounds check to every buffer and
# descriptor index each shader uses and reports the shader and line of any
# that is out of range. Robust buffer access is off on our device, so such
# an index is a real write or read somewhere in GPU memory: the class of bug
# that freezes a driver. Also runs the MPM water's NaN test (kke_tests
# MpmWaterGpu.*) the same way.
#
#   tools/ci/gpu_av_demos.sh [--games] [BIN_DIR] [OUT_DIR]
#
# BIN_DIR is the build's bin folder (default build/bin). OUT_DIR keeps one log
# per run and report.md (default a temporary folder, printed at the end).
# Needs the validation layer (apt install vulkan-validationlayers). Frames:
# KKE_QUIT_AT_FRAME (default 600; GPU-assisted runs are several times
# slower), at a fixed 1/60 s step so every run sees the same frames.
# Without a screen it runs under xvfb-run; without a GPU set
# VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json (lavapipe).
# Exit 0: every run clean. 1: errors (see report.md). 2: nothing ran.
set -uo pipefail

games=0
if [ "${1:-}" = "--games" ]; then
	games=1
	shift
fi
bin="$(cd "${1:-build/bin}" && pwd)"
out="${2:-$(mktemp -d -t kke-gpuav-XXXXXX)}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
frames="${KKE_QUIT_AT_FRAME:-600}"

# The UI library samples have no engine scene of their own.
skip=" imgui_demo rmlui_demo "

run() {
	if [ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] || ! command -v xvfb-run >/dev/null; then
		"$@"
	else
		xvfb-run -a -s "-screen 0 1280x720x24" "$@"
	fi
}

report="$out/report.md"
{
	echo "# GPU-assisted validation run"
	echo
	echo "$(date -u '+%Y-%m-%d %H:%M UTC'), $frames frames each, bin: $bin"
	echo
	echo "| Run | Result | Errors | Distinct messages |"
	echo "|---|---|---|---|"
} >"$report"

failed=0
checked=0
details=""

# First prove the layer's GPU-assisted checks run here at all: a 0 from a
# layer that never checked proves nothing (docs/QUALITY.md). The canary makes
# one write past the end of a buffer and must see it reported.
canary="$bin/tools/kke_sync_canary"
if [ -x "$canary" ]; then
	"$canary" --gpu-av >"$out/canary.log" 2>&1
	canaryStatus=$?
	if [ "$canaryStatus" -ne 0 ]; then
		echo "FAIL canary: GPU-assisted validation does not run here (exit $canaryStatus; $out/canary.log). The demo results would prove nothing."
		echo "| kke_sync_canary --gpu-av | NOT OK (exit $canaryStatus): GPU-assisted validation does not run here | | |" >>"$report"
		exit 1
	fi
	echo "ok    canary: a write past the end of a buffer is reported"
	echo "| kke_sync_canary --gpu-av | the known out-of-range write was reported | | |" >>"$report"
else
	echo "warning: no $canary, so nothing proves the checks run"
fi

# One run: $1 = name, $2 = folder to run in, rest = the command.
check() {
	local name="$1" dir="$2"
	shift 2
	local log="$out/$name.log"
	(cd "$dir" &&
		KKE_GPU_AV=1 KKE_QUIT_AT_FRAME="$frames" KKE_FIXED_DT=60 KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1 \
			KKE_WINDOW="${KKE_WINDOW:-1280x720}" \
			timeout "${KKE_DEMO_TIMEOUT:-900}" bash -c "$(declare -f run); run $(printf '%q ' "$@")" >"$log" 2>&1)
	local status=$?
	checked=$((checked + 1))
	local summary errors distinct result
	summary="$(grep -o 'validation summary: [0-9]* error(s), GPU-assisted [a-z]*' "$log" | tail -n 1)"
	errors="$(grep -c 'Validation Error' "$log" || true)"
	# Distinct messages: the VUID (or the message's first words when it has none).
	distinct="$(grep -o 'Validation Error: \[ [^]]* \]' "$log" | sort | uniq -c | sort -rn)"
	if grep -q 'KKE_GPU_AV is set but the validation layer is not installed' "$log"; then
		result="NO LAYER"
		failed=1
	elif [ "$errors" -gt 0 ]; then
		result="ERRORS"
		failed=1
	elif [ "$status" -eq 124 ]; then
		result="TIMEOUT"
		failed=1
	elif [ -z "$summary" ] && [ "$status" -ne 0 ]; then
		result="CRASH ($status)"
		failed=1
	elif ! grep -q 'GPU-assisted validation on' "$log"; then
		result="NOT CHECKED (no GPU-assisted line)"
		failed=1
	else
		result="clean"
	fi
	printf '%-5s %s: %s errors (%s)\n' "$([ "$result" = clean ] && echo ok || echo FAIL)" "$name" "$errors" "$result"
	echo "| $name | $result | $errors | $(printf '%s' "$distinct" | grep -c . || true) |" >>"$report"
	if [ -n "$distinct" ]; then
		details+=$'\n'"## $name"$'\n\n```\n'"$distinct"$'\n```\n\nFirst one in full:\n\n```\n'"$(grep -m 1 -A 3 'Validation Error' "$log")"$'\n```\n'
	fi
}

for exe in "$bin"/demos/*_demo; do
	[ -x "$exe" ] || continue
	demo="$(basename "$exe")"
	case "$skip" in *" $demo "*) continue ;; esac
	check "$demo" "$(dirname "$exe")" "./$demo"
done
if [ "$games" -eq 1 ]; then
	for exe in "$bin"/games/*; do
		[ -f "$exe" ] && [ -x "$exe" ] || continue
		check "game-$(basename "$exe")" "$(dirname "$exe")" "./$(basename "$exe")"
	done
fi
if [ -x "$bin/tests/kke_tests" ]; then
	check "kke_tests-MpmWaterGpu" "$bin" ./tests/kke_tests --gtest_filter='MpmWaterGpu.*'
elif [ -x "$bin/kke_tests" ]; then
	check "kke_tests-MpmWaterGpu" "$bin" ./kke_tests --gtest_filter='MpmWaterGpu.*'
fi

[ "$checked" -gt 0 ] || {
	echo "gpu_av_demos.sh: nothing to run in $bin" >&2
	exit 2
}
printf '%s' "$details" >>"$report"
echo "report: $report"
exit "$failed"
