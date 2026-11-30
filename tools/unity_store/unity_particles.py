#!/usr/bin/env python3
"""Unity particle prefabs -> khymera-engine particle effects (docs/ASSETS.md "Unity Asset Store packs").

Reads every .prefab under an unpacked Unity pack that holds ParticleSystem
components and writes, at the pack's root:

  khy-effects.json         effect name -> effect, the format khy::ParticleLibrary
                           loads (docs/PARTICLE_EFFECTS.md)
  khy-effects-report.json  per effect: where it came from, what each Unity
                           particle system became and what could not come along

Our particles are procedural (smoke, spark, glow, flake, ring) with no
texture sheets, so this is a translation, not a copy: each Unity system
becomes one layer whose kind is picked from its renderer (stretched
billboards are sparks, additive glows are glows, smoke/dust/fog textures
are smoke, debris/meshes are flakes, rings/shockwaves are rings) and whose
numbers come from its modules (lifetime, speed, size, colour, gravity,
emission rate and bursts, shape, size/colour/alpha over life, noise,
rotation, collision, trails, death sub-emitters). No Unity code is used.

    unity_particles.py PACK_DIR [PACK_DIR ...]   # needs PyYAML
"""
import json
import math
import os
import re
import sys

import yaml

try:  # optional: only to keep a texture's colour
    from PIL import Image
except ImportError:  # pragma: no cover
    Image = None


class _Loader(yaml.SafeLoader):
    pass


_Loader.add_multi_constructor('tag:unity3d.com', lambda l, s, n: l.construct_mapping(n, deep=True))


def unity_docs(path):
    """fileID -> (class id, type name, body) for a Unity YAML file."""
    try:
        text = open(path, encoding='utf-8', errors='replace').read()
    except OSError:
        return {}
    out = {}
    for m in re.finditer(r'^--- !u!(\d+) &(-?\d+)[^\n]*\n(.*?)(?=^--- |\Z)', text, re.S | re.M):
        try:
            d = yaml.load(m.group(3), Loader=_Loader)
        except yaml.YAMLError:
            continue
        if isinstance(d, dict) and d:
            k = next(iter(d))
            out[int(m.group(2))] = (int(m.group(1)), k, d[k] or {})
    return out


# ---- Unity value types ----------------------------------------------------

def curve_at(curve, t):
    """An AnimationCurve at t (0..1), keys joined by straight lines."""
    keys = (curve or {}).get('m_Curve') or []
    if not keys:
        return 1.0
    keys = sorted(keys, key=lambda k: k.get('time', 0.0))
    if t <= keys[0].get('time', 0.0):
        return float(keys[0].get('value', 0.0))
    for a, b in zip(keys, keys[1:]):
        ta, tb = a.get('time', 0.0), b.get('time', 0.0)
        if t <= tb:
            f = 0.0 if tb <= ta else (t - ta) / (tb - ta)
            return float(a.get('value', 0.0)) + (float(b.get('value', 0.0)) - float(a.get('value', 0.0))) * f
    return float(keys[-1].get('value', 0.0))


def minmax_range(mm, t=0.0):
    """A MinMaxCurve's (low, high) at t: constant, curve, two curves or two constants."""
    if not isinstance(mm, dict):
        return (float(mm or 0.0),) * 2
    state = mm.get('minMaxState', 0)
    s = float(mm.get('scalar', 0.0))
    if state == 0:
        return (s, s)
    if state == 1:
        v = s * curve_at(mm.get('maxCurve'), t)
        return (v, v)
    if state == 2:
        a, b = s * curve_at(mm.get('minCurve'), t), s * curve_at(mm.get('maxCurve'), t)
        return (min(a, b), max(a, b))
    lo = float(mm.get('minScalar', 0.0))
    return (min(lo, s), max(lo, s))


def minmax_curve_samples(mm, n=8):
    """A MinMaxCurve over life as n multipliers (the max curve; 1 when constant)."""
    if not isinstance(mm, dict) or mm.get('minMaxState', 0) in (0, 3):
        return []
    return [round(curve_at(mm.get('maxCurve'), i / (n - 1)), 3) for i in range(n)]


def rgba(c):
    c = c or {}
    return [float(c.get('r', 1.0)), float(c.get('g', 1.0)), float(c.get('b', 1.0)), float(c.get('a', 1.0))]


def gradient_at(g, t):
    g = g or {}
    nc, na = int(g.get('m_NumColorKeys', 2)), int(g.get('m_NumAlphaKeys', 2))
    ck = [(g.get(f'ctime{i}', 0) / 65535.0, rgba(g.get(f'key{i}'))[:3]) for i in range(max(1, nc))]
    ak = [(g.get(f'atime{i}', 0) / 65535.0, rgba(g.get(f'key{i}'))[3]) for i in range(max(1, na))]

    def lerp(keys, t):
        keys = sorted(keys, key=lambda k: k[0])
        if t <= keys[0][0]:
            return keys[0][1]
        for (ta, va), (tb, vb) in zip(keys, keys[1:]):
            if t <= tb:
                f = 0.0 if tb <= ta else (t - ta) / (tb - ta)
                if isinstance(va, list):
                    return [x + (y - x) * f for x, y in zip(va, vb)]
                return va + (vb - va) * f
        return keys[-1][1]
    return lerp(ck, t) + [lerp(ak, t)]


def minmax_colors(mg):
    """A MinMaxGradient's start colours (one, or the two it picks between)."""
    mg = mg or {}
    state = mg.get('minMaxState', 0)
    if state == 0:
        return [rgba(mg.get('maxColor'))]
    if state == 1:
        return [gradient_at(mg.get('maxGradient'), 0.0)]
    if state == 2:
        return [rgba(mg.get('minColor')), rgba(mg.get('maxColor'))]
    if state == 3:
        return [gradient_at(mg.get('minGradient'), 0.0), gradient_at(mg.get('maxGradient'), 0.0)]
    return [gradient_at(mg.get('maxGradient'), x) for x in (0.0, 0.5, 1.0)]  # random colour from a gradient


def quat_rotate(q, v):
    x, y, z, w = q
    # v' = q v q*
    ix = w * v[0] + y * v[2] - z * v[1]
    iy = w * v[1] + z * v[0] - x * v[2]
    iz = w * v[2] + x * v[1] - y * v[0]
    iw = -x * v[0] - y * v[1] - z * v[2]
    return [ix * w + iw * -x + iy * -z - iz * -y,
            iy * w + iw * -y + iz * -x - ix * -z,
            iz * w + iw * -z + ix * -y - iy * -x]


def quat_mul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return [aw * bx + ax * bw + ay * bz - az * by,
            aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw,
            aw * bw - ax * bx - ay * by - az * bz]


def euler_quat(deg):
    """Unity euler (degrees, applied Z, X, Y) as a quaternion."""
    x, y, z = (math.radians(float(d)) / 2 for d in deg)
    qx = [math.sin(x), 0, 0, math.cos(x)]
    qy = [0, math.sin(y), 0, math.cos(y)]
    qz = [0, 0, math.sin(z), math.cos(z)]
    return quat_mul(qy, quat_mul(qx, qz))


# ---- one pack -----------------------------------------------------------

class Pack:
    def __init__(self, root):
        self.root = root
        self.guid_path = {}
        for d, _, files in os.walk(root):
            for f in files:
                if f.endswith('.meta'):
                    p = os.path.join(d, f)
                    try:
                        head = open(p, encoding='utf-8', errors='replace').read(300)
                    except OSError:
                        continue
                    m = re.search(r'^guid: ([0-9a-f]{32})', head, re.M)
                    if m:
                        self.guid_path[m.group(1)] = p[:-5]
        self._mats = {}
        self.texture_path = {}  # texture file name -> its path in the pack

    def material(self, ref):
        """(material name, shader name, main texture name, tint rgba) for a material reference."""
        guid = (ref or {}).get('guid')
        if not guid:
            return ('', '', '', [1, 1, 1, 1])
        if guid in self._mats:
            return self._mats[guid]
        path = self.guid_path.get(guid, '')
        info = (os.path.splitext(os.path.basename(path))[0] if path else 'builtin', '', '', [1, 1, 1, 1])
        if path.endswith('.mat'):
            for _, typ, body in unity_docs(path).values():
                if typ != 'Material':
                    continue
                shader = body.get('m_Shader') or {}
                sp = self.guid_path.get(shader.get('guid', ''), '')
                shader_name = os.path.basename(sp) if sp else str(shader.get('fileID', ''))
                tex, tint = '', [1, 1, 1, 1]
                props = body.get('m_SavedProperties') or {}
                for entry in props.get('m_TexEnvs') or []:
                    for k, v in (entry or {}).items():
                        g = ((v or {}).get('m_Texture') or {}).get('guid')
                        if g and k in ('_MainTex', '_BaseMap', '_BaseColorMap', '_MainTexture', '_Albedo') and not tex:
                            tex = os.path.basename(self.guid_path.get(g, ''))
                            self.texture_path[tex] = self.guid_path.get(g, '')
                for entry in props.get('m_Colors') or []:
                    for k, v in (entry or {}).items():
                        if k in ('_TintColor', '_Color', '_BaseColor'):
                            tint = rgba(v)
                kw = ' '.join(body.get('m_ShaderKeywords', '') if isinstance(body.get('m_ShaderKeywords'), str) else [])
                info = (body.get('m_Name', info[0]), shader_name + ' ' + kw, tex, tint)
        self._mats[guid] = info
        return info


def texture_hue(path):
    """A texture's colour, weighted by its alpha and brightness, scaled so
    its brightest channel is 1 (the hue, not how bright it is), or None
    when it can't be read or is grey (a grey texture changes nothing)."""
    if not Image or not path or not os.path.isfile(path):
        return None
    try:
        with Image.open(path) as im:
            im.draft('RGBA', (64, 64))
            small = im.convert('RGBA').resize((32, 32))
    except Exception:  # Pillow raises many kinds on files it half-reads
        return None
    acc, weight = [0.0, 0.0, 0.0], 0.0
    data = small.tobytes()
    for i in range(0, len(data), 4):
        r, g, b, a = data[i], data[i + 1], data[i + 2], data[i + 3]
        w = (a / 255.0) * (max(r, g, b) / 255.0)
        acc = [acc[0] + r * w, acc[1] + g * w, acc[2] + b * w]
        weight += w
    if weight <= 1e-6:
        return None
    top = max(acc)
    hue = [c / top for c in acc]
    if min(hue) > 0.85:
        return None
    return [round(c, 3) for c in hue]


SMOKE_WORDS = ('smoke', 'dust', 'fog', 'steam', 'cloud', 'mist', 'gas', 'puff', 'haze', 'soot')
FLAKE_WORDS = ('debris', 'rock', 'leaf', 'leaves', 'shard', 'chunk', 'stone', 'pebble', 'splinter', 'confetti', 'paper', 'feather', 'glass', 'snow')
RING_WORDS = ('ring', 'shockwave', 'wave', 'circle', 'ripple', 'halo')
SPARK_WORDS = ('spark', 'ember', 'streak', 'trail', 'line', 'rain', 'drop', 'bullet', 'tracer')
GLOW_WORDS = ('fire', 'flame', 'glow', 'flare', 'flash', 'light', 'magic', 'plasma', 'energy', 'star', 'orb', 'spark', 'electric', 'lightning', 'heal', 'aura')


def pick_kind(render_mode, mat_name, shader, tex, system_name):
    words = ' '.join((mat_name, tex, system_name)).lower()
    additive = 'add' in shader.lower() or 'additive' in words
    if render_mode == 1:
        return 'spark', 'stretched billboard'
    if render_mode == 4:
        return 'flake', 'mesh particles shown as tumbling flakes'
    if render_mode == 2 or any(w in words for w in RING_WORDS):
        return 'ring', 'ring/shockwave texture or flat billboard'
    if any(w in words for w in SMOKE_WORDS):
        return 'smoke', 'smoke/dust texture'
    if any(w in words for w in FLAKE_WORDS):
        return 'flake', 'debris/leaf texture'
    if any(w in words for w in SPARK_WORDS) and not additive:
        return 'spark', 'spark/ember texture'
    if additive or any(w in words for w in GLOW_WORDS):
        return 'glow', 'additive or fire/glow material'
    return 'smoke', 'alpha-blended billboard'


def r3(x):
    return round(float(x), 3)


def convert_system(pack, docs, ps_id, ps, rot_of, sub_name):
    """One ParticleSystem -> (layers, notes, death sub-emitter ids)."""
    notes, dropped = [], []
    go = docs.get(ps.get('m_GameObject', {}).get('fileID'), (0, '', {}))[2]
    name = go.get('m_Name', 'system')
    renderer = next((b for (cls, typ, b) in docs.values() if typ == 'ParticleSystemRenderer' and b.get('m_GameObject', {}).get('fileID') == ps.get('m_GameObject', {}).get('fileID')), {})
    mats = renderer.get('m_Materials') or [{}]
    mat_name, shader, tex, tint = pack.material(mats[0] if mats else {})
    render_mode = int(renderer.get('m_RenderMode', 0) or 0)
    if renderer.get('m_Enabled', 1) == 0:
        return [], [f'{name}: renderer off (only feeds sub-emitters)'], []
    kind, why = pick_kind(render_mode, mat_name, shader, tex, name)
    # Our particles draw no textures, but Unity's colour is the tint times
    # the texture: keep the texture's hue (an orange fire sheet under a
    # white tint is orange, not white).
    hue = texture_hue(pack.texture_path.get(tex, ''))
    if hue:
        tint = [tint[0] * hue[0], tint[1] * hue[1], tint[2] * hue[2], tint[3]]

    init = ps.get('InitialModule') or {}
    life = minmax_range(init.get('startLifetime'))
    speed = minmax_range(init.get('startSpeed'))
    size = minmax_range(init.get('startSize'))
    colors = minmax_colors(init.get('startColor'))
    gravity = minmax_range(init.get('gravityModifier'))
    length = float(ps.get('lengthInSec', 1.0) or 1.0)
    looping = bool(ps.get('looping', 0))
    delay = minmax_range(ps.get('startDelay'))[0]

    L = {'kind': kind}
    L['life'] = [r3(max(0.02, life[0])), r3(max(0.02, life[1]))]
    L['speed'] = [r3(max(0.0, speed[0])), r3(max(0.0, speed[1]))]
    L['radius'] = [r3(max(0.002, size[0] / 2)), r3(max(0.002, size[1] / 2))]
    hdr = kind in ('spark', 'glow', 'ring')
    boost = 4.0 if hdr else 1.0
    L['colors'] = [[r3(c[i] * tint[i] * boost) for i in range(3)] for c in colors]
    alpha = max(0.05, min(1.0, colors[0][3] * tint[3]))
    if not hdr:
        L['opacity'] = r3(alpha)
    L['rise'] = r3(-9.81 * (gravity[0] + gravity[1]) / 2)
    L['drag'] = 0.2
    L['growth'] = 0.0
    if delay > 0:
        L['delay'] = r3(delay)

    # Emission: a steady rate and/or bursts.
    em = ps.get('EmissionModule') or {}
    rate = minmax_range(em.get('rateOverTime') or em.get('rate'))[1] if em.get('enabled', 1) else 0.0
    bursts = []
    if em.get('enabled', 1):
        for b in em.get('m_Bursts') or []:
            if 'countCurve' in b:
                c = sum(minmax_range(b.get('countCurve'))) / 2
            else:
                c = (float(b.get('minCount', 0)) + float(b.get('maxCount', 0))) / 2
            cycles = int(b.get('cycleCount', 1) or 1)
            interval = float(b.get('repeatInterval', 0.01) or 0.01)
            for k in range(min(max(cycles, 1), 6)):
                bursts.append((float(b.get('time', 0.0)) + k * interval, c))
            if cycles > 6 or cycles == 0:
                notes.append(f'{name}: a burst repeating {"forever" if cycles == 0 else cycles} times kept as 6')
    if rate > 0:
        L['rate'] = r3(rate)
        if not looping:
            L['duration'] = r3(length)
    if rate <= 0 and not bursts:
        notes.append(f'{name}: emits nothing on its own')

    # Shape: where particles are born and which way they go.
    sh = ps.get('ShapeModule') or {}
    up = True
    if sh.get('enabled', 0):
        st = int(sh.get('type', 4))
        radius = float((sh.get('radius') or {}).get('value', sh.get('radius', 1.0)) if isinstance(sh.get('radius'), dict) else sh.get('radius', 1.0) or 0.0)
        angle = float(sh.get('angle', 25.0) or 0.0)
        scale = sh.get('m_Scale') or {'x': 1, 'y': 1, 'z': 1}
        if st in (0, 1):
            L['spread'], L['jitter'] = 180, r3(radius)
        elif st in (2, 3):
            L['spread'], L['jitter'] = 90, r3(radius)
        elif st in (4, 7, 8, 9):
            L['spread'], L['jitter'] = r3(max(1.0, angle)), r3(radius)
        elif st in (5, 15, 16):
            L['box'] = [r3(float(scale.get('x', 1)) / 2), r3(float(scale.get('y', 1)) / 2), r3(float(scale.get('z', 1)) / 2)]
            L['spread'] = 10
        elif st in (10, 11, 17):
            L['spread'], L['jitter'] = 90, r3(radius)
        elif st in (12, 18):
            L['box'] = [r3(radius), 0.0, r3(radius if st == 18 else 0.0)]
            L['spread'] = 10
        else:
            L['spread'], L['jitter'] = 180, 0.3
            dropped.append(f'{name}: emits from a mesh: shown as a 0.3 m ball')
        # Cones emit along the shape's +Z, turned by its own rotation and the object's.
        q = quat_mul(rot_of(ps.get('m_GameObject', {}).get('fileID')), euler_quat([(sh.get('m_Rotation') or {}).get(a, 0) for a in 'xyz']))
        d = quat_rotate(q, [0.0, 0.0, 1.0])
        up = d[1] > 0.5
        if d[1] < -0.5:
            # Straight down (rain, a shower): around up, at a negative speed.
            L['speed'] = [r3(-L['speed'][1]), r3(-L['speed'][0])]
            up = True
            notes.append(f'{name}: pointed down: plays around up at a negative speed')
        elif not up and st in (4, 7, 8, 9):
            notes.append(f'{name}: pointed sideways: plays around the spot\'s normal')
    else:
        L['spread'] = 180 if speed[1] > 0 else 0
    L['up'] = up

    # Over life: size, colour and alpha; spin; noise; forces; collision; trails.
    sz = ps.get('SizeModule') or {}
    if sz.get('enabled', 0):
        s = minmax_curve_samples(sz.get('curve'))
        if s:
            L['sizeOverLife'] = s
    col = ps.get('ColorModule') or {}
    if col.get('enabled', 0):
        g = (col.get('gradient') or {})
        grad = g.get('maxGradient') if g.get('minMaxState', 1) in (1, 3) else None
        if grad:
            samples = [gradient_at(grad, i / 7) for i in range(8)]
            # Unity multiplies the start colour by the gradient; ours replaces it.
            L['colorOverLife'] = [[r3(c[i] * colors[0][i] * tint[i] * boost) for i in range(3)] for c in samples]
            L['opacityOverLife'] = [r3(c[3]) for c in samples]
    elif not hdr:
        L['opacityOverLife'] = [1, 1, 1, 0.6, 0]
    rotm = ps.get('RotationModule') or {}
    if rotm.get('enabled', 0):
        lo, hi = minmax_range(rotm.get('curve') or rotm.get('z'))
        L['spin'] = [r3(lo), r3(hi)]
    noise = ps.get('NoiseModule') or {}
    if noise.get('enabled', 0):
        strength = minmax_range(noise.get('strength'))[1]
        freq = float(noise.get('frequency', 0.5) or 0.5)
        L['turbulence'] = r3(strength * 2.0)
        L['turbulenceSize'] = r3(min(10.0, max(0.2, 1.0 / max(freq, 0.01))))
    force = ps.get('ForceModule') or {}
    if force.get('enabled', 0):
        L['rise'] = r3(L['rise'] + sum(minmax_range(force.get('y'))) / 2)
    vel = ps.get('VelocityModule') or {}
    if vel.get('enabled', 0):
        vy = sum(minmax_range(vel.get('y'))) / 2
        if abs(vy) > 1e-3:
            L['speed'] = [r3(max(0.0, L['speed'][0] + vy)), r3(max(0.0, L['speed'][1] + vy))]
            L['up'] = vy > 0 or L['up']
            notes.append(f'{name}: velocity over life ({vy:.2f} m/s up) added to its speed')
        orb = minmax_range(vel.get('orbitalY'))[1] if vel.get('orbitalY') else 0.0
        if abs(orb) > 1e-3:
            L['vortex'] = r3(orb)
    clamp = ps.get('ClampVelocityModule') or {}
    if clamp.get('enabled', 0):
        L['drag'] = r3(max(0.2, float(clamp.get('dampen', 0.1) or 0.1) * 10))
    if (ps.get('CollisionModule') or {}).get('enabled', 0):
        L['collide'] = True
    trail = ps.get('TrailModule') or {}
    if trail.get('enabled', 0):
        L['trail'] = r3(min(1.0, minmax_range(trail.get('lifetime'))[1] * (L['life'][0] + L['life'][1]) / 2))
        L['trailWidth'] = r3(max(0.1, minmax_range(trail.get('widthOverTrail'))[1]))
    if (ps.get('UVModule') or {}).get('enabled', 0):
        dropped.append(f'{name}: texture sheet animation (no textures here: procedural {kind})')
    if (ps.get('LightsModule') or {}).get('enabled', 0):
        dropped.append(f'{name}: a light per particle')
    if render_mode == 4:
        dropped.append(f'{name}: particle meshes')
    if kind == 'flake':
        L['shape'] = 'shard'
        L['flip'] = [-8, 8]
    if kind == 'spark':
        L['stretch'] = 0.03
    if kind == 'ring':
        L['flat'] = True
        L['thickness'] = 0.15
        if 'sizeOverLife' not in L:  # Unity grows rings with a size curve; without one, spread out
            L['growth'] = r3(max(L['radius'][1] * 2, 1.0))

    death = []
    sub = ps.get('SubModule') or {}
    if sub.get('enabled', 0):
        for s in sub.get('subEmitters') or []:
            ref = (s.get('emitter') or {}).get('fileID')
            if s.get('type', 0) == 2 and ref:
                death.append(ref)
                L['onDeath'] = sub_name(ref)
            elif ref:
                dropped.append(f'{name}: a sub-emitter on {"birth" if s.get("type", 0) == 0 else "collision"}')

    layers = []
    base = dict(L)
    if bursts:
        for t, c in bursts:
            b = dict(base)
            b.pop('rate', None)
            b.pop('duration', None)
            b['count'] = r3(max(1.0, c))
            b['delay'] = r3(base.get('delay', 0.0) + t)
            if not b['delay']:
                b.pop('delay')
            layers.append(b)
    if rate > 0:
        layers.append(base)
    info = {'system': name, 'kind': kind, 'why': why, 'material': mat_name, 'texture': tex}
    if hue:
        info['textureColour'] = hue
    return [(layers, info)], notes + dropped, death


def convert_prefab(pack, path):
    docs = unity_docs(path)
    systems = {fid: body for fid, (cls, typ, body) in docs.items() if typ == 'ParticleSystem'}
    if not systems:
        return None
    # Each object's world rotation (Transform m_Father chains).
    tr_of_go = {}
    for fid, (cls, typ, body) in docs.items():
        if typ in ('Transform', 'RectTransform'):
            tr_of_go[(body.get('m_GameObject') or {}).get('fileID')] = fid

    def rot_of(go_id, depth=0):
        tf = docs.get(tr_of_go.get(go_id), (0, '', {}))[2]
        q = [float((tf.get('m_LocalRotation') or {}).get(a, 0 if a != 'w' else 1)) for a in 'xyzw']
        father = (tf.get('m_Father') or {}).get('fileID')
        if father and depth < 32:
            parent_go = (docs.get(father, (0, '', {}))[2].get('m_GameObject') or {}).get('fileID')
            return quat_mul(rot_of(parent_go, depth + 1), q)
        return q

    effect = os.path.splitext(os.path.basename(path))[0]
    key = re.sub(r'[^a-z0-9]+', '_', effect.lower()).strip('_')

    def sub_name(ref):
        go = docs.get((systems.get(ref) or {}).get('m_GameObject', {}).get('fileID'), (0, '', {}))[2]
        return key + '__' + re.sub(r'[^a-z0-9]+', '_', go.get('m_Name', str(ref)).lower()).strip('_')

    # Systems used as death sub-emitters become effects of their own.
    subs = set()
    for ps in systems.values():
        for s in ((ps.get('SubModule') or {}).get('subEmitters') or []) if (ps.get('SubModule') or {}).get('enabled', 0) else []:
            if (s.get('emitter') or {}).get('fileID'):
                subs.add(s['emitter']['fileID'])
    effects, report = {}, {'source': os.path.relpath(path, pack.root), 'systems': [], 'notes': []}
    main_layers = []
    for fid, ps in systems.items():
        out, notes, _ = convert_system(pack, docs, fid, ps, rot_of, sub_name)
        report['notes'] += notes
        for layers, info in out:
            info['layers'] = len(layers)
            info['subEmitter'] = fid in subs
            report['systems'].append(info)
            if fid in subs:
                sub = [dict(l, count=l.get('count', max(1.0, l.get('rate', 4) * 0.25))) for l in layers]
                for l in sub:
                    l.pop('rate', None)
                    l.pop('duration', None)
                    l.pop('delay', None)
                if sub:
                    effects[sub_name(fid)] = {'description': f'Death burst of {effect} ({info["system"]})', 'layers': sub[:1]}
            else:
                main_layers += layers
    if not main_layers:
        return None
    # A death burst whose system could not be rebuilt: no onDeath to it.
    for e in list(effects.values()) + [{'layers': main_layers}]:
        for l in e['layers']:
            if l.get('onDeath') and l['onDeath'] not in effects:
                del l['onDeath']
    effects[key] = {'description': f'{effect}, from Unity ({os.path.relpath(path, pack.root)})', 'layers': main_layers[:12]}
    if len(main_layers) > 12:
        report['notes'].append(f'{len(main_layers)} layers kept as 12')
    report['effect'] = key
    return effects, report


def convert_pack(root):
    pack = Pack(root)
    effects, reports = {}, {}
    for d, _, files in os.walk(root):
        for f in sorted(files):
            if not f.endswith('.prefab'):
                continue
            p = os.path.join(d, f)
            try:
                if b'ParticleSystem:' not in open(p, 'rb').read():
                    continue
                got = convert_prefab(pack, p)
            except Exception as e:  # one broken prefab must not stop the pack
                reports[os.path.relpath(p, root)] = {'error': f'{type(e).__name__}: {e}'}
                continue
            if not got:
                continue
            fx, rep = got
            name = rep['effect']
            while name in effects and effects[name]['description'] != fx[name]['description']:
                name += '_2'
            if name != rep['effect']:
                fx[name] = fx.pop(rep['effect'])
                rep['effect'] = name
            effects.update(fx)
            reports[name] = rep
    if effects:
        json.dump(effects, open(os.path.join(root, 'khy-effects.json'), 'w'), indent=1)
        json.dump(reports, open(os.path.join(root, 'khy-effects-report.json'), 'w'), indent=1)
    return len([r for r in reports.values() if 'effect' in r]), len([r for r in reports.values() if 'error' in r])


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    for root in sys.argv[1:]:
        n, bad = convert_pack(root)
        if n or bad:
            print(f'{os.path.basename(root.rstrip("/"))}: {n} effects, {bad} prefabs failed', flush=True)
    return 0


if __name__ == '__main__':
    sys.exit(main())
