# khy/TextureStyle.h

Stylised textures (docs/RENDERING_PRINCIPLES.md "Stylised textures"): photo textures (CC0 scans) made flatter and more cartoony so they sit with low-poly art (Synty). Kees 2026-11-29: "a little bit cel-shaded or cartoony, a little bit flatter". Done once when a picture is loaded, so it costs nothing per frame and works for every shader (models, breakables, terrain, decals): an edge-keeping smooth (a Kuwahara filter, summed-area tables), the brightness in a few soft steps (posterise), colour pulled toward a palette tint, and a strength that mixes it all with the original.

- `struct TextureStyle`: How one picture is stylised. strength 0 leaves it as it is.
- `bool isNone() const`: True when it would change nothing.
- `nlohmann::json toJson() const`: As data: {strength, soften, levels, step_softness, saturation, tint = {r, g, b}, tint_amount}.
- `static bool fromJson(const nlohmann::json& in, TextureStyle& out, std::string* error = nullptr)`: Reads toJson's form; unknown keys or wrong types fail with `error`. Values are clamped to their ranges.
- `void stylizeImage(uint8_t* rgba, uint32_t width, uint32_t height, const TextureStyle& style)`: Stylises RGBA8 sRGB pixels in place (`width` x `height`, alpha kept).
- `class TextureStyles`: Which pictures get which style: rules by path ("textures/ground/dirt.png", or with * for any run of characters: "*/ground/*", "*" for every colour picture). The most specific rule that matches wins (the most characters that aren't *; of equal ones the last set), so "*" is a game-wide default and a path its own exception. Read by the texture loaders (khy::Texture and the GL tier) when a colour picture is loaded; data maps (normals, roughness) are left alone.
- `static TextureStyles& shared()`: The one the loaders read.
- `void set(const std::string& pattern, const TextureStyle& style)`: Adds or replaces the rule for `pattern`; a style that changes nothing removes it.
- `void remove(const std::string& pattern)`: Removes the rule for `pattern`.
- `const TextureStyle* find(const std::string& path) const`: The style for `path`, or nullptr when no rule matches.
- `struct Rule`: The rules in the order they were set.
- `const std::vector<Rule>& rules() const`: Every rule, oldest first.
- `uint64_t revision() const`: Counts changes, so a cache can tell (a texture loaded before a change is loaded again).
- `nlohmann::json toJson() const`: Every rule as data ({pattern: style}), and back (replacing all).
- `bool fromJson(const nlohmann::json& in, std::string* error = nullptr)`: (see toJson)
- `void clear()`: every rule gone (a change: the revision goes up)
- `static bool matches(const std::string& pattern, const std::string& path)`: True when `pattern` (with * as any run of characters) matches all of `path`.
