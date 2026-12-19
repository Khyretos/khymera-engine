#include "khy/ScriptLights.h"
#include <algorithm>
#include <string>

namespace khy {

int ScriptLights::add(Lighting& lighting, const std::string& owner, const Desc& desc) {
    if (!desc.shadows && m_clusterFirst && m_clusterFirst()) {
        const int slot = addMany(lighting, owner, desc);
        return slot >= 0 ? slot : addKey(lighting, owner, desc);
    }
    const int slot = addKey(lighting, owner, desc);
    return slot >= 0 ? slot : addMany(lighting, owner, desc);
}

int ScriptLights::addKey(Lighting& lighting, const std::string& owner, const Desc& desc) {
    // Slot 0 is the sun and 1 the mood's fill light: the mood and the clock set (and switch off) those every frame.
    for (int i = 2; i < Lighting::kMaxLights; ++i) {
        if (lighting.lights[static_cast<size_t>(i)].enabled || std::find_if(m_entries.begin(), m_entries.end(), [slot=i](const Entry& e){ return e.slot == slot; }) != m_entries.end()) continue;
        Light& l = lighting.lights[static_cast<size_t>(i)];
        l = Light{};
        l.enabled = true;
        l.isDirectional = false;
        l.position = desc.position;
        l.color = desc.color;
        l.intensity = desc.intensity;
        l.range = desc.range;
        l.castsShadows = desc.shadows;
        l.rayShadows = desc.rays;
        l.inverseSquare = desc.inverseSquare;
        l.direction = desc.direction; // G837: a spot's cone
        l.spotInner = desc.spotInner;
        l.spotOuter = desc.spotOuter;
        m_entries.push_back({i, owner});
        return i;
    }
    return -1;
}

int ScriptLights::addMany(Lighting& lighting, const std::string& owner, const Desc& desc) {
    // The many lights (ENG-F08), reusing a freed one first; a light with shadows needs a key slot.
    if (desc.shadows) return -1;
    size_t many = 0;
    while (many < lighting.manyLights.size() && lighting.manyLights[many].enabled) ++many;
    if (many == lighting.manyLights.size()) {
        if (many >= Lighting::kMaxManyLights) return -1;
        lighting.manyLights.emplace_back();
    }
    Light& l = lighting.manyLights[many];
    l = Light{};
    l.enabled = true;
    l.isDirectional = false;
    l.position = desc.position;
    l.color = desc.color;
    l.intensity = desc.intensity;
    l.range = desc.range > 0.0f ? desc.range : Lighting::kDefaultManyRange;
    // G593 r5 (Windows 4e75014fb: still one broad lit road, no pool per post): the many lights kept the plain falloff
    // whatever the script asked, so every street lamp and room light past the first 14 lit a flat disk to its range.
    l.inverseSquare = desc.inverseSquare;
    l.direction = desc.direction; // G837: a spot's cone (the many lights shade it too)
    l.spotInner = desc.spotInner;
    l.spotOuter = desc.spotOuter;
    const int slot = Lighting::kMaxLights + static_cast<int>(many);
    m_entries.push_back({slot, owner});
    return slot;
}

bool ScriptLights::owns(int slot, const std::string& owner) const {
    return std::find_if(m_entries.begin(), m_entries.end(), [slot, owner](const Entry& e){ return e.slot == slot && e.owner == owner; }) != m_entries.end();
}

void ScriptLights::remove(Lighting& lighting, int slot) {
    if (slot >= 0 && (slot < Lighting::kMaxLights || static_cast<size_t>(slot - Lighting::kMaxLights) < lighting.manyLights.size())) {
        lighting.at(slot).enabled = false;
        m_entries.erase(std::remove_if(m_entries.begin(), m_entries.end(), [slot](const Entry& e){ return e.slot == slot; }), m_entries.end());
    }
}

void ScriptLights::releaseAll(Lighting& lighting, const std::string& owner) {
    for (auto& e : m_entries) {
        if (e.owner == owner && e.slot >= 0 && (e.slot < Lighting::kMaxLights || static_cast<size_t>(e.slot - Lighting::kMaxLights) < lighting.manyLights.size())) {
            lighting.at(e.slot).enabled = false;
        }
    }
    m_entries.erase(std::remove_if(m_entries.begin(), m_entries.end(), [owner](const Entry& e){ return e.owner == owner; }), m_entries.end());
}

void ScriptLights::clear(Lighting& lighting) {
    for (auto& e : m_entries) {
        if (e.slot >= 0 && (e.slot < Lighting::kMaxLights || static_cast<size_t>(e.slot - Lighting::kMaxLights) < lighting.manyLights.size())) {
            lighting.at(e.slot).enabled = false;
        }
    }
    m_entries.clear();
}

size_t ScriptLights::count(const std::string& owner) const {
    return static_cast<size_t>(std::count_if(m_entries.begin(), m_entries.end(), [owner](const Entry& e){ return e.owner == owner; }));
}

} // namespace khy
