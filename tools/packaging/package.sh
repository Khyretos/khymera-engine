#!/usr/bin/env bash
# Packages a built bin/ folder into a downloadable archive (docs/RELEASES.md).
#
#   tools/packaging/package.sh --bin build/bin --platform linux|windows|macos \
#       --version v0.1.0-alpha --out dist [--deps build/_deps] [--strip <strip tool>] [--cooked DIR] \
#       [--arch x86_64|arm64] [--moltenvk /path/to/libMoltenVK.dylib]
#
# --arch: the CPU the build is for (x86_64 unless said; arm64 for Apple
# Silicon). macOS packages carry MoltenVK, so no Vulkan SDK is needed to
# play, and kke_demo as a double-clickable .app (tools/packaging/macos_app.sh).
#
# --cooked DIR: art cooked with kke_cook (docs/COOKED_ART.md) to add under
# runtime/assets/ (DIR/synty -> runtime/assets/synty, ...). Such a package is private: only
# the builds of the same bake (the same .kke-art.key and .kke-art.build) can read it.
#
# Output: <out>/kk-engine-<version>-<platform>-<arch>.{tar.gz|zip} plus a
# .sha256 next to it. The archive holds one folder laid out like the build's
# bin/ (docs/WHERE_IS_WHAT.md): editor/, games/, demos/, benchmark/, tools/,
# runtime/ (the shared shaders, fonts, manifests...), lib/ (Linux, macOS),
# the kke launcher (Linux, macOS), README.txt, LICENSE and
# THIRD_PARTY_LICENSES.txt.
#
# Paid art packs (Synty) are never shipped: the script refuses to package
# if anything that looks like one ended up in bin/ (see assets/README.md).
set -euo pipefail

die() {
	echo "package.sh: error: $*" >&2
	exit 1
}

bin="" platform="" version="" out="" deps="" strip_tool="" cooked="" arch="x86_64" moltenvk=""
while [ $# -gt 0 ]; do
	case "$1" in
	--bin)
		bin="$2"
		shift 2
		;;
	--platform)
		platform="$2"
		shift 2
		;;
	--version)
		version="$2"
		shift 2
		;;
	--out)
		out="$2"
		shift 2
		;;
	--deps)
		deps="$2"
		shift 2
		;;
	--strip)
		strip_tool="$2"
		shift 2
		;;
	--cooked)
		cooked="$2"
		shift 2
		;;
	--arch)
		arch="$2"
		shift 2
		;;
	--moltenvk)
		moltenvk="$2"
		shift 2
		;;
	*) die "unknown argument '$1'" ;;
	esac
done
[ -n "$bin" ] && [ -n "$platform" ] && [ -n "$version" ] && [ -n "$out" ] || die "--bin, --platform, --version and --out are required"
[ -d "$bin" ] || die "bin folder '$bin' does not exist"
[ -d "$bin/runtime/shaders" ] || die "'$bin' has no runtime/shaders/ folder: is it a build's bin/ folder?"
case "$platform" in
linux | macos) exe="" ;;
windows) exe=".exe" ;;
*) die "platform must be linux, windows or macos, got '$platform'" ;;
esac
[[ "$version" =~ ^[A-Za-z0-9._-]+$ ]] || die "version '$version' may only hold letters, digits, '.', '_' and '-'"
case "$arch" in x86_64 | arm64) ;; *) die "arch must be x86_64 or arm64, got '$arch'" ;; esac

repo="$(cd "$(dirname "$0")/../.." && pwd)"
name="kk-engine-$version-$platform-$arch"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
stage="$out/$name"
rm -rf "$stage"
mkdir -p "$stage"
# A failed run leaves no half-built folder behind.
trap 'rm -rf "$stage"' EXIT

# --- Copy bin/, minus what only a developer's build tree needs. ----------
# Unit tests (tests/), run logs, local saves, ImGui layout files and link
# by-products stay out.
# Symlinks are copied as links: a shared library's soname
# (libspdlog.so.1.14 -> libspdlog.so.1.14.1) is what the games ask for.
(cd "$bin" && find . \( -type f -o -type l \) \
	! -path "./tests/*" \
	! -name '*.log' ! -name 'imgui.ini' ! -path './runtime/save/*' \
	! -name '*.a' ! -name '*.lib' ! -name '*.exp' ! -name '*.ilk' ! -name '*.pdb' \
	! -name '*.dll.a' ! -name 'CTestTestfile.cmake' ! -name '*_tests.cmake' \
	-print0) | while IFS= read -r -d '' f; do
	mkdir -p "$stage/$(dirname "$f")"
	cp -P -p "$bin/$f" "$stage/$f"
done

# --- Refuse to ship paid art packs. ------------------------------------
# Synty packs arrive as FBX/Unity files under a synty/ or Polygon folder;
# none of that is built into bin/ by CMake, so anything found here came
# from a local asset folder and must not go out.
# The one FBX that ships is Quaternius' CC0 mannequin (in the repository,
# docs/DEPENDENCIES.md): characters without art are that, not blocks.
# Cooked art (--cooked) comes in now, so the check below sees it too: a
# cooked file starts with KKECOOK2 and is let through, anything else isn't.
if [ -n "$cooked" ]; then
	[ -d "$cooked" ] || die "--cooked folder '$cooked' does not exist"
	mkdir -p "$stage/runtime/assets"
	cp -r "$cooked/." "$stage/runtime/assets/"
	# The sound packs' credit lines (CC BY and the packs that ask for it,
	# docs/AUDIO.md "Licences and credits"): next to LICENSE.txt, where
	# players look.
	if [ -f "$stage/runtime/assets/sounds/SOUND_CREDITS.txt" ]; then
		mv "$stage/runtime/assets/sounds/SOUND_CREDITS.txt" "$stage/SOUND_CREDITS.txt"
	elif [ -d "$stage/runtime/assets/sounds" ]; then
		die "the cooked sound library has no SOUND_CREDITS.txt (kke_cook --sounds writes it)"
	fi
fi
# Paid or third-party art must not be in the package (tools/packaging/art_guard.sh
# says what is let through: cooked files, the CC0 animation set, kit tag files).
leak="$("$repo/tools/packaging/art_guard.sh" "$stage")" || [ -n "$leak" ] || die "the art check could not run on $stage"
[ -z "$leak" ] || die "refusing to package paid/third-party art found in $bin:
$leak"

# --- macOS: MoltenVK next to the demos (engine/src/VulkanLibrary.cpp finds
# it there), and kke_demo as an .app to double-click. ----------------------
if [ "$platform" = macos ]; then
	app_version="$(echo "$version" | sed -E 's/^v//; s/[^0-9.].*$//')"
	[ -n "$app_version" ] || app_version="0.0.0"
	"$repo/tools/packaging/macos_app.sh" --bin "$bin" --game kke_demo --out "$stage" --name "KK Engine Demo" \
		--id com.kreativekompas.kke-demo --version "$app_version" ${moltenvk:+--moltenvk "$moltenvk"}
	# The programs in games/, demos/ ... take it from lib/ (engine/src/VulkanLibrary.cpp).
	mkdir -p "$stage/lib"
	cp "$stage/KK Engine Demo.app/Contents/Frameworks/libMoltenVK.dylib" "$stage/lib/libMoltenVK.dylib"
fi

# --- Every demo must be there and executable. ---------------------------
# demos holds paths inside the package: games/kke_demo, demos/cloth_demo ...
demos=()
for d in games/kke_demo games/sandbox demos/physics_demo demos/melt_demo demos/jiggle_demo demos/sea_demo demos/imgui_demo \
	demos/rmlui_demo demos/audio_demo games/climb_race demos/flying_demo games/racing demos/procedural_demo \
	demos/cloth_demo demos/farm_demo games/pet_companion games/platoon games/duel games/goblin_horde games/cookbook; do
	if [ -f "$stage/$d$exe" ]; then demos+=("$d"); fi
done
[ -f "$stage/games/kke_demo$exe" ] || die "games/kke_demo$exe is missing from $bin"
[ -e "$stage/editor/kke_editor$exe" ] || die "editor/kke_editor$exe is missing from $bin"
# The benchmark has its own folder (benchmark/), next to the demos it runs.
[ -f "$stage/benchmark/kke_benchmark$exe" ] || die "benchmark/kke_benchmark$exe is missing from $bin (KKE_ENABLE_BENCHMARKS=OFF?)"
[ -f "$stage/benchmark/benchmark_suite.yaml" ] || die "benchmark/benchmark_suite.yaml is missing from $bin"
rm -rf "$stage/benchmark/results" # a local run's results never ship
rm -f "$stage/tools/kke_cook$exe" # the art cooker is a tool for whoever bakes, not for players

# --- Strip symbols (optional). -----------------------------------------
if [ -n "$strip_tool" ]; then
	command -v "$strip_tool" >/dev/null || die "strip tool '$strip_tool' not found"
	while IFS= read -r -d '' f; do
		"$strip_tool" --strip-unneeded "$f" || die "'$strip_tool' failed on $f"
	done < <(find "$stage"/editor "$stage"/games "$stage"/demos "$stage"/tools "$stage"/benchmark -maxdepth 1 -type f \( -name "*$exe" -o -name '*.dll' \) $([ -z "$exe" ] && echo "-perm -u+x") -print0)
fi

# --- Linux: every shared library the demos need must exist on the build
# machine (a "not found" here means a user's machine would fail too). ---
if [ "$platform" = linux ] && command -v ldd >/dev/null; then
	for d in "${demos[@]}" benchmark/kke_benchmark; do
		missing="$(ldd "$stage/$d" | grep 'not found' || true)"
		[ -z "$missing" ] || die "$d links against libraries that are not installed: $missing"
	done
fi

# --- Licences. ----------------------------------------------------------
cp "$repo/LICENSE" "$stage/LICENSE.txt"
"$repo/tools/packaging/third_party_licenses.sh" --platform "$platform" ${deps:+--deps "$deps"} \
	>"$stage/THIRD_PARTY_LICENSES.txt"

# --- The installer's payload (docs/INSTALL.md): games, demos, docs, skills, the assistant's
# config and the agent tools, in install/ next to the programs. The editor's installer screen
# copies the programs and this into the folder the person picks. -------------
python3 "$repo/tools/packaging/install_layout.py" --payload "$stage" "$stage/install" >/dev/null ||
	die "install_layout.py --payload failed"
if [ "$platform" = windows ]; then
	# Double-click to install (the editor opens on its installer screen). A setup .exe that
	# does the same is windows_setup.nsi, made below when NSIS is installed.
	printf '@echo off\r\nrem Installs Kreative Kompas (docs/INSTALL.md): the editor opens on its installer screen.\r\nset "KKE_INSTALLER=1"\r\nstart "" "%%~dp0editor\\kke_editor.exe"\r\n' \
		>"$stage/Install Kreative Kompas.cmd"
fi

# --- README. -------------------------------------------------------------
{
	echo "Kreative Kompas Engine $version ($platform, $arch)"
	echo "https://github.com/Khyretos/kk-engine"
	echo
	echo "In this folder:"
	echo "  editor/     the editor (kke_editor$exe: the showcase with the editor open)"
	echo "  games/      the games (kke_demo$exe is the main one, the walkable showcase)"
	echo "  demos/      one demo per engine feature"
	echo "  benchmark/  plays every demo by itself and writes a report (below)"
	echo "  tools/      helper programs (the server, asset checks)"
	echo "  runtime/    the files every program shares; leave it next to the others"
	echo
	echo "Demos:"
	for d in "${demos[@]}"; do echo "  $d$exe"; done
	echo
	if [ "$platform" = windows ]; then
		echo "Double-click a program to start it (games\\kke_demo.exe is the main one)."
		echo "Windows SmartScreen may warn that the app is unrecognised: it is"
		echo "not code-signed yet. Choose 'More info' then 'Run anyway'."
	elif [ "$platform" = macos ]; then
		if [ "$arch" = arm64 ]; then echo "Built for Apple Silicon Macs (M1 or newer), macOS 11 or newer."; else echo "Built for Intel Macs (x86_64), macOS 11 or newer."; fi
		echo "Double-click 'KK Engine Demo' to start the main demo, or run any demo"
		echo "from Terminal in this folder (./kke editor, ./kke game kke_demo, ./kke list)."
		echo "Vulkan comes with it (MoltenVK, lib/libMoltenVK.dylib): nothing else to"
		echo "install. The demos are not signed by a"
		echo "registered Apple developer: the first time, right-click the app and choose"
		echo "Open, or run 'xattr -dr com.apple.quarantine .' in this folder once."
	else
		echo "Run a program from a terminal in this folder (./kke editor,"
		echo "./kke game kke_demo, ./kke demo cloth, ./kke list) or double-click it in"
		echo "your file manager. ./kke install-icon puts the Kreative Kompas icon on the"
		echo "taskbar and in the menu. Built on Ubuntu 24.04: needs glibc 2.39 or newer"
		echo "(Ubuntu 24.04+, Debian 13+, Fedora 40+) and FreeType, X11 or Wayland."
	fi
	echo
	if [ "$platform" = macos ]; then
		echo "Requirements: macOS 11 or newer; Apple Silicon or a recent discrete GPU"
		echo "for the bigger demos."
	else
		echo "Requirements: a 64-bit CPU with AVX2 (Intel Haswell / AMD Zen or newer)"
		echo "and a GPU driver with Vulkan 1.3 (any current NVIDIA, AMD or Intel driver)."
	fi
	echo
	if [ -n "$cooked" ]; then
		echo "This is a PRIVATE build with the demos' art baked in. Please don't"
		echo "share it further or upload it anywhere."
	else
		echo "The sandbox demo, built on paid art packs, shows an 'assets not"
		echo "found' screen: those packs are not redistributable. Point KKE_ASSETS_DIR"
		echo "at your own copy of the packs to use them (docs/SCENES.md)."
	fi
	echo
	echo "BENCHMARK: how well does it run on this computer?"
	echo "  1. Close other programs (and plug a laptop in)."
	if [ "$platform" = windows ]; then
		echo "  2. Open the benchmark folder and double-click kke_benchmark.exe."
		echo "     A black window shows the progress."
	else
		echo "  2. Run ./benchmark/kke_benchmark from a terminal in this folder."
	fi
	echo "  3. The demos open one after another and play by themselves, about"
	echo "     10 minutes in all (kke_benchmark --quick: about 4). Don't touch"
	echo "     the mouse or keyboard meanwhile."
	echo "  4. At the end benchmark/results opens. Send the files"
	echo "     kke-benchmark-<date>_<time>.json and kke-benchmark-<date>_<time>-shots.zip"
	echo "     from it back (the .txt next to them is the same result for you to"
	echo "     read). They hold your CPU, GPU, driver, OS, RAM and computer name,"
	echo "     and pictures of the demos' own windows, nothing else about you."
	echo
	echo "Licence: MIT (LICENSE.txt). Bundled libraries: THIRD_PARTY_LICENSES.txt."
	[ ! -f "$stage/SOUND_CREDITS.txt" ] || echo "Sound effects: SOUND_CREDITS.txt."
} >"$stage/README.txt"
[ "$platform" = windows ] && sed -i 's/$/\r/' "$stage/README.txt" "$stage/LICENSE.txt" "$stage/THIRD_PARTY_LICENSES.txt"
[ "$platform" = windows ] && [ -f "$stage/SOUND_CREDITS.txt" ] && sed -i 's/$/\r/' "$stage/SOUND_CREDITS.txt"

# --- Archive + checksum. ------------------------------------------------
cd "$out"
if [ "$platform" = windows ]; then
	archive="$name.zip"
	rm -f "$archive"
	command -v zip >/dev/null || die "zip is not installed"
	zip -qr9 "$archive" "$name"
	# The setup .exe (tools/packaging/windows_setup.nsi): one file to double-click.
	if command -v makensis >/dev/null; then
		makensis -V2 -DREPO="$repo" -DSTAGE="$stage" -DOUT="$out/kreative-kompas-$version-setup.exe" -DVERSION="$version" \
			"$repo/tools/packaging/windows_setup.nsi" || die "makensis failed"
	else
		echo "package.sh: NSIS (makensis) is not installed: no setup .exe, the zip's 'Install Kreative Kompas.cmd' installs" >&2
	fi
else
	archive="$name.tar.gz"
	tar -czf "$archive" "$name"
fi
# macOS has shasum, not GNU sha256sum; both print the same line.
if command -v sha256sum >/dev/null; then sha256sum "$archive"; else shasum -a 256 "$archive"; fi >"$archive.sha256"
rm -rf "$stage"
echo "packaged $out/$archive ($(du -h "$archive" | cut -f1)): ${demos[*]}"
