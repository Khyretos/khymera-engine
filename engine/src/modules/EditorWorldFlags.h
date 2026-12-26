#pragma once
// What the editor's World panel can change on a streamed world, as JSON: world_editor.json's "cells", "layersOff" and
// "stream". Kept by the panel too, so a world its script makes again (a saved Lua file) gets them back (R51).
#include "khy/WorldStream.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <string>

namespace khy::editor {

inline nlohmann::json worldFlags(const WorldStreamer& s) {
    nlohmann::json j;
    nlohmann::json cells = nlohmann::json::object();
    for (const StreamCell* c : s.cells()) {
        const bool pinned = s.pinned(c->name), forced = s.forced(c->name);
        if (c->layer.empty() && !pinned && !forced) continue;
        cells[c->name] = { { "layer", c->layer }, { "pinned", pinned }, { "forced", forced } };
    }
    j["cells"] = cells;
    nlohmann::json off = nlohmann::json::array();
    for (const std::string& l : s.layers())
        if (!s.layerEnabled(l)) off.push_back(l);
    j["layersOff"] = off;
    const StreamConfig& c = s.config();
    j["stream"] = { { "loadRadius", c.loadRadius }, { "unloadRadius", c.unloadRadius }, { "requiredRadius", c.requiredRadius }, { "maxLoaded", c.maxLoaded }, { "maxLoading", c.maxLoading }, { "maxStartsPerUpdate", c.maxStartsPerUpdate } };
    return j;
}

inline void putWorldFlags(WorldStreamer& s, const nlohmann::json& j) {
    const nlohmann::json saved = j.value("cells", nlohmann::json::object()); // kept in a variable: items() of a temporary would dangle
    for (const auto& [name, c] : saved.items()) {
        if (!s.hasCell(name)) continue;
        s.setCellLayer(name, c.value("layer", ""));
        s.pin(name, c.value("pinned", false));
        s.force(name, c.value("forced", false));
    }
    for (const std::string& l : s.layers()) s.setLayerEnabled(l, true);
    for (const auto& l : j.value("layersOff", nlohmann::json::array())) s.setLayerEnabled(l.get<std::string>(), false);
    if (!j.contains("stream")) return;
    StreamConfig& c = s.config();
    const nlohmann::json& g = j["stream"];
    c.loadRadius = g.value("loadRadius", c.loadRadius);
    c.unloadRadius = std::max(g.value("unloadRadius", c.unloadRadius), c.loadRadius);
    c.requiredRadius = g.value("requiredRadius", c.requiredRadius);
    c.maxLoaded = g.value("maxLoaded", c.maxLoaded);
    c.maxLoading = g.value("maxLoading", c.maxLoading);
    c.maxStartsPerUpdate = g.value("maxStartsPerUpdate", c.maxStartsPerUpdate);
}

} // namespace khy::editor
