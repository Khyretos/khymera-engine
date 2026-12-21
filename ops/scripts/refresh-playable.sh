#!/bin/bash
# Puts a soucouyant build into Kees's playable folders (play-destruction = Kreative Destruction, play-games/*).
# Saves, settings and logs there are never touched. Replaces the kireserver version (refresh-play.sh) since 2026-11-29.
#
#   ops/scripts/refresh-playable.sh [BIN_DIR]
#
# BIN_DIR: the build's bin folder (games/, demos/, lib/, runtime/); default $KHY_BUILDS/build-docker/linux/bin.
# KHY_REPO (default /media/development/Software/khymera-engine) and KHY_BUILDS (default
# /media/gaming-1/khymera-engine-builds) move the two roots. G613: was kk-engine / kk-engine-builds.
# After it: start a game from play-games and check its log says "asset catalog: N assets" and no "not installed".
set -euo pipefail
repo=${KHY_REPO:-/media/development/Software/khymera-engine}
base=${KHY_BUILDS:-/media/gaming-1/khymera-engine-builds}
bin=${1:-$base/build-docker/linux/bin}
bin=${bin%/}
low="taskset -c 0-5 nice -n 19 ionice -c3"
keep="--exclude=saves --exclude=save --exclude=logs --exclude=settings.json --exclude=imgui.ini --exclude=*_save.json --exclude=*_progress.json --exclude=*_lobby.json --exclude=*.log --exclude=*.db --exclude=climb_race_ghosts"
# G745: test scripts (scripts/zz_*.lua, proof and measuring runs) never reach the playable folders
tests="--exclude=zz_*.lua"
for need in "$repo/.git" "$base" "$bin/runtime" "$bin/games"; do
    [ -e "$need" ] || { echo "missing: $need (repo $repo, builds $base, bin $bin)"; exit 2; }
done
echo "repo $repo"
echo "builds $base"
echo "bin $bin"
# G650: only a build of the newest integration head reaches the playable folders
stamp=$(awk 'NR==1{print $1}' "$bin/build-stamp.txt" 2>/dev/null || true)
[ -n "$stamp" ] || { echo "REFUSED: no build-stamp.txt in $bin (rebuild first)"; exit 4; }
git -C "$repo" diff --quiet "$stamp" claude/integration -- engine games demos plugins cmake CMakeLists.txt ||
    { echo "REFUSED: the build is $stamp, claude/integration is $(git -C "$repo" rev-parse --short claude/integration) (rebuild first)"; exit 4; }
running=$(ls -l /proc/[0-9]*/exe 2>/dev/null || true) # ls fails on other users' processes: under pipefail that hid the match
if grep -qE -- "-> $base/(play-destruction|play-games)/" <<<"$running"; then echo "a playable game is running: stopping"; exit 3; fi
folder() { # FOLDER PROGRAM_PATH NAME
    [ -d "$1" ] || { echo "  skipped $1 (no such folder)"; return 0; }
    [ -f "$2" ] || { echo "  skipped $1 (no $2 in this build)"; return 0; }
    $low strip -o "$1/$3.new" "$2" && chmod 755 "$1/$3.new" && mv -f "$1/$3.new" "$1/$3"
    for l in "$1"/lib*.so*; do
        [ -e "$l" ] || continue
        n=$(basename "$l")
        [ -e "$bin/lib/$n" ] && cp -a --remove-destination "$bin/lib/$n" "$1/$n"
    done
    rm -f "$1/runtime/api/lua/kke.lua"
    for d in api shaders ui scripts assets/branding assets/fonts "games/$3"; do
        [ -d "$bin/runtime/$d" ] || continue
        mkdir -p "$1/runtime/$d" && $low rsync -a $keep $tests "$bin/runtime/$d/" "$1/runtime/$d/"
    done
    # G745: the game's scripts as the build has them: a script the tree no longer has, or a zz_* test script an older copy
    # left, goes (play-games ran 100 scripts for the tree's 98, zz_jitter.lua in every match)
    if [ -d "$bin/runtime/games/$3/scripts" ]; then
        $low rsync -a --delete --delete-excluded $tests "$bin/runtime/games/$3/scripts/" "$1/runtime/games/$3/scripts/"
    fi
    cp "$bin/build-stamp.txt" "$1/build-stamp.txt"
    echo "  $1 <- $2 ($(git -C "$repo" log --oneline -1))"
}
folder "$base/play-destruction" "$bin/games/kreative_destruction" kreative_destruction
for d in textures decals; do
    [ -d "$repo/games/kreative_destruction/assets/$d" ] && [ -d "$base/play-destruction" ] && mkdir -p "$base/play-destruction/runtime/games/kreative_destruction/assets/$d" &&
        $low rsync -a "$repo/games/kreative_destruction/assets/$d/" "$base/play-destruction/runtime/games/kreative_destruction/assets/$d/"
done
folder "$base/play-games/chaos_buddies" "$bin/games/chaos_buddies" chaos_buddies
# G743: the pack art the game names (levels, scripts, data: the lobby rooms' 29 POLYGON_Office props), the pictures and
# material lists of those packs, the sounds sound_events.yaml lists and the assets/animations files the sources name, from
# the PC's art folders into play-games' runtime/assets (the folder above copies only the program, scripts and data, so a
# model first used after the play-games folder was made stayed a grey stand-in)
art() { # FOLDER GAME
    [ -d "$1/runtime" ] || return 0
    local packs=${KHY_ASSETS_DIR:-$repo/assets/synty} list
    list=$(mktemp)
    if ! python3 -I - "$repo" "$2" "$packs" >"$list" <<'PY'
import re, sys
from pathlib import Path
repo, game, packs = Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3])
sys.path.insert(0, str(repo / "tools" / "packaging"))
import export_game as e  # noqa: E402
if packs.is_dir():
    models = e.referenced_art(game, packs) + e.gathered_art(game, packs)
    for line in e.with_material_lists(packs, [str(p) for p in models + e.main_textures(models)]):
        for root in (packs, packs.resolve()):  # a pack folder may be a link to another disk
            try:
                print("synty\t" + str(Path(line).relative_to(root)))
                break
            except ValueError:
                continue
sounds = repo / "assets" / "sounds"
mapping = sounds / "sound_events.yaml"
if mapping.is_file():
    print("sounds\tsound_events.yaml")
    for m in re.finditer(r"([^\"'\n:\[\],]+\.(?:wav|ogg|mp3|flac))", mapping.read_text(errors="replace"), re.I):
        f = m.group(1).strip().lstrip("- ").strip()
        if (sounds / f).is_file():
            print("sounds\t" + f)
for m in re.finditer(r"assets/animations/([^\"'\n]+?\.(?:fbx|glb|gltf))", e.game_sources(game), re.I):
    if (repo / "assets" / "animations" / m.group(1)).is_file():
        print("animations\t" + m.group(1))
PY
    then
        echo "  art for $2: the list failed, play-games keeps the art it has"
        rm -f "$list"
        return 0
    fi
    local kind src n
    for kind in synty sounds animations; do
        case $kind in synty) src=$packs ;; *) src=$repo/assets/$kind ;; esac
        n=$(awk -F'\t' -v k="$kind" '$1 == k' "$list" | wc -l)
        [ "$n" -gt 0 ] && [ -d "$src" ] || continue
        mkdir -p "$1/runtime/assets/$kind"
        awk -F'\t' -v k="$kind" '$1 == k { print $2 }' "$list" | sort -u |
            $low rsync -a --files-from=- "$src/" "$1/runtime/assets/$kind/"
        echo "  art for $2: $n $kind file(s) from $src"
    done
    rm -f "$list"
}
art "$base/play-games/chaos_buddies" chaos_buddies
# G251: Goblin Horde too, its fort and goblins drawn from the pack art it names
[ -d "$base/play-games" ] && mkdir -p "$base/play-games/goblin_horde"
# a new folder has no libraries yet and folder() only updates the ones present: start from the ones Chaos Buddies ships
for l in "$base"/play-games/chaos_buddies/lib*.so*; do
    [ -e "$l" ] && [ ! -e "$base/play-games/goblin_horde/$(basename "$l")" ] && [ -d "$base/play-games/goblin_horde" ] && cp -a "$l" "$base/play-games/goblin_horde/"
done || true
folder "$base/play-games/goblin_horde" "$bin/games/goblin_horde" goblin_horde
# its monsters, heroes and waves (runtime/data), its fort (runtime/levels) and the engine's own assets (moods, key
# pictures, fonts) sit beside games/, not in it
for d in data levels textures assets; do
    [ -d "$base/play-games/goblin_horde" ] && [ -d "$bin/runtime/$d" ] && mkdir -p "$base/play-games/goblin_horde/runtime/$d" && $low rsync -a $keep "$bin/runtime/$d/" "$base/play-games/goblin_horde/runtime/$d/"
done || true
art "$base/play-games/goblin_horde" goblin_horde
folder "$base/play-games/destruction_demo" "$bin/demos/destruction_demo" destruction_demo
# Rows 23/24: the destruction demo's pack art too, as Chaos Buddies and Goblin Horde get theirs (G743). Its
# folder was an export (runtime/isolated: it reads runtime/assets/synty, not the checkout's packs) and only the program and
# scripts were refreshed, so models it named after that export never came: 9 of its 14 POLYGON_Construction files, without
# the crane's heavy ball (SK_Veh_Crane_01_WreckingBall_02) and the excavator (SK_Veh_Excavator_02). KHY_OPTION_DEMO_ART=off: as before.
[ "${KHY_OPTION_DEMO_ART:-}" = off ] || art "$base/play-games/destruction_demo" destruction_demo
# Kees 15 Dec: the editor and launcher the desktop entry and ~/.local/bin/khy start ($repo/play, a link to $base/play-editor)
# follow every install. It was a 9 Dec copy nothing refreshed, so both editors ran an old build and fixes looked lost. The
# build's own khy script (tools/launcher/khy.sh) refuses to start a build that is not the newest head.
if [ -d "$base/play-editor" ] && [ -f "$bin/editor/khy_editor" ]; then
    # 20 Dec: tests/ came too (khy_tests). It was left out, so play-editor ran a 15 Dec khy_tests beside the new stamp.
    $low rsync -a $keep "$bin/" "$base/play-editor/"
    # 21 Dec: a docker build writes its own source folder there ("/src"), so ./khy bake found no source on this PC.
    echo "$repo" > "$base/play-editor/.source-dir"
    echo "  $base/play-editor <- $bin ($(awk 'NR==1{print $1}' "$bin/build-stamp.txt"))"
fi
# 20 Dec stale-build guard: no program in the playable folders may be older than this build. play-editor is a plain copy of
# the build, so each of its programs must be byte-equal to the build's (one the copy skipped, like the 15 Dec khy_tests left
# beside the 20 Dec stamp, fails), and one the build no longer has is a leftover. The stripped game programs elsewhere
# must carry the build's commit, which every engine program embeds (engine/include/khy/BuildCommit.h). Any STALE line
# fails the install (exit 5). KHY_STALE_GUARD=off skips it.
stale=0
is_elf() { head -c 4 "$1" 2>/dev/null | LC_ALL=C command grep -aq $'^\x7fELF'; }
programs() { find "$1" -maxdepth 3 -type f -perm -u+x ! -name '*.so*' ! -path '*/runtime/*' ! -path '*/lib/*' -print0; }
if [ "${KHY_STALE_GUARD:-}" != off ]; then
    if [ -d "$base/play-editor" ] && [ -f "$bin/editor/khy_editor" ]; then
        while IFS= read -r -d '' f; do
            is_elf "$f" || continue
            r=${f#"$base/play-editor/"}
            if [ ! -e "$bin/$r" ]; then echo "STALE: $f is not in the build (a leftover from $(date -r "$f" '+%d %b'))"; stale=$((stale + 1))
            elif ! cmp -s "$f" "$bin/$r"; then echo "STALE: $f differs from the build's $r ($(date -r "$f" '+%d %b %H:%M'))"; stale=$((stale + 1)); fi
        done < <(programs "$base/play-editor")
    fi
    for dir in "$base/play-destruction" "$base/play-games"/*; do
        [ -d "$dir" ] || continue
        while IFS= read -r -d '' f; do
            is_elf "$f" || continue
            LC_ALL=C command grep -aqF -- "$stamp" "$f" && continue
            echo "STALE: $f does not carry build $stamp ($(date -r "$f" '+%d %b %H:%M'))"; stale=$((stale + 1))
        done < <(programs "$dir")
    done
fi
[ "$stale" = 0 ] || { echo "REFUSED: $stale program(s) in the playable folders are not this build's $stamp (see the STALE lines)"; exit 5; }
echo DONE
