#!/usr/bin/env bash
# Packages a built bin/ folder into a downloadable archive (docs/RELEASES.md).
#
#   tools/packaging/package.sh --bin build/bin --platform linux|windows|macos \
#       --version v0.1.0-alpha --out dist [--deps build/_deps] [--strip <strip tool> | --no-strip] [--cooked DIR] \
#       [--arch x86_64|arm64] [--moltenvk /path/to/libMoltenVK.dylib] [--editor-only | --split] [--no-python]
#
# Stripping (G1025): Linux and Windows programs are stripped unless --no-strip says otherwise (the Windows 0.1.0 dry
# run, N31 on 40992f280, was packed without --strip: 52 programs of ~150 MB, ~52 MB of each debug info, 8.46 GB in
# all). --strip names the tool; without it the platform's own is looked for (x86_64-w64-mingw32-strip or strip). The
# debug info is not thrown away: when objcopy is there, each program's goes to <program>.debug in
# <out>/khymera-engine-<version>-<platform>-<arch>-symbols.{zip|tar.gz}, laid out like the package, and the program
# keeps a link to it (.gnu_debuglink): unpack it over the package and gdb finds the names and lines again.
# macOS packages are stripped only when --strip is given.
#
# --split (G1025): two downloads instead of one. The main one holds the editor, the games (the starter game and the
# example games), the helper tools a game maker uses, runtime/, Python and the installer's payload; ...-extras holds
# the feature demos, the benchmark and the engine developers' own tools, with their data, laid out in the same folder:
# unpack it into the main download's folder.
#
# Python: every Linux and Windows download carries its own Python (tools/packaging/python_runtime.py: pinned by SHA-256,
# from the build cache, fetched into it the first time), so export, the AI assistant and ./khy need nothing installed
# on the user's PC (Kees: embedded Python, nothing to install). --no-python leaves it out (a quick local test package);
# --python is still accepted and changes nothing. macOS packages have none.
#
# --editor-only: the editor's download without the example games, demos and the benchmark (each game and demo is a
# download of its own: tools/packaging/export_game.py --game all). It keeps the editor, the starter kits' program
# (games/starter_game), the tools, runtime/ and the installer's payload with the starter template.
#
# --arch: the CPU the build is for (x86_64 unless said; arm64 for Apple
# Silicon). macOS packages carry MoltenVK, so no Vulkan SDK is needed to
# play, and khy_demo as a double-clickable .app (tools/packaging/macos_app.sh).
#
# --cooked DIR: art cooked with khy_cook (docs/COOKED_ART.md) to add under
# runtime/assets/ (DIR/synty -> runtime/assets/synty, ...). Such a package is private: only
# the builds of the same bake (the same .khy-art.key and .khy-art.build) can read it.
#
# --private: an internal build for ourselves that is not made with --cooked (the desktop package BUILD plays from): the
# art guard lets the games' impostor cards through, as it does for --cooked (tools/packaging/art_guard.sh). Without
# --private or --cooked a package refuses them: a public package never carries pictures of the packs' models.
#
# Output: <out>/khymera-engine-<version>-<platform>-<arch>.{tar.gz|zip} plus a
# .sha256 next to it. The archive holds one folder laid out like the build's
# bin/ (docs/WHERE_IS_WHAT.md): editor/, games/, demos/, benchmark/, tools/,
# runtime/ (the shared shaders, fonts, manifests...), lib/ (Linux, macOS),
# the khy launcher (Linux, macOS), README.txt, LICENSE and
# THIRD_PARTY_LICENSES.txt.
#
# Paid art packs (Synty) are never shipped: the script refuses to package
# if anything that looks like one ended up in bin/ (see assets/README.md).
set -euo pipefail

die() {
	echo "package.sh: error: $*" >&2
	exit 1
}

private="" bin="" platform="" version="" out="" deps="" strip_tool="" no_strip="" cooked="" arch="x86_64" moltenvk="" editor_only="" split="" python=1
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
	--no-strip)
		no_strip=1
		shift
		;;
	--split)
		split=1
		shift
		;;
	--cooked)
		cooked="$2"
		shift 2
		;;
	--private)
		private=1
		shift
		;;
	--arch)
		arch="$2"
		shift 2
		;;
	--moltenvk)
		moltenvk="$2"
		shift 2
		;;
	--python)
		python=1
		shift
		;;
	--no-python)
		python=""
		shift
		;;
	--editor-only)
		editor_only=1
		shift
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

[ "$platform" != macos ] || python="" # the macOS app carries no Python
[ -z "$editor_only" ] || [ "$platform" != macos ] || die "--editor-only is for Linux and Windows (the macOS app opens khy_demo)"
[ -z "$split" ] || [ -z "$editor_only" ] || die "--split and --editor-only are two ways to cut the download: pick one"
[ -z "$split" ] || [ "$platform" != macos ] || die "--split is for Linux and Windows (the macOS download is one app)"
[ -z "$no_strip" ] || [ -z "$strip_tool" ] || die "--strip and --no-strip say opposite things: pick one"
# The strip tool (G1025): the platform's own when --strip names none. A Windows package is made on Linux (the MinGW
# cross build) or in MSYS2, where plain strip is MinGW's.
if [ -z "$strip_tool" ] && [ -z "$no_strip" ] && [ "$platform" != macos ]; then
	candidates=(strip)
	[ "$platform" != windows ] || candidates=(x86_64-w64-mingw32-strip strip)
	for t in "${candidates[@]}"; do
		if command -v "$t" >/dev/null; then
			strip_tool="$t"
			break
		fi
	done
	[ -n "$strip_tool" ] || die "no strip tool found (${candidates[*]}): install binutils, or pass --no-strip for a local test package"
fi
repo="$(cd "$(dirname "$0")/../.." && pwd)"
name="khymera-engine-$version-$platform-$arch"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
stage="$out/$name"
# The debug info (stripping) and the extras (--split) are staged beside the package, each in a folder named like it,
# so their archives unpack into the same folder as the main one.
symbols_stage="$out/.symbols-$name"
extras_stage="$out/.extras-$name"
rm -rf "$stage" "$symbols_stage" "$extras_stage"
mkdir -p "$stage"
# A failed run leaves no half-built folder behind.
trap 'rm -rf "$stage" "$symbols_stage" "$extras_stage"' EXIT

# --- Copy bin/, minus what only a developer's build tree needs. ----------
# Unit tests (tests/), run logs, local saves, benchmark results (they name the
# PC), ghosts and renders a run wrote, ImGui layout files and link by-products
# stay out.
# Symlinks are copied as links: a shared library's soname
# (libspdlog.so.1.14 -> libspdlog.so.1.14.1) is what the games ask for.
(cd "$bin" && find . \( -type f -o -type l \) \
	! -path "./tests/*" \
	! -name '*.log' ! -name 'imgui.ini' ! -name '.source-dir' ! -path './runtime/save/*' \
	! -path './runtime/benchmark/*' ! -path './runtime/renders/*' ! -path './runtime/climb_race_ghosts/*' \
	! -name '*.a' ! -name '*.lib' ! -name '*.exp' ! -name '*.ilk' ! -name '*.pdb' \
	! -name '*.dll.a' ! -name 'CTestTestfile.cmake' ! -name '*_tests.cmake' \
	-print0) | while IFS= read -r -d '' f; do
	mkdir -p "$stage/$(dirname "$f")"
	cp -P -p "$bin/$f" "$stage/$f"
done

# A program in games/ or demos/ that no target of this build makes (bin/.programs-made, G655) is a copy made by hand
# or left by an old configure: N31 shipped games/starter_game179.exe, 138 MB that nothing starts (G1025).
if [ -f "$bin/.programs-made" ]; then
	for p in "$stage"/games/* "$stage"/demos/*; do
		[ -f "$p" ] || continue
		base="$(basename "$p")"
		case "$base" in *.dll | *.so | *.so.* | *.dylib | *.json | *.yaml | *.txt) continue ;; esac
		[ -z "$exe" ] || [ "${base%"$exe"}" != "$base" ] || continue # Windows: only .exe files are programs
		[ -n "$exe" ] || [ -x "$p" ] || continue
		kind="$(basename "$(dirname "$p")")"
		if ! grep -qx "$kind/${base%"$exe"}" "$bin/.programs-made"; then
			echo "package.sh: leaving out $kind/$base: no target of this build makes it (bin/.programs-made)" >&2
			rm -f "$p"
		fi
	done
fi
rm -f "$stage/.programs-made" # the build's own list, not something a player needs

# A build's runtime/ fills up while its programs run here (screenshots, saves, settings): only what the allow-list
# names goes on (tools/packaging/runtime_layout.py).
python3 "$repo/tools/packaging/runtime_layout.py" trim "$stage" || die "could not trim $stage/runtime"

# The helper programs a game maker uses (the editor, ./khy and the agent tools call them): they stay in the editor's
# download and in --split's main one. The engine developers' own test, benchmark and hosting tools (the dedicated
# server among them) are in the full download (--split: the extras).
maker_tool() {
	case "$1" in
	khy_assets | khy_bakedata | khy_check | khy_dep | khy_gen | khy_imgdiff | khy_impostor | khy_kit | khy_model_info | khy_registry | khy_seal | khy_texcook) return 0 ;;
	*) return 1 ;;
	esac
}

# --- Editor only: the example games and demos are downloads of their own. --
# Kept: games/starter_game (every starter kit's program) and the data of the
# programs that stay (khy_demo's is the editor's).
if [ -n "$editor_only" ]; then
	left=()
	for p in "$stage"/games/*"$exe" "$stage"/demos/*"$exe"; do
		[ -f "$p" ] || continue
		base="$(basename "$p")"
		base="${base%"$exe"}"
		case "$base" in *.* | starter_game) continue ;; esac # libraries beside the programs stay
		rm -f "$p"
		left+=("$base")
	done
	rm -rf "$stage/demos" "$stage/benchmark"
	# Helper programs: only the game maker's (maker_tool).
	for p in "$stage"/tools/khy_*"$exe"; do
		[ -f "$p" ] || continue
		base="$(basename "$p")"
		maker_tool "${base%"$exe"}" || rm -f "$p"
	done
	for base in ${left[@]+"${left[@]}"}; do
		[ "$base" = khy_demo ] || rm -rf "$stage/runtime/games/$base" "$stage/runtime/marketplace/$base"
	done
fi

# --- Refuse to ship paid art packs. ------------------------------------
# Synty packs arrive as FBX/Unity files under a synty/ or Polygon folder;
# none of that is built into bin/ by CMake, so anything found here came
# from a local asset folder and must not go out.
# The one FBX that ships is Quaternius' CC0 mannequin (in the repository,
# docs/DEPENDENCIES.md): characters without art are that, not blocks.
# Cooked art (--cooked) comes in now, so the check below sees it too: a
# cooked file starts with KHYCOOK2 and is let through, anything else isn't.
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
		die "the cooked sound library has no SOUND_CREDITS.txt (khy_cook --sounds writes it)"
	fi
fi
# --- macOS: MoltenVK next to the demos (engine/src/VulkanLibrary.cpp finds
# it there), and khy_demo as an .app to double-click. ----------------------
if [ "$platform" = macos ]; then
	app_version="$(echo "$version" | sed -E 's/^v//; s/[^0-9.].*$//')"
	[ -n "$app_version" ] || app_version="0.0.0"
	"$repo/tools/packaging/macos_app.sh" --bin "$bin" --game khy_demo --out "$stage" --name "Khymera Engine Demo" \
		--id com.kreativekompas.khy-demo --version "$app_version" ${moltenvk:+--moltenvk "$moltenvk"}
	# The programs in games/, demos/ ... take it from lib/ (engine/src/VulkanLibrary.cpp).
	mkdir -p "$stage/lib"
	cp "$stage/Khymera Engine Demo.app/Contents/Frameworks/libMoltenVK.dylib" "$stage/lib/libMoltenVK.dylib"
fi

# --- Every demo must be there and executable. ---------------------------
# demos holds paths inside the package: games/khy_demo, demos/cloth_demo ...
demos=()
for d in games/khy_demo games/sandbox tools/khy_physics_bench demos/melt_demo demos/jiggle_demo demos/sea_demo \
	demos/audio_demo games/climb_race demos/flying_demo games/racing demos/procedural_demo \
	demos/cloth_demo demos/farm_demo games/pet_companion games/platoon games/duel games/goblin_horde games/cookbook; do
	if [ -f "$stage/$d$exe" ]; then demos+=("$d"); fi
done
if [ -n "$editor_only" ]; then
	[ -f "$stage/games/starter_game$exe" ] || die "games/starter_game$exe is missing from $bin"
	demos=(games/starter_game)
else
	[ -f "$stage/games/khy_demo$exe" ] || die "games/khy_demo$exe is missing from $bin"
fi
[ -e "$stage/editor/khy_editor$exe" ] || die "editor/khy_editor$exe is missing from $bin"
# The benchmark has its own folder (benchmark/), next to the demos it runs.
if [ -z "$editor_only" ]; then
	[ -f "$stage/benchmark/khy_benchmark$exe" ] || die "benchmark/khy_benchmark$exe is missing from $bin (KHY_ENABLE_BENCHMARKS=OFF?)"
	[ -f "$stage/benchmark/benchmark_suite.yaml" ] || die "benchmark/benchmark_suite.yaml is missing from $bin"
fi
rm -rf "$stage/benchmark/results" # a local run's results never ship
rm -f "$stage/tools/khy_cook$exe" # the art cooker is a tool for whoever bakes, not for players

# --- Strip symbols (the default on Linux and Windows, G1025), keeping the debug info apart. ---
symbols_made=""
if [ -n "$strip_tool" ]; then
	command -v "$strip_tool" >/dev/null || die "strip tool '$strip_tool' not found"
	# objcopy from the same binutils as the strip tool (x86_64-w64-mingw32-strip -> x86_64-w64-mingw32-objcopy).
	objcopy_tool="${strip_tool%strip}objcopy"
	if [ "$platform" = macos ] || ! command -v "$objcopy_tool" >/dev/null; then
		[ "$platform" = macos ] || echo "package.sh: $objcopy_tool not found: the programs are stripped without a symbols download" >&2
		objcopy_tool=""
	fi
	folders=("$stage"/editor "$stage"/games "$stage"/tools)
	[ -n "$editor_only" ] || folders+=("$stage"/demos "$stage"/benchmark)
	while IFS= read -r -d '' f; do
		rel="${f#"$stage"/}"
		debug=""
		if [ -n "$objcopy_tool" ]; then
			debug="$symbols_stage/$name/$rel.debug"
			mkdir -p "$(dirname "$debug")"
			"$objcopy_tool" --only-keep-debug "$f" "$debug" || die "'$objcopy_tool --only-keep-debug' failed on $f"
		fi
		before="$(wc -c <"$f")"
		"$strip_tool" --strip-unneeded "$f" || die "'$strip_tool' failed on $f"
		[ -n "$debug" ] || continue
		# A file that had (almost) no debug info to lose gets no symbols file and no link.
		if [ $((before - $(wc -c <"$f"))) -lt 1048576 ]; then
			rm -f "$debug"
			continue
		fi
		"$objcopy_tool" "--add-gnu-debuglink=$debug" "$f" || die "'$objcopy_tool --add-gnu-debuglink' failed on $f"
		symbols_made=1
	done < <(find "${folders[@]}" -maxdepth 1 -type f \( -name "*$exe" -o -name '*.dll' \) $([ -z "$exe" ] && echo "-perm -u+x") -print0)
fi

# --- Linux: every shared library the demos need must exist on the build
# machine (a "not found" here means a user's machine would fail too). ---
if [ "$platform" = linux ] && command -v ldd >/dev/null; then
	programs=("${demos[@]}")
	[ -n "$editor_only" ] || programs+=(benchmark/khy_benchmark)
	for d in "${programs[@]}"; do
		missing="$(ldd "$stage/$d" | grep 'not found' || true)"
		[ -z "$missing" ] || die "$d links against libraries that are not installed: $missing"
	done
fi

# --- The download's own Python (the default; --no-python leaves it out). -
if [ -n "$python" ]; then
	# Into the build cache first when it is not there yet (a fresh CI worker); a no-op when it is. SHA-256 checked.
	python3 "$repo/tools/packaging/python_runtime.py" fetch "$platform" >/dev/null || die "the carried Python could not be fetched"
	python3 "$repo/tools/packaging/python_runtime.py" unpack "$platform" "$stage" || die "the carried Python could not be added"
fi

# --- Licences. ----------------------------------------------------------
cp "$repo/LICENSE" "$stage/LICENSE.txt"
cp "$repo/TRADEMARKS.md" "$stage/TRADEMARKS.md" # the brand is not part of the licence
"$repo/tools/packaging/third_party_licenses.sh" --platform "$platform" ${deps:+--deps "$deps"} \
	>"$stage/THIRD_PARTY_LICENSES.txt"
if [ -n "$python" ]; then
	licence="$(find "$stage/python" -maxdepth 3 -name LICENSE.txt | head -1)"
	[ -n "$licence" ] || die "the carried Python came without its licence"
	{
		printf '\n==== Python (python/), Python Software Foundation License ====\n\n'
		cat "$licence"
		printf '\n'
		cat "$repo/tools/packaging/python_licences/bundled-libraries.txt"
	} >>"$stage/THIRD_PARTY_LICENSES.txt"
fi

# --- The installer's payload (docs/INSTALL.md): games, demos, docs, skills, the assistant's
# config and the agent tools, in install/ next to the programs. The editor's installer screen
# copies the programs and this into the folder the person picks. -------------
python3 "$repo/tools/packaging/install_layout.py" --payload ${editor_only:+--editor-only} "$stage" "$stage/install" >/dev/null ||
	die "install_layout.py --payload failed"
# The payload copies the demos as they are here: their own .khy/ notes (history, assistant) stay out of it.
python3 "$repo/tools/packaging/runtime_layout.py" trim "$stage/install" || die "could not trim $stage/install"
if [ "$platform" = windows ]; then
	# Double-click to install (the editor opens on its installer screen). A setup .exe that
	# does the same is windows_setup.nsi, made below when NSIS is installed.
	printf '@echo off\r\nrem Installs Khymera Engine (docs/INSTALL.md): the editor opens on its installer screen.\r\nset "KHY_INSTALLER=1"\r\nstart "" "%%~dp0editor\\khy_editor.exe"\r\n' \
		>"$stage/Install Khymera Engine.cmd"
fi

# Pictures of paid packs' models (tools/packaging/private_only.txt, G1025): only private builds carry them.
if [ -z "$cooked" ] && [ -z "$private" ]; then
	while IFS= read -r pattern; do
		case "$pattern" in "" | "#"*) continue ;; esac
		for f in "$stage"/$pattern; do
			[ -e "$f" ] || continue
			rm -f "$f"
			echo "package.sh: leaving out ${f#"$stage"/}: a private build's file (tools/packaging/private_only.txt)" >&2
		done
	done <"$repo/tools/packaging/private_only.txt"
	# The animation packs a public package comes without on purpose (khy/AssetWarnings.h): a log line, no red banner over the game.
	if [ -d "$stage/runtime/assets/animations" ]; then
		printf '%s\n' "# Packs this download comes without on purpose (README.txt), by their id in the engine" ual1 ual2 >"$stage/runtime/assets/animations/LEFT_OUT.txt"
	fi
fi

# Paid or third-party art must not be in the package (checked last, on everything
# that goes in, install/ included) (tools/packaging/art_guard.sh
# says what is let through: cooked files, the CC0 animation set, kit tag files).
guard_mode=""
if [ -n "$cooked" ] || [ -n "$private" ]; then guard_mode=private; fi
leak="$("$repo/tools/packaging/art_guard.sh" "$stage" $guard_mode)" || [ -n "$leak" ] || die "the art check could not run on $stage"
[ -z "$leak" ] || die "refusing to package paid/third-party art found in $bin:
$leak"
python3 "$repo/tools/packaging/runtime_layout.py" check "$stage" ||
	die "the package holds files that are not the engine's (the lines above)"

# The editor's own download must hold what a first hour needs: the starter game, its own Python, the kits and
# template, the mannequin, and every manual page the editor or a lesson names.
if [ -n "$editor_only" ]; then
	python3 "$repo/tools/packaging/check_editor_package.py" "$stage" $([ -n "$python" ] || echo --no-python) ||
		die "the editor download is not complete (the lines above say what is missing)"
fi

# --- Split (G1025): the demos, the benchmark and the developers' tools as a download of their own. ---
# They move, with their data (runtime/games/<demo>, runtime/marketplace/<demo>) and the demos' projects in the
# installer's payload (install/demos), to the extras folder, laid out as here. The DLLs stay: tools/ and the main
# download's other folders keep theirs, and demos/ and benchmark/ take their own along.
extras_programs=()
if [ -n "$split" ]; then
	extras="$extras_stage/$name"
	mkdir -p "$extras"
	move_out() { # $1: a path inside the package
		[ -e "$stage/$1" ] || return 0
		mkdir -p "$(dirname "$extras/$1")"
		mv "$stage/$1" "$extras/$1"
	}
	for p in "$stage"/demos/*"$exe" "$stage"/benchmark/*"$exe"; do
		[ -f "$p" ] || continue
		base="$(basename "$p")"
		base="${base%"$exe"}"
		case "$base" in *.*) continue ;; esac # libraries beside the programs
		[ -n "$exe" ] || [ -x "$p" ] || continue
		extras_programs+=("$(basename "$(dirname "$p")")/$base")
		move_out "runtime/games/$base"
		move_out "runtime/marketplace/$base"
	done
	move_out demos
	move_out benchmark
	move_out install/demos
	for p in "$stage"/tools/khy_*"$exe"; do
		[ -f "$p" ] || continue
		base="$(basename "$p")"
		maker_tool "${base%"$exe"}" && continue
		extras_programs+=("tools/${base%"$exe"}")
		move_out "tools/$base"
		move_out "runtime/games/${base%"$exe"}" # khy_physics_bench's scenes ...
	done
	[ ${#extras_programs[@]} -gt 0 ] || die "--split: the build has no demos, benchmark or developer tools to put in the extras"
	# The licences go with it too: it is a download of its own.
	cp "$stage/LICENSE.txt" "$stage/TRADEMARKS.md" "$stage/THIRD_PARTY_LICENSES.txt" "$extras/"
fi

# --- README. -------------------------------------------------------------
{
	echo "Khymera Engine $version ($platform, $arch): fuse your ideas"
	echo "A product of Kreative Kompas."
	echo "https://github.com/Khyretos/khymera-engine"
	echo
	echo "In this folder:"
	echo "  editor/     the editor (khy_editor$exe: the showcase with the editor open)"
	if [ -n "$editor_only" ]; then
		echo "  games/      starter_game$exe, which runs the games you make from the starter kits"
		echo "              (the example games and demos are separate downloads)"
	elif [ -n "$split" ]; then
		echo "  games/      the games (khy_demo$exe is the main one, the walkable showcase), and"
		echo "              starter_game$exe, which runs the games you make from the starter kits"
		echo "  The feature demos, the benchmark and the engine developers' tools are a download of"
		echo "  their own: $name-extras ($([ "$platform" = windows ] && echo .zip || echo .tar.gz)). Unpack it into this folder."
	else
		echo "  games/      the games (khy_demo$exe is the main one, the walkable showcase)"
		echo "  demos/      one demo per engine feature"
		echo "  benchmark/  plays every demo by itself and writes a report (below)"
	fi
	if [ -n "$split" ]; then
		echo "  tools/      the helper programs a game maker uses (asset checks, kits, ...)"
	else
		echo "  tools/      helper programs (the server, asset checks)"
	fi
	echo "  runtime/    the files every program shares; leave it next to the others"
	[ -z "$python" ] || echo "  python/     the Python that export and the AI assistant run on (nothing to install)"
	echo
	if [ -z "$editor_only" ]; then
		echo "Demos:"
		for d in "${demos[@]}"; do
			if [ -f "$stage/$d$exe" ]; then echo "  $d$exe"; else echo "  $d$exe (extras)"; fi
		done
		echo
	fi
	if [ -n "$editor_only" ]; then
		if [ "$platform" = windows ]; then
			echo "Double-click editor\\khy_editor.exe to start the editor. Windows SmartScreen may"
			echo "warn that it is unrecognised (not code-signed yet): 'More info', then 'Run anyway'."
		else
			echo "Start the editor: ./khy editor, or double-click editor/khy_editor."
			echo "./khy install-icon puts the Khymera icon on the taskbar and in the menu."
			echo "Built on Ubuntu 24.04: needs glibc 2.39 or newer (Ubuntu 24.04+, Debian 13+,"
			echo "Fedora 40+) and FreeType, X11 or Wayland."
		fi
	elif [ "$platform" = windows ]; then
		echo "Double-click a program to start it (games\\khy_demo.exe is the main one)."
		echo "Windows SmartScreen may warn that the app is unrecognised: it is"
		echo "not code-signed yet. Choose 'More info' then 'Run anyway'."
	elif [ "$platform" = macos ]; then
		if [ "$arch" = arm64 ]; then echo "Built for Apple Silicon Macs (M1 or newer), macOS 11 or newer."; else echo "Built for Intel Macs (x86_64), macOS 11 or newer."; fi
		echo "Double-click 'Khymera Engine Demo' to start the main demo, or run any demo"
		echo "from Terminal in this folder (./khy editor, ./khy game khy_demo, ./khy list)."
		echo "Vulkan comes with it (MoltenVK, lib/libMoltenVK.dylib): nothing else to"
		echo "install. The demos are not signed by a"
		echo "registered Apple developer: the first time, right-click the app and choose"
		echo "Open, or run 'xattr -dr com.apple.quarantine .' in this folder once."
	else
		echo "Run a program from a terminal in this folder (./khy editor,"
		echo "./khy game khy_demo, ./khy demo cloth, ./khy list) or double-click it in"
		echo "your file manager. ./khy install-icon puts the Khymera icon on the"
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
	elif [ -z "$editor_only" ]; then
		echo "Sandbox starts empty: it is built on paid art packs, which we may not pass"
		echo "on. Point KHY_ASSETS_DIR at your own copy of the packs to use them"
		echo "(docs/SCENES.md)."
		echo "Some moves in Duel, Goblin Horde, Tennis and the character demos use simpler"
		echo "clips: this download comes without the full Universal Animation Library 2."
		echo "It is free (CC0, quaternius.itch.io/universal-animation-library-2): put its"
		echo "UAL2.fbx in runtime/assets/animations to get them."
	fi
	if [ -n "$split" ]; then
		echo
		echo "The extras download (the demos and the benchmark) must be unpacked into this"
		echo "folder: on its own, a demo from it stops at once."
	fi
	echo
	if [ -z "$editor_only" ]; then
		echo "BENCHMARK: how well does it run on this computer?"
		[ -z "$split" ] || echo "  (benchmark/ comes with the extras download: unpack it into this folder first.)"
		echo "  1. Close other programs (and plug a laptop in)."
		if [ "$platform" = windows ]; then
			echo "  2. Open the benchmark folder and double-click khy_benchmark.exe."
			echo "     A black window shows the progress."
		else
			echo "  2. Run ./benchmark/khy_benchmark from a terminal in this folder."
		fi
		echo "  3. The demos open one after another and play by themselves, about"
		echo "     10 minutes in all (khy_benchmark --quick: about 4). Don't touch"
		echo "     the mouse or keyboard meanwhile."
		echo "  4. At the end benchmark/results opens. Send the files"
		echo "     khy-benchmark-<date>_<time>.json and khy-benchmark-<date>_<time>-shots.zip"
		echo "     from it back (the .txt next to them is the same result for you to"
		echo "     read). They hold your CPU, GPU, driver, OS, RAM and computer name,"
		echo "     and pictures of the demos' own windows, nothing else about you."
		echo
	fi
	echo "Licence: MIT (LICENSE.txt). Bundled libraries: THIRD_PARTY_LICENSES.txt."
	[ ! -f "$stage/SOUND_CREDITS.txt" ] || echo "Sound effects: SOUND_CREDITS.txt."
} >"$stage/README.txt"
[ "$platform" = windows ] && sed -i 's/$/\r/' "$stage/README.txt" "$stage/LICENSE.txt" "$stage/THIRD_PARTY_LICENSES.txt"
[ "$platform" = windows ] && [ -f "$stage/SOUND_CREDITS.txt" ] && sed -i 's/$/\r/' "$stage/SOUND_CREDITS.txt"

# The extras' own README (--split), beside the main one's README.txt when unpacked into its folder.
if [ -n "$split" ]; then
	{
		echo "Khymera Engine $version ($platform, $arch): the extras"
		echo "Unpack this into the folder of the main download ($name)."
		echo "On its own nothing in here starts: the shared files are in the main download."
		echo "It adds"
		echo "  demos/      one demo per engine feature"
		echo "  benchmark/  plays every demo by itself and writes a report (README.txt says how)"
		echo "  tools/      the engine developers' own tools (the dedicated server, benchmarks, test programs)"
		echo
		echo "Programs in it:"
		for d in "${extras_programs[@]}"; do echo "  $d$exe"; done
		echo
		echo "Licence: MIT (LICENSE.txt). Bundled libraries: THIRD_PARTY_LICENSES.txt."
	} >"$extras/README-extras.txt"
	[ "$platform" != windows ] || sed -i 's/$/\r/' "$extras/README-extras.txt"
fi

# --- Archive + checksum. ------------------------------------------------
# pack DIR ARCHIVE: DIR/$name as one archive in $out, with its .sha256 beside it.
pack() {
	if [ "$platform" = windows ]; then
		rm -f "$out/$2"
		(cd "$1" && zip -qr9 "$out/$2" "$name")
	else
		tar -czf "$out/$2" -C "$1" "$name"
	fi
	# macOS has shasum, not GNU sha256sum; both print the same line.
	(cd "$out" && if command -v sha256sum >/dev/null; then sha256sum "$2"; else shasum -a 256 "$2"; fi >"$2.sha256")
}
ext=tar.gz
[ "$platform" != windows ] || ext=zip
[ "$platform" != windows ] || command -v zip >/dev/null || die "zip is not installed"
if [ -n "$split" ]; then
	pack "$extras_stage" "$name-extras.$ext"
	echo "packaged $out/$name-extras.$ext ($(du -h "$out/$name-extras.$ext" | cut -f1)): ${extras_programs[*]}"
fi
if [ -n "$symbols_made" ]; then
	pack "$symbols_stage" "$name-symbols.$ext"
	echo "packaged $out/$name-symbols.$ext ($(du -h "$out/$name-symbols.$ext" | cut -f1)): the programs' debug info"
fi
rm -rf "$symbols_stage" "$extras_stage"
cd "$out"
if [ "$platform" = windows ]; then
	archive="$name.zip"
	rm -f "$archive"
	zip -qr9 "$archive" "$name"
	# The setup .exe (tools/packaging/windows_setup.nsi): one file to double-click.
	if command -v makensis >/dev/null; then
		makensis -V2 -DREPO="$repo" -DSTAGE="$stage" -DOUT="$out/kreative-kompas-$version-setup.exe" -DVERSION="$version" \
			"$repo/tools/packaging/windows_setup.nsi" || die "makensis failed"
	else
		echo "package.sh: NSIS (makensis) is not installed: no setup .exe, the zip's 'Install Khymera Engine.cmd' installs" >&2
	fi
else
	archive="$name.tar.gz"
	tar -czf "$archive" "$name"
fi
# macOS has shasum, not GNU sha256sum; both print the same line.
if command -v sha256sum >/dev/null; then sha256sum "$archive"; else shasum -a 256 "$archive"; fi >"$archive.sha256"
rm -rf "$stage"
echo "packaged $out/$archive ($(du -h "$archive" | cut -f1)): ${demos[*]}"
