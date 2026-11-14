---
id: assets/follow-the-source-engines-rules
title: Draw imported assets by the source engine's rules
area: assets
kind: fix
status: merged
date: 2026-11-13
tasks: [137, 137b, 137d, 137e]
tags: [unity, import, alpha, materials, skeleton, binds, animals, missing faces]
what: "Unity animals missed faces close up, the tiger had the wrong texture, and animal clips tore meshes: our renderer and importer did not follow Unity's rules."
why: The same files looked fine in Unity and broken here; Kees judges by the look, not by our excuses.
how: "Copy the source engine's rules, not just its data: Unity ignores a texture's alpha on Opaque materials, finds materials by a fixed search, keeps the mesh's own binds when another file's clips drive it, and only takes the channels the clips key."
purpose: When importing from another engine's store, read its rules first, then the files.
kees: several animals, like the giraffe, the elephant, that have missing faces ... a tiger with the wrong texture applied
source: Kees 2026-11-13 12:35 (look check, screenshot)
proof: [showcase/rendering/task137/, showcase/3d-gameplay/task137e/]
related: [assets/probe-before-guessing-asset-conventions, camera/close-up-frames-the-visible-part]
---

## Lessons (each tested in the cloud)

- 137: the made-up box shows the holes with the old rule and none with the new.
- 137b: "missing faces" after a texture fix can be a texture made for another mesh: the clip file's mesh had
  other UVs than the mesh the prefab draws. Check which mesh Unity actually draws.
- 137d: a file's saved scene is not its rest pose; compare bind poses, as the skinning uses them. In an FBX
  cluster, `Transform` is the mesh in the bone's space at bind.
- 137d r2: take only the channels the clips key; keep every other channel at the mesh file's own value.
- 137d r3: when two files bind different skeletons, no single rule fits every animal: measure both ways on
  the clips and pick per animal (elephant: Unity's way; zebra: the clip file's binds).
- 137e: a number printed in a log can be a default, not a measurement: print "not tried".

The animals are at the bottom of the list now (good enough for now).
