#pragma once
// Buttons in the world: walk up to one and press interact (E, or Y on a
// controller) to use it. Kees 2026-11-15: a mini-game should start and
// stop "by pressing a button in the game, not triggering it with a
// keypress", and always have a way out. Every game with Lua has them
// (button.* in docs/SCRIPTING.md, ScriptModule); the prompt "E Start target
// practice" shows while one is in reach, like the prompts on the demos'
// controls bar.
//
//   khy::WorldButtons buttons;
//   int id = buttons.add("targets.lua", { 3, 0, 4 }, 2.2f, "Start target practice");
//   int near = buttons.focus(playerFeet);   // 0: none in reach
//   if (near && interactPressed) ...         // the game runs that button's action
//
// Pure logic (no engine); tests in tests/test_world_buttons.cpp.

#include <glm/glm.hpp>

#include <cstddef>
#include <string>
#include <vector>

namespace khy {

// Buttons in the world that the player uses by walking up and pressing interact.
class WorldButtons {
// One button: its id, owner, place and what it does.
public:
    struct Button {
        int id = 0;
        std::string owner;    // the script (or module) that placed it
        glm::vec3 position{ 0.0f };
        float reach = 2.2f;   // m from the player's feet (sideways), the height at most reach + 1 m apart
        std::string label;    // what pressing it does now ("Start target practice")
        std::string action = "interact"; // the input action that presses it
        bool enabled = true;
        bool prompt = true;   // false: no "E ..." line; the game says it itself (a pickup callout)
        int callback = 0;     // the owner's handle for what it does (a Lua reference)
    };

    // A new button; its id (never 0).
    int add(const std::string& owner, const glm::vec3& position, float reach, std::string label, std::string action = "interact", int callback = 0);
    bool remove(int id);
    Button* find(int id);                 // null when no button has that id
    const Button* find(int id) const;     // the same, read only
    bool owns(int id, const std::string& owner) const; // the button exists and belongs to `owner`
    // Every button of `owner` goes; their callbacks are returned (to let them go).
    std::vector<int> releaseAll(const std::string& owner);
    std::vector<int> clear(); // every button goes; their callbacks are returned
    // The enabled button nearest `player` within its reach (sideways, and
    // not more than reach + 1 m above or below), 0 when none is.
    int focus(const glm::vec3& player) const;
    size_t count(const std::string& owner) const;
    size_t size() const { return m_buttons.size(); }                // buttons of every owner
    const std::vector<Button>& all() const { return m_buttons; }    // every button

private:
    std::vector<Button> m_buttons;
    int m_next = 1;
};

} // namespace khy
