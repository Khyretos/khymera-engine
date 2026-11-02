#!/usr/bin/env python3
"""Exports a game built for the web as a folder that plays in a browser
(P5, docs/WEB.md).

    emcmake cmake --preset web && cmake --build build-web --target starter_game
    tools/packaging/web_export.py --build build-web --game starter_game --out dist/web

writes dist/web/starter_game/ and dist/web/starter_game.zip:

    index.html          the page (tools/packaging/web/index.html)
    kke-isolation.js    cross-origin isolation where the host can't set headers
    kke-saves.js        keeps what the game writes (settings, saves) in the browser
    <game>.js           the engine's JavaScript side
    <game>.wasm.gz      the engine and the game, gzipped
    <game>.data.gz      the game's files (scripts, models, shaders, fonts), gzipped
    <game>.data.js      their loader
    <game>.lateN.gz     big files the game can start without (the CJK and emoji
    <game>.late.json    fonts, then the sky pictures), fetched once it runs, and their list
    THIRD_PARTY_LICENSES.txt, LICENSE.txt

Gzipped, because static hosts (itch.io too) send .wasm and .data as they
are: the page unpacks them itself (DecompressionStream), so a player
downloads ~23 MB before starter_game starts instead of ~90 MB (a build with
the sky pictures: the same, they come later). The late
files follow while they play; until they arrive, Chinese, Japanese and
Korean text and emoji show as boxes and moods show gradient skies (--late
adds files, --early keeps some in the first download, --no-late keeps
everything there).

The zip uploads to itch.io as it is (an HTML game; tick "SharedArrayBuffer
support"). The folder plays from any static host; try it on this machine with
tools/packaging/web/serve.py.

The game's files are what its build copied into bin/ (CMake's
engine_copy_runtime_file), minus other games' folders and executables. Paid
art packs never go in: as tools/packaging/package.sh does, the export refuses
when anything that looks like one is there (cooked files, KKECOOK2, pass).
"""
import argparse
import fnmatch
import gzip
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
WEB = REPO / 'tools' / 'packaging' / 'web'
# Files a desktop build leaves in bin/ that no browser needs.
SKIP_SUFFIXES = {'.log', '.a', '.ini', '.cmake'}
SKIP_DIRS = {'benchmark', 'android-libs'}
# The one FBX that ships (Quaternius' CC0 mannequin, docs/DEPENDENCIES.md).
ALLOWED_FBX = {'assets/animations/UAL1_Standard.fbx'}
# Fetched after the game starts, one batch after the other (big, and the
# game can start without them): 19 MB of CJK glyphs and 11 MB of emoji,
# then the sky pictures (~45 MB; a mood whose picture isn't there yet shows
# its gradient sky). Whoever skipped a missing file tries it again when a
# batch lands (kke::lateFilesArrived: UiModule's fonts, SkyResolver's skies).
LATE_GROUPS = (
    ('fonts', ('assets/fonts/NotoSansCJK-Regular.ttc', 'assets/fonts/NotoColorEmoji.ttf')),
    ('skies', ('assets/skies/*',)),
)


def die(message):
    print(f'web_export.py: error: {message}', file=sys.stderr)
    sys.exit(1)


def emscripten_root():
    root = os.environ.get('KKE_EMSCRIPTEN_ROOT')
    if root:
        return Path(root)
    # Arch's package keeps the tools in /usr/lib/emscripten, off PATH.
    config = shutil.which('em-config') or shutil.which('em-config', path='/usr/lib/emscripten')
    if not config:
        die('em-config not found: run "source <emsdk>/emsdk_env.sh" first, or set KKE_EMSCRIPTEN_ROOT')
    out = subprocess.run([config, 'EMSCRIPTEN_ROOT'], capture_output=True, text=True, check=True).stdout.strip()
    return Path(out)


def looks_paid(rel, path):
    low = rel.lower()
    paid = ('synty' in low or 'polygon' in low or '/sourcefiles/' in f'/{low}' or
            low.endswith(('.fbx', '.unitypackage', '.prefab', '.controller', '.mat')))
    if not paid or rel in ALLOWED_FBX:
        return False
    with open(path, 'rb') as f:
        return f.read(8) != b'KKECOOK2'


def game_files(bin_dir, game):
    """bin/'s files this game reads, as paths relative to bin/."""
    games = {p.name for p in (bin_dir / 'games').iterdir()} if (bin_dir / 'games').is_dir() else set()
    executables = {p.stem for p in bin_dir.glob('*.wasm')}
    picked, paid = [], []
    for path in sorted(bin_dir.rglob('*')):
        if not path.is_file():
            continue
        rel = path.relative_to(bin_dir).as_posix()
        parts = rel.split('/')
        if len(parts) == 1:
            stem = path.name.split('.')[0]
            if stem in executables or path.suffix in ('.js', '.wasm', '.html'):
                continue  # this game's own .js/.wasm go next to the page, others' not at all
        if parts[0] in SKIP_DIRS or path.suffix in SKIP_SUFFIXES:
            continue
        if parts[0] in ('games', 'marketplace') and len(parts) > 1 and parts[1] != game and parts[1] in games | executables:
            continue
        if looks_paid(rel, path):
            paid.append(rel)
            continue
        picked.append(rel)
    if paid:
        die('refusing to export paid/third-party art found in bin/:\n  ' + '\n  '.join(paid))
    return picked


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--build', required=True, help='the web build folder (emcmake cmake --preset web)')
    parser.add_argument('--game', required=True, help='the game target, e.g. starter_game')
    parser.add_argument('--out', required=True, help='where <game>/ and <game>.zip go')
    parser.add_argument('--title', help="the page's title (default: the game's name)")
    parser.add_argument('--late', action='append', metavar='PATTERN',
                        help='more files (relative to bin/, wildcards allowed) to fetch after the game starts')
    parser.add_argument('--early', action='append', metavar='PATTERN',
                        help="files to keep in the first download although they'd come late (the starting mood's sky, say)")
    parser.add_argument('--no-late', action='store_true', help='everything in the first download')
    args = parser.parse_args()

    build = Path(args.build).resolve()
    bin_dir = build / 'bin'
    game = args.game
    if not re.fullmatch(r'[A-Za-z0-9_-]+', game):
        die(f"game '{game}' may only hold letters, digits, '_' and '-'")
    for suffix in ('.js', '.wasm'):
        if not (bin_dir / f'{game}{suffix}').is_file():
            die(f'{bin_dir / (game + suffix)} is missing: build it with cmake --build {args.build} --target {game}')
    if not (bin_dir / 'shaders').is_dir():
        die(f"'{bin_dir}' has no shaders/ folder: is it a web build's bin/ folder?")

    out = Path(args.out).resolve() / game
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    root = emscripten_root()

    # The game's files, packed into one .data file and its loader; the late
    # ones into <game>.late.gz (their bytes one after another) and its list.
    files = game_files(bin_dir, game)
    groups = [] if args.no_late else list(LATE_GROUPS) + ([('extra', tuple(args.late))] if args.late else [])
    early = args.early or []
    late, batches = [], []
    for _, patterns in groups:
        batch = [rel for rel in files if rel not in late and any(fnmatch.fnmatchcase(rel, p) for p in patterns)
                 and not any(fnmatch.fnmatchcase(rel, p) for p in early)]
        if batch:
            late += batch
            batches.append(batch)
    files = [rel for rel in files if rel not in late]
    if batches:
        listing = []
        for i, batch in enumerate(batches, 1):
            name = f'{game}.late{i}.gz'
            entry = {'file': name, 'files': []}
            with gzip.open(out / name, 'wb', compresslevel=9) as z:
                for rel in batch:
                    data = (bin_dir / rel).read_bytes()
                    z.write(data)
                    entry['files'].append({'path': rel, 'size': len(data)})
            listing.append(entry)
        (out / f'{game}.late.json').write_text(json.dumps({'batches': listing}, indent=1), encoding='utf-8')
    with tempfile.TemporaryDirectory() as stage:
        for rel in files:
            dest = Path(stage) / rel
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(bin_dir / rel, dest)
        packager = [sys.executable, str(root / 'tools' / 'file_packager.py'), f'{game}.data',
                    '--preload', f'{stage}@/', f'--js-output={game}.data.js', '--no-node', '--quiet']
        subprocess.run(packager, cwd=out, check=True)

    # The engine and the game. Older Emscriptens write a separate worker script.
    for suffix in ('.js', '.wasm', '.worker.js'):
        src = bin_dir / f'{game}{suffix}'
        if src.is_file():
            shutil.copy2(src, out / src.name)
    # Gzipped: the page unpacks them (index.html), as a static host sends them as they are.
    for name in (f'{game}.wasm', f'{game}.data'):
        with open(out / name, 'rb') as f, gzip.open(out / f'{name}.gz', 'wb', compresslevel=9) as z:
            shutil.copyfileobj(f, z)
        (out / name).unlink()
    title = args.title or game.replace('_', ' ').title()
    page = (WEB / 'index.html').read_text(encoding='utf-8')
    escaped = title.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;')
    sizes = {name: (out / name).stat().st_size for name in (f'{game}.wasm.gz', f'{game}.data.gz')}
    page = page.replace('@TITLE@', escaped).replace('@GAME@', game).replace('@SIZES@', json.dumps(sizes))
    page = page.replace('@LATE@', 'true' if late else 'false')
    (out / 'index.html').write_text(page, encoding='utf-8')
    shutil.copy2(WEB / 'kke-isolation.js', out / 'kke-isolation.js')
    shutil.copy2(WEB / 'kke-saves.js', out / 'kke-saves.js')

    # Licences: ours, and every third-party part linked in, Emscripten's runtime too.
    shutil.copy2(REPO / 'LICENSE', out / 'LICENSE.txt')
    env = dict(os.environ, KKE_EMSCRIPTEN_ROOT=str(root))
    with open(out / 'THIRD_PARTY_LICENSES.txt', 'w', encoding='utf-8') as f:
        subprocess.run(['bash', str(REPO / 'tools' / 'packaging' / 'third_party_licenses.sh'), '--platform', 'web',
                        '--deps', str(build / '_deps')], stdout=f, env=env, check=True)

    archive = out.with_suffix('.zip')
    with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED) as z:
        for path in sorted(out.rglob('*')):
            if path.is_file():
                z.write(path, path.relative_to(out).as_posix())

    sizes = {p.name: p.stat().st_size for p in out.iterdir() if p.is_file()}
    first = sum(size for name, size in sizes.items() if not name.startswith(f'{game}.late'))
    later = sum(size for name, size in sizes.items() if name.startswith(f'{game}.late'))
    print(f'{out}: {len(files)} game files + {len(late)} late; download before it starts {first / 1e6:.1f} MB '
          f'(wasm {sizes[game + ".wasm.gz"] / 1e6:.1f} MB, data {sizes[game + ".data.gz"] / 1e6:.1f} MB gzipped), '
          f'then {later / 1e6:.1f} MB while it runs; zip {archive.stat().st_size / 1e6:.1f} MB')


if __name__ == '__main__':
    main()
