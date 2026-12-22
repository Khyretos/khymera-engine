#!/usr/bin/env bash
# Fetches the Vulkan validation layer 1.3.296 into a folder of its own and prints the folder to put in
# VK_LAYER_PATH. Nothing is installed: only a step that sets VK_LAYER_PATH uses it.
#
#   export VK_LAYER_PATH="$(bash tools/ci/vulkan_checker.sh [FOLDER])"
#
# Why: Ubuntu 24.04 has 1.3.275. Its synchronization checks report a frame's compute pass as racing with the
# same command buffer two frames earlier, though the engine waited for that frame's fence before recording the
# buffer again. It comes and goes with the timing (racing, when a second race starts: about half of the runs)
# and is gone in 1.3.296. Real errors are still reported and still fail the step.
# Remove this once the CI image's own layer is 1.3.296 or newer.
set -euo pipefail
version='1.3.296.0~rc2-1lunarg24.04-1'
sha256='ec4f840ed68040ba4804aa2485f416dfe6ce960ea75b2c80282ad18ef5dfd3f7'
url="https://packages.lunarg.com/vulkan/1.3.296/pool/main/v/vulkan-validationlayers/vulkan-validationlayers_${version}_amd64.deb"
out="${1:-$(mktemp -d)}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
curl -fsSL --retry 5 --retry-delay 5 --retry-all-errors -o "$out/layer.deb" "$url"
echo "$sha256  $out/layer.deb" | sha256sum -c - >&2
dpkg -x "$out/layer.deb" "$out/files"
# The manifest names the library without a folder: point it at this copy, not at an installed one.
mkdir -p "$out/layer.d"
sed "s#\"library_path\": \"#&$out/files/usr/lib/x86_64-linux-gnu/#" \
    "$out/files/usr/share/vulkan/explicit_layer.d/VkLayer_khronos_validation.json" > "$out/layer.d/VkLayer_khronos_validation.json"
grep -q "$out/files" "$out/layer.d/VkLayer_khronos_validation.json"
echo "$out/layer.d"
