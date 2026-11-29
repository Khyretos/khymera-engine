#!/usr/bin/env python3
"""Read-only report of the skeletons in the Unity packs whose clips don't
retarget onto our mannequin, and of the MalberS animals whose clip files
play wrong: per pack, the first model and the first clip files with their
bones (names, parents, rest places), plus the pack's text files (readmes,
clip lists). Names and numbers only: nothing of the packs leaves the PC.

usage: unity_skeletons.py ROOT KHY_MODEL_INFO > report.txt
"""
import glob
import os
import re
import subprocess
import sys

PACKS = [  # words in the pack folder's name, how many clip files to show
    (('rpg character', 'mecanim'), 2), (('crafting', 'mecanim'), 2), (('everyday',), 2), (('fighter',), 2),
    (('warrior',), 2), (('huge', 'mocap'), 2), (('low poly human',), 2), (('human basic',), 1),
]
TEXT = ('.txt', '.pdf', '.csv', '.md', '.html', '.json', '.rtf', '.doc', '.docx', '.xlsx')


def info(tool, f, *flags):
    try:
        r = subprocess.run([tool, f, *flags], capture_output=True, text=True, timeout=180)
        lines = r.stdout.splitlines()
    except (OSError, subprocess.TimeoutExpired) as e:
        return [f'  failed: {e}']
    clips = [l for l in lines if l.startswith("  clip '")]
    keep = [l for l in lines if not l.startswith("  clip '") and 'clips cut by' not in l]
    if clips:
        keep.append(f'  {len(clips)} clips: ' + ', '.join(c.split("'")[1] for c in clips[:8]))
    return keep


def show(tool, pack, f):
    print(f'\n- {os.path.relpath(f, pack)}')
    meta = f + '.meta'
    if os.path.exists(meta):
        with open(meta, errors='replace') as m:
            t = m.read()
        for key in ('animationType', 'avatarSetup', 'globalScale'):
            mm = re.search(r'^\s*' + key + r': ([^\n]*)', t, re.M)
            if mm:
                print(f'  unity {key}={mm.group(1).strip()}')
    for line in info(tool, f, '--bones', '--scene'):
        print(line)


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    root, tool = sys.argv[1], sys.argv[2]
    packs = sorted(p for p in os.listdir(root) if os.path.isdir(os.path.join(root, p)) and not p.startswith(('_', '.')))
    print('packs:', '; '.join(packs))
    for words, n in PACKS:
        names = [p for p in packs if all(w in p.lower() for w in words)]
        for name in names:
            pack = os.path.join(root, name)
            print('\n' + '=' * 70 + f'\n{name}\n' + '=' * 70)
            files = sorted(glob.glob(os.path.join(pack, '**', '*.[fF][bB][xX]'), recursive=True))
            texts = sorted(f for f in glob.glob(os.path.join(pack, '**', '*'), recursive=True) if f.lower().endswith(TEXT) and 'khy-' not in f)
            print(f'{len(files)} FBX files; text files: ' + ', '.join(os.path.relpath(t, pack) for t in texts[:30]))
            models = [f for f in files if not re.search(r'anim|@|motion|mocap', os.path.relpath(f, pack), re.I)]
            clips = [f for f in files if f not in models]
            for f in (models[:1] + clips[:n]):
                show(tool, pack, f)
    # MalberS: the rabbit and the cougar, model and two clip files each
    for name in [p for p in packs if 'poly art' in p.lower()]:
        pack = os.path.join(root, name)
        for animal in ('Rabbit', 'Cougar', 'Boar', 'Tiger'):
            print('\n' + '=' * 70 + f'\n{name}: {animal}\n' + '=' * 70)
            files = sorted(glob.glob(os.path.join(pack, '**', animal, '**', '*.[fF][bB][xX]'), recursive=True))
            models = [f for f in files if '/Models/' in f and '4x4' not in f and 'Proxy' not in f]
            clips = [f for f in files if '/Anims/' in f or '/Animations' in f]
            walk = [c for c in clips if 'walk' in os.path.basename(c).lower()]
            for f in models[:1] + (walk or clips)[:1]:
                show(tool, pack, f)
                if f in models:
                    for line in info(tool, f, '--skin', '--parts'):
                        if line.startswith(('  skin', '  part', '  mesh')):
                            print(line)
    return 0


if __name__ == '__main__':
    sys.exit(main())
