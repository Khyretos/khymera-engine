#!/usr/bin/env bash
# smoke.sh TARGET...: pack each export into a copy of the site's web root, serve it with the site's rules and start
# each demo in Firefox. One JSON line per demo in $WORK/results/smoke.jsonl, screenshots in $WORK/results/smoke/.
. "$(dirname "$0")/common.sh"
ROOT=$WORK/smoke-root; rm -rf "$ROOT"; mkdir -p "$ROOT/play/game/all" "$WORK/results"; chmod 777 "$WORK/results"
KEYDIR=$(mktemp -d); trap 'rm -rf "$KEYDIR"' EXIT   # a new key for this run, never kept
ids=()
for t in "$@"; do
    id=$(site_id "$t")
    if python3 "$SRC/tools/packaging/web/site_demo.py" "$WORK/dist/$t" "$ROOT/play/game/all/$id" > "$WORK/results/$id.pack.log" 2>&1; then ids+=("$id")
    else echo "{\"id\":\"$id\",\"state\":\"packing failed\"}" >> "$WORK/results/smoke.jsonl"; fi
done
[ ${#ids[@]} -gt 0 ] || exit 1
chmod -R a+rX "$ROOT"
serve khy-smoke-web "$ROOT"
browser smoke.js container:khy-smoke-web "${ids[@]}" | tee "$WORK/results/smoke.jsonl"
docker rm -f khy-smoke-web >/dev/null
