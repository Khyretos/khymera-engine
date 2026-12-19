#!/bin/bash
# gate_hand_checks.sh [BASE]: the quick checks every patch's gate runs, so a patch that breaks one fails its own gate
# instead of leaving the head broken for the next patch (179adf965: a comment in EditorClipUi.cpp read as a credit, the
# head's check_credits failed and no patch's gate had said so).
#
#   tools/ci/gate_hand_checks.sh            # the checks on the tree as it is; exit 1 if any fails
#   tools/ci/gate_hand_checks.sh BASE       # also on BASE (a commit) in a temporary worktree: a check that fails here
#                                           # but passed on BASE is the patch's ("PATCH BROKE"); one that already
#                                           # failed on BASE is the head's ("BASE ALREADY FAILS"), and is still a failure
#
# The checks: credits (check_credits.py), licences (check_licences.py), generated files (check_generated.py), the C++
# comment ratchet (gen_cpp_api.py --ratchet), std includes (check_std_includes.py), Lua formats (check_lua_formats.py)
# the credits checker's own tests, the complete-art bake check (G121) with its tests, and the manual as a book (book.py
# --strict, as .forgejo/workflows/docs.yml builds the website: a doc without a SUMMARY.md chapter or a link to nowhere
# fails here, G786), the overlay pass's sRGB switch (check_overlay_encoding.py, the darker logo of 14 Dec), the logo
# colour checker's tests, `local a, b = f and f(x)` in any Lua file (K115: the and/or keeps one value), and a call in a
# const member function to a member function with no const version (check_const_calls.py: HARD's G409 build break,
# which only the PC's build found, a gate round later). Python only:
# no build, seconds each.
set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BASE="${1:-}"

CHECKS=(
  "credits|python3 tools/ci/check_credits.py"
  "licences|python3 tools/ci/check_licences.py"
  "generated|python3 tools/ci/check_generated.py"
  "cpp comment ratchet|python3 tools/editor/gen_cpp_api.py --ratchet"
  "std includes|python3 tools/ci/check_std_includes.py"
  "lua formats|python3 tools/ci/check_lua_formats.py"
  "panel style (scroll bars, dividers)|python3 tools/ci/check_panel_style.py"
  "credits tests|python3 tools/ci/test_check_credits.py"
  "overlay encoding|python3 tools/ci/check_overlay_encoding.py"
  "logo colours tests|python3 tools/ci/test_check_logo_colours.py"
  "bake complete (G121)|python3 tools/ci/check_bake_complete.py"
  "bake complete tests|python3 tools/ci/test_check_bake_complete.py"
  'docs book (book.py --strict)|d="$(mktemp -d)"; python3 tools/docs_site/book.py "$d" --strict; r=$?; rm -rf "$d"; exit $r'
  "used models tests|python3 -m unittest discover -s tools/project -p test_used_models.py"
  "lua and/or drops a value (K115)|python3 tools/ci/check_lua_and_multi.py"
  "lua and/or tests|python3 tools/ci/test_check_lua_and_multi.py"
  "const calls (G409)|python3 tools/ci/check_const_calls.py"
  "const calls tests|python3 tools/ci/test_check_const_calls.py"
  "isolation reads and writes (G913)|python3 tools/ci/check_isolation_io.py"
  "isolation reads and writes tests|python3 tools/ci/test_check_isolation_io.py"
  "tools unittests|bash tools/ci/run_tools_unittests.sh"
)

run_all() { # dir -> one "name|0/1" line a check
  local dir="$1"
  for c in "${CHECKS[@]}"; do
    local name="${c%%|*}" cmd="${c#*|}"
    if (cd "$dir" && eval "$cmd" >/dev/null 2>&1); then echo "$name|0"; else echo "$name|1"; fi
  done
}

mapfile -t NOW < <(run_all "$ROOT")
declare -A BEFORE=()
if [ -n "$BASE" ]; then
  TMP="$(mktemp -d)"
  if git -C "$ROOT" worktree add -q --detach "$TMP/base" "$BASE" >/dev/null 2>&1; then
    while IFS= read -r line; do BEFORE["${line%%|*}"]="${line#*|}"; done < <(run_all "$TMP/base")
    git -C "$ROOT" worktree remove --force "$TMP/base" >/dev/null 2>&1
  else
    echo "gate_hand_checks: could not check out $BASE; checking the tree only"
  fi
  rm -rf "$TMP"
fi

fail=0
for line in "${NOW[@]}"; do
  name="${line%%|*}"; rc="${line#*|}"
  if [ "$rc" = 0 ]; then
    echo "PASS  $name"
  else
    fail=1
    if [ -n "$BASE" ] && [ "${BEFORE[$name]:-}" = 0 ]; then echo "FAIL  $name  (PATCH BROKE: it passed on $BASE)"
    elif [ -n "$BASE" ] && [ "${BEFORE[$name]:-}" = 1 ]; then echo "FAIL  $name  (BASE ALREADY FAILS: $BASE fails it too)"
    else echo "FAIL  $name"; fi
  fi
done
[ "$fail" = 0 ] && echo "gate_hand_checks: OK" || echo "gate_hand_checks: FAIL (run the failing check by hand for its message)"
exit "$fail"
