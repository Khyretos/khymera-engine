#!/usr/bin/env python3
"""Write <pack>/kke-materials.json for each unpacked Unity pack under ROOT:
  {"byName":  {materialName: texture path relative to the pack},
   "byModel": {model path relative to the pack: {fbxMaterialName: texture}}}
byName comes from the pack's .mat files (first albedo-like texture slot),
byModel from the FBX .meta "externalObjects" material remaps, and from the
pack's prefabs: the material a renderer of the model's mesh uses, as
{"*": texture} for the whole model (also given to models in the same folder
that no prefab uses: an animal's rig and animation files). Our own format;
no Unity code is used. Resumable: packs that already have the file are skipped
unless --force.
Our image loader reads no TIFF, so every .tif/.tiff also gets a .png copy
beside it (same name; never overwrites; needs Pillow). The engine prefers
that copy when a model or material names the .tif.
usage: unity_materials.py ROOT [--only NAME ...] [--force]"""
import argparse, os, re, json, time

TEX_KEYS = ('_MainTex', '_BaseMap', '_BaseColorMap', '_MainTexture', '_Albedo',
            '_AlbedoMap', '_Diffuse', '_BaseTexture', '_Texture', '_Color_Map')
GUID = re.compile(r'^guid: ([0-9a-f]{32})', re.M)
REMAP = re.compile(r'type: UnityEngine:Material\s*\n\s*assembly: [^\n]*\n\s*name: ([^\n]*)\n'
                   r'\s*second: \{fileID: -?\d+, guid: ([0-9a-f]{32})')

def read(p):
    try:
        with open(p, encoding='utf-8', errors='replace') as f:
            return f.read()
    except OSError:
        return ''

def convert_tiffs(pack_dir):
    """A .png beside every .tif/.tiff that has none. Returns (written, failed)."""
    try:
        from PIL import Image
    except ImportError:
        return 0, 0
    written = failed = 0
    for dp, _, fs in os.walk(pack_dir):
        for f in fs:
            if not f.lower().endswith(('.tif', '.tiff')):
                continue
            out = os.path.join(dp, os.path.splitext(f)[0] + '.png')
            if os.path.exists(out):
                continue
            try:
                with Image.open(os.path.join(dp, f)) as im:
                    im.convert('RGBA' if 'A' in im.getbands() else 'RGB').save(out)
                written += 1
            except Exception:  # Pillow raises many kinds on files it can't read
                failed += 1
    return written, failed

def pack_materials(pack_dir):
    guid_path, mat_files, fbx_metas = {}, [], []
    for dp, _, fs in os.walk(pack_dir):
        for f in fs:
            if not f.endswith('.meta'):
                continue
            asset = os.path.join(dp, f[:-5])
            m = GUID.search(read(os.path.join(dp, f))[:400])
            if m:
                guid_path[m.group(1)] = asset
            low = f.lower()
            if low.endswith('.mat.meta'):
                mat_files.append((asset, m.group(1) if m else None))
            elif low.endswith('.fbx.meta'):
                fbx_metas.append(os.path.join(dp, f))
    mats, tex_of_guid = {}, {}
    for p, g in mat_files:
        txt = read(p)
        tex = ''
        for key in TEX_KEYS:
            m = re.search(r'- ' + re.escape(key) + r':\s*\n\s*m_Texture: \{fileID: -?\d+, guid: ([0-9a-f]{32})', txt)
            if m and m.group(1) in guid_path and os.path.exists(guid_path[m.group(1)]):
                tex = os.path.relpath(guid_path[m.group(1)], pack_dir)
                break
        if not tex:
            continue
        name = re.search(r'm_Name: (.*)', txt)
        mats[name.group(1).strip() if name else os.path.splitext(os.path.basename(p))[0]] = tex
        if g:
            tex_of_guid[g] = tex
    by_model = {}
    # Prefabs: which material each renderer of a model's mesh shows.
    DOC = re.compile(r'^--- !u!(\d+) &(-?\d+)[^\n]*\n(.*?)(?=^--- |\Z)', re.S | re.M)
    REF = re.compile(r'\{fileID: -?\d+, guid: ([0-9a-f]{32})')
    whole = {}
    for asset in guid_path.values():
        if not asset.lower().endswith('.prefab'):
            continue
        mesh_of, mats_of = {}, {}
        for m in DOC.finditer(read(asset)):
            body = m.group(3)
            go = re.search(r'm_GameObject: \{fileID: (-?\d+)\}', body)
            if not go:
                continue
            mesh = re.search(r'm_Mesh: \{fileID: -?\d+, guid: ([0-9a-f]{32})', body)
            if mesh:
                mesh_of[go.group(1)] = mesh.group(1)
            used = re.search(r'm_Materials:\s*\n((?:\s*- \{[^\n]*\n)+)', body)
            if used:
                mats_of[go.group(1)] = REF.findall(used.group(1))
        for go, mesh in mesh_of.items():
            model = guid_path.get(mesh)
            texs = [tex_of_guid[g] for g in mats_of.get(go, []) if g in tex_of_guid]
            if model and texs and model.lower().endswith('.fbx'):
                whole.setdefault(os.path.relpath(model, pack_dir), []).append((os.path.basename(asset)[:-7], texs[0]))
    # Several prefabs dress one model (Fox Black, Fox Default, Fox Snow):
    # the one named like the model, else a "default" one, else the first.
    def pick(model, dressed):
        stem = os.path.splitext(os.path.basename(model))[0].lower()
        dressed = sorted(dressed)
        for name, tex in dressed:
            if name.lower() == stem:
                return tex
        for name, tex in dressed:
            if 'default' in name.lower():
                return tex
        return dressed[0][1]
    whole = {rel: pick(rel, dressed) for rel, dressed in whole.items()}
    for rel, tex in whole.items():
        by_model.setdefault(rel, {})['*'] = tex
    # Rig and animation files beside a model a prefab uses: the same skin.
    for mp in fbx_metas:
        rel = os.path.relpath(mp[:-5], pack_dir)
        if rel in whole:
            continue
        sib = [t for r, t in whole.items() if os.path.dirname(r) == os.path.dirname(rel)]
        if sib:
            by_model.setdefault(rel, {})['*'] = sib[0]
            continue
        # Else a material named like the model's folder ("Wolf" for Wolf/SKM_Wolf_Animations.fbx).
        folder = os.path.basename(os.path.dirname(rel)).lower()
        named = [t for n, t in mats.items() if n.lower() == folder]
        if named:
            by_model.setdefault(rel, {})['*'] = named[0]
    for mp in fbx_metas:
        remap = {n.strip(): tex_of_guid[g] for n, g in REMAP.findall(read(mp)) if g in tex_of_guid}
        if remap:
            by_model.setdefault(os.path.relpath(mp[:-5], pack_dir), {}).update(remap)
    return mats, by_model

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('root')
    ap.add_argument('--only', nargs='*')
    ap.add_argument('--force', action='store_true')
    ap.add_argument('--budget', type=float, default=0, help='stop after this many seconds (resumable)')
    a = ap.parse_args()
    t0 = time.time()
    for pack in sorted(os.listdir(a.root)):
        pd = os.path.join(a.root, pack)
        out = os.path.join(pd, 'kke-materials.json')
        if not os.path.isdir(pd) or pack.startswith('_') or (a.only and pack not in a.only):
            continue
        if os.path.isdir(pd) and not pack.startswith('_'):
            written, failed = convert_tiffs(pd)
            if written or failed:
                print(f'{pack}: {written} TIFF textures copied to PNG, {failed} unreadable')
        if os.path.exists(out) and not a.force:
            continue
        if a.budget and time.time() - t0 > a.budget:
            print('BUDGET'); return
        mats, by_model = pack_materials(pd)
        with open(out, 'w') as f:
            json.dump({'byName': mats, 'byModel': by_model}, f, indent=1, sort_keys=True)
        print(f'{pack}: {len(mats)} materials with a texture, {len(by_model)} models remapped')
    print('DONE')

if __name__ == '__main__':
    main()
