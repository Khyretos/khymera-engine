# khy/HumanPack.h

MakeHuman's CC0 human as tools/makehuman/cook_human.py cooks it (docs/HUMANS.md): the base mesh, every morph target, the modifier lists, the skeleton and its skin weights. Read-only data; khy::Human (khy/Human.h) turns slider values into a body.

- `struct HumanTarget`: One body change: the vertices it moves and by how much.
- `struct HumanModifier`: One slider of the body: its group and name, and the target or targets it uses.
- `struct HumanQuad`: One quad of the body (a triangle repeats its last corner).
- `struct HumanGroup`: A named group of faces of the body.
- `struct HumanBoneDef`: One bone of the default rig: its name, parent and joints.
- `class HumanPack`: The base human: its points, faces, targets, modifiers and rig.
- `static HumanPack load(const std::string& path)`: Reads a human pack from a file; throws with the reason when it can't.
- `static HumanPack parse(const std::vector<uint8_t>& bytes, const std::string& name)`: Reads a human pack from bytes.
- `const std::vector<glm::vec3>& positions() const`: The points.
- `const std::vector<glm::vec2>& uvs() const`: The texture coordinates.
- `const std::vector<HumanQuad>& quads() const`: The quads.
- `const std::vector<HumanGroup>& groups() const`: The face groups.
- `int findGroup(const std::string& name) const`: -1 = none
- `const std::vector<HumanTarget>& targets() const`: The targets.
- `int findTarget(const std::string& name) const`: -1 = none
- `const std::vector<HumanModifier>& modifiers() const`: The sliders.
- `int findModifier(const std::string& name) const`: -1 = none
- `std::string description(const std::string& modifier) const`: MakeHuman's description of a modifier ("" when it has none).
- `const std::vector<HumanBoneDef>& bones() const`: The bones.
- `const std::map<std::string, std::vector<uint32_t>>& joints() const`: The vertices whose centre is each joint ("spine05____head").
- `const std::map<std::string, std::array<std::string, 3>>& planes() const`: The three joints whose plane sets a bone's roll ("upperarm01.L____plane").
- `struct BoneWeights`: One bone's skin: the vertices it moves and how much (same order).
- `const std::map<std::string, BoneWeights>& weights() const`: By bone name.
- `const std::map<std::string, std::string>& source() const`: Where the data came from ({"repo", "commit"}), for credits and bug reports.
- `const std::string& licence() const`: the data's licence, from its meta file
