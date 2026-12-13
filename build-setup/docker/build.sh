#!/usr/bin/env bash
# Builds KHY for one platform inside its container (see build-setup/docker-compose.yml).
#   build.sh linux    -> dist/linux    (all games, tools, tests; tests are run unless RUN_TESTS=0)
#   build.sh windows  -> dist/windows  (cross-compiled with MinGW-w64)
#   build.sh android  -> dist/android  (khy-demos.apk, khy-benchmark.apk; arm64-v8a)
# Build trees live in build-docker/<platform>/ so they survive container
# runs and never mix with your own build/ directory.
#
# Settings (environment, all optional; tools/bake sets them):
#   JOBS=N              parallel compile jobs (default: every core)
#   KHY_BUILD_TYPE      Release | RelWithDebInfo (default) | Debug (linux, windows)
#   KHY_VERSION_NAME    version shown in the games and their file names
#   RUN_TESTS=0         skip the unit tests (linux, windows)
#   KHY_CMAKE_ARGS      extra configure arguments, split on spaces (mirrors, -DKHY_FETCH_SKIES=OFF)
#   KHY_TARGET=<game>   build only that game's target, no tests, nothing copied to dist/
#                       (the editor's Export Game for Windows and Android: tools/packaging/export_game.py)
set -euo pipefail
platform="${1:-linux}"
src=/src
out="$src/dist/$platform"
bld="$src/build-docker/$platform"
jobs="${JOBS:-$(nproc)}"
only=()
[ -z "${KHY_TARGET:-}" ] || only=(--target "$KHY_TARGET")
# One game's target: built, and that's all (export_game.py packs it from the build tree).
built_one() { [ -z "${KHY_TARGET:-}" ] && return 1; echo "built $KHY_TARGET in $bld"; exit 0; }
# shellcheck disable=SC2206 # split on spaces on purpose
# At most 2 links at once (Kees 13 Dec: 12 parallel ld, ~36 GB, ran kireserver out of memory). KHY_CMAKE_ARGS
# comes after, so it can still choose its own pool.
extra=(-DCMAKE_JOB_POOLS=link=2 -DCMAKE_JOB_POOL_LINK=link ${KHY_CMAKE_ARGS:-})
# A Release build is what players get: no Vulkan validation layers (they
# aren't on players' PCs, and asking for them only logs a warning).
validation=ON
[ "${KHY_BUILD_TYPE:-}" != Release ] || validation=OFF
mkdir -p "$out" "$bld"

case "$platform" in
linux)
	# libstdc++/libgcc static, like the public release: the games then need
	# only glibc, FreeType and the system's Vulkan driver.
	cmake -S "$src" -B "$bld" -G Ninja -DCMAKE_BUILD_TYPE="${KHY_BUILD_TYPE:-RelWithDebInfo}" -DKHY_ENABLE_FEMFX=ON -DKHY_ENABLE_VALIDATION="$validation" \
		"-DCMAKE_EXE_LINKER_FLAGS=-static-libstdc++ -static-libgcc" \
		${KHY_VERSION_NAME:+"-DKHY_VERSION_NAME=$KHY_VERSION_NAME"} "${extra[@]}"
	cmake --build "$bld" -j "$jobs" "${only[@]}"
	# G650: which commit these programs are, for refresh-playable.sh and the films.
	mkdir -p "$bld/bin"
	echo "$(git -C "$src" rev-parse --short HEAD 2>/dev/null || echo unknown) $(date -Is)" > "$bld/bin/build-stamp.txt"
	built_one || true
	if [ "${RUN_TESTS:-1}" = "1" ]; then (cd "$bld/bin" && ./tests/khy_tests --gtest_brief=1); fi
	rm -rf "$out" && mkdir -p "$out"
	cp -r "$bld/bin/." "$out/"
	;;
windows)
	# KHY_BUILD_TYPE / KHY_VERSION_NAME: bake_with_art.sh --windows makes
	# a Release build named like the Linux one it packages alongside.
	cmake -S "$src" -B "$bld" -G Ninja -DCMAKE_BUILD_TYPE="${KHY_BUILD_TYPE:-RelWithDebInfo}" -DKHY_ENABLE_FEMFX=ON -DKHY_ENABLE_VALIDATION="$validation" \
		-DCMAKE_TOOLCHAIN_FILE="$src/build-setup/cmake/toolchains/mingw-w64-x86_64.cmake" \
		${KHY_VERSION_NAME:+"-DKHY_VERSION_NAME=$KHY_VERSION_NAME"} "${extra[@]}"
	cmake --build "$bld" -j "$jobs" "${only[@]}"
	built_one || true
	wine="$(command -v wine || command -v wine64 || true)"
	if [ -n "$wine" ] && [ "${RUN_TESTS:-1}" = "1" ]; then
		(cd "$bld/bin" && WINEDEBUG=-all "$wine" ./tests/khy_tests.exe --gtest_brief=1) || echo "warning: tests under Wine failed (see above)"
	fi
	cp -r "$bld/bin/." "$out/"
	;;
android)
	# The android-arm64 preset's settings (FEMFX on NEON through SIMDe,
	# third_party/simde), then the APK (docs/ANDROID.md).
	cmake -S "$src" -B "$bld" -G Ninja -DCMAKE_BUILD_TYPE=Release -DKHY_ENABLE_FEMFX=ON \
		-DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
		-DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-28 -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON \
		-DKHY_ENABLE_TESTS=OFF -DKHY_ENABLE_VALIDATION=OFF ${KHY_VERSION_NAME:+"-DKHY_VERSION_NAME=$KHY_VERSION_NAME"} "${extra[@]}"
	cmake --build "$bld" -j "$jobs" "${only[@]}"
	built_one || true
	# KHY_COOKED: cooked art for a PRIVATE with-art build (bake_with_art.sh --android).
	apk_args=() suffix=""
	if [ -n "${KHY_COOKED:-}" ]; then
		apk_args=(--cooked "$KHY_COOKED")
		suffix="-with-art"
	fi
	python3 "$src/build-setup/android/build_apk.py" --build "$bld" "${apk_args[@]}" --out "$out/khy-demos$suffix.apk"
	python3 "$src/build-setup/android/build_apk.py" --build "$bld" --benchmark "${apk_args[@]}" --out "$out/khy-benchmark$suffix.apk"
	;;
*)
	echo "unknown platform '$platform' (linux | windows | android)" >&2
	exit 2
	;;
esac
echo "done: $out"
