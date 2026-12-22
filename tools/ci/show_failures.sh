#!/usr/bin/env bash
# show_failures.sh TITLE COMMAND...: runs COMMAND and, when it fails, says why as GitHub annotations: they show on the run's
# page without opening the log (and without signing in). A failed Google Test gives one each, up to 9 (GitHub shows 10 per
# step), with what it printed; anything else gives the end of its output. The exit code stays the command's.
set -uo pipefail
title=$1; shift
log=$(mktemp); trap 'rm -f "$log"' EXIT
"$@" 2>&1 | tee "$log"
code=${PIPESTATUS[0]}
[ "$code" -eq 0 ] && exit 0
python3 - "$title" "$code" "$log" <<'PY'
import re, sys

title, code, path = sys.argv[1:]
lines = open(path, encoding="utf-8", errors="replace").read().splitlines()


def say(name, text):
    text = text[-3000:].replace("%", "%25").replace("\r", "").replace("\n", "%0A")
    print(f"::error title={name.replace(',', ' ').replace(':', '.')}::{text or 'no output'}")


failed = []
start = 0
for i, line in enumerate(lines):
    if re.match(r"\[ (RUN  |     OK|  SKIPPED|  PASSED) ", line):
        start = i + 1
    m = re.match(r"\[  FAILED  \] ([\w/]+\.[\w/]+).* \(\d+ ms\)$", line)
    if m:
        failed.append((m[1], "\n".join(lines[max(start, i - 25):i])))
        start = i + 1
for name, text in failed[:8]:
    say(name, text)
if not failed or len(failed) > 8:
    say(f"{title} (exit {code})", "\n".join(lines[-30:]))
PY
exit "$code"
