#!/usr/bin/env python3
"""Writes a copy of a binary FBX file that holds only the animation clips asked for; everything else stays as it was.

    python3 tools/assets/fbx_keep_clips.py IN.fbx OUT.fbx CLIP [CLIP ...]

CLIP is a clip's name as the file says it after any "Armature|" (SafetyVault, WallRun_L_Loop): the whole name, not a part of it.
The other clips' stacks, layers, curve nodes, curves, their connections and takes are left out; the skeleton, mesh and every
value of the kept clips are the original's bytes. It fails when a clip is not in the file.

The file layout (a header, then nested records of typed properties, each record naming where it ends) is Autodesk's binary FBX
format as the Blender project documented it ("FBX binary file format specification", code.blender.org, 2013); written anew.
"""
import pathlib
import struct
import sys

MAGIC = b"Kaydara FBX Binary  \x00\x1a\x00"
SIZES = {b"Y": 2, b"C": 1, b"I": 4, b"F": 4, b"D": 8, b"L": 8}
ANIM = {"AnimationStack", "AnimationLayer", "AnimationCurveNode", "AnimationCurve"}


class Node:
    def __init__(self, name, count, props, children, nested):
        self.name, self.count, self.props, self.children, self.nested = name, count, props, children, nested

    def values(self):
        """The simple properties (integers, strings); arrays and raw bytes come as None."""
        got, at, data = [], 0, self.props
        for _ in range(self.count):
            kind = data[at:at + 1]
            at += 1
            if kind in SIZES:
                fmt = {b"Y": "<h", b"C": "<B", b"I": "<i", b"F": "<f", b"D": "<d", b"L": "<q"}[kind]
                got.append(struct.unpack_from(fmt, data, at)[0])
                at += SIZES[kind]
            elif kind in (b"S", b"R"):
                size = struct.unpack_from("<I", data, at)[0]
                got.append(data[at + 4:at + 4 + size].decode("utf-8", "replace") if kind == b"S" else None)
                at += 4 + size
            elif kind in (b"f", b"d", b"l", b"i", b"b"):
                size = struct.unpack_from("<III", data, at)[2]
                got.append(None)
                at += 12 + size
            else:
                raise SystemExit(f"fbx_keep_clips: a property of unknown kind {kind!r} in {self.name}")
        return got


def read_node(data, at, wide):
    head = "<QQQ" if wide else "<III"
    end, count, size = struct.unpack_from(head, data, at)
    at += struct.calcsize(head)
    length = data[at]
    name = data[at + 1:at + 1 + length].decode("ascii")
    at += 1 + length
    if end == 0:
        return None, at
    props = data[at:at + size]
    at += size
    children, nested = [], at < end
    while at < end:
        child, at = read_node(data, at, wide)
        if child is None:
            break
        children.append(child)
    return Node(name, count, props, children, nested), end


def write_node(out, node, wide):
    head = "<QQQ" if wide else "<III"
    start = len(out)
    out += b"\0" * struct.calcsize(head)
    out += bytes([len(node.name)]) + node.name.encode("ascii") + node.props
    for child in node.children:
        write_node(out, child, wide)
    if node.nested:
        out += b"\0" * (struct.calcsize(head) + 1)   # the empty record that closes a list of children
    struct.pack_into(head, out, start, len(out), node.count, len(node.props))


def clip_name(value):
    return value.split("\0", 1)[0].split("::")[-1].split("|")[-1]


def keep_clips(data, wanted):
    if not data.startswith(MAGIC):
        raise SystemExit("fbx_keep_clips: not a binary FBX file")
    version = struct.unpack_from("<I", data, len(MAGIC))[0]
    wide = version >= 7500
    at, top = len(MAGIC) + 4, []
    while True:
        node, at = read_node(data, at, wide)
        if node is None:
            break
        top.append(node)
    footer = data[at:]
    by_name = {n.name: n for n in top}
    objects, connections = by_name["Objects"], by_name["Connections"]
    kinds, stacks = {}, {}
    for obj in objects.children:
        values = obj.values()
        if obj.name in ANIM:
            kinds[values[0]] = obj.name
            if obj.name == "AnimationStack":
                stacks[values[0]] = clip_name(values[1])
    missing = sorted(set(wanted) - set(stacks.values()))
    if missing:
        raise SystemExit(f"fbx_keep_clips: no clip {', '.join(missing)} in the file; it holds {len(stacks)} clips")
    links = [c.values() for c in connections.children]   # ("OO" or "OP", child, parent[, property])
    kept = {i for i, n in stacks.items() if n in wanted}
    for kind in ("AnimationLayer", "AnimationCurveNode", "AnimationCurve"):   # each hangs under the one before
        kept |= {link[1] for link in links if kinds.get(link[1]) == kind and link[2] in kept}
    dropped = set(kinds) - kept
    objects.children = [o for o in objects.children if not (o.name in ANIM and o.values()[0] in dropped)]
    connections.children = [c for c, link in zip(connections.children, links) if link[1] not in dropped and link[2] not in dropped]
    takes = by_name.get("Takes")
    if takes:
        takes.children = [t for t in takes.children if t.name != "Take" or clip_name(t.values()[0]) in wanted]
        for current in takes.children:
            if current.name == "Current":
                value = wanted[0].encode()
                current.props, current.count = b"S" + struct.pack("<I", len(value)) + value, 1
    definitions = by_name.get("Definitions")
    if definitions:   # how many of each kind there are now
        counts = {kind: sum(1 for i in kept if kinds[i] == kind) for kind in ANIM}
        for entry in definitions.children:
            if entry.name == "ObjectType" and entry.values()[0] in ANIM:
                for child in entry.children:
                    if child.name == "Count":
                        child.props = b"I" + struct.pack("<i", counts[entry.values()[0]])
            elif entry.name == "Count":
                entry.props = b"I" + struct.pack("<i", entry.values()[0] - len(dropped))
    out = bytearray(data[:len(MAGIC) + 4])
    for node in top:
        write_node(out, node, wide)
    out += b"\0" * (25 if wide else 13)
    # the footer: 16 bytes of id, 4 zeros, zeros up to the next multiple of 16, the version, 120 zeros, 16 bytes of magic
    out += footer[:16] + b"\0" * 4
    out += b"\0" * (16 - len(out) % 16)
    out += struct.pack("<I", version) + b"\0" * 120 + footer[-16:]
    return bytes(out), len(stacks)


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    source, target, wanted = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), sys.argv[3:]
    data = source.read_bytes()
    out, had = keep_clips(data, wanted)
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(out)
    print(f"{target}: {len(wanted)} of {had} clips, {len(out) / 1e6:.2f} MB (from {len(data) / 1e6:.2f} MB)")


if __name__ == "__main__":
    main()
