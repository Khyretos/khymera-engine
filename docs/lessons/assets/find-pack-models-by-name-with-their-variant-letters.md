---
id: assets/find-pack-models-by-name-with-their-variant-letters
title: Find a pack's model by its name, numbers and variant letters included
area: assets
kind: fix
status: merged
date: 2026-11-15
tasks: [202]
tags: [unity, packs, model names, polytope, weapons]
what: "After 175b the sparring hall still showed the Synty sword: Polytope's meshes are named PT_Sword_01_a (_b, _c), and unity:<pack>/PT_Sword only accepted digits after the name."
why: "A pack names its models its own way; a finder that only knows one pattern silently falls back to a stand-in, and the game looks wrong with no error."
how: "khy::findUnityModel takes the name itself, then the name with a number after it, then either with one variant letter after a separator (_a, -b, ' c'); the first variant wins, and asking for PT_Sword_01_b by name gets that one. A letter glued on (PT_Swords) is another word and never matches."
purpose: "Any game that loads models from a store pack by a short name: name the model, not its exact file, and let the finder pick the default variant."
settings:
  - name: unity:<pack>/<name>
    default: "the name, then name + number, then name (+ number) + _letter"
    range: "a full name (PT_Sword_01_b) picks one variant"
    does: "which file models.load uses; the sparring log line (your weapon: unity:...) says which"
proof: [tests/test_weapon_grip.cpp]
related: [animation/held-weapons-sit-in-the-palm-and-stay-out-of-the-floor]
---

## What happened

PC batch 28 (2026-11-15) unpacked the Polytope weapons for the first time. Their meshes are named
`PT_Sword_01_a`, `PT_Sword_01_b`, `PT_Longsword_01_a` and so on. The weapon files asked for
`unity:Low Poly Medieval Weapons/PT_Sword`, and the finder accepted only `PT_Sword` or `PT_Sword`
plus digits. Nothing matched, so the Synty sword stood in.

## The fix

`engine/src/UnityModelFind.cpp`: if the file's name minus a final `_x`, `-x` or ` x` (one letter
after a separator) matches the name, or the name plus digits, it counts as a third-rank match. The
ranking is then the name itself, then with a number, then with a variant letter. Within a rank an
.fbx comes before other formats, then the lowest name (so `_01_a`), then the shorter path.

## How to check it

`UnityModelFind.AVariantLetterAfterTheNameIsFound`:
- `PT_Sword` finds `PT_Sword_01_a` among _a, _b and _c.
- `PT_Sword_01_b` finds that one.
- `PT_Shield` finds `PT_Shield_02 b`.
- `PT_Swords` alone is not taken for `PT_Sword`.

On the PC, the sparring log says `your sword_shield: unity:Low Poly Medieval Weapons/PT_Sword`.

## Lesson

Look up a store model by its short name and let the finder accept the pack's own numbering and
variant letters. When it falls back to a stand-in, log which name it tried, so a mismatch shows up in
the first run, not in a video.

## Soucouyant result (2026-11-15)

Merged at 5c6c2ef4: the Polytope swords load (PT_Sword_01_a). Video /media/development/Software/khymera-engine/showcase/3d-gameplay/task202/spar-polytope.mp4. Open: they render plain grey because the material texture path points at the pack's original folder (task 202b).
