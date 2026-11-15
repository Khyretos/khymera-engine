#pragma once
// ScriptCombat: melee combat for Lua scripts, combat.* (kke/Combat.h, kke/Moveset.h, task 175).
//
//   local hero = combat.add{ team = 0, weapon = "sword_shield", build = "light" }
//   combat.place(hero, pos, facing)                -- every frame, from the body
//   combat.press(hero, "light", "left")            -- a swing from the left, buffered
//   for _, e in ipairs(combat.step(dt)) do ... end -- what landed: hit, blocked, parried...
//   local s = combat.started(hero)                 -- a move began: play s.clip (s.mirror, s.rate)
//
// One CombatWorld per ScriptModule; fighters belong to the script that added them and go when
// it unloads. docs/COMBAT.md, docs/api/lua/combat.yaml.
#include "kke/Combat.h"
#include "kke/Moveset.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

struct lua_State;

namespace kke {

class ScriptVM;
class ModelModule;

class ScriptCombat {
public:
    ScriptCombat();
    ~ScriptCombat();
    ScriptCombat(const ScriptCombat&) = delete;
    ScriptCombat& operator=(const ScriptCombat&) = delete;

    // `models` gives the model module (weapons follow hand bones), or null.
    void bind(ScriptVM& vm, std::function<ModelModule*()> models);
    // Folders weapons are read from, first match wins (the game's combat/, then assets/combat).
    void setFolders(std::vector<std::filesystem::path> folders);
    // `source` was unloaded: its fighters go.
    void release(const std::string& source);

    CombatWorld& world() { return m_world; }
    size_t fighters() const { return m_fighters.size(); }
    // A weapon by name (loaded once), null with the reason in `error`.
    const Weapon* weapon(const std::string& name, std::string* error = nullptr);

private:
    struct Fighter {
        CombatantId id = 0;
        std::string source;
        std::unique_ptr<ComboRunner> combo;
        // combat.wield: the weapon model follows a hand bone; while a swing
        // is active its blade is the strike volume.
        uint32_t body = 0, item = 0;
        int bone = -1;
        glm::mat4 grip{1.0f};
        float length = 0.0f, radius = 0.05f;
        bool started = false;
        MoveStart start;
        float shot = 0.0f;
    };
    Fighter* fighter(lua_State* L, int index, const char* fn);
    void follow(Fighter& f, float dt);

    CombatWorld m_world;
    std::map<CombatantId, Fighter> m_fighters;
    std::map<std::string, Weapon> m_weapons;
    std::vector<std::filesystem::path> m_folders;
    std::function<ModelModule*()> m_models;
    ScriptVM* m_vm = nullptr;
};

} // namespace kke
