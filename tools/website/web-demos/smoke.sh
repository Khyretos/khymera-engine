#!/usr/bin/env bash
# smoke.sh TARGET...: pack each export into a copy of the site's web root, serve it with the site's rules and start
# each demo in Firefox. One JSON line per demo in $WORK/results/smoke.jsonl, screenshots in $WORK/results/smoke/.
# SMOKE=phone: as a phone in Chromium (phone.js; results/phone.jsonl and results/phone/).
# SMOKE=deep: played for a while, looking for crashes (deep.js; results/deep.jsonl and results/deep/).
. "$(dirname "$0")/common.sh"
SMOKE=${SMOKE:-smoke}
ROOT=$WORK/$SMOKE-root; rm -rf "$ROOT"; mkdir -p "$ROOT/play/game/all" "$WORK/results"; chmod 777 "$WORK/results"
KEYDIR=$(mktemp -d); trap 'rm -rf "$KEYDIR"' EXIT   # a new key for this run, never kept
ids=()
for t in "$@"; do
    id=$(site_id "$t")
    if python3 "$SRC/tools/packaging/web/site_demo.py" "$WORK/dist/$t" "$ROOT/play/game/all/$id" > "$WORK/results/$id.pack.log" 2>&1; then ids+=("$id")
    else echo "{\"id\":\"$id\",\"state\":\"packing failed\"}" >> "$WORK/results/$SMOKE.jsonl"; fi
done
[ ${#ids[@]} -gt 0 ] || exit 1
chmod -R a+rX "$ROOT"
serve khy-$SMOKE-web "$ROOT"
browser "$SMOKE.js" container:khy-$SMOKE-web "${ids[@]}" | tee "$WORK/results/$SMOKE.jsonl"
docker rm -f khy-$SMOKE-web >/dev/null
