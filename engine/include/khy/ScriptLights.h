#pragma once
// ScriptLights manages point lights placed by Lua scripts in free engine slots.
#include "khy/Application.h"

#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace khy {

// Manages the point lights scripts place.
class ScriptLights {
// A light's description: place, colour and range (and a spot's cone).
public:
    struct Desc {
        glm::vec3 position{0.0f};
        glm::vec3 color{1.0f};
        float intensity = 1.0f;
        float range = 10.0f;
        bool shadows = false;
        bool rays = false; // shadows ray-traced where the shadow rays trace (Light::rayShadows)
        bool inverseSquare = false; // fades with the square of the distance too (Light::inverseSquare; key lights only)
        // G837: a spot (Light::spotOuter > 0): its cone round `direction` (the way it points), degrees from the axis.
        glm::vec3 direction{ 0.0f, -1.0f, 0.0f };
        float spotInner = 0.0f;
        float spotOuter = 0.0f;
    };
    // Adds a new point light to the first available free slot and returns its index, or -1 if none are free.
    // With the 16 key slots full, a light without shadows goes to Lighting::manyLights (slot 16 and up).
    int add(Lighting& lighting, const std::string& owner, const Desc& desc);
    // Returns true if the specified slot is owned by the given owner; otherwise false.
    bool owns(int slot, const std::string& owner) const;
    // Turns off the light in the specified slot and frees it for reuse.
    void remove(Lighting& lighting, int slot);
    // Removes all lights placed by the specified owner from their slots.
    void releaseAll(Lighting& lighting, const std::string& owner);
    // Clears every script-placed light from all slots in the engine.
    void clear(Lighting& lighting);
    // Returns the number of lights currently owned by the specified owner.
    size_t count(const std::string& owner) const;
    // G420 (forward+ lamps): when this says true, a light without shadows goes to the clustered many lights first
    // (Lighting::manyLights, ENG-F08: each pixel walks only the lights its cell lists) and takes a key slot only when
    // those are full, instead of the other way round. Key slots are walked by every lit pixel. Unset or false: key first.
    // ScriptModule sets it from graphics.clusteredLamps (and KHY_CLUSTERED_LAMPS); never on the GL tier (no clusters).
    void setClusterFirst(std::function<bool()> wanted) { m_clusterFirst = std::move(wanted); }

private:
    // A light a script made: its slot and the script.
    struct Entry {
        int slot;
        std::string owner;
    };
    std::vector<Entry> m_entries;
    std::function<bool()> m_clusterFirst;
    int addKey(Lighting& lighting, const std::string& owner, const Desc& desc);  // a key slot, or -1
    int addMany(Lighting& lighting, const std::string& owner, const Desc& desc); // a many-lights slot (no shadows), or -1
};

} // namespace khy
