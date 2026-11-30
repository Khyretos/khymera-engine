#!/usr/bin/env bash
# trace.sh TARGET: a demo that stops in the browser: relink its web build with function names into a copy, start it in
# Firefox and print every page error with its stack ($WORK/results/trace-TARGET.txt). Run build.sh TARGET first.
# TRACE_FLAGS: the extra link flags; "--profiling-funcs" alone keeps the released build's behaviour, names added.
. "$(dirname "$0")/common.sh"
TRACE_FLAGS=${TRACE_FLAGS:---profiling-funcs -sASSERTIONS=1}
t=${1:?usage: trace.sh TARGET}; id=$(site_id "$t"); B=build-web
rm -rf "$WORK/trace-dist/$t" && mkdir -p "$WORK/trace-dist" "$WORK/results" && chmod 777 "$WORK/results" && cp -r "$WORK/dist/$t" "$WORK/trace-dist/$t"
in_emsdk "mkdir -p /work/out/trace-link && cmd=\$(ninja -C $B -t commands $t | tail -1) && new=\$(echo \"\$cmd\" | sed \"s# -o bin/$t.js # -o /work/out/trace-link/$t.js $TRACE_FLAGS #\") && cd $B && eval \"\$new\"" > "$WORK/results/trace-link.log" 2>&1
cp "$WORK/trace-link/$t.js" "$WORK/trace-dist/$t/$t.js" && gzip -9 -c "$WORK/trace-link/$t.wasm" > "$WORK/trace-dist/$t/$t.wasm.gz"
ROOT=$WORK/trace-root; rm -rf "$ROOT"; mkdir -p "$ROOT/play/game/all"
python3 "$SRC/tools/packaging/web/site_demo.py" "$WORK/trace-dist/$t" "$ROOT/play/game/all/$id" > /dev/null
chmod -R a+rX "$ROOT"; serve khy-trace-web "$ROOT"
browser crash.js container:khy-trace-web "$id" | tee "$WORK/results/trace-$t.txt"
docker rm -f khy-trace-web >/dev/null
