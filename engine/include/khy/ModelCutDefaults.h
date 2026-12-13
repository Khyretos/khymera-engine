#pragma once
// The engine's own model cuts under a game's (G670): assets/kits/model_cuts.json holds cuts for the packs the engine
// knows (Synty vehicles' windows painted into the body's atlas, cut into "Window" so vehicle.spawn draws them
// see-through), and every game gets them. Both are in the model_cuts.json format (khy/ModelFaceCut.h).
#include <nlohmann/json.hpp>

namespace khy {

// `game` with `defaults` added under it: each of the defaults' cuts goes into its model's list unless the game already
// has a cut of that name for that model (the game's wins). Keys starting "_doc" are notes and are left out of the
// defaults. Anything that is not the format is left for ModelFaceCuts::fromJson to report.
inline nlohmann::json withDefaultCuts(nlohmann::json game, const nlohmann::json& defaults) {
    if (!game.is_object()) game = nlohmann::json::object();
    if (!defaults.is_object()) return game;
    for (auto m = defaults.begin(); m != defaults.end(); ++m) {
        if (m.key().rfind("_doc", 0) == 0 || !m->is_array()) continue;
        nlohmann::json& mine = game[m.key()];
        if (!mine.is_array()) mine = nlohmann::json::array();
        const nlohmann::json had = mine;
        for (const auto& cut : *m) {
            const auto named = [&](const nlohmann::json& h) { return h.is_object() && cut.is_object() && h.value("name", "") == cut.value("name", ""); };
            bool taken = false;
            for (const auto& h : had) taken = taken || named(h);
            if (!taken) mine.push_back(cut);
        }
    }
    return game;
}

} // namespace khy
