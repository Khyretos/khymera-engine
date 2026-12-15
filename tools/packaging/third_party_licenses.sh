#!/usr/bin/env bash
# Writes THIRD_PARTY_LICENSES.txt for a build: the licence text of every
# third-party component that ends up in a download or image
# (docs/DEPENDENCIES.md "What ships with a game").
#
#   tools/packaging/third_party_licenses.sh --platform linux|windows|android|macos|web \
#       [--deps build/_deps] > THIRD_PARTY_LICENSES.txt
#
# Used by tools/packaging/package.sh (release downloads) and
# build-setup/docker/server/Dockerfile (the dedicated-server image).
set -euo pipefail
# The same order on every PC (G841): sort and the globs below order by the locale (en_US puts ALS before AgX), the
# Python port (third_party_licenses.py) by byte. C orders by byte here too.
export LC_ALL=C

die() {
	echo "third_party_licenses.sh: error: $*" >&2
	exit 1
}

platform="" deps=""
while [ $# -gt 0 ]; do
	case "$1" in
	--platform)
		platform="$2"
		shift 2
		;;
	--deps)
		deps="$2"
		shift 2
		;;
	*) die "unknown argument '$1'" ;;
	esac
done
case "$platform" in linux | windows | android | macos | web) ;; *) die "--platform must be linux, windows, android, macos or web" ;; esac
[ -z "$deps" ] || [ -d "$deps" ] || die "--deps folder '$deps' does not exist"
repo="$(cd "$(dirname "$0")/../.." && pwd)"

banner() { # <component> <what>
	printf '\n\n==============================================================================\n%s (%s)\n==============================================================================\n\n' "$1" "$2"
}

add() { # <component> <folder>
	local lic f
	lic="$(find "$2" -maxdepth 1 -type f \( -iname 'LICENSE*' -o -iname 'LICENCE*' -o -iname 'COPYING*' \
		-o -iname 'COPYRIGHT*' -o -iname 'NOTICE*' -o -iname '*-LICENSE.txt' \) | sort)"
	if [ -z "$lic" ] && [ -f "$2/src/lua.h" ]; then
		# Lua ships its MIT licence as the last comment block of lua.h.
		banner "$1" "src/lua.h"
		sed -n '/^\* Copyright (C) 1994/,/^\*\*\*\*\*/p' "$2/src/lua.h" | grep . || die "no licence block found in $2/src/lua.h"
		return 0
	fi
	if [ -z "$lic" ] && [ -f "$2/sqlite3.h" ]; then
		# SQLite is public domain; its dedication heads sqlite3.h.
		banner "$1" "sqlite3.h, public domain"
		sed -n '2,/^\*\*\*\*\*/p' "$2/sqlite3.h" | grep -i "disclaims copyright" >/dev/null || die "no public-domain dedication found in $2/sqlite3.h"
		sed -n '2,/^\*\*\*\*\*/p' "$2/sqlite3.h" | sed '$d'
		return 0
	fi
	[ -n "$lic" ] || die "no licence file found for $1 in $2"
	# Licences a top-level file only points to: FreeType's FTL (its
	# LICENSE.TXT offers FTL or GPL) and the fmt copy bundled in spdlog.
	# Steam Audio's third-party notices (Intel IPP, FFTS, ...) sit
	# beside its licence.
	for f in "$2/docs/FTL.TXT" "$2/include/spdlog/fmt/bundled/fmt.license.rst" "$2/THIRDPARTY.md"; do
		if [ -f "$f" ]; then lic="$lic"$'\n'"$f"; fi
	done
	while IFS= read -r f; do
		banner "$1" "$(basename "$f")"
		cat "$f"
	done <<<"$lic"
}

echo "Third-party software in this build of Khymera Engine."
echo "Each component's licence text follows, as shipped by its authors."
echo "The full list, with what each licence asks of you: docs/DEPENDENCIES.md"
echo "(https://github.com/Khyretos/khymera-engine/blob/main/docs/DEPENDENCIES.md)."
if [ -n "$deps" ] && [ -d "$deps/freetype-src" ]; then
	# The FreeType Project License asks for this credit in the documentation.
	echo
	echo "Portions of this software are copyright (C) The FreeType Project"
	echo "(www.freetype.org). All rights reserved."
fi

# Code and assets kept in this repository.
# CC0 asks for no credit; given gladly, with where to get the library (docs/DEPENDENCIES.md).
banner "Universal Animation Library by Quaternius (mannequin and animations)" "CC0 1.0 Universal, public domain"
echo "https://quaternius.itch.io/universal-animation-library"
add "Universal Animation Library 2 by Quaternius (one clip), https://quaternius.itch.io/universal-animation-library-2" "$repo/assets/animations/starter"
add "AMD FEMFX" "$repo/third_party/FEMFX"
add "bc7enc" "$repo/third_party/bc7enc"
add "cgltf" "$repo/third_party/cgltf"
add "HarfBuzz" "$repo/third_party/harfbuzz"
add "HFSM2" "$repo/third_party/hfsm2"
add "luacheck" "$repo/third_party/luacheck"
add "RmlUi HarfBuzz font engine" "$repo/third_party/rmlui-harfbuzz"
# third_party/tracy is not listed: KHY_ENABLE_TRACY cannot be on in a shipping build (build-setup/cmake/tracy.cmake).
add "tinybvh" "$repo/third_party/tinybvh"
add "Noto fonts (assets/fonts)" "$repo/assets/fonts"
add "Xelu's Free Controller & Key Prompts (assets/prompts/xelu, CC0)" "$repo/assets/prompts/xelu"
for f in "$repo"/third_party/LICENSES/*.txt; do
	[ -f "$f" ] || continue
	banner "$(basename "$f" .txt)" "third_party/LICENSES/$(basename "$f")"
	cat "$f"
done

# Everything CMake fetched (FetchContent: build/_deps/<name>-src).
if [ -n "$deps" ]; then
	for src in "$deps"/*-src; do
		[ -d "$src" ] || continue
		comp="$(basename "$src" -src)"
		# Tests and build-time tools only, not shipped.
		case "$comp" in googletest | wayland_scanner_src | corrosion) continue ;; esac
		if [ "$comp" = rnnoise_model ]; then
			# RNNoise's trained weights (the download holds only models/ and src/
			# rnnoise_data*.c, no licence file). They come from the RNNoise
			# project under the same BSD licence, printed from rnnoise-src.
			[ -d "$deps/rnnoise-src" ] || die "rnnoise_model without rnnoise-src: its licence (RNNoise's COPYING) would be missing"
			continue
		fi
		if [ "$comp" = accesskit_c ]; then
			# MIT (we take MIT of its MIT/Apache choice) and the Chromium notice; its COPYING.LIB
			# covers only its Meson build files, which are not used.
			for f in "$src/LICENSE-MIT" "$src/LICENSE.chromium"; do
				banner "AccessKit" "$(basename "$f")"
				cat "$f"
			done
			# The Rust crates it links in, from where cargo left them.
			python3 "$repo/tools/packaging/rust_licenses.py" "$src/Cargo.lock" || die "Rust crate licences for AccessKit: see above"
			continue
		fi
		add "$comp" "$src"
	done
fi

# macOS and iOS packages carry MoltenVK (Vulkan on Metal) in the bundle
# (tools/packaging/macos_app.sh, docs/MACOS.md).
if [ "$platform" = macos ]; then
	moltenvk="$repo/tools/packaging/licenses/moltenvk.txt"
	[ -f "$moltenvk" ] || die "$moltenvk is missing (git pull?)"
	banner "MoltenVK" "Apache-2.0"
	cat "$moltenvk"
fi

# Windows builds link the MinGW-w64 runtime (CRT, winpthreads) statically
# into every .exe/.dll (build-setup/cmake/toolchains/mingw-w64-x86_64.cmake); its
# licences ask for their notices to travel with the binaries. libstdc++
# and libgcc are under the GCC Runtime Library Exception: no notice needed.
if [ "$platform" = windows ]; then
	# A copy of Debian's mingw-w64 copyright file (the notices of every
	# part of the runtime) lives in the repository, so packaging works on
	# any host (Arch has no such file) and not only inside the container.
	mingw="$repo/tools/packaging/licenses/mingw-w64-runtime.txt"
	[ -f "$mingw" ] || die "$mingw is missing (git pull?)"
	banner "MinGW-w64 runtime (CRT, winpthreads)" "Debian copyright file"
	cat "$mingw"
fi

# Web builds (tools/packaging/web_export.py, docs/WEB.md) carry Emscripten's
# runtime: its JavaScript glue, libc (musl), libc++ and compiler-rt are linked
# into the .js and .wasm. Their licence texts come from the SDK that built them.
if [ "$platform" = web ]; then
	root="${KHY_EMSCRIPTEN_ROOT:-}"
	[ -n "$root" ] && [ -d "$root" ] || die "--platform web needs KHY_EMSCRIPTEN_ROOT (the emscripten folder of the SDK, e.g. em-config EMSCRIPTEN_ROOT)"
	banner "Emscripten" "LICENSE (MIT / University of Illinois NCSA)"
	cat "$root/LICENSE"
	for f in "$root/system/lib/libc/musl/COPYRIGHT" "$root/system/lib/libcxx/LICENSE.TXT" "$root/system/lib/libcxxabi/LICENSE.TXT" "$root/system/lib/compiler-rt/LICENSE.TXT"; do
		[ -f "$f" ] || die "$f is missing from the Emscripten SDK"
		banner "Emscripten runtime: $(basename "$(dirname "$f")")" "$(basename "$f")"
		cat "$f"
	done
fi
