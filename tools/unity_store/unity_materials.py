#!/usr/bin/env python3
"""Write <pack>/kke-materials.json for each unpacked Unity pack under ROOT:
  {"byName":  {materialName: texture path relative to the pack},
   "byModel": {model path relative to the pack: {fbxMaterialName: texture}},
   "parts":   {model path: {part (FBX node) name: texture}},
   "looks":   {model path: {prefab name: {part name or "*": texture}}},
   "matFiles": {.mat path relative to the pack: texture},
   "alpha":   {texture: "opaque" | "cutout" | "blend"}}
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
Materials with no texture get one baked into <pack>/kke-baked/: a palette
shader's 16 colours as a 4x4 grid (MalberS' Color4x4), or a plain _Color.
"parts" is per prefab renderer (a tusk's colour beside the skin's texture).
"matFiles" lets the engine find a material the way Unity's importer does
(a .mat named like the FBX's material in a Materials folder next to the model,
then in each folder above it). "alpha" says what a texture's alpha means to
the materials that show it: Unity draws an Opaque material whole, whatever
the alpha holds (often smoothness), so the engine must not cut holes there.
A texture an alpha-tested material uses is "cutout" even if an opaque one
uses it too; a material whose mode can't be told is left out.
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

COLOUR = re.compile(r'- (\w+): \{r: ([-\d.e]+), g: ([-\d.e]+), b: ([-\d.e]+), a: ([-\d.e]+)\}')

def colours(mat_text):
    """A .mat's colour slots: {name: (r, g, b)}, 0..1 (Unity keeps them sRGB in gamma-space projects)."""
    out = {}
    for n, r, g, b, _ in COLOUR.findall(mat_text):
        try:
            out[n] = tuple(min(1.0, max(0.0, float(x))) for x in (r, g, b))
        except ValueError:
            pass
    return out

def bake_palette(pack_dir, name, cells):
    """<pack>/kke-baked/<name>.png: one colour, or a 4x4 grid of them (Color1
    top left, row by row; 32 px a cell so mip levels keep cells apart).
    Returns its path relative to the pack, or '' without Pillow."""
    try:
        from PIL import Image
    except ImportError:
        return ''
    side = 4 if len(cells) == 16 else 1
    cell = 32 if side == 4 else 4
    img = Image.new('RGB', (side * cell, side * cell))
    for i, c in enumerate(cells[:side * side]):
        x, y = (i % side) * cell, (i // side) * cell
        img.paste(tuple(int(round(v * 255)) for v in c), (x, y, x + cell, y + cell))
    safe = re.sub(r'[^A-Za-z0-9 _.-]', '_', name).strip(' .') or 'unnamed'  # an empty .mat name made '.png'
    out = os.path.join(pack_dir, 'kke-baked', safe + '.png')
    os.makedirs(os.path.dirname(out), exist_ok=True)
    img.save(out)
    return os.path.relpath(out, pack_dir)

ALPHA_KEYWORDS = {'_ALPHATEST_ON': 'cutout', '_ALPHABLEND_ON': 'blend', '_ALPHAPREMULTIPLY_ON': 'blend',
                  '_SURFACE_TYPE_TRANSPARENT': 'blend'}

ALPHA_RANK = {'opaque': 0, '': 1, 'blend': 2, 'cutout': 3}

def floats(mat_text):
    """A .mat's float slots: {name: value}."""
    out = {}
    for n, v in re.findall(r'^\s*- (\w+): (-?[\d.]+(?:e-?\d+)?)\s*$', mat_text, re.M):
        try:
            out[n] = float(v)
        except ValueError:
            pass
    return out

def alpha_mode(mat_text):
    """How Unity draws a .mat's albedo alpha: 'opaque', 'cutout', 'blend', or ''
    when it can't be told (a custom shader with a cut-off slot and no mode)."""
    f = floats(mat_text)
    words = set(re.findall(r'_[A-Z][A-Z0-9_]+', ' '.join(re.findall(r'm_ShaderKeywords: ([^\n]*)', mat_text))))
    valid = re.search(r'm_ValidKeywords:\s*\n((?:\s*- [^\n]*\n)+)', mat_text)
    if valid:
        words |= set(re.findall(r'- (\S+)', valid.group(1)))
    for w, mode in ALPHA_KEYWORDS.items():
        if w in words and mode == 'cutout':
            return 'cutout'
    if any(ALPHA_KEYWORDS.get(w) == 'blend' for w in words):
        return 'blend'
    tag = re.search(r'RenderType: (\w+)', mat_text)
    tag = tag.group(1) if tag else ''
    queue = re.search(r'm_CustomRenderQueue: (-?\d+)', mat_text)
    queue = int(queue.group(1)) if queue else -1
    mode = f.get('_Mode', 0.0)  # built-in Standard: 0 Opaque, 1 Cutout, 2 Fade, 3 Transparent
    if mode == 1 or f.get('_AlphaClip', 0.0) == 1 or tag == 'TransparentCutout' or 2450 <= queue < 3000:
        return 'cutout'
    if mode >= 2 or f.get('_Surface', 0.0) == 1 or tag == 'Transparent' or queue >= 3000:
        return 'blend'
    # The Standard / URP Lit family says its mode in _Mode / _Surface: 0 = Opaque.
    if '_Mode' in f or '_Surface' in f:
        return 'opaque'
    # Another shader: a cut-off slot may mean its own alpha test.
    if '_Cutoff' in f or '_AlphaCutoff' in f:
        return ''
    return 'opaque'

def animal_kind(rel):
    """'SKM_Elephant_Female' for .../SKM_Elephant_Female_Animations.fbx or ..._Rig.fbx."""
    stem = os.path.splitext(os.path.basename(rel))[0]
    return re.sub(r'_(rig|animations?)(_.*)?$', '', stem, flags=re.I).lower()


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
    mats, tex_of_guid, mat_files_tex, alpha = {}, {}, {}, {}
    for p, g in mat_files:
        txt = read(p)
        name = re.search(r'm_Name: (.*)', txt)
        name = name.group(1).strip() if name else os.path.splitext(os.path.basename(p))[0]
        cols = colours(txt)
        tex = ''
        # A palette shader (MalberS' Color4x4) colours by where a part's UVs
        # fall on a 4x4 grid: its own texture (_MainTex) is only a mask.
        if '_Color1' in cols and '_Color16' in cols:
            tex = bake_palette(pack_dir, name, [cols['_Color%d' % i] for i in range(1, 17)])
        if not tex:
            for key in TEX_KEYS:
                m = re.search(r'- ' + re.escape(key) + r':\s*\n\s*m_Texture: \{fileID: -?\d+, guid: ([0-9a-f]{32})', txt)
                if m and m.group(1) in guid_path and os.path.exists(guid_path[m.group(1)]):
                    tex = os.path.relpath(guid_path[m.group(1)], pack_dir)
                    break
        # A plain colour (a tusk, a horn): a small image of that colour.
        if not tex:
            plain = cols.get('_Color') or cols.get('_BaseColor')
            if plain and min(plain) < 0.95:  # white is no colour: the model's own texture stays
                tex = bake_palette(pack_dir, name, [plain])
        if not tex:
            continue
        mats[name] = tex
        mat_files_tex[os.path.relpath(p, pack_dir)] = tex
        # Several materials may show one texture: the one that cuts most wins
        # (cutout over blend over can't-tell over opaque).
        mode = alpha_mode(txt)
        if ALPHA_RANK[mode] >= ALPHA_RANK.get(alpha.get(tex), -1):
            alpha[tex] = mode
        if g:
            tex_of_guid[g] = tex
    by_model = {}
    # Prefabs: which material each renderer of a model's mesh shows.
    DOC = re.compile(r'^--- !u!(\d+) &(-?\d+)[^\n]*\n(.*?)(?=^--- |\Z)', re.S | re.M)
    REF = re.compile(r'\{fileID: -?\d+, guid: ([0-9a-f]{32})')
    whole, dressed_parts = {}, {}
    for asset in guid_path.values():
        if not asset.lower().endswith('.prefab'):
            continue
        mesh_of, mats_of, go_name = {}, {}, {}
        for m in DOC.finditer(read(asset)):
            body = m.group(3)
            if m.group(1) == '1':  # a GameObject: its name is the FBX node's
                nm = re.search(r'm_Name: ([^\n]*)', body)
                if nm:
                    go_name[m.group(2)] = nm.group(1).strip()
                continue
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
                rel = os.path.relpath(model, pack_dir)
                whole.setdefault(rel, []).append((os.path.basename(asset)[:-7], texs[0]))
                # A part names one texture only when all its materials show it:
                # a tree's LOD0 shows bark and leaves, and the bark atlas on
                # the leaves drew coloured squares (task 137b). Its materials
                # then find their textures one by one, as Unity does.
                if go in go_name and len(set(texs)) == 1:
                    dressed_parts.setdefault(rel, {}).setdefault(os.path.basename(asset)[:-7], {})[go_name[go]] = texs[0]
    # Prefabs that place a model as it is with other materials (polyperfect's
    # Bear_Polar from Bear_Grizzly from SKM_Bear_Rig.fbx): a whole-model look.
    SRC = re.compile(r'm_SourcePrefab: \{fileID: -?\d+, guid: ([0-9a-f]{32})')
    MATMOD = re.compile(r'propertyPath: m_Materials\.Array\.data\[\d+\]\s*\n\s*value:[^\n]*\n\s*objectReference: \{fileID: -?\d+, guid: ([0-9a-f]{32})')
    def source_fbx(asset, depth=0):
        if depth > 8:
            return None
        m = SRC.search(read(asset))
        src = guid_path.get(m.group(1)) if m else None
        if not src:
            return None
        if src.lower().endswith('.fbx'):
            return src
        return source_fbx(src, depth + 1) if src.lower().endswith('.prefab') else None
    for asset in guid_path.values():
        if not asset.lower().endswith('.prefab'):
            continue
        texs = [tex_of_guid[g] for g in MATMOD.findall(read(asset)) if g in tex_of_guid]
        fbx = source_fbx(asset) if texs else None
        if fbx:
            rel = os.path.relpath(fbx, pack_dir)
            dressed_parts.setdefault(rel, {}).setdefault(os.path.basename(asset)[:-7], {})['*'] = texs[0]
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
    # A model only prefab variants dress (polyperfect's Elephant_Female from
    # SKM_Elephant_Female_Rig.fbx): its own look, not a sibling's.
    for rel, by_prefab in dressed_parts.items():
        own = [(name, p['*']) for name, p in by_prefab.items() if '*' in p]
        if rel not in whole and own:
            whole[rel] = pick(rel, own)
    # Per part: the parts of the prefab picked the same way.
    parts = {}
    for rel, by_prefab in dressed_parts.items():
        named = {n: p for n, p in by_prefab.items() if '*' not in p}
        if named:
            chosen = pick(rel, [(name, name) for name in named])
            parts[rel] = named[chosen]
    for rel, tex in whole.items():
        by_model.setdefault(rel, {})['*'] = tex
    # Rig and animation files beside a model a prefab uses: the same skin.
    for mp in fbx_metas:
        rel = os.path.relpath(mp[:-5], pack_dir)
        if rel in whole:
            continue
        # The sibling of the same animal first: SKM_Elephant_Female_Animations
        # wears SKM_Elephant_Female_Rig's skin, not SKM_Elephant_Rig's.
        sib = sorted(((animal_kind(r) != animal_kind(rel), r), t) for r, t in whole.items()
                     if os.path.dirname(r) == os.path.dirname(rel))
        if sib:
            by_model.setdefault(rel, {})['*'] = sib[0][1]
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
    # Every prefab's dress of a model: the skins a viewer can pick from.
    looks = {rel: by_prefab for rel, by_prefab in dressed_parts.items() if by_prefab}
    alpha = {t: m for t, m in alpha.items() if m}  # can't tell: the engine's usual rule
    return mats, by_model, parts, looks, mat_files_tex, alpha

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
        mats, by_model, parts, looks, mat_files, alpha = pack_materials(pd)
        with open(out, 'w') as f:
            json.dump({'byName': mats, 'byModel': by_model, 'parts': parts, 'looks': looks,
                       'matFiles': mat_files, 'alpha': alpha}, f, indent=1, sort_keys=True)
        print(f'{pack}: {len(mats)} materials with a texture, {len(by_model)} models remapped, {len(parts)} dressed per part, '
              f'{sum(len(v) for v in looks.values())} prefab looks, '
              f'{sum(1 for v in alpha.values() if v == "opaque")} opaque textures')
    print('DONE')

if __name__ == '__main__':
    main()
