#!/usr/bin/env python3
"""Read Unity import data from an unpacked .unitypackage tree and write
engine-neutral sidecars next to each source file (our own format, no Unity code):
  <model>.fbx.kke-clips.json   clip splits from the FBX's .meta (name, frames, loop, mirror)
  <name>.controller.kke-graph.json   AnimatorController -> states, blend trees, transitions
  <name>.overrideController.kke-graph.json  base controller + clip overrides
usage: unity_import.py ROOT"""
import os, re, sys, json, yaml

root = sys.argv[1]

class L(yaml.SafeLoader): pass
L.add_multi_constructor('tag:unity3d.com', lambda l, s, n: l.construct_mapping(n, deep=True))
def docs(path):
    txt = open(path, encoding='utf-8', errors='replace').read()
    out = {}
    for m in re.finditer(r'^--- !u!(\d+) &(-?\d+)[^\n]*\n(.*?)(?=^--- |\Z)', txt, re.S | re.M):
        try: d = yaml.load(m.group(3), Loader=L)
        except Exception: continue
        if isinstance(d, dict) and d:
            k = next(iter(d)); out[int(m.group(2))] = (int(m.group(1)), k, d[k])
    return out

# guid -> asset path, and per-model fileID -> clip name
guid_path, clipnames = {}, {}
for dp, _, fs in os.walk(root):
    for f in fs:
        if not f.endswith('.meta'): continue
        mp = os.path.join(dp, f)
        try: head = open(mp, encoding='utf-8', errors='replace').read()
        except Exception: continue
        g = re.search(r'^guid: ([0-9a-f]{32})', head, re.M)
        if g: guid_path[g.group(1)] = mp[:-5]
        if f.lower().endswith('.fbx.meta') and g:
            names = {}
            for a, b in re.findall(r'^\s+(\d+): (\S.*)$', head.split('externalObjects')[0], re.M):
                names[int(a)] = b.strip()
            for a, b in re.findall(r'first:\s*\n\s*74: (-?\d+)\s*\n\s*second: (.+)', head):
                names[int(a)] = b.strip()
            clipnames[g.group(1)] = names

def rel(p): return os.path.relpath(p, root) if p else None

def motion_ref(ref, ctl_docs):
    if not ref or not isinstance(ref, dict) or not ref.get('fileID'): return None
    g = ref.get('guid'); fid = ref['fileID']
    if g:
        p = guid_path.get(g)
        if p and p.lower().endswith('.fbx'):
            return {'file': rel(p), 'clip': clipnames.get(g, {}).get(fid, str(fid))}
        return {'file': rel(p) if p else 'missing:' + g}
    d = ctl_docs.get(fid)
    if d and d[1] == 'BlendTree':
        bt = d[2]
        return {'blendTree': bt.get('m_Name'), 'type': {0: '1D', 1: '2D simple', 2: '2D freeform dir', 3: '2D freeform cart', 4: 'direct'}.get(bt.get('m_BlendType'), bt.get('m_BlendType')),
                'param': bt.get('m_BlendParameter'), 'paramY': bt.get('m_BlendParameterY') if bt.get('m_BlendType') else None,
                'children': [{'motion': motion_ref(c.get('m_Motion'), ctl_docs), 'threshold': c.get('m_Threshold'),
                              'position': [c.get('m_Position', {}).get('x'), c.get('m_Position', {}).get('y')], 'speed': c.get('m_TimeScale'), 'mirror': bool(c.get('m_Mirror'))}
                             for c in bt.get('m_Childs') or []]}
    return {'fileID': fid}

MODES = {1: 'true', 2: 'false', 3: '>', 4: '<', 6: '==', 7: '!='}
PTYPE = {1: 'float', 3: 'int', 4: 'bool', 9: 'trigger'}

def transition(t, names):
    return {'to': names.get(t.get('m_DstState', {}).get('fileID')) or ('exit' if t.get('m_IsExit') else names.get(t.get('m_DstStateMachine', {}).get('fileID'))),
            'when': [{'param': c.get('m_ConditionEvent'), 'is': MODES.get(c.get('m_ConditionMode'), c.get('m_ConditionMode')), 'value': c.get('m_EventTreshold')} for c in t.get('m_Conditions') or []],
            'fade': t.get('m_TransitionDuration'), 'fadeInSeconds': bool(t.get('m_HasFixedDuration')),
            'exitTime': t.get('m_ExitTime') if t.get('m_HasExitTime') else None, 'offset': t.get('m_TransitionOffset'),
            'interrupt': t.get('m_InterruptionSource')}

def machine(fid, D, names):
    sm = D[fid][2]
    out = {'name': sm.get('m_Name'), 'default': names.get(sm.get('m_DefaultState', {}).get('fileID')), 'states': [], 'any': [], 'machines': []}
    for cs in sm.get('m_ChildStates') or []:
        sid = cs['m_State']['fileID']; s = D.get(sid, (0, '', {}))[2]
        out['states'].append({'name': s.get('m_Name'), 'tag': s.get('m_Tag') or None, 'speed': s.get('m_Speed'),
                              'speedParam': s.get('m_SpeedParameter') if s.get('m_SpeedParameterActive') else None,
                              'mirror': bool(s.get('m_Mirror')), 'loopOffset': s.get('m_CycleOffset'),
                              'motion': motion_ref(s.get('m_Motion'), D),
                              'transitions': [transition(D[t['fileID']][2], names) for t in s.get('m_Transitions') or [] if t.get('fileID') in D]})
    out['any'] = [transition(D[t['fileID']][2], names) for t in sm.get('m_AnyStateTransitions') or [] if t.get('fileID') in D]
    out['entry'] = [transition(D[t['fileID']][2], names) for t in sm.get('m_EntryTransitions') or [] if t.get('fileID') in D]
    for c in sm.get('m_ChildStateMachines') or []:
        if c['m_StateMachine']['fileID'] in D: out['machines'].append(machine(c['m_StateMachine']['fileID'], D, names))
    return out

n_clip = n_ctl = n_err = 0
for dp, _, fs in os.walk(root):
    for f in fs:
        p = os.path.join(dp, f); fl = f.lower()
        try:
            if fl.endswith('.fbx.meta'):
                txt = open(p, encoding='utf-8', errors='replace').read()
                if 'clipAnimations:' not in txt or re.search(r'clipAnimations: \[\]', txt): continue
                d = yaml.load(re.sub(r'^%.*\n', '', txt, flags=re.M), Loader=L)
                mi = d.get('ModelImporter', {})
                an = mi.get('animations', {})
                rig = mi.get('animationType'); clips = []
                for c in an.get('clipAnimations') or []:
                    clips.append({'name': c.get('name'), 'take': c.get('takeName'), 'first': c.get('firstFrame'), 'last': c.get('lastFrame'),
                                  'loop': bool(c.get('loopTime')), 'mirror': bool(c.get('mirror')), 'cycleOffset': c.get('cycleOffset'),
                                  'rootMotion': {'keepY': bool(c.get('keepOriginalPositionY')), 'keepXZ': bool(c.get('keepOriginalPositionXZ')), 'keepRot': bool(c.get('keepOriginalOrientation'))},
                                  'events': [{'name': e.get('functionName'), 'at': e.get('time'), 'data': e.get('data') or e.get('intParameter') or e.get('floatParameter') or None} for e in c.get('events') or []]})
                if clips:
                    json.dump({'source': rel(p[:-5]), 'rig': {0: 'none', 1: 'legacy', 2: 'generic', 3: 'humanoid'}.get(rig, rig),
                               'scale': mi.get('meshes', {}).get('globalScale'), 'clips': clips}, open(p[:-5] + '.kke-clips.json', 'w'), indent=1)
                    n_clip += 1
            elif fl.endswith('.controller') or fl.endswith('.overridecontroller'):
                D = docs(p); names = {k: v[2].get('m_Name') for k, v in D.items()}
                out = {'source': rel(p)}
                for k, (cls, typ, body) in D.items():
                    if typ == 'AnimatorController':
                        out['name'] = body.get('m_Name')
                        out['parameters'] = [{'name': a['m_Name'], 'type': PTYPE.get(a['m_Type'], a['m_Type']), 'default': a.get({1: 'm_DefaultFloat', 3: 'm_DefaultInt'}.get(a['m_Type'], 'm_DefaultBool'))} for a in body.get('m_AnimatorParameters') or []]
                        out['layers'] = []
                        for ly in body.get('m_AnimatorLayers') or []:
                            mk = ly.get('m_Mask') or {}
                            out['layers'].append({'name': ly['m_Name'], 'weight': ly.get('m_DefaultWeight'), 'additive': ly.get('m_BlendingMode') == 1,
                                                  'mask': rel(guid_path.get(mk.get('guid'))) if mk.get('guid') else None, 'syncedTo': ly.get('m_SyncedLayerIndex'),
                                                  'machine': machine(ly['m_StateMachine']['fileID'], D, names) if ly['m_StateMachine']['fileID'] in D else None})
                    elif typ == 'AnimatorOverrideController':
                        out['name'] = body.get('m_Name')
                        bc = body.get('m_Controller') or {}
                        out['base'] = rel(guid_path.get(bc.get('guid')))
                        out['overrides'] = [{'from': motion_ref(c.get('m_OriginalClip'), D), 'to': motion_ref(c.get('m_OverrideClip'), D)} for c in body.get('m_Clips') or []]
                json.dump(out, open(p + '.kke-graph.json', 'w'), indent=1); n_ctl += 1
        except Exception as e:
            n_err += 1; print('ERR', rel(p), type(e).__name__, str(e)[:120])
# ---- materials: which texture each material shows, per pack (kke-materials.json)
TEX_KEYS = ('_MainTex', '_BaseMap', '_BaseColorMap', '_MainTexture', '_Albedo', '_AlbedoMap', '_Diffuse', '_BaseTexture')
n_mat = 0
for pack in sorted(os.listdir(root)):
    pack_dir = os.path.join(root, pack)
    if not os.path.isdir(pack_dir):
        continue
    mats, tex_of_guid = {}, {}
    for dp, _, fs in os.walk(pack_dir):
        for f in fs:
            if not f.endswith('.mat'):
                continue
            p = os.path.join(dp, f)
            try:
                txt = open(p, encoding='utf-8', errors='replace').read()
            except OSError:
                continue
            tex = ''
            for key in TEX_KEYS:
                m = re.search(r'- ' + re.escape(key) + r':\s*\n\s*m_Texture: \{fileID: \d+, guid: ([0-9a-f]{32})', txt)
                if m and guid_path.get(m.group(1)):
                    tex = os.path.relpath(guid_path[m.group(1)], pack_dir)
                    break
            name = re.search(r'm_Name: (.*)', txt)
            g = re.search(r'^guid: ([0-9a-f]{32})', open(p + '.meta', encoding='utf-8', errors='replace').read(), re.M) if os.path.exists(p + '.meta') else None
            if tex:
                mats[(name.group(1).strip() if name else os.path.splitext(f)[0])] = tex
                if g:
                    tex_of_guid[g.group(1)] = tex
    by_model = {}
    for dp, _, fs in os.walk(pack_dir):
        for f in fs:
            if not f.lower().endswith('.fbx.meta'):
                continue
            txt = open(os.path.join(dp, f), encoding='utf-8', errors='replace').read()
            remap = {}
            for name, guid in re.findall(r'type: UnityEngine:Material\s*\n\s*assembly: [^\n]*\n\s*name: ([^\n]*)\n\s*second: \{fileID: \d+, guid: ([0-9a-f]{32})', txt):
                if guid in tex_of_guid:
                    remap[name.strip()] = tex_of_guid[guid]
            if remap:
                by_model[os.path.relpath(os.path.join(dp, f[:-5]), pack_dir)] = remap
    if mats or by_model:
        json.dump({'byName': mats, 'byModel': by_model}, open(os.path.join(pack_dir, 'kke-materials.json'), 'w'), indent=1)
        n_mat += 1
print('clip sidecars', n_clip, 'graphs', n_ctl, 'errors', n_err, 'packs with materials', n_mat)
