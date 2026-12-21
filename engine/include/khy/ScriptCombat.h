#pragma once
// ScriptCombat: melee combat for Lua scripts, combat.* (khy/Combat.h, khy/Moveset.h, task 175).
//
//   local hero = combat.add{ team = 0, weapon = "sword_shield", build = "light" }
//   combat.place(hero, pos, facing)                -- every frame, from the body
//   combat.press(hero, "light", "left")            -- a swing from the left, buffered
//   for _, e in ipairs(combat.step(dt)) do ... end -- what landed: hit, blocked, parried...
//   local s = combat.started(hero)                 -- a move began: play s.clip (s.mirror, s.rate)
//
// One CombatWorld per ScriptModule; fighters belong to the script that added them and go when
// it unloads. docs/COMBAT.md, docs/api/lua/combat.yaml.
#include "khy/Combat.h"
#include "khy/CombatTargeting.h"
#include "khy/EnemyBrain.h"
#include "khy/Hitboxes.h"
#include "khy/LimbHits.h"
#include "khy/Moveset.h"
#include "khy/SwordForm.h"
#include "khy/WeaponForm.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

struct lua_State;

namespace khy {

class ScriptVM;
class ModelModule;
struct ModelData;

// Task 175b: how a hand holds a weapon model (combat.wield without an offset or a turn). The
// handle, `gripAt` of the way up the item's long side (khy::modelHeldShape: a model lying in its
// file is turned up), lies in the palm (khy::Equipment, the palms measured on the body's skin),
// `handleRadius` m thick, the blade out past the thumb: a sword as a hand holds one, not hung from
// the wrist bone by its origin (the partner's sword went through the floor at rest).
struct WeaponGrip {
    glm::mat4 inBone{1.0f};                 // the item in the hand bone's space
    glm::vec3 handle{0.0f};                 // item space: the palm's middle on the handle
    glm::vec3 along{0.0f, 1.0f, 0.0f};      // item space: from the handle toward the tip
    float toTip = 0.0f, toEnd = 0.0f;       // m from the handle to the tip and to the pommel
    bool palm = false;                      // false: the body has no measured palm, the bone holds it
};
// Where a weapon sits in the hand of a body.
WeaponGrip weaponGrip(const ModelData& body, int handBone, bool left, const ModelData& item, float gripAt = 0.12f,
                      float handleRadius = 0.02f);
// The same from a grip someone placed (a grab point from the editor's Interactions, task 158-6 /
// 202b): `gripFrame` in item space, its origin on the handle's axis where the palm's middle goes, +Y
// toward the blade (the working end), +Z the way the palm faces through the handle.
WeaponGrip weaponGripAt(const ModelData& body, int handBone, bool left, const ModelData& item, const glm::mat4& gripFrame,
                        float handleRadius = 0.02f);

// Turns `held` (the item, world) about its handle so that neither its tip nor its pommel is under
// `floorY`, keeping the blade's heading; true when it had to. Nothing when the hand itself is there.
bool liftHeldOffFloor(glm::mat4& held, const WeaponGrip& grip, float floorY, const glm::vec3& facing);
// Task 196: a fighter that is down holds its weapon loosely on the floor: the blade turned about the
// handle to lie flat (its tip `floorY` high), pointing `away` (from the body, so it lies beside it,
// never across it or stood on its point). `amount` 0..1 eases it in. True when it turned.
bool layHeldOnFloor(glm::mat4& held, const WeaponGrip& grip, float floorY, const glm::vec3& away, float amount);
// Turns `held` about its handle until its blade (handle to tip, `bladeRadius` thick) is out of every
// one of `body`'s capsules (the wielder's own torso, head, legs, other arm: Kees saw the knife arm go
// through the attacker when it settled); true when it had to. A few small turns, each just far
// enough for the deepest capsule.
bool keepHeldOutOfBody(glm::mat4& held, const WeaponGrip& grip, float bladeRadius, const std::vector<Capsule>& body);
// Task 202b: turns `held` about its handle `weight` (0..1) of the way to the rest guard: the blade
// forward, kHeldRestDown below level and kHeldRestOut to the holding hand's side, clear of the
// body at its side (the partner's resting blade lay across its own body). True when it turned.
bool restHeld(glm::mat4& held, const WeaponGrip& grip, const glm::vec3& facing, bool left, float weight);
constexpr float kHeldRestDown = 0.6f;  // radians below level (~35 degrees): the tip clears the floor from the hip
constexpr float kHeldRestOut = 0.35f;  // the share of the blade's line to the side, away from the legs
constexpr float kHeldRestRate = 3.0f;   // per second: the blade eases into the rest guard over ~0.3 s
constexpr float kHeldRestLeave = 12.0f; // per second: and out of it over ~0.08 s when a swing starts (no one-frame snap)
// How far above the fighter's feet a held item's ends stay (m): a blade may touch the floor, not go in.
constexpr float kHeldFloorClearance = 0.02f;
// Task 196: the wide way of an item's cross-section between `from` and `to` of its length past the
// handle (item space, square to grip.along): the way a blade's edges or a hammer head's faces point.
// `flatness`: how much wider than thick that part is (1 = round, a stick: no edge to lead with).
glm::vec3 strikeWideAxis(const ModelData& item, const WeaponGrip& grip, float from, float to, float* flatness = nullptr);
// A cross-section less flat than this has no edge or face to aim (a stick, a club): any side strikes.
constexpr float kRoundFlatness = 1.6f;
// How deep a blade may sink into a body it hits before it is held out (m): a cut goes in a little.
constexpr float kBladeSink = 0.03f;

// Melee combat for Lua scripts (combat.*).
class ScriptCombat {
public:
    ScriptCombat();
    ~ScriptCombat();
    ScriptCombat(const ScriptCombat&) = delete;
    ScriptCombat& operator=(const ScriptCombat&) = delete;

    // `models` gives the model module (weapons follow hand bones), or null.
    void bind(ScriptVM& vm, std::function<ModelModule*()> models);
    // Where an item's own grab point is (task 202b): the first grab shape of its asset in the game's
    // interactions.json (khy/Interactions.h), item space, with its handle radius; false: none. The
    // script module sets it; combat.wield then holds the item there unless the script places it.
    using GrabLookup = std::function<bool(uint32_t item, glm::mat4& frame, float& handleRadius)>;
    // Sets how to find where a fighter can be grabbed.
    void setGrabLookup(GrabLookup lookup) { m_grab = std::move(lookup); }
    // Folders weapons are read from, first match wins (the game's combat/, then assets/combat).
    void setFolders(std::vector<std::filesystem::path> folders);
    // `source` was unloaded: its fighters go.
    void release(const std::string& source);

    // The combat world.
    CombatWorld& world() { return m_world; }
    // How many fighters there are.
    size_t fighters() const { return m_fighters.size(); }
    // A weapon by name (loaded once), null with the reason in `error`.
    const Weapon* weapon(const std::string& name, std::string* error = nullptr);
    // The style file `name`.form.json|yml in the weapon folders (khy/WeaponForm.h), or null with the reason.
    std::shared_ptr<const WeaponFormData> weaponForm(const std::string& name, std::string* error = nullptr);

    // For the editor's Weapon Styles view (EditorWeaponStyleUi.cpp): the fighters that fight from a style file, a
    // loaded style to change in place (every fighter in it shows the change with its next frame), the file it was
    // read from, and one fighter held still in one key of its style (null: it moves again).
    struct StyleFighter {
        CombatantId id = 0;
        uint32_t body = 0, item = 0; // model instances
        std::string weapon, style;   // "longsword", "longsword_high_guard"
        bool left = false;
        bool held = false;           // held still in a key (holdStyleKey)
    };
    // Who fights from a style file now.
    std::vector<StyleFighter> styleFighters() const;
    // The loaded style `name` to change in place, or null when no fighter has asked for it yet.
    WeaponFormData* editStyle(const std::string& name);
    // The file style `name` is read from ("" when there is none).
    std::filesystem::path styleFile(const std::string& name) const;
    // Writes style `name` as it is now over its file (saveWeaponFormFile). False with the reason.
    bool saveStyle(const std::string& name, std::filesystem::path* written = nullptr, std::string* error = nullptr);
    // Reads style `name` from its file again, dropping what was changed here. False with the reason.
    bool reloadStyle(const std::string& name, std::string* error = nullptr);
    // Holds fighter `id`'s weapon in this key of its style (a copy), or lets it move again (null).
    void holdStyleKey(CombatantId id, const WeaponFormKey* key);
    // What a fighter's last frame of its style came to (the hands' places and misses, the clipping), or null.
    const WeaponFormResult* styleResult(CombatantId id) const;
    // Every style file in the weapon folders by name ("longsword_plough"), sorted (Kees 2026-12-04: "the dropdown
    // should occupy all the styles").
    std::vector<std::string> styleNames() const;
    // The weapon style `style` belongs to: the weapon whose file names it as its form, else the weapon its name starts
    // with ("longsword_ox": longsword); "" when none.
    std::string styleWeapon(const std::string& style);
    // Fighter `id` changes to style `name` of its weapon, as combat.formStyle does (the blade goes to the new guard
    // over `seconds`). False with the reason.
    bool setFighterStyle(CombatantId id, const std::string& name, float seconds = 0.3f, std::string* error = nullptr);
    // Shows fighter `id`'s attack from `from` once, the style alone (no hit is made), `speed` times as fast as a light
    // attack (0.25: slow motion). Let go of a held key first (holdStyleKey(id, null)). False when its style has no such
    // attack.
    bool previewStyleAttack(CombatantId id, SwingFrom from, float speed = 1.0f);
    // True while fighter `id`'s style is in a cut (a preview or a real attack).
    bool styleCutting(CombatantId id) const;

private:
    // One combat.add fighter: its combo runner, what it wields and how, and its enemy brain.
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
        bool left = false;      // held in the left hand (the rest guard's side)
        float rest = 0.0f;      // 0..1: how far the blade has eased into the rest guard (task 202b)
        bool placed = false;    // combat.wield {placed = true}: something else puts the item (the player's hand); its blade is read
        // combat.body (task 175b): the body's hurt boxes ride its bones (the duel's per-part capsules,
        // khy::hitboxesFromBodyShape), so a blade hits what it touches, not a sphere in front.
        uint32_t hurtBody = 0;
        std::shared_ptr<const HitboxSet> hitboxes;
        bool drawCuts = false;  // task 177: a limb cut off is drawn cut off on hurtBody (combat.body {wounds = true})
        // G1013: the body's skin as one piece per bone (combat.body {skin = true}), placed with the hurt boxes: a blade
        // lands where it meets the skin (the event's onSkin, piece and rest), not the capsules' air round a limb.
        std::shared_ptr<const std::vector<BonePiece>> skin;
        std::vector<glm::mat4> skinMatrices; // this step's (bone world times inverse bind)
        std::vector<int> armChain; // the holding hand, forearm and upper arm: the blade may touch those
        int kept = 0;           // frames the blade was turned out of its own body
        // Task 196, strike surfaces (Weapon::strike): the item's wide way across its striking part
        // (item space, square to the blade; a blade's edges, a hammer head's faces), the roll and tilt
        // the hand gives it now so that side leads, and how it met the last step's motion.
        glm::vec3 wide{1.0f, 0.0f, 0.0f};
        bool round = false;               // no edge to lead with (strikeWideAxis flatness under kRoundFlatness)
        float roll = 0.0f, tilt = 0.0f;   // degrees
        glm::vec3 tiltAxis{1.0f, 0.0f, 0.0f}; // item space
        glm::mat4 adjust{1.0f};           // item space, about the handle: roll and tilt (and keep-out)
        bool adjustShared = false;        // placed: the script passes it to the hand (combat.heldAdjust)
        glm::vec3 lastCentre{0.0f};
        bool haveLast = false;
        float quality = 1.0f;
        std::string surface;              // "edge", "face", "point", "flat" (a blade's side), "side" (a head's)
        float down = 0.0f;                // 0..1: how far the weapon is laid on the floor (the fighter is down)
        int laid = 0;                     // frames the weapon lay on the floor
        int aimed = 0, wrong = 0, keptOff = 0; // frames: rolled to lead, landed wrong, held out of a body it hit
        float wristTurn = 0.0f; // degrees the blade stands off the hand's own line this frame (combat.info's wristTurn)
        // How far the handle as drawn last frame stood from the fist as drawn (m; combat.info's gripGap): 0 while the item
        // is placed from the drawn pose (ModelModule::attach); a frame's worth of hand motion if it trails.
        float gripGap = 0.0f;
        glm::mat4 inHand{ 1.0f }; // the item in the hand's bone, as follow() last put it
        bool haveInHand = false;
        int wristLimited = 0; // frames the blade was brought back toward the hand's own line (a wrist turns 55 degrees)
        int lifted = 0; // frames the floor guard lifted the item (combat.info's weaponLifted)
        bool started = false;
        MoveStart start;
        // Weapon::form "sword": the arm follows the sword form (khy/SwordForm.h) through a pose modifier on the body.
        SwordForm form;
        bool formOn = false;                 // this fighter put the form's pose modifier on its body
        TwoBoneChain formArm;                // the holding upper arm, forearm and hand
        glm::vec3 formAlong{0.0f, 1.0f, 0.0f}, formEdge{1.0f, 0.0f, 0.0f}; // the blade's length and its edge in the hand bone
        // Weapon::form naming a style file (*.form.json, khy/WeaponForm.h): the whole body follows it (both hands, the
        // chest, the stance and its steps), aimed where the game says (combat.formAim).
        WeaponForm style;
        bool styleOn = false;
        bool styleHeld = false;               // the editor holds the weapon in styleHeldKey (holdStyleKey)
        WeaponFormKey styleHeldKey;
        std::string weaponName;               // the weapon it was added with
        WeaponFormRig styleRig;
        float aimYaw = 0.0f, aimPitch = 0.0f; // degrees right / up of straight ahead the next attack is aimed
        float advance = 0.0f;                 // m the style's steps have carried the body forward, not yet taken (combat.formAdvance)
        WeaponFormResult styleResult;         // what the last frame's pose came to (combat.info's form table)
        // Body contact (combat.bodyContact, khy/BodyContact.h): the style's arms are kept out of the fighter's own body.
        std::shared_ptr<const BodyContact> bodyContact;
        WeaponFormContactState contactState;
        // Walking in the guard: where the fighter was placed last step (its feet follow the body over the floor,
        // WeaponForm::walk), and the metres of the style's own steps handed out that the game has yet to move it by.
        glm::vec3 walkFeet{ 0.0f }, walkFacing{ 0.0f, 0.0f, 1.0f };
        bool walkHave = false;
        float walkOwed = 0.0f;
        float shot = 0.0f;
        // Task 184, free-flow targeting: the enemy chosen (the soft lock), the hard lock, and the numbers for both.
        targeting::Lock lock;
        CombatantId target = 0;
        targeting::Config targeting;
        // Task 185, enemy AI: the mind (combat.brain), null for a fighter the game steers itself.
        std::unique_ptr<enemy::Brain> brain;
    };
    // The enemies of fighter `f` that may be chosen: alive, on another team, with how dangerous each is now.
    std::vector<targeting::Candidate> enemiesOf(const Fighter& f) const;
    // The fighter whose id is at `index`, else a Lua error naming `fn`.
    Fighter* fighter(lua_State* L, int index, const char* fn);
    // Puts the wielded item in the hand for this frame: aimed, kept out of
    // bodies and the floor, back within a wrist's turn of the hand's line,
    // dropped beside a fighter that is down. Its blade becomes the strike volume.
    void follow(Fighter& f, float dt);
    void formOff(Fighter& f); // takes the sword form's pose modifier off the body
    // Turns the blade about its handle at the weapon's aim rate: rolled so
    // the edge leads the motion, a thrust tilted toward the nearest hurt box.
    void aim(Fighter& f, const glm::mat4& base, float dt);
    glm::mat4 styleGrip(const Fighter& f) const; // the style's own grip in the item's space (identity without one)
    // The fighter's hurt boxes from its hitboxes on the body's pose this frame.
    void placeHurtBoxes(Fighter& f);

    CombatWorld m_world;
    std::map<int, enemy::AttackTokens> m_tokens; // per team: who may strike now
    std::map<CombatantId, Fighter> m_fighters;
    std::map<const ModelData*, std::shared_ptr<const BodyContact>> m_bodyContacts; // one cut per body model (combat.bodyContact)
    std::map<std::string, Weapon> m_weapons;
    std::map<std::string, std::shared_ptr<WeaponFormData>> m_forms; // style files by name, read once (the editor changes them in place)
    std::map<const ModelData*, std::shared_ptr<const HitboxSet>> m_bodies; // hurt boxes per body model, fitted once
    std::map<const ModelData*, std::shared_ptr<const HitboxSet>> m_woundBodies; // the same with wounds (combat.body {wounds = true})
    // G1013/G811: one cut into bone pieces per body model (combat.body {skin = true}, combat.skinRecord), and each body
    // instance's pose over the last ticks for a host judging a friend's hit (combat.skinRecord, combat.skinJudge).
    std::map<const ModelData*, std::shared_ptr<const std::vector<BonePiece>>> m_skins;
    std::map<uint32_t, LimbPoseHistory> m_skinHistory;
    std::map<const ModelData*, std::vector<glm::vec4>> m_skinBounds; // per piece of m_skins: a ball round it, rest space (xyz centre, w radius)
    // The pieces of a model instance's body (cut the first time; null when it has no skin), with its pose now.
    std::shared_ptr<const std::vector<BonePiece>> skinOf(uint32_t instance, glm::mat4* model = nullptr, std::vector<glm::mat4>* skin = nullptr);
    std::vector<std::filesystem::path> m_folders;
    std::function<ModelModule*()> m_models;
    GrabLookup m_grab;
    ScriptVM* m_vm = nullptr;
};

} // namespace khy
