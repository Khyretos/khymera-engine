#!/usr/bin/env bash
# Makes a game's macOS .app from a build's bin/ folder (P3, docs/MACOS.md).
#
#   tools/packaging/macos_app.sh --bin build/bin --game kke_demo --out dist \
#       [--name "KK Demo"] [--id com.kreativekompas.kke_demo] [--version 0.1.0] \
#       [--icon my.icns] [--moltenvk /path/to/libMoltenVK.dylib] [--no-sign]
#
# The bundle:
#   <Name>.app/Contents/MacOS/<game>        the game
#   <Name>.app/Contents/Frameworks/*.dylib  MoltenVK (Vulkan on Metal) and the
#                                           build's own dylibs (RmlUi, spdlog...)
#   <Name>.app/Contents/Resources/          shaders, assets, scripts... (what
#                                           SDL_GetBasePath() points the game at)
#   <Name>.app/Contents/Info.plist, Resources/AppIcon.icns
#
# The games find MoltenVK in Frameworks (engine/src/VulkanLibrary.cpp) and
# their dylibs through the @executable_path/../Frameworks rpath
# (CMakeLists.txt), so nothing is rewritten with install_name_tool.
# On a Mac the bundle is signed ad hoc (codesign -s -): free, no Apple
# account, enough for it to start on this Mac and on Apple Silicon;
# another Mac asks once (right-click > Open). Notarising for downloads
# needs a paid Apple developer account: future work, like the consoles.
#
# MoltenVK comes from --moltenvk, else the Vulkan SDK ($VULKAN_SDK/lib),
# else Homebrew's molten-vk, else /usr/local/lib or /opt/homebrew/lib.
# Runs with macOS's bash 3.2 and on Linux (to check a bundle's layout).
set -euo pipefail

die() {
	echo "macos_app.sh: error: $*" >&2
	exit 1
}

bin="" game="" out="" name="" id="" version="0.1.0" icon="" moltenvk="" sign=1
while [ $# -gt 0 ]; do
	case "$1" in
	--bin) bin="$2"; shift 2 ;;
	--game) game="$2"; shift 2 ;;
	--out) out="$2"; shift 2 ;;
	--name) name="$2"; shift 2 ;;
	--id) id="$2"; shift 2 ;;
	--version) version="$2"; shift 2 ;;
	--icon) icon="$2"; shift 2 ;;
	--moltenvk) moltenvk="$2"; shift 2 ;;
	--no-sign) sign=0; shift ;;
	*) die "unknown argument '$1'" ;;
	esac
done
[ -n "$bin" ] && [ -n "$game" ] && [ -n "$out" ] || die "--bin, --game and --out are required"
# bin/ by kind (docs/WHERE_IS_WHAT.md): the game in games/ or demos/, its
# dylibs in lib/, the shared files in runtime/.
[ -d "$bin/runtime/shaders" ] || die "'$bin' has no runtime/shaders/ folder: is it a build's bin/ folder?"
exe_path=""
for kind in games demos editor tools; do
	if [ -f "$bin/$kind/$game" ] && [ -x "$bin/$kind/$game" ]; then exe_path="$bin/$kind/$game"; break; fi
done
[ -n "$exe_path" ] || die "no game '$game' in $bin/games or $bin/demos"
case "$game" in *[!A-Za-z0-9_-]*) die "game name '$game' may only hold letters, digits, '_' and '-'" ;; esac
case "$version" in *[!0-9.]* | "") die "version '$version' must be numbers and dots (1.2.3), as Info.plist wants" ;; esac
[ -n "$name" ] || name="$game"
[ -n "$id" ] || id="com.kreativekompas.$(echo "$game" | tr '_' '-')"
case "$name" in *[\<\>\&/]*) die "name '$name' may not hold < > & or /" ;; esac
case "$id" in *[!A-Za-z0-9.-]*) die "bundle id '$id' may only hold letters, digits, '.' and '-'" ;; esac

repo="$(cd "$(dirname "$0")/../.." && pwd)"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
app="$out/$name.app"
rm -rf "$app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Frameworks" "$app/Contents/Resources"
trap '[ $? -eq 0 ] || rm -rf "$app"' EXIT

# --- MoltenVK. ------------------------------------------------------------
if [ -z "$moltenvk" ]; then
	for c in "${VULKAN_SDK:-/nonexistent}/lib/libMoltenVK.dylib" \
		"$(command -v brew >/dev/null && brew --prefix molten-vk 2>/dev/null || echo /nonexistent)/lib/libMoltenVK.dylib" \
		/usr/local/lib/libMoltenVK.dylib /opt/homebrew/lib/libMoltenVK.dylib; do
		if [ -f "$c" ]; then moltenvk="$c"; break; fi
	done
fi
[ -n "$moltenvk" ] && [ -f "$moltenvk" ] || die "no libMoltenVK.dylib found: install the Vulkan SDK or 'brew install molten-vk', or pass --moltenvk"
cp -L "$moltenvk" "$app/Contents/Frameworks/libMoltenVK.dylib"

# --- The game and the build's dylibs. ------------------------------------
cp -p "$exe_path" "$app/Contents/MacOS/$game"
for f in "$bin"/lib/*.dylib; do
	[ -e "$f" ] || continue
	cp -P -p "$f" "$app/Contents/Frameworks/"
done

# --- Resources: every folder and data file of bin/runtime/, but no logs or
# a local run's leftovers (saves, ImGui layout). -------------------------
for f in "$bin"/runtime/*; do
	[ -e "$f" ] || continue
	base="$(basename "$f")"
	case "$base" in
	*.dylib | *.so | *.so.* | *.log | imgui.ini | *.a | CTestTestfile.cmake | *_tests.cmake | benchmark | results | save) continue ;;
	esac
	if [ -d "$f" ]; then
		cp -R -p "$f" "$app/Contents/Resources/"
	elif [ ! -x "$f" ]; then
		cp -p "$f" "$app/Contents/Resources/"
	fi
done
# The packages' licence texts, when there.
[ -f "$repo/LICENSE" ] && cp "$repo/LICENSE" "$app/Contents/Resources/LICENSE.txt"
"$repo/tools/packaging/third_party_licenses.sh" --platform macos >"$app/Contents/Resources/THIRD_PARTY_LICENSES.txt"

# --- Icon: --icon, the game's own (games/<game>/icon.icns), the engine's. --
for top in games demos; do
	if [ -z "$icon" ] && [ -f "$repo/$top/$game/icon.icns" ]; then icon="$repo/$top/$game/icon.icns"; fi
done
[ -n "$icon" ] || icon="$repo/assets/branding/kk-engine.icns"
[ -f "$icon" ] || die "icon '$icon' does not exist"
cp "$icon" "$app/Contents/Resources/AppIcon.icns"

# --- Info.plist. ---------------------------------------------------------
sed -e "s|@EXECUTABLE@|$game|g" -e "s|@IDENTIFIER@|$id|g" -e "s|@NAME@|$name|g" -e "s|@VERSION@|$version|g" \
	"$repo/tools/packaging/macos/Info.plist.in" >"$app/Contents/Info.plist"
printf 'APPL????' >"$app/Contents/PkgInfo"
if command -v plutil >/dev/null; then plutil -lint -s "$app/Contents/Info.plist" || die "Info.plist is not valid"; fi

# --- Sign ad hoc (macOS only). -------------------------------------------
if [ "$sign" = 1 ] && command -v codesign >/dev/null; then
	# Inside out: the dylibs, then the bundle (codesign --deep is deprecated for this).
	for f in "$app/Contents/Frameworks"/*.dylib; do
		[ -L "$f" ] || codesign --force --sign - --timestamp=none "$f"
	done
	codesign --force --sign - --timestamp=none "$app"
	codesign --verify --strict "$app" || die "the signed bundle does not verify"
	signed="signed ad hoc"
else
	signed="not signed (no codesign here)"
fi

echo "made $app ($(du -sh "$app" | cut -f1), $signed)"
