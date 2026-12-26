#!/usr/bin/env python3
"""keep_demos.py FOLDER ID...: keep only these demos in a site's demo files (docs/website/demo, the site's play/game).

Removes every other folder of FOLDER/all, then each pack in FOLDER/p that nothing left asks for. Exits 1, with nothing
removed, when a demo that should stay isn't there. preview.sh uses it for the demos of an earlier site (DEMOS_FROM).
"""

import shutil
import sys
from pathlib import Path


def keep(folder, ids):
    """(demos removed, packs removed) of the site's demo files in folder."""
    demos = {path.name: path for path in (folder / 'all').iterdir() if path.is_dir()}
    missing = sorted(set(ids) - set(demos))
    if missing:
        sys.exit('keep_demos: not in this site: ' + ', '.join(missing))
    gone = sorted(set(demos) - set(ids))
    for name in gone:
        shutil.rmtree(demos[name])
    scripts = ''.join(path.read_text(encoding='utf-8') for path in folder.rglob('*') if path.suffix in ('.js', '.json', '.html'))
    unused = [pack for pack in sorted((folder / 'p').iterdir()) if pack.name not in scripts]
    for pack in unused:
        pack.unlink()
    return gone, [pack.name for pack in unused]


if __name__ == '__main__':
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    demos_gone, packs_gone = keep(Path(sys.argv[1]), sys.argv[2:])
    print(f'keep_demos: {len(sys.argv) - 2} demos stay; left out: {", ".join(demos_gone) or "none"} and {len(packs_gone)} packs')
