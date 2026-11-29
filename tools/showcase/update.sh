#!/bin/sh
# Rebuild the engine showcase page (showcase/index.html) after a PC batch: every task with its proof,
# plus the Recent work tab (newest batches first, with their pictures and proof tags).
#
#   tools/showcase/update.sh FILES_DIR [SHOWCASE_DIR]
#
# FILES_DIR holds the copies the batch fetched from the project files: TASKS.md, recent-work.json and
# recent-media.tar.p00, .p01, ... with recent-media.sha256 (the list thread refreshes them after every
# green batch). SHOWCASE_DIR defaults to showcase/ in this checkout. Python 3 standard library only;
# open SHOWCASE_DIR/index.html in a browser afterwards.
set -eu
FILES=${1:?usage: tools/showcase/update.sh FILES_DIR [SHOWCASE_DIR]}
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${2:-$HERE/../../showcase}
mkdir -p "$OUT"
if ls "$FILES"/recent-media.tar.p?? >/dev/null 2>&1; then
    (cd "$FILES" && cat recent-media.tar.p?? > recent-media.tar && sha256sum -c --ignore-missing recent-media.sha256)
    tar -xf "$FILES/recent-media.tar" -C "$OUT"
    rm -f "$FILES/recent-media.tar"
fi
python3 "$HERE/build_showcase.py" "$FILES/TASKS.md" "$OUT"
# recent.py reads <project files>/status/recent-work.json: give it that layout.
mkdir -p "$FILES/status"
[ -f "$FILES/recent-work.json" ] && cp "$FILES/recent-work.json" "$FILES/status/recent-work.json"
KHY_PROJECT_FILES="$FILES" python3 "$HERE/recent.py" "$OUT"
echo "showcase: open $OUT/index.html"
