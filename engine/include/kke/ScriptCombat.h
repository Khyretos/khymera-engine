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
#include "kke/Hitboxes.h"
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
struct ModelData;

// Task 175b: how a hand holds a weapon model (combat.wield without an offset or a turn). The
// handle, `gripAt` of the way up the item's long side (kke::modelHeldShape: a model lying in its
// file is turned up), lies in the palm (kke::Equipment, the palms measured on the body's skin),
// `handleRadius` m thick, the blade out past the thumb: a sword as a hand holds one, not hung from
// the wrist bone by its origin (the partner's sword went through the floor at rest).
struct WeaponGrip {
    glm::mat4 inBone{1.0f};                 // the item in the hand bone's space
    glm::vec3 handle{0.0f};                 // item space: the palm's middle on the handle
    glm::vec3 along{0.0f, 1.0f, 0.0f};      // item space: from the handle toward the tip
    float toTip = 0.0f, toEnd = 0.0f;       // m from the handle to the tip and to the pommel
    bool palm = false;                      // false: the body has no measured palm, the bone holds it
};
WeaponGrip weaponGrip(const ModelData& body, int handBone, bool left, const ModelData& item, float gripAt = 0.12f,
                      float handleRadius = 0.02f);
// Turns `held` (the item, world) about its handle so that neither its tip nor its pommel is under
// `floorY`, keeping the blade's heading; true when it had to. Nothing when the hand itself is there.
bool liftHeldOffFloor(glm::mat4& held, const WeaponGrip& grip, float floorY, const glm::vec3& facing);
// Turns `held` about its handle until its blade (handle to tip, `bladeRadius` thick) is out of every
// one of `body`'s capsules (the wielder's own torso, head, legs, other arm: Kees saw the knife arm go
// through the attacker when it settled); true when it had to. A few small turns, each just far
// enough for the deepest capsule.
bool keepHeldOutOfBody(glm::mat4& held, const WeaponGrip& grip, float bladeRadius, const std::vector<Capsule>& body);
// How far above the fighter's feet a held item's ends stay (m): a blade may touch the floor, not go in.
constexpr float kHeldFloorClearance = 0.02f;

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
        // Task 175b: the handle in item space and how far the item reaches past it each way: the
        // floor guard keeps both ends above the fighter's feet, the blade starts at the handle.
        WeaponGrip held;
        bool placed = false;    // combat.wield {placed = true}: something else puts the item (the player's hand); its blade is read
        // combat.body (task 175b): the body's hurt boxes ride its bones (the duel's per-part capsules,
        // kke::hitboxesFromBodyShape), so a blade hits what it touches, not a sphere in front.
        uint32_t hurtBody = 0;
        std::shared_ptr<const HitboxSet> hitboxes;
        std::vector<int> armChain; // the holding hand, forearm and upper arm: the blade may touch those
        int kept = 0;           // frames the blade was turned out of its own body
        int lifted = 0; // frames the floor guard lifted the item (combat.info's weaponLifted)
        bool started = false;
        MoveStart start;
        float shot = 0.0f;
    };
    Fighter* fighter(lua_State* L, int index, const char* fn);
    void follow(Fighter& f, float dt);
    void placeHurtBoxes(Fighter& f);

    CombatWorld m_world;
    std::map<CombatantId, Fighter> m_fighters;
    std::map<std::string, Weapon> m_weapons;
    std::map<const ModelData*, std::shared_ptr<const HitboxSet>> m_bodies; // hurt boxes per body model, fitted once
    std::vector<std::filesystem::path> m_folders;
    std::function<ModelModule*()> m_models;
    ScriptVM* m_vm = nullptr;
};

} // namespace kke
