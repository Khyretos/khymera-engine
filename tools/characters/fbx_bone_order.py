"""The bones (FBX LimbNodes) of binary .fbx files in file order; with two or more files, whether they all match the first.

A body drawn with the mannequin's pose (PlayerBody::setBodyModel) needs the mannequin's bones, the same names in the same
order. Plain Python, no Blender:

    python3 tools/characters/fbx_bone_order.py assets/animations/UAL1_Standard.fbx dressed.fbx
prints "SAME n bones" or "DIFFERENT at i: a vs b" per file (exit 1 when any differs); one file lists its bones.
(13 Dec 2026: Quaternius' Superhero_Male/Female_FullBody have UAL1_Standard's 65 LimbNodes in its order.)
"""
import struct, sys


def read(path):
    """The file's top-level nodes: (name, properties, children)."""
    d=open(path,'rb').read(); assert d[:18]==b'Kaydara FBX Binary'
    ver=struct.unpack('<I',d[23:27])[0]; big=ver>=7500
    def node(o):
        if big: end,n,pl=struct.unpack('<QQQ',d[o:o+24]); o+=24
        else: end,n,pl=struct.unpack('<III',d[o:o+12]); o+=12
        if end==0: return None,o
        nl=d[o]; name=d[o+1:o+1+nl].decode(); o+=1+nl
        props=[]
        for _ in range(n):
            t=chr(d[o]); o+=1
            if t=='S' or t=='R':
                l=struct.unpack('<I',d[o:o+4])[0]; props.append(d[o+4:o+4+l]); o+=4+l
            elif t in 'YCIFDL':
                sz={'Y':2,'C':1,'I':4,'F':4,'D':8,'L':8}[t]; props.append(struct.unpack('<'+{'Y':'h','C':'?','I':'i','F':'f','D':'d','L':'q'}[t],d[o:o+sz])[0]); o+=sz
            else:
                cnt,enc,cl=struct.unpack('<III',d[o:o+12]); o+=12+cl; props.append(None)
        kids=[]
        while o<end:
            k,o2=node(o)
            if k is None: o=o2; break
            kids.append(k); o=o2
        return (name,props,kids),end
    o=27; top=[]
    while o<len(d)-200:
        n,o=node(o)
        if n is None: break
        top.append(n)
    return top
def bones(path):
    out = []
    for n in read(path):
        if n[0] == 'Objects':
            for k in n[2]:
                if k[0] == 'Model' and len(k[1]) > 2 and k[1][2] == b'LimbNode':
                    out.append(k[1][1].split(b'\x00')[0].decode())
    return out


if __name__ == '__main__':
    files = sys.argv[1:]
    if not files:
        print(__doc__)
        sys.exit(2)
    first = bones(files[0])
    if len(files) == 1:
        print('\n'.join(first))
        sys.exit(0)
    bad = False
    for f in files[1:]:
        b = bones(f)
        if b == first:
            print('%s: SAME %d bones' % (f, len(b)))
            continue
        bad = True
        i = next((i for i, (x, y) in enumerate(zip(first, b)) if x != y), min(len(first), len(b)))
        print('%s: DIFFERENT at %d: %s vs %s (%d vs %d bones)' % (f, i, first[i] if i < len(first) else '-',
                                                                   b[i] if i < len(b) else '-', len(first), len(b)))
    sys.exit(1 if bad else 0)
