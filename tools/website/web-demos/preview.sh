#!/usr/bin/env bash
# preview.sh: build the website image khy-website:preview from the repository's HEAD, with the playground and every
# demo that docs/website/data/demo_web.yaml offers (exports from build.sh), and serve it hardened on
# $PREVIEW_BIND:$PREVIEW_PORT. DEMOS_FROM=IMAGE: no exports, but the playground and demos of an earlier site image, as they
# are (what demo_web.yaml no longer offers is left out). RELEASE=FILE: the released files for the Download page, from
# release_files.py; without it that page says they are on their way. Publishing is a separate step (docs/DEPLOY_WEB.md).
. "$(dirname "$0")/common.sh"
: "${PREVIEW_PORT:?set PREVIEW_PORT}"; PREVIEW_BIND=${PREVIEW_BIND:-127.0.0.1}   # docker takes no name here
CTX=$(mktemp -d); KEYDIR=$(mktemp -d); trap 'rm -rf "$CTX" "$KEYDIR"' EXIT
git -C "$SRC" archive HEAD | tar -x -C "$CTX"
[ -z "${RELEASE:-}" ] || python3 "$SRC/tools/website/release_files.py" --into "$CTX/docs/website" "$RELEASE"
demo=$CTX/docs/website/demo
# One key for this build's shared packs, outside the site's folders, removed afterwards.
pack() { no_paid_art "$1" || exit 1; python3 "$SRC/tools/packaging/web/site_demo.py" "$1" "$2" --shared "$demo/p" --key "$KEYDIR/key"; }
mkdir -p "$WORK/results"
offered=$(grep -oE 'play/game/all/[a-z0-9-]+' "$CTX/docs/website/data/demo_web.yaml" | sed 's#.*/##' | sort -u)
if [ -n "${DEMOS_FROM:-}" ]; then
    from=$(docker create "$DEMOS_FROM"); docker cp -q "$from:/usr/share/nginx/html/play/game/." "$demo"; docker rm "$from" >/dev/null
    python3 "$HERE/keep_demos.py" "$demo" $offered
    no_paid_art "$demo" "$demo"/all/*   # by names: these packs are encrypted already
    offered=
else
    pack "$WORK/dist-playground/starter_game" "$demo" > "$WORK/results/preview-pack.log"
fi
for id in $offered; do
    case $id in showcase) t=khy_demo ;; *) t=${id//-/_} ;; esac
    pack "$WORK/dist/$t" "$demo/all/$id" >> "$WORK/results/preview-pack.log"
    echo "packed $id"
done
docker build -q -f "$CTX/docs/website/Dockerfile" ${SITE_URL:+--build-arg SITE_URL="$SITE_URL"} -t khy-website:preview "$CTX"
docker rm -f khy-preview >/dev/null 2>&1 || true
docker run -d --name khy-preview --read-only --tmpfs /tmp:size=32m,mode=1777 --cap-drop ALL --security-opt no-new-privileges:true \
    --pids-limit 128 --memory 256m -p "$PREVIEW_BIND:$PREVIEW_PORT:8080" khy-website:preview >/dev/null
sleep 2
for p in / /demos/ /demos/tennis/ /editor/ /download/ /play/ /play/game/index.html /docs/; do
    echo "$(curl -s -o /dev/null -w '%{http_code}' "http://$PREVIEW_BIND:$PREVIEW_PORT$p") $p"
done
python3 "$SRC/tools/website/check_demo_headers.py" "http://$PREVIEW_BIND:$PREVIEW_PORT"
