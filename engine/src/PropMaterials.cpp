// Credit: original (reading what a prop is made of from the words the art packs name it with).
#include "kke/PropMaterials.h"

#include "NameWords.h"

#include <nlohmann/json.hpp>

#include <vector>

namespace kke {

std::string guessPropMaterial(const std::string& assetName) {
    using name_words::any;
    const std::vector<std::string> ws = name_words::words(assetName);
    if (ws.empty()) return {};
    struct Rule {
        const char* material;
        std::vector<const char*> words;
    };
    // The first rule with a word wins: named materials, then what things usually are.
    static const Rule kRules[] = {
        { "cardboard", { "cardboard", "carton", "parcel", "package" } },
        { "plastic", { "plastic", "crash" } },
        { "glass", { "glass", "window", "windscreen", "windshield", "bottle", "jar", "mirror", "bulb", "lightbulb" } },
        { "brick", { "brick" } },
        { "concrete", { "concrete", "cement", "jersey" } },
        { "wood", { "wood", "wooden", "timber", "plank", "log", "logpile", "plywood" } },
        { "steel", { "steel", "metal", "iron", "chrome", "tin", "copper", "brass" } },
        { "stone", { "stone", "rock", "boulder", "marble", "granite", "cobble" } },
        // What things usually are.
        { "plastic", { "cone", "bucket", "tub", "wheelie" } },
        { "concrete", { "kerb", "curb", "slab", "pillar", "culvert" } },
        { "steel", { "oil", "pipe", "girder", "rail", "railing", "container", "locker", "dumpster", "skip", "bin", "can", "drum", "veh", "vehicle", "car",
                     "truck", "van", "bike", "motorbike", "anvil", "scaffold", "toolcabinet", "generator", "engine", "hydrant", "lamp", "pole" } },
        { "wood", { "crate", "barrel", "box", "pallet", "fence", "chair", "table", "bench", "door", "shelf", "stool", "bed", "desk", "cabinet",
                    "workbench", "ladder", "cupboard", "wardrobe", "beam", "board", "chest", "coffin", "wheelbarrow", "stall", "gate", "tree", "stump" } },
        { "stone", { "statue", "column", "gravestone", "tombstone", "headstone", "fountain", "monument", "ruin" } },
    };
    // Road barrels are plastic, and a building site's drums are steel; elsewhere a barrel is wooden (the list above).
    if (any(ws, { "barrel" }) && !any(ws, { "wood", "wooden" })) {
        if (any(ws, { "traffic", "water" })) return "plastic";
        if (assetName.find("Construction") != std::string::npos) return "steel";
    }
    for (const Rule& r : kRules)
        if (any(ws, r.words)) return r.material;
    return {};
}

PropMaterials& PropMaterials::shared() {
    static PropMaterials props;
    return props;
}

std::string PropMaterials::chosen(const std::string& asset) const {
    const auto it = m_chosen.find(asset);
    return it == m_chosen.end() ? std::string() : it->second;
}

std::string PropMaterials::of(const std::string& asset) const {
    const std::string mine = chosen(asset);
    return mine.empty() ? guessPropMaterial(asset) : mine;
}

void PropMaterials::set(const std::string& asset, const std::string& material) {
    if (asset.empty()) return;
    if (material.empty()) m_chosen.erase(asset);
    else m_chosen[asset] = material;
}

bool PropMaterials::add(const nlohmann::json& choices, std::string* error) {
    auto fail = [error] {
        if (error) *error = "prop materials must be a map of asset name -> material id";
        return false;
    };
    if (!choices.is_object()) return fail();
    for (auto it = choices.begin(); it != choices.end(); ++it)
        if (!it->is_string()) return fail();
    for (auto it = choices.begin(); it != choices.end(); ++it) set(it.key(), it->get<std::string>());
    return true;
}

nlohmann::json PropMaterials::toJson() const {
    nlohmann::json out = nlohmann::json::object();
    for (const auto& [asset, material] : m_chosen) out[asset] = material;
    return out;
}

void PropMaterials::clear() { m_chosen.clear(); }

} // namespace kke
