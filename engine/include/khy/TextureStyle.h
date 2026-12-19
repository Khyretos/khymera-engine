#pragma once
// Stylised textures (docs/RENDERING_PRINCIPLES.md "Stylised textures"): photo textures (CC0 scans) made flatter and
// more cartoony so they sit with low-poly art (Synty). Kees 2026-11-29: "a little bit cel-shaded or cartoony, a
// little bit flatter". Done once when a picture is loaded, so it costs nothing per frame and works for every shader
// (models, breakables, terrain, decals): an edge-keeping smooth (a Kuwahara filter, summed-area tables), the
// brightness in a few soft steps (posterise), colour pulled toward a palette tint, and a strength that mixes it all
// with the original.
//
//   khy::TextureStyle cartoon;
//   cartoon.strength = 1.0f; cartoon.levels = 5; cartoon.soften = 0.5f;
//   khy::TextureStyles::shared().set("textures/ground/*", cartoon); // before the level loads its textures
//
// Credit: Kuwahara filter, M. Kuwahara et al. 1976, https://en.wikipedia.org/wiki/Kuwahara_filter (learned from the
// description, our own code); posterise and tint are the usual image-editor operations.
#include <glm/glm.hpp>

#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace khy {

// How one picture is stylised. strength 0 leaves it as it is.
struct TextureStyle {
    float strength = 1.0f;   // 0 = the original .. 1 = fully stylised
    float soften = 0.5f;     // 0..1: how much fine detail is smoothed away (edges stay); 1 = a 1/64 of the width radius
    int levels = 5;          // brightness steps (2..32); 0 = none (no posterise)
    float stepSoftness = 0.35f; // 0 = hard steps .. 1 = the steps blend into each other
    float saturation = 1.15f;// colour: 1 as it is, more is more cartoony
    glm::vec3 tint{ 1.0f };  // sRGB 0..1: the palette colour it leans toward
    float tintAmount = 0.0f; // 0..1: how far toward the tint (keeping each pixel's brightness)
    // True when it would change nothing.
    bool isNone() const;
    // As data: {strength, soften, levels, step_softness, saturation, tint = {r, g, b}, tint_amount}.
    nlohmann::json toJson() const;
    // Reads toJson's form; unknown keys or wrong types fail with `error`. Values are clamped to their ranges.
    static bool fromJson(const nlohmann::json& in, TextureStyle& out, std::string* error = nullptr);
};

// Stylises RGBA8 sRGB pixels in place (`width` x `height`, alpha kept).
void stylizeImage(uint8_t* rgba, uint32_t width, uint32_t height, const TextureStyle& style);

// Which pictures get which style: rules by path ("textures/ground/dirt.png", or with * for any run of characters:
// "*/ground/*", "*" for every colour picture). The most specific rule that matches wins (the most characters that
// aren't *; of equal ones the last set), so "*" is a game-wide default and a path its own exception. Read by the texture loaders
// (khy::Texture and the GL tier) when a colour picture is loaded; data maps (normals, roughness) are left alone.
class TextureStyles {
public:
    // The one the loaders read.
    static TextureStyles& shared();
    // Adds or replaces the rule for `pattern`; a style that changes nothing removes it.
    void set(const std::string& pattern, const TextureStyle& style);
    // Removes the rule for `pattern`.
    void remove(const std::string& pattern);
    // The style for `path`, or nullptr when no rule matches.
    const TextureStyle* find(const std::string& path) const;
    // The rules in the order they were set.
    struct Rule {
        std::string pattern;
        TextureStyle style;
    };
    // Every rule, oldest first.
    const std::vector<Rule>& rules() const { return m_rules; }
    // Counts changes, so a cache can tell (a texture loaded before a change is loaded again).
    uint64_t revision() const { return m_revision; }
    // Every rule as data ({pattern: style}), and back (replacing all).
    nlohmann::json toJson() const;
    bool fromJson(const nlohmann::json& in, std::string* error = nullptr); // (see toJson)
    void clear(); // every rule gone (a change: the revision goes up)

    // True when `pattern` (with * as any run of characters) matches all of `path`.
    static bool matches(const std::string& pattern, const std::string& path);

private:
    std::vector<Rule> m_rules;
    uint64_t m_revision = 0;
};

} // namespace khy
