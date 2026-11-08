#!/usr/bin/env python3
"""Unpack .unitypackage files without Unity (docs/ASSETS.md "Unity Asset Store packs").

A .unitypackage is a gzip tar of GUID folders, each holding `asset` (the
file), `asset.meta` (Unity's import settings) and `pathname` (where it goes).
Every package found under SRC is written to OUT/<package name>/<pathname>,
with its import settings beside it as <pathname>.meta. Files already there
with the right size are skipped, so a run stopped half way can be repeated.

    unpack_unitypackage.py SRC OUT [--only TEXT] [--skip TEXT ...]
"""
import argparse
import os
import shutil
import sys
import tarfile


def clean(path):
    parts = [p for p in path.replace('\\', '/').split('/') if p not in ('', '.', '..')]
    return '/'.join(parts)


def unpack(package, out):
    # Python 3.10's streaming mode ('r|gz') trips over the gzip header of
    # some packages; the seeking mode reads them all.
    paths = {}
    with tarfile.open(package, 'r:gz') as tar:
        for m in tar:
            parts = m.name.lstrip('./').split('/')
            if len(parts) == 2 and parts[1] == 'pathname':
                paths[parts[0]] = tar.extractfile(m).read().decode('utf-8', 'replace').splitlines()[0]
    written = 0
    with tarfile.open(package, 'r:gz') as tar:
        for m in tar:
            parts = m.name.lstrip('./').split('/')
            if len(parts) != 2 or parts[0] not in paths or parts[1] not in ('asset', 'asset.meta'):
                continue
            dst = os.path.join(out, clean(paths[parts[0]]) + ('.meta' if parts[1] == 'asset.meta' else ''))
            if os.path.exists(dst) and os.path.getsize(dst) == m.size:
                continue
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            with tar.extractfile(m) as src, open(dst, 'wb') as f:
                shutil.copyfileobj(src, f, 1 << 20)
            written += 1
    return len(paths), written


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('src')
    ap.add_argument('out')
    ap.add_argument('--only', default='', help='only packages whose path contains this')
    ap.add_argument('--skip', action='append', default=[], help='skip packages whose path contains this')
    a = ap.parse_args()
    found = sorted((os.path.join(d, f) for d, _, fs in os.walk(a.src) for f in fs if f.endswith('.unitypackage')), key=os.path.getsize)
    for package in found:
        rel = os.path.relpath(package, a.src)
        if (a.only and a.only not in rel) or any(s in rel for s in a.skip):
            continue
        name = os.path.basename(package)[:-len('.unitypackage')]
        files, written = unpack(package, os.path.join(a.out, name))
        print(f'{rel}: {files} files, {written} written', flush=True)
    return 0


if __name__ == '__main__':
    sys.exit(main())
