#!/usr/bin/env python3
"""Read-only probe of the unpacked Unity packs for the Unity import demo's
look problems: scale, bones, skins, materials. Writes a text report (names
and numbers only, no asset data) so the packs never leave the machine.

usage: unity_probe.py ROOT KHY_MODEL_INFO > report.txt
  ROOT            the unity-store library (assets/unity-store)
  KHY_MODEL_INFO  the built khy_model_info tool (build/bin/tools/khy_model_info)

What it prints, per area:
  - every FBX the demo shows an animal or character from: Unity's import
    settings from its .meta (globalScale, useFileScale, animationType),
    what the FBX says (units, axes, mirrored nodes, blend shapes) and how
    our loader reads it (parts, bounds, skin weights; bones for the
    skeletons that retarget badly);
  - every prefab that places such a model: the scales it sets;
  - every .mat of the animal packs: shader, texture slots, colours.
"""
import glob
import os
import re
import subprocess
import sys

GUID = re.compile(r'^guid: ([0-9a-f]{32})', re.M)


def read(p):
    try:
        with open(p, encoding='utf-8', errors='replace') as f:
            return f.read()
    except OSError:
        return ''


def meta_settings(fbx):
    m = read(fbx + '.meta')
    out = []
    for key in ('globalScale', 'useFileScale', 'useFileUnits', 'fileScale', 'animationType', 'avatarSetup', 'importAnimation',
                'bakeAxisConversion', 'preserveHierarchy', 'optimizeGameObjects', 'importBlendShapes'):
        mm = re.search(r'^\s*' + key + r': ([^\n]*)', m, re.M)
        if mm:
            out.append(f'{key}={mm.group(1).strip()}')
    return ' '.join(out) if out else '(no .meta)'


def model_info(tool, fbx, *flags):
    try:
        r = subprocess.run([tool, fbx, *flags], capture_output=True, text=True, timeout=120)
        lines = r.stdout.splitlines()
    except (OSError, subprocess.TimeoutExpired) as e:
        return [f'  probe failed: {e}']
    # Clip lines: how many and the first few names are enough.
    clips = [l for l in lines if l.startswith("  clip '")]
    keep = [l for l in lines[1:] if not l.startswith("  clip '")]
    if clips:
        keep.append(f'  {len(clips)} clips: ' + ', '.join(c.split("'")[1] for c in clips[:12]) + (' ...' if len(clips) > 12 else ''))
    return keep


def guid_map(pack):
    out = {}
    for meta in glob.glob(os.path.join(pack, '**', '*.meta'), recursive=True):
        mm = GUID.search(read(meta)[:400])
        if mm:
            out[mm.group(1)] = meta[:-5]
    return out


def prefab_scales(prefab, guids, pack):
    text = read(prefab)
    scales = re.findall(r'm_LocalScale: \{x: ([-\d.e]+), y: ([-\d.e]+), z: ([-\d.e]+)\}', text)
    odd = sorted({s for s in scales if s != ('1', '1', '1')})
    mods = re.findall(r'propertyPath: m_LocalScale\.([xyz])\s*\n\s*value: ([-\d.e]+)', text)
    meshes = sorted({os.path.relpath(guids.get(g, g), pack) for g in re.findall(r'm_Mesh: \{fileID: -?\d+, guid: ([0-9a-f]{32})', text)})
    src = sorted({os.path.relpath(guids.get(g, g), pack) for g in re.findall(r'm_SourcePrefab: \{fileID: -?\d+, guid: ([0-9a-f]{32})', text)})
    mats = sorted({os.path.basename(guids.get(g, g)) for g in re.findall(r'- \{fileID: -?\d+, guid: ([0-9a-f]{32}), type: 2\}', text)})
    return odd, mods, meshes, src, mats


def materials(pack, guids, under=None):
    for mat in sorted(glob.glob(os.path.join(pack, '**', '*.mat'), recursive=True)):
        if under and under not in mat:
            continue
        text = read(mat)
        sh = re.search(r'm_Shader: \{fileID: (-?\d+)(?:, guid: ([0-9a-f]{32}))?', text)
        shader = os.path.basename(guids.get(sh.group(2), sh.group(2) or '')) if sh and sh.group(2) else (f'builtin {sh.group(1)}' if sh else '?')
        texs = []
        for name, guid, sx, sy, ox, oy in re.findall(
                r'- (\w+):\s*\n\s*m_Texture: \{fileID: -?\d+, guid: ([0-9a-f]{32})[^\n]*\n\s*m_Scale: \{x: ([-\d.e]+), y: ([-\d.e]+)\}\s*\n\s*m_Offset: \{x: ([-\d.e]+), y: ([-\d.e]+)\}',
                text):
            tex = os.path.basename(guids.get(guid, '?' + guid[:6]))
            extra = '' if (sx, sy, ox, oy) == ('1', '1', '0', '0') else f' scale {sx},{sy} offset {ox},{oy}'
            texs.append(f'{name}={tex}{extra}')
        cols = [f'{n}=({r},{g},{b},{a})' for n, r, g, b, a in
                re.findall(r'- (\w+): \{r: ([-\d.e]+), g: ([-\d.e]+), b: ([-\d.e]+), a: ([-\d.e]+)\}', text)]
        kw = re.search(r'm_ShaderKeywords: ([^\n]*)', text)
        print(f'  mat {os.path.relpath(mat, pack)}: shader {shader}; keywords {kw.group(1).strip() if kw else ""}')
        print(f'      textures: {"; ".join(texs) or "-"}')
        print(f'      colours: {"; ".join(cols) or "-"}')


def section(title):
    print('\n' + '=' * 78 + '\n' + title + '\n' + '=' * 78)


def probe_fbx(tool, pack, fbx, *flags):
    print(f'\n- {os.path.relpath(fbx, pack)}')
    print(f'  unity: {meta_settings(fbx)}')
    for line in model_info(tool, fbx, '--scene', '--skin', *flags):
        print(line)


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    root, tool = sys.argv[1], sys.argv[2]
    packs = {p: os.path.join(root, p) for p in sorted(os.listdir(root)) if os.path.isdir(os.path.join(root, p)) and not p.startswith(('_', '.'))}

    def find_pack(*words):
        for name, path in packs.items():
            if all(w.lower() in name.lower() for w in words):
                return name, path
        return None, None

    # ---- polyperfect animals
    name, pack = find_pack('low poly animated animals')
    if pack:
        section(f'{name}: every animal FBX, then the prefabs')
        guids = guid_map(pack)
        for fbx in sorted(glob.glob(os.path.join(pack, '**', 'Meshes', 'Animals', '**', '*.fbx'), recursive=True)):
            probe_fbx(tool, pack, fbx)
        for prefab in sorted(glob.glob(os.path.join(pack, '**', 'Prefabs', 'Animals', '**', '*.prefab'), recursive=True)):
            odd, mods, meshes, src, mats = prefab_scales(prefab, guids, pack)
            print(f'\n- prefab {os.path.relpath(prefab, pack)}: scales {odd or "all 1"}; scale overrides {mods or "-"}')
            print(f'  meshes {meshes or "-"}; from {src or "-"}; materials {mats or "-"}')

    # ---- MalberS forest animals (and the Animal Controller's own)
    for words in (('poly art',), ('malbers',)):
        name, pack = find_pack(*words)
        if not pack:
            continue
        section(f'{name}: models (with bones), one clip file per animal, prefabs, materials')
        guids = guid_map(pack)
        for models in sorted(glob.glob(os.path.join(pack, '**', 'Models'), recursive=True)):
            for fbx in sorted(glob.glob(os.path.join(models, '**', '*.[fF][bB][xX]'), recursive=True)):
                probe_fbx(tool, pack, fbx, '--bones')
            animal = os.path.dirname(models)
            for sub in ('Animations v2', 'Anims', 'Animations'):
                clips = sorted(glob.glob(os.path.join(animal, sub, '**', '*.[fF][bB][xX]'), recursive=True))
                if clips:
                    walk = [c for c in clips if 'walk' in os.path.basename(c).lower()] or clips
                    probe_fbx(tool, pack, walk[0], '--bones')
                    print(f'  ({len(clips)} clip files in {sub})')
                    break
        for prefab in sorted(glob.glob(os.path.join(pack, '**', '*.prefab'), recursive=True)):
            odd, mods, meshes, src, mats = prefab_scales(prefab, guids, pack)
            if meshes or src:
                print(f'\n- prefab {os.path.relpath(prefab, pack)}: scales {odd or "all 1"}; scale overrides {mods or "-"}')
                print(f'  meshes {meshes or "-"}; from {src or "-"}; materials {mats or "-"}')
        materials(pack, guids)

    # ---- the character clip packs that retarget badly
    for words, limit in ((('fighting',), 4), (('low poly human', 'rpg'), 200), (('human basic',), 3)):
        name, pack = find_pack(*words)
        if not pack:
            continue
        section(f'{name}: skeletons')
        files = sorted(glob.glob(os.path.join(pack, '**', '*.[fF][bB][xX]'), recursive=True))
        models = [f for f in files if not re.search(r'anim|@|motion', os.path.relpath(f, pack), re.I)]
        clips = [f for f in files if f not in models]
        bow = [f for f in clips if 'bowshot' in f.lower()]
        for fbx in (models + bow + clips[:2])[:limit]:
            probe_fbx(tool, pack, fbx, '--bones')
        print(f'  ({len(models)} model files, {len(clips)} clip files)')

    # ---- where a cheetah is
    section('Cheetah, anywhere')
    for p in sorted(glob.glob(os.path.join(root, '**', '*[cC]heetah*'), recursive=True))[:40]:
        print('  ' + os.path.relpath(p, root))
    return 0


if __name__ == '__main__':
    sys.exit(main())
