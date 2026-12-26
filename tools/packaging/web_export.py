#!/usr/bin/env python3
"""Exports a game built for the web as a folder that plays in a browser
(P5, docs/WEB.md).

    emcmake cmake --preset web && cmake --build build-web --target starter_game
    tools/packaging/web_export.py --build build-web --game starter_game --out dist/web

writes dist/web/starter_game/ and dist/web/starter_game.zip:

    index.html          the page (tools/packaging/web/index.html)
    khy-isolation.js    cross-origin isolation where the host can't set headers
    khy-saves.js        keeps what the game writes (settings, saves) in the browser
    <game>.js           the engine's JavaScript side
    <game>.wasm.gz      the engine and the game, gzipped
    <game>.data.gz      the game's files (scripts, models, shaders, fonts), gzipped
    <game>.data.js      their loader
    <game>.lateN.gz     big files the game can start without (the CJK and emoji fonts, with
    <game>.late.json    --sounds the recorded sounds, then the sky pictures), fetched once it runs, and their list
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
when anything that looks like one is there (cooked files, KHYCOOK2, pass).

--sounds DIR adds recorded sounds: a library tools/sounds/map_sounds.py made from free packs only (docs/WEB.md "Sounds").
The browser downloads these files and anyone may take them, so the export refuses a library with a pack that isn't CC0 for
its effects, or with music from a pack whose music isn't.

--cooked DIR adds art cooked for this build (docs/COOKED_ART.md; khy_cook with the key the web build was made with): DIR's
folders become assets/<folder>/. Every file must be cooked, never raw art, and nothing from Mixamo goes in. Cooking and the
site's locked packs make copying more work, not impossible: the page that opens them has to hold the key.

A New project (a folder with game.json, scripts and its own assets, made in the editor) has no program of its own: it runs
in its host (game.json "host"). `--project DIR --name NAME` packs the host's web build with the project's own files in the
host's place, the same rules as the native export (tools/packaging/export_game.py): the project's folders (scripts/, levels/,
ui/ ...), its root data files (game.json ...) and its assets/ without the licensed pack folders. The browser only has what
is packed, so the page holds nothing of anyone else's.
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

sys.path.insert(0, str(Path(__file__).resolve().parent))
import runtime_layout  # noqa: E402  saves and settings stay out of a web export

REPO = Path(__file__).resolve().parents[2]
WEB = REPO / 'tools' / 'packaging' / 'web'
# Files a desktop build leaves in bin/ that no browser needs.
SKIP_SUFFIXES = {'.log', '.a', '.ini', '.cmake'}
SKIP_DIRS = {'benchmark', 'android-libs'}
# The FBX files that ship (Quaternius' CC0 mannequin, one clip of volume 2's free edition, one body and four farm animals,
# docs/DEPENDENCIES.md).
ALLOWED_FBX = {'assets/animations/UAL1_Standard.fbx', 'assets/animations/UAL2_Starter_RM.fbx',
               'assets/bodies/ubc_female/Superhero_Female_FullBody.fbx'} | {
    f'assets/animals/quaternius/{name}.fbx' for name in ('Cow', 'Horse', 'Pig', 'Sheep')}
# Fetched after the game starts, one batch after the other (big, and the
# game can start without them): 19 MB of CJK glyphs and 11 MB of emoji,
# then the recorded sounds (--sounds), then the sky pictures (~45 MB; a mood
# whose picture isn't there yet shows its gradient sky). Whoever skipped a
# missing file tries it again when a batch lands (khy::lateFilesArrived:
# UiModule's fonts, AudioModule's sounds, SkyResolver's skies).
LATE_GROUPS = (
    ('fonts', ('assets/fonts/NotoSansCJK-Regular.ttc', 'assets/fonts/NotoColorEmoji.ttf')),
    ('sounds', ('assets/sounds/*.flac', 'assets/sounds/*.wav', 'assets/sounds/*.mp3')),
    ('skies', ('assets/skies/*',)),
)


# What a project folder never brings: C++ sources, docs, tools and the like (as export_game.py's NOT_THE_GAMES_FILES).
PROJECT_SKIP_DIRS = {'assets', 'docs', 'src', 'animation', 'tools', 'build', 'tests', 'node_modules', '__pycache__'}
# Licensed art folders of a project's assets/: never raw (the browser has no cooked copy of them yet, so they stay out).
LICENSED_ASSET_FOLDERS = {'synty', 'animations', 'sounds', 'unity-store', 'mixamo', 'zips', 'incoming'}
ROOT_DATA_EXT = {'.json', '.yaml', '.yml', '.toml', '.ini', '.cfg'}


def project_overlay(project, host):
    """{path in the browser's file system: file on disk} for a New project that runs in `host`: everything it holds that the
    game reads, under games/<host>/ (where the host looks for its scripts and data)."""
    base = Path(project)
    target = f'games/{host}'
    found = {}

    def add(path, rel):
        if runtime_layout.personal(rel):  # saves, settings, logs and the assistant's config (it may hold a key) stay here
            return
        found[f'{target}/{rel}'] = path

    for d in sorted(p for p in base.iterdir() if p.is_dir() and p.name not in PROJECT_SKIP_DIRS and not p.name.startswith('.')):
        for f in sorted(d.rglob('*')):
            if f.is_file():
                add(f, f.relative_to(base).as_posix())
    assets = base / 'assets'
    if assets.is_dir():
        for d in sorted(assets.iterdir()):
            if d.name in LICENSED_ASSET_FOLDERS or d.name.startswith('.'):
                continue
            if d.is_dir():
                for f in sorted(d.rglob('*')):
                    if f.is_file():
                        add(f, f.relative_to(base).as_posix())
            elif d.suffix.lower() not in ('.md', '.txt'):
                add(d, f'assets/{d.name}')
    for f in sorted(base.iterdir()):
        if f.is_file() and f.suffix.lower() in ROOT_DATA_EXT:
            add(f, f.name)
    return found


def die(message):
    print(f'web_export.py: error: {message}', file=sys.stderr)
    sys.exit(1)


def emscripten_root():
    root = os.environ.get('KHY_EMSCRIPTEN_ROOT')
    if root:
        return Path(root)
    # Arch's package keeps the tools in /usr/lib/emscripten, off PATH.
    config = shutil.which('em-config') or shutil.which('em-config', path='/usr/lib/emscripten')
    if not config:
        die('em-config not found: run "source <emsdk>/emsdk_env.sh" first, or set KHY_EMSCRIPTEN_ROOT')
    out = subprocess.run([config, 'EMSCRIPTEN_ROOT'], capture_output=True, text=True, check=True).stdout.strip()
    return Path(out)


def looks_paid(rel, path):
    low = rel.lower()
    paid = ('synty' in low or 'polygon' in low or '/sourcefiles/' in f'/{low}' or
            low.endswith(('.fbx', '.unitypackage', '.prefab', '.controller', '.mat')))
    if not paid or rel in ALLOWED_FBX:
        return False
    with open(path, 'rb') as f:
        head = f.read(256)
    # A kit tag file (names, roles, tags, sizes: never a mesh), as tools/packaging/art_guard.sh lets through.
    if re.fullmatch(r'assets/kits/[^/]+\.kit\.json', rel) and b'"format":"khy.kit"' in b''.join(head.split()):
        return False
    return head[:8] != b'KHYCOOK2'


def sound_files(library):
    """{path in the browser's file system: file on disk} for a sound library whose files may be handed out: every pack's
    licence says CC0 (for its effects), and no file is music from a pack whose music isn't."""
    base = Path(library)
    mapping = base / 'sound_events.yaml'
    if not mapping.is_file():
        die(f"--sounds '{base}' has no sound_events.yaml (tools/sounds/map_sounds.py makes one)")
    text = mapping.read_text(encoding='utf-8')
    head, _, events = text.partition('\nevents:')
    licences = dict(re.findall(r'^  "([^"]+)":\n    licence: "([^"]*)"', head, re.M))
    found = {'assets/sounds/sound_events.yaml': mapping}
    wrong = []
    for rel in sorted(set(re.findall(r'^      - "([^"]+)"', events, re.M))):
        licence = licences.get(rel.split('/')[0], '')
        music_apart = 'music' in licence.lower() and '/music/' in f'/{rel.lower()}'
        if not licence.startswith(('CC0', 'SFX CC0')) or music_apart or '..' in rel.split('/'):
            wrong.append(f'{rel} ({licence or "no licence in the mapping"})')
        elif not (base / rel).is_file():
            die(f"--sounds: the mapping names '{rel}', which is not in '{base}'")
        else:
            found[f'assets/sounds/{rel}'] = base / rel
    if wrong:
        die('refusing to export sounds that are not CC0:\n  ' + '\n  '.join(wrong))
    if len(found) == 1:
        die(f"--sounds '{base}': the mapping names no files")
    return found


def cooked_files(folder):
    """{path in the browser's file system: file on disk} for a folder of cooked art (khy_cook's output). Refuses a raw file,
    anything from Mixamo (never public) and sounds (--sounds brings those)."""
    base = Path(folder)
    if not base.is_dir():
        die(f"--cooked folder '{base}' does not exist")
    found, wrong = {}, []
    for path in sorted(base.rglob('*')):
        if not path.is_file():
            continue
        rel = path.relative_to(base).as_posix()
        with open(path, 'rb') as f:
            head = f.read(8)
        if 'mixamo' in rel.lower():
            wrong.append(f'{rel} (Mixamo: never in a public download)')
        elif rel.split('/')[0] == 'sounds':
            wrong.append(f'{rel} (sounds come with --sounds)')
        elif head != b'KHYCOOK2':
            wrong.append(f'{rel} (not cooked)')
        else:
            found[f'assets/{rel}'] = path
    if wrong:
        die('refusing to export these files of --cooked:\n  ' + '\n  '.join(wrong[:40]))
    if not found:
        die(f"--cooked folder '{base}' holds no files")
    return found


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
        if parts[0] in SKIP_DIRS or path.suffix in SKIP_SUFFIXES or runtime_layout.personal(rel):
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
    parser.add_argument('--sounds', metavar='DIR', help='recorded sounds to bring along: a library of CC0 packs (tools/sounds/map_sounds.py)')
    parser.add_argument('--cooked', metavar='DIR', help="art cooked for this build (khy_cook's output folder), added under assets/")
    parser.add_argument('--project', metavar='DIR', help="a New project's folder: it runs in --game (its host), with its own files in the host's place")
    parser.add_argument('--name', help="the export's folder and zip name (default: --game); for a project, its own name")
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

    name = args.name or game
    if not re.fullmatch(r'[A-Za-z0-9_-]+', name):
        die(f"name '{name}' may only hold letters, digits, '_' and '-'")
    out = Path(args.out).resolve() / name
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    root = emscripten_root()

    # The game's files, packed into one .data file and its loader; the late
    # ones into <game>.late.gz (their bytes one after another) and its list.
    files = game_files(bin_dir, game)
    source = {rel: bin_dir / rel for rel in files}
    if args.project:
        proj = Path(args.project).resolve()
        if not (proj / 'game.json').is_file():
            die(f"'{proj}' has no game.json: it is not a project folder")
        mine = f'games/{game}/'
        files = [rel for rel in files if not rel.startswith(mine)]  # the host's own scripts and data make way for the project's
        overlay = project_overlay(proj, game)
        paid = [rel for rel, path in overlay.items() if looks_paid(rel, path)]
        if paid:
            die('refusing to export paid/third-party art found in the project:\n  ' + '\n  '.join(paid))
        source.update(overlay)
        files = sorted(set(files) | set(overlay))
        print(f'{name}: {len(overlay)} file(s) of the project {proj.name} in place of {game} scripts and data', flush=True)
    if args.cooked:
        art = cooked_files(args.cooked)
        source.update(art)  # in place of a raw file of the same name (the free animations, cooked along)
        files = sorted(set(files) | set(art))
        print(f'{name}: {len(art)} cooked art file(s), {sum(p.stat().st_size for p in art.values()) / 1e6:.1f} MB', flush=True)
    if args.sounds:
        sounds = sound_files(args.sounds)
        source.update(sounds)
        files = sorted(set(files) | set(sounds))
        print(f'{name}: {len(sounds) - 1} recorded sound(s) from {Path(args.sounds).name}', flush=True)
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
                    data = source[rel].read_bytes()
                    z.write(data)
                    entry['files'].append({'path': rel, 'size': len(data)})
            listing.append(entry)
        (out / f'{game}.late.json').write_text(json.dumps({'batches': listing}, indent=1), encoding='utf-8')
    with tempfile.TemporaryDirectory() as stage:
        for rel in files:
            dest = Path(stage) / rel
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source[rel], dest)
        if args.project:  # whose folder holds this game's game.json and scripts (khy RuntimeFolder)
            (Path(stage) / 'project').write_text(f'games/{game}\n', encoding='utf-8')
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
    shutil.copy2(WEB / 'khy-isolation.js', out / 'khy-isolation.js')
    shutil.copy2(WEB / 'khy-saves.js', out / 'khy-saves.js')

    # Licences: ours, and every third-party part linked in, Emscripten's runtime too.
    shutil.copy2(REPO / 'LICENSE', out / 'LICENSE.txt')
    if args.sounds and (Path(args.sounds) / 'SOUND_CREDITS.txt').is_file():
        shutil.copy2(Path(args.sounds) / 'SOUND_CREDITS.txt', out / 'SOUND_CREDITS.txt')
    env = dict(os.environ, KHY_EMSCRIPTEN_ROOT=str(root))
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
