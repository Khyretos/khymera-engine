#pragma once
// One object's own physics on top of its material (docs/MATERIALS.md "Per object"): this crate is tougher than
// wood usually is, that bottle shatters sooner, this sign is a 2 mm hollow sheet. Multipliers, so the material's
// values stay the default and a tuned object follows any change to the material. Like Unreal's per-component
// physical material override and Unity's per-collider material, but scaling the material instead of replacing it.
//
//   khy::MaterialTuning t;
//   t.pierce = 3.0f;                                      // takes three times the speed to shoot through
//   const khy::MaterialInfo tough = t.apply(*khy::MaterialLibrary::shared().find("wood"));
#include "khy/MaterialLibrary.h"

#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <string>

namespace khy {

// Per-object scales and choices on a MaterialInfo. 1 (and Auto, 0 thickness) leaves the material as it is.
struct MaterialTuning {
    // Every strength together (tension, compression, shear, hits, cracks, bullets, folds): 2 = twice as hard to break.
    float toughness = 1.0f;
    // How hard it is to shoot through (bulletResistance, bulletLimit): 2 = a round needs more speed to go through.
    float pierce = 1.0f;
    // How hard it is to crack and shatter (crackStrength, hitStrength): 0.5 = a bottle bursts at half the blow.
    float shatter = 1.0f;
    // How hard it is to dent, fold and tear (bend and tear materials: the yield, crease, tear strain).
    float bend = 1.0f;
    // m: its wall or sheet (shell); 0 = the material's own.
    float thickness = 0.0f;
    // Hollow or solid: Auto keeps the material's (cardboard is a shell, stone is solid).
    enum class Hollow : uint8_t { Auto, Solid, Hollow };
    Hollow hollow = Hollow::Auto;

    // True when nothing is changed.
    bool isDefault() const;
    // `base` with these scales and choices (the id stays).
    MaterialInfo apply(const MaterialInfo& base) const;
    // This one, then `more` on top (an asset's tuning, then one copy's): the scales multiply, its thickness and
    // hollow win where it sets them.
    MaterialTuning then(const MaterialTuning& more) const;
    // As data: { toughness, pierce, shatter, bend, thickness, hollow = "auto"|"solid"|"hollow" }, only what differs.
    nlohmann::json toJson() const;
    // Reads what toJson writes; unknown keys or wrong types fail with `error`.
    static bool fromJson(const nlohmann::json& in, MaterialTuning& out, std::string* error = nullptr);
    // "auto", "solid", "hollow".
    static const char* hollowName(Hollow h);
    // From hollowName; false for anything else.
    static bool hollowFromName(const std::string& name, Hollow& out);
};

} // namespace khy
