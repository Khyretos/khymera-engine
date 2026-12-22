#!/usr/bin/env bash
# build.sh [TARGET...]: the web builds of the site's demos (all but the two games without arguments), one export each in
# $WORK/dist, and the website's playground (starter_game with docs/website/demo-level) in $WORK/dist-playground.
# $WORK/cooked/TARGET/: art cooked with this tree's key (docs/COOKED_ART.md), which that demo's export brings along.
# SOUNDS=DIR: the recorded sounds the demos bring along, a library of CC0 packs (tools/sounds/map_sounds.py, docs/WEB.md).
# Before each target the build's runtime assets, games and marketplace folders are emptied, so an export holds only
# what that game copies. A finished export with paid art in it goes to $WORK/refused/, unless PAID_DEMOS allows it. Results: $WORK/results/build.txt (docs/DEPLOY_WEB.md).
. "$(dirname "$0")/common.sh"
TARGETS=${*:-"starter_game destruction_demo walk_demo voxel_demo wfc_demo worlds_demo dungeon_demo
particles_demo jiggle_demo cloth_demo melt_demo water_demo sea_demo ragdoll_demo procedural_demo retarget_proof
audio_demo crowd_demo farm_demo flying_demo khy_demo duel goblin_horde platoon
pet_companion sandbox character_creator cookbook biomes climb_race racing party tennis rollback_fight two_d_demo
first_lua_game"}
mkdir -p "$WORK/results" "$WORK/emcache" "$WORK/logs"
R=$WORK/results/build.txt; : > "$R"
JOBS=${JOBS:-$CPUS}
B=build-web
sounds=${SOUNDS:+--sounds /work/sounds}
in_emsdk "emcmake cmake --preset web -B $B -DKHY_ENABLE_FEMFX=ON -DCMAKE_JOB_POOLS=link=$LINK_JOBS -DCMAKE_JOB_POOL_LINK=link" > "$WORK/logs/configure.log" 2>&1 \
    || { echo "configure failed (see $WORK/logs/configure.log)" | tee -a "$R"; exit 1; }
for t in $TARGETS; do
    # A project of scripts only runs inside another demo's program (its game.json "host"): build that, pack the project.
    host=$t project=
    case $t in two_d_demo) project=demos/$t ;; first_lua_game) project=games/$t ;; esac
    [ -z "$project" ] || host=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["host"])' "$SRC/$project/game.json")
    rm -rf "$SRC/$B/bin/assets" "$SRC/$B/bin/games" "$SRC/$B/bin/marketplace"
    if ! in_emsdk "nice cmake --build $B --target $host -j $JOBS" > "$WORK/logs/$t.log" 2>&1; then echo "$t build failed" >> "$R"; continue; fi
    ours=$(grep 'warning:' "$WORK/logs/$t.log" | grep -vc '_deps/\|third_party/' || true)
    echo "$t built, warnings outside third-party code: $ours" >> "$R"
    rm -rf "$WORK/dist/$t"
    art=; [ ! -d "$WORK/cooked/$t" ] || art="--cooked /work/out/cooked/$t"
    if in_emsdk "python3 tools/packaging/web_export.py --build $B --game $host ${project:+--project $project --name $t} $sounds $art --out /work/out/dist && rm -f /work/out/dist/$t.zip" > "$WORK/logs/$t.export.log" 2>&1; then
        if no_paid_art "$WORK/dist/$t" > "$WORK/logs/$t.art.log" 2>&1; then
            echo "$t exported, art checked" >> "$R"
        else
            mkdir -p "$WORK/refused"; rm -rf "$WORK/refused/$t"; mv "$WORK/dist/$t" "$WORK/refused/$t"
            echo "$t REFUSED, not published: files that are not free (see $WORK/logs/$t.art.log)" >> "$R"; continue
        fi
    else
        echo "$t export failed" >> "$R"; continue
    fi
    if [ "$t" = starter_game ]; then
        rm -rf "$SRC/.level-web" "$WORK/dist-playground/starter_game" && cp -r "$SRC/docs/website/demo-level" "$SRC/.level-web"
        if in_emsdk "python3 tools/packaging/web_export.py --build $B --game starter_game --project .level-web --title 'Khymera Playground' $sounds --out /work/out/dist-playground && rm -f /work/out/dist-playground/starter_game.zip" > "$WORK/logs/playground.export.log" 2>&1; then
            echo "playground exported" >> "$R"
        else
            echo "playground export failed" >> "$R"
        fi
        rm -rf "$SRC/.level-web"
    fi
done
cat "$R"
