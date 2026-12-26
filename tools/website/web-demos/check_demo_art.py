#!/usr/bin/env python3
"""check_demo_art.py [--paid DIR]... [--allow DEMO]... FOLDER...: is there paid art in a finished web demo? Exits 1 and
names every file.

What we publish holds only truly free art, but for the demos the owner named (--allow). web_export.py refuses raw paid files, but takes cooked ones when it is given
some (--cooked), so this looks at the finished thing itself. FOLDER is an export (build.sh's $WORK/dist/<demo>) or a
demo's folder as the site serves it; both name every file they hold in <game>.data.js and <game>.late.json.

- In an export the packs can be opened, so every file is read. A file passes when the repository holds the same bytes
  (paid art is never committed), when it is text or a compiled shader, or when FREE names it. Anything else is refused:
  a new free file has to be named here (and in docs/DEPENDENCIES.md) first. Cooked art is refused whatever it is called.
- On the site the packs are encrypted, so only the names are checked.

--paid DIR: a folder of paid art on this machine (assets/synty, say). A packed file with the bytes of one in there is
refused under any name, unless the repository holds it too.
--allow DEMO: this demo (its folder's name, - and _ alike) may bring paid art along, but only cooked: a raw paid file is
refused there too. Exits 2 when a folder has no file list: nothing was checked.
"""

import argparse
import fnmatch
import gzip
import hashlib
import json
import os
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
# Free files the repository doesn't hold (docs/DEPENDENCIES.md has each licence): the sky pictures and the font a build
# fetches, and two pictures of the engine's own theme that demos from before December 2026 have (removed with rmlui_demo).
FREE = ('assets/skies/*.hdr', 'assets/fonts/NotoSansCJK-Regular.ttc', 'ui/assets/arrow_down.png', 'ui/assets/check.png')
# Sound packs whose effects are CC0 (web_export.py checks each file's licence when it adds them).
FREE_SOUNDS = ('assets/sounds/Essentials_Series_NOX_SOUND/*', 'assets/sounds/inteface_sfx_pack_1_ogg/*',
               'assets/sounds/Convenience Store Audio Pack/*/SFX/*')
TEXT = {'', '.json', '.yaml', '.yml', '.lua', '.rml', '.rcss', '.txt', '.md', '.cube', '.tmj', '.tag', '.mtl', '.toml', '.csv'}
PAID_NAMES = re.compile(r'synty|polygon|mixamo|unity-store|/sourcefiles/|\.unitypackage$', re.I)
KIT = re.compile(r'assets/kits/[^/]+\.kit\.json')  # names, roles, tags and sizes of a pack: never a mesh


def listed(folder):
    """[(path, size, bytes or None)] for every file a demo packs, None when the folder has no list of them."""
    scripts, late = sorted(folder.glob('*.data.js')), sorted(folder.glob('*.late.json'))
    if not scripts:
        return None
    found = []
    for script in scripts:
        text = script.read_text(encoding='utf-8')
        starts = [m.end() - 1 for m in re.finditer(r'loadPackage\(\{', text)]
        if not starts:
            return None
        files = json.JSONDecoder().raw_decode(text[starts[-1]:])[0]['files']
        pack = script.with_name(script.name.removesuffix('.js') + '.gz')
        data = gzip.decompress(pack.read_bytes()) if pack.is_file() else None
        for f in files:
            found.append((f['filename'].lstrip('/'), f['end'] - f['start'], None if data is None else data[f['start']:f['end']]))
    for path in late:
        for batch in json.loads(path.read_text(encoding='utf-8'))['batches']:
            pack = folder / batch['file']
            data, at = gzip.decompress(pack.read_bytes()) if pack.is_file() else None, 0
            for f in batch['files']:
                found.append((f['path'].lstrip('/'), f['size'], None if data is None else data[at:at + f['size']]))
                at += f['size']
    return found


def repository():
    """The blob ids and the file names of what the repository holds."""
    out = subprocess.run(['git', '-C', str(REPO), 'ls-files', '-s', '-z'], capture_output=True, check=True).stdout.decode()
    rows = [row.split('\t', 1) for row in out.split('\0') if row]
    return {meta.split()[1] for meta, _ in rows}, {os.path.basename(path) for _, path in rows}


def blob(data):
    return hashlib.sha1(b'blob %d\0' % len(data) + data).hexdigest()


class PaidLibrary:
    """Files of paid art by size, read only when a packed file has the same size."""

    def __init__(self, folders):
        self.by_size, self.sums = {}, {}
        for folder in folders:
            for base, _, names in os.walk(folder):
                for name in names:
                    path = os.path.join(base, name)
                    if os.path.isfile(path):
                        self.by_size.setdefault(os.path.getsize(path), []).append(path)

    def match(self, data):
        for path in self.by_size.get(len(data), []) if data else []:
            if path not in self.sums:
                self.sums[path] = hashlib.sha256(Path(path).read_bytes()).digest()
            if self.sums[path] == hashlib.sha256(data).digest():
                return path
        return None


def why_refused(rel, data, blobs, names, library, allowed=False):
    """The reason a packed file may not be published, or None. allowed: cooked paid art may be in this demo."""
    if allowed and (data is None or data[:8] == b'KHYCOOK2'):
        return None
    if KIT.fullmatch(rel) and (data is None or b'"format":"khy.kit"' in b''.join(data[:256].split())):
        return None
    if PAID_NAMES.search(rel):
        return "a paid pack's name"
    if data is not None:
        if data[:8] == b'KHYCOOK2':
            return 'cooked art'
        if blob(data) in blobs:
            return None
        same = library.match(data)
        if same:
            return f'the same bytes as {same}'
    elif os.path.basename(rel) in names:  # a build puts files under other folders than the repository
        return None
    suffix = os.path.splitext(rel)[1].lower()
    if suffix == '.spv' or any(fnmatch.fnmatchcase(rel, p) for p in FREE + FREE_SOUNDS):
        return None
    if suffix in TEXT and (data is None or b'\0' not in data[:4096]):
        return None
    return 'not in the repository and not on the list of free files'


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--paid', action='append', default=[], metavar='DIR', help='a folder of paid art to compare with')
    parser.add_argument('--allow', action='append', default=[], metavar='DEMO', help='a demo that may hold cooked paid art')
    parser.add_argument('folder', nargs='+', type=Path)
    args = parser.parse_args()
    for folder in args.paid:
        if not os.path.isdir(folder):
            parser.error(f"--paid '{folder}' is not a folder")
    blobs, names = repository()
    library = PaidLibrary(args.paid)
    allow = {demo.replace('_', '-') for demo in args.allow}
    refused = unknown = 0
    for folder in args.folder:
        files = listed(folder)
        if not files:
            print(f'{folder}: no list of files (<game>.data.js), nothing checked')
            unknown += 1
            continue
        allowed = folder.resolve().name.replace('_', '-') in allow
        bad = [(rel, size, why) for rel, size, data in files if (why := why_refused(rel, data, blobs, names, library, allowed))]
        read = 'every file read' if all(data is not None for _, _, data in files) else 'names only'
        print(f'{folder}: {len(files)} files, {read}: ' + (f'{len(bad)} REFUSED' if bad else 'may hold cooked paid art, nothing raw' if allowed else 'no paid art'))
        for rel, size, why in bad:
            print(f'    {rel} ({size} bytes): {why}')
        refused += bool(bad)
    sys.exit(1 if refused else 2 if unknown else 0)


if __name__ == '__main__':
    main()
