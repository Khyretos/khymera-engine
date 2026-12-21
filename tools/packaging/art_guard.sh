#!/usr/bin/env bash
# Prints every file in a package folder that looks like paid or third-party
# art (Synty, POLYGON, Unity sources, FBX, raw sound-library files) and exits
# 1 when there is one; exits 0 when the folder is clean. package.sh runs it on
# its staging folder before it packs anything (tests/test_art_guard.cpp).
#
#   tools/packaging/art_guard.sh STAGE_DIR [private]
#
# Refused in a public package even when the rules below would let it through: what
# tools/packaging/private_only.txt names (pictures of paid packs' models, G1025).
#
# Let through on purpose:
#   - with the word "private" (a package made with --cooked: art builds for ourselves): a game's impostor cards,
#     <runtime/>games/<game>/impostors/<name>.impostor.json ("kind": "khy.impostor"), .impostor.png and
#     .impostor_normal.png (a PNG): pictures of the packs' models, shipped as the models are; a public package refuses them;
#   - cooked files (they start with KHYCOOK2), and empty files (the names a sealed bundle leaves behind);
#   - runtime/assets/animations/UAL1_Standard.fbx and
#     UAL2_Starter_RM.fbx (CC0, docs/ASSETS.md), and the farm animals in runtime/assets/animals/quaternius/ (CC0);
#   - the jiggle demo's woman, runtime/assets/bodies/ubc_female/*.fbx (Quaternius Universal Base Characters, CC0,
#     docs/DEPENDENCIES.md; it stays in the editor download, U1 round 2);
#   - the offline manual's pages (runtime/manual/): a page named after a pack
#     ("synty-material-names-...html") is text, not art; a model file or
#     texture in there is still refused by its type;
#   - kit tag files, runtime/assets/kits/<pack>.kit.json (task 171,
#     docs/KITS.md): names, roles, tags and sizes only, never a mesh. Allowed
#     only directly in that folder and only when the file says it is a kit
#     ("format": "khy.kit" at its top), so a mesh renamed .kit.json is still
#     refused;
#   - the offline manual's pages, runtime/manual/**.md and .html: text about
#     the packs (a lesson named "synty-material-names-..."), never the art;
#   - the same pages and project notes in the installer's payload
#     (install/docs, install/<games|demos>/<name>/docs): .md, .html and .txt
#     files that really are text.
set -euo pipefail
stage="${1:?usage: art_guard.sh STAGE_DIR [private]}"
private="${2:-}"
[ -d "$stage" ] || { echo "art_guard.sh: '$stage' is not a folder" >&2; exit 2; }

is_text() { LC_ALL=C grep -Iq . "$1"; } # a binary file (a model renamed .md) is not

is_kit_tags() { # $1 = path relative to the stage, starting with ./
	case "$1" in
	./runtime/assets/kits/*/*) return 1 ;;
	./runtime/assets/kits/*.kit.json) head -c 256 "$2" | tr -d ' \0\n\r\t' | grep -q '"format":"khy.kit"' ;;
	*) return 1 ;;
	esac
}

is_card() { # $1 = path relative to the stage, starting with ./; only for a private package
	[ "$private" = private ] || return 1
	case "$1" in
	./runtime/games/*/impostors/*/* | ./runtime/demos/*/impostors/*/* | ./games/*/impostors/*/* | ./demos/*/impostors/*/*) return 1 ;;
	./runtime/games/*/impostors/*.impostor.json | ./runtime/demos/*/impostors/*.impostor.json | ./games/*/impostors/*.impostor.json | ./demos/*/impostors/*.impostor.json)
		head -c 256 "$2" | tr -d ' \0\n\r\t' | grep -q '"kind":"khy.impostor"' ;;
	./runtime/games/*/impostors/*.impostor.png | ./runtime/games/*/impostors/*.impostor_normal.png | ./runtime/demos/*/impostors/*.impostor.png | ./runtime/demos/*/impostors/*.impostor_normal.png | \
		./games/*/impostors/*.impostor.png | ./games/*/impostors/*.impostor_normal.png | ./demos/*/impostors/*.impostor.png | ./demos/*/impostors/*.impostor_normal.png)
		[ "$(head -c 4 "$2" | tail -c 3)" = PNG ] ;;
	*) return 1 ;;
	esac
}

# Sounds from the sound library (runtime/assets/sounds) count as art here:
# their packs allow them inside a game only, so only cooked ones pass.
leak="$(cd "$stage" && find . -type f \( \( \( -ipath '*synty*' -o -ipath '*polygon*' -o -ipath '*/SourceFiles/*' \) ! -path './runtime/manual/*' \) \
	-o \( -ipath './runtime/assets/sounds/*' \( -iname '*.wav' -o -iname '*.flac' -o -iname '*.ogg' -o -iname '*.opus' -o -iname '*.mp3' \) \) \
	-o -iname '*.fbx' -o -iname '*.unitypackage' -o -iname '*.prefab' -o -iname '*.controller' -o -iname '*.mat' \) \
	! -path './runtime/assets/animations/UAL1_Standard.fbx' \
	! -path './runtime/assets/animations/UAL2_Starter_RM.fbx' \
	! -path './runtime/assets/animals/quaternius/*.fbx' \
	! -path './runtime/assets/bodies/ubc_female/*.fbx' -print |
	while IFS= read -r f; do
		case "$f" in
		./runtime/manual/*.md | ./runtime/manual/*.html) continue ;;
		./install/docs/*.md | ./install/docs/*.html | ./install/games/*/docs/*.md | ./install/games/*/docs/*.txt | ./install/demos/*/docs/*.md | ./install/demos/*/docs/*.txt)
			is_text "$f" && continue ;;
		esac
		[ -s "$f" ] || continue # an empty file gives nothing away (an export's sealed bundle leaves them, khy/AssetBundle.h)
		[ "$(head -c 8 "$f" | tr -d '\0')" = KHYCOOK2 ] && continue
		is_kit_tags "$f" "$f" && continue
		is_card "$f" "$f" && continue
		echo "$f"
	done)"
# A public package never holds what tools/packaging/private_only.txt names (pictures of paid packs' models, G1025).
if [ "$private" != private ]; then
	list="$(dirname "$0")/private_only.txt"
	[ -f "$list" ] || list=/dev/null # an install's copy of this script may come without the list
	while IFS= read -r pattern; do
		case "$pattern" in "" | "#"*) continue ;; esac
		for f in "$stage"/$pattern; do
			[ -e "$f" ] || continue
			leak="${leak:+$leak
}./${f#"$stage"/}"
		done
	done <"$list"
fi
[ -z "$leak" ] && exit 0
printf '%s\n' "$leak"
exit 1
