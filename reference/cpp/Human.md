# khy/Human.h

A MakeHuman body made from slider values (docs/HUMANS.md). Set the sliders by MakeHuman's own names ("macrodetails/Age", "nose/nose-hump-decr|incr"), then bake() once into an ordinary skinned model: the engine's GPU skinning animates it, so a custom character costs the same per frame as any other model. reshape() updates a bake in place while a creator screen drags a slider.

- `class Human`: Pure CPU, unit-tested in tests/test_human.cpp. Not thread-safe: it keeps the body-type shape between calls (one Human per thread).
- `const HumanPack& pack() const`: The pack it was made from.
- `void set(const std::string& modifier, float value)`: Clamped to the modifier's range. Setting one ancestry value scales the other two so the three still add up to 1. Unknown names are kept (a newer pack may know them) and change nothing.
- `float get(const std::string& modifier) const`: the default when unset
- `void reset()`: everything back to the default body
- `void setAll(const std::map<std::string, float>& values)`: All sliders at once (the rest at their defaults), each value as it is but clamped; the ancestry three are scaled to add up to 1 only if they don't. A loaded look uses this, so it bakes exactly as saved.
- `std::map<std::string, float> values() const`: Every value that differs from its default, by name (what a save holds).
- `void setStyle(std::map<std::string, float> offsets)`: A style layer (docs/HUMANS.md "Anime style"): offsets added to the detail sliders when the body is shaped (each sum clamped to its slider's range), never part of values() or get(): the same person, drawn another way, and back again with an empty map. Body-type sliders (age, gender, ...) aren't offset.
- `const std::map<std::string, float>& style() const`: the offsets setStyle set
- `static const std::map<std::string, float>& animeFace()`: The anime face: bigger eyes set a little lower, a small nose and mouth, a narrower, softer jaw (MakeHuman's own face sliders).
- `std::vector<std::pair<int, float>> targetWeights() const`: Each target that moves the body now, with its weight.
- `std::vector<glm::vec3> shapedPositions() const`: Every pack vertex, shaped by the sliders (metres), the soles on y = 0.
- `glm::vec3 jointPosition(const std::string& joint, const std::vector<glm::vec3>& shaped) const`: Each joint's position on the shaped body: the centre of its vertices.
- `struct BakeOptions`: How to bake the body: which groups to draw.
- `struct Bake`: The baked body: a model and where each vertex came from.
- `Bake bake() const`: Bakes the body into a model.
- `Bake bake(const BakeOptions& options) const`: Bakes the body into a model with options.
- `void reshape(Bake& bake) const`: Moves a bake's vertices, normals, bones and bounds to the current sliders without rebuilding it.
