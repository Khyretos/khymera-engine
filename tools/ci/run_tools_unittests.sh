#!/bin/bash
# run_tools_unittests.sh: every python unittest file under tools/ (test_*.py), one directory at a time (the tests import
# their siblings), so a tool whose test no gate ran (tools/agent G137/G139/G143, tools/docs_site, tools/packaging...) fails here.
# Exit 1 if any directory's tests fail; prints each failing directory and its failing test names.
cd "$(dirname "$0")/../.." || exit 2
rc=0
for d in $(find tools -name 'test_*.py' -printf '%h\n' | sort -u); do
  out=$(cd "$d" && python3 -m unittest discover -s . -p 'test_*.py' 2>&1)
  if ! echo "$out" | tail -n 3 | grep -qE '^OK$'; then
    # tools/agents and a few others print a long report before their summary: look for the unittest summary line
    if echo "$out" | grep -qE '^(FAILED|ERROR)|^(FAIL|ERROR):'; then
      echo "FAILED in $d:"; echo "$out" | grep -E '^(FAIL|ERROR):' | sed 's/^/  /'; rc=1
    fi
  fi
done
exit $rc
