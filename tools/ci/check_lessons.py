#!/usr/bin/env python3
"""The lessons database is whole (task 155).

    python3 tools/ci/check_lessons.py

Fails when a lesson in docs/lessons/ lacks what, why or how (or a fix lacks
its purpose), sits in the wrong folder, links to a lesson or page that does
not exist, holds something the docs must never hold (an IP address, a port,
a secret, a private machine name), or when docs/lessons/index.json or the
table in docs/lessons/index.md is out of date
(`python3 tools/lessons/lessons.py index` rewrites both).
"""

import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "lessons"))
import lessons  # noqa: E402

if __name__ == "__main__":
    sys.exit(lessons.main(["check"]))
