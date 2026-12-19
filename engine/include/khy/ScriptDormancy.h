#pragma once
// ScriptDormancy: the dormancy.* Lua API over khy::Dormancy (G430): a game's buildings are dormant (one static mesh and box) or
// awake (their pieces in the world); the engine decides which each frame from where the players are and what was hit, and tells
// the game's functions to build the pieces (wake) or put the building back to its static mesh (sleep).
#include "khy/Dormancy.h"

#include <map>
#include <span>
#include <string>

struct lua_State;

namespace khy {

class ScriptVM;

// The dormancy.* Lua functions and the buildings the scripts made.
class ScriptDormancy {
public:
    // Adds the dormancy.* functions to a script.
    void bind(ScriptVM& vm);
    // One frame: where every player is. Calls the wake and sleep functions of the buildings that changed.
    void update(float dt, ScriptVM& vm, std::span<const glm::vec3> viewers);
    // Takes away the buildings `source` made.
    void release(const std::string& source);
    // How many buildings scripts made.
    size_t size() const { return m_entries.size(); }
    // The logic underneath, read only.
    const Dormancy& logic() const { return m_dormancy; }

private:
    // A watched thing's script and its wake and sleep callbacks.
    struct Entry {
        std::string source;
        int onWake = 0, onSleep = 0; // Lua function refs (0: none)
    };
    ScriptVM* m_vm = nullptr;
    Dormancy m_dormancy;
    std::map<int, Entry> m_entries;
};

} // namespace khy
