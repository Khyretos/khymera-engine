# khy/BoneAutoMap.h

The canonical bone-slot auto-mapper (task 46d-0, part A). Gives each bone of a humanoid skeleton the slot it fills (the names canonicalBoneName and isHumanBoneName use: pelvis, spine_01..05, neck_01/02, head, and per side clavicle, upperarm, lowerarm, hand, thigh, calf, foot, ball), so any rig can be matched to any other through the shared slot names.

- `struct RigProfile`: A slot is given to one bone only. A bone that fits no slot keeps "" (a twist bone, a prop socket, a finger the names did not say). The slot names the shape step hands out, and the core slots a map must fill: the rig profile (assets/rigs/humanoid.json), data a user or an AI can edit or copy for another naming without a rebuild. defaultRigProfile() is the same content built in.
- `RigProfile defaultRigProfile()`: The built-in profile.
- `bool rigProfileFromJson(const std::string& text, RigProfile& out, std::string* error = nullptr)`: Reads a profile from JSON text ({"name", "pelvis", "spine": [...], "neck": [...], "head", "leg": [...], "arm": [...], "sides": [l, r], "core": [...], "aliases": {"Hip_Ctrl": "pelvis"}}); a key left out keeps the built-in value. False with `error` on bad JSON.
- `std::string rigProfileToJson(const RigProfile& profile)`: The profile as JSON text.
- `struct SlotMapOptions`: What autoMapHumanoid is told: which way the rig faces, whether to skip the shape step, and the rig profile.
- `struct SlotMap`: What autoMapHumanoid found: each bone's slot, how it was placed, and which core slots are still empty.
- `bool complete() const`: True when every core slot has a bone.
- `int boneOf(const std::string& slot) const`: The bone filling a slot, -1 for none.
- `SlotMap autoMapHumanoid(const ModelData& model, const BoneAliases& aliases = BoneAliases{}, const SlotMapOptions& options = {})`: Maps a skeleton's bones to the canonical slots. `aliases`: names a rig's own file gives that the names step cannot place.
- `ModelData withSlotNames(const ModelData& model, const SlotMap& map)`: A copy of the model whose bones carry their slot names (a bone with no slot keeps its own name): the form every name-based tool here (matchBones, mirrorBones, rest matching) understands, so a rig that no name table knows works with all of them.
- `std::vector<ModelAnimation> retargetBySlots(const ModelData& source, const ModelData& target, BoneMatch* report = nullptr, const SlotMapOptions& sourceOptions = {}, const SlotMapOptions& targetOptions = {})`: Every clip of `source` as a clip for `target`, whatever the bones are called: both rigs are mapped (names, then shape), renamed to the slots and retargeted (retargetAnimations: rest matching, hips scaled by leg length). `report` gets what paired up and what did not. `sourceOptions` / `targetOptions`: which way each faces (shape step) and the profile.
