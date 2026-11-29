# Khymera Retarget Proof

One clip each from UAL2, Mixamo and Mesh2Motion, played on the Vitruvian body and the Synty mannequin side by side, through
`khy::retargetBySlots` (both rigs mapped to the humanoid slots by name, then by shape). Made so a screen recording shows the
auto-mapper working on real clips (task 46d-0).

- Rows: one per clip pack found. Columns: the pack's own rig (the reference), the Vitruvian body, the Synty mannequin.
- The panel lists, per figure, how many bones were paired and how many slots the names and the shape placed.
- A pack or body that is not on the machine is left out and listed under "Not found".

Where it looks: `assets/animations/UAL2.fbx`, folders `assets/animations/mixamo` and `assets/animations/mesh2motion`,
`assets/animations/synty`, `assets/bodies/vitruvian_voluptuous.glb`. Or set `KHY_PROOF_UAL2`, `KHY_PROOF_MIXAMO`, `KHY_PROOF_M2M`
(a clip file each), `KHY_PROOF_VITRUVIAN`, `KHY_PROOF_SYNTY` (a body file each); `KHY_PROOF_CLIP` picks a clip by part of its name
(default: a walk).

Run: `./khy game retarget_proof`.
