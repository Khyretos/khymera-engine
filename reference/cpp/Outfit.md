# khy/Outfit.h

A humanoid's clothes as colours (docs/OUTFITS.md): the skin, a top, the trousers and the shoes, painted onto any skinned humanoid by which bone moves each part of it (the UAL mannequin, a Synty character: the usual bone names, canonicalBoneName). No textures, no extra meshes: the model is split into one mesh per body region, each with a material of its own, so the outfit costs what the plain model does.

- `struct Outfit`: A humanoid's clothes as colours (docs/OUTFITS.md): the skin, a top, the trousers and the shoes, painted onto any skinned humanoid by which bone moves each part of it (the UAL mannequin, a Synty character: the usual bone names, canonicalBoneName). No textures, no extra meshes: the model is split into one mesh per body region, each with a material of its own, so the outfit costs what the plain model does.
- `enum class BodyRegion : uint8_t`: The places of a body that take a colour: skin, top, bottom, shoes.
- `BodyRegion regionOfBone(const std::string& boneName, bool sleeves = false)`: Which region a bone dresses (head and hands are skin; spine, clavicles, upper arms the top; pelvis and legs the bottom; feet the shoes). An unknown bone counts as the top.
- `ModelData dressModel(const ModelData& model, const Outfit& outfit)`: The model in that outfit: each skinned mesh split by region (a triangle goes where most of its vertices' weight is), the materials' colours the outfit's, textures dropped. Static meshes stay as they are.
- `std::string outfitKey(const Outfit& outfit)`: A short text that is the same for the same outfit: a name for a dressed copy (one per outfit, shared by everyone wearing it).
- `struct NamedColour`: Named choices for menus. Skin tones span the whole range of people (lightest to deepest), so everyone can be themselves.
- `const std::vector<NamedColour>& skinTones()`: The skin tones.
- `const std::vector<NamedColour>& clothColours()`: The cloth colours.
