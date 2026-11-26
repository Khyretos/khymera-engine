#!/usr/bin/env bash
# Turns ONE exported Linux game folder (tools/export NAME --platform linux) into one AppImage: a single file your friend
# marks executable and double-clicks (docs/EXPORT.md). The same runtime and the same packer idea as appimage.sh (which
# packs the whole engine download); this one holds just the game's folder.
#
#   tools/packaging/appimage_game.sh --runtime FILE --out FILE.AppImage --title "Chaos Buddies" FOLDER NAME
#
# Normally run in its container (build-setup/docker/appimage.Dockerfile has the runtime and its licences):
#   docker run --rm -v <repo>:/src -v <the folders>:/work --entrypoint /src/tools/packaging/appimage_game.sh kke-build-appimage \
#       --runtime /opt/appimage/runtime-x86_64 --out /work/NAME.AppImage --title "Chaos Buddies" /work/linux/NAME NAME
#
# AppRun runs the game from ~/.local/share/<NAME> (links to the AppImage's runtime/ files): the AppImage is read-only,
# and a game saves its settings and saves beside its shared files. The folder's runtime/isolated marker stays inside, so
# the game reads only its own files and has no editor, exactly like the plain folder.
set -euo pipefail

die() {
	echo "appimage_game.sh: error: $*" >&2
	exit 1
}

repo="$(cd "$(dirname "$0")/../.." && pwd)"
runtime="" out="" title=""
while [ $# -gt 0 ]; do
	case "$1" in
	--runtime) runtime="$2"; shift 2 ;;
	--out) out="$2"; shift 2 ;;
	--title) title="$2"; shift 2 ;;
	-*) die "unknown argument '$1'" ;;
	*) break ;;
	esac
done
[ $# -eq 2 ] || die "usage: --runtime FILE --out FILE.AppImage [--title NAME] FOLDER NAME"
folder="$1" game="$2"
[ -n "$title" ] || title="$game"
[ -f "$runtime" ] || die "--runtime: the AppImage runtime file is missing"
[ -n "$out" ] || die "--out FILE.AppImage"
[ -x "$folder/$game" ] || die "'$folder' holds no program called $game: export it for Linux first"
[ -f "$folder/runtime/isolated" ] || die "'$folder' has no runtime/isolated marker: it is not an export folder"
command -v mksquashfs >/dev/null || die "mksquashfs is not installed (squashfs-tools)"
# A project's name may hold spaces, quotes and any letters; not a slash, a line break or a leading dash.
case "$game" in
-* | */* | *[[:cntrl:]]*) die "the program name '$game' can't be a file name in an AppImage" ;;
esac
squoted="'${game//\'/\'\\\'\'}'" # the name as one word of the sh script below
notice="$(dirname "$runtime")/LICENSES-runtime.txt"
[ -f "$notice" ] || die "$notice is missing: the runtime's licences must ship with it"

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
app="$work/app"
cp -a "$folder" "$app"

cat >"$app/AppRun" <<EOT
#!/bin/sh
# Starts the game from this AppImage (tools/packaging/appimage_game.sh).
here="\$(dirname "\$(readlink -f "\$0")")"
data="\${XDG_DATA_HOME:-\$HOME/.local/share}/"$squoted
if mkdir -p "\$data" 2> /dev/null && [ -w "\$data" ]; then
    for f in "\$data"/*; do [ -L "\$f" ] && rm -f "\$f"; done # last start's mount point is gone
    for f in "\$here"/runtime/*; do
        n="\$(basename "\$f")"
        [ -e "\$data/\$n" ] || ln -s "\$f" "\$data/\$n"
    done
    cd "\$data" || exit 1
fi
exec "\$here"/$squoted "\$@"
EOT
chmod +x "$app/AppRun"

cp "$repo/assets/branding/logo-512.png" "$app/$game.png"
ln -s "$game.png" "$app/.DirIcon"
cat >"$app/$game.desktop" <<EOT
[Desktop Entry]
Type=Application
Name=$title
Comment=$title, made with the Kreative Kompas Engine
Exec=AppRun
Icon=$game
Categories=Game;
Terminal=false
EOT
if command -v desktop-file-validate >/dev/null; then
	desktop-file-validate "$app/$game.desktop" || die "the desktop entry is not valid"
fi
{
	echo
	echo "================================================================"
	echo "The AppImage file itself starts with the AppImage runtime, a small"
	echo "program that opens it. It and the libraries inside it:"
	cat "$notice"
} >>"$app/THIRD_PARTY_LICENSES.txt"

mksquashfs "$app" "$work/image.squashfs" -root-owned -noappend -comp zstd -b 1M -mkfs-time 0 -all-time 0 -quiet -no-progress >/dev/null
mkdir -p "$(dirname "$out")"
cat "$runtime" "$work/image.squashfs" >"$out.part"
chmod 755 "$out.part"
mv "$out.part" "$out"
(cd "$(dirname "$out")" && sha256sum "$(basename "$out")" >"$(basename "$out").sha256")
echo "packaged $out ($(du -h "$out" | cut -f1))"
