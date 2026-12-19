#pragma once

#include "CommandHud.h"
#include "CommandInput.h"
#include "Humanoid.h"
#include "Scenery.h"

#include "khy/Module.h"
#include "khy/OrderBridge.h"
#include "khy/OrderScript.h"
#include "khy/Orders.h"
#include "khy/ai/AiWorld.h"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace khy {
class DynamicMeshRenderer;
class InputModule;
class ModelModule;
class RigidBodyModule;
} // namespace khy

namespace platoon {

// Platoon (README.md): a squad of six on a training ground, five enemies
// dug in across it. Select soldiers (click, drag a box, groups, a finger,
// a controller's reticle) and order them: go there in a formation, hold
// position, take cover, attack a target, focus fire, regroup; everyone or
// one soldier at a time.
//
// Orders are the engine's (khy/Orders.h, docs/COMMANDS.md); every soldier,
// friend or foe, is an agent of the AI core (khy/ai/AiWorld.h) and the
// orders reach it through khy::AiOrderBridge. Formations and cover are this
// layer's: slots come from khy::formationSlots, cover spots from the
// crates and walls on the field. Shots are the AI's Attack events; this
// game rolls the hit (cover and line of sight count) and deals the damage.
//
// Headless: KHY_PLATOON_DEMO=1 plays a whole assault by itself and logs
// it; KHY_PLATOON_QUIT=<s> quits after that long.
class PlatoonModule : public khy::Module, public khy::IOrderHost {
public:
    PlatoonModule();
    ~PlatoonModule() override;
    const char* name() const override { return "Platoon"; }
    bool drawsOnGlTier() const override { return true; } // its drawing goes through the RHI the GL tier runs
    std::vector<khy::ModuleDependency> dependencies() const override;
    void init(khy::Application& app) override;
    void update(const khy::UpdateContext& ctx) override;
    // Paused or not: hides the command HUD under the game's menu (update() does not run while the pause menu is open).
    void frameStart(const khy::UpdateContext&) override { if (m_hud) m_hud->syncCover(); }
    void render(const khy::RenderContext& ctx) override;
    void renderShadow(const khy::ShadowRenderContext& ctx) override;
    void onInput(const khy::InputEvent& event) override;
    void shutdown() override;

    // khy::IOrderHost: Lua orders go to whoever is selected.
    uint32_t player() const override { return 0; }
    std::vector<uint32_t> selected() const override { return m_selection.ids(); }

    static constexpr uint32_t kFirstSoldier = 1, kFirstEnemy = 100;

private:
    struct Soldier {
        uint32_t id = 0;
        std::string name;
        bool enemy = false;
        float hp = 100.0f, maxHp = 100.0f;
        bool dead = false;
        float deadFor = 0.0f;
        glm::vec3 pos{0.0f};
        glm::vec3 spawn{0.0f};     // where it starts (the demo's loop puts everyone back)
        float spawnYaw = 0.0f;
        float yaw = 0.0f;          // AiWorld's convention: 0 = +Z, 90 = +X
        uint32_t aimAt = 0;        // who it last shot at
        float sinceShot = 1e9f;
        bool covering = false;     // told to hold a cover spot:
        glm::vec3 coverPos{0.0f};  //   where to crouch
        glm::vec3 coverFacing{0.0f}; // toward the cover (and the danger past it)
        std::unique_ptr<command_kit::Humanoid> body;
    };
    // Something to hide behind: a crate, a barrier (a box on the ground).
    struct CoverObject {
        glm::vec3 pos{0.0f};
        glm::vec3 half{0.0f};      // its own half extents (x across, z deep)
        float yaw = 0.0f;          // degrees about +Y
    };
    struct CoverSpot {
        glm::vec3 pos{0.0f};       // where to crouch
        glm::vec3 facing{0.0f};    // toward the cover (and the danger past it)
        int object = -1;
    };
    struct Tracer { glm::vec3 from{0.0f}, to{0.0f}; float left = 0.0f; bool hit = false; };

    void buildField();
    // Objective and waves, all from levels/range.level.json: an "objective" entity (props title, done, wave_delay)
    // and "enemy" entities with a "wave" prop (1 = on the field at the start, 2 = comes when wave 1 is down, ...).
    struct PendingEnemy { int wave = 1; glm::vec3 pos{0.0f}; };
    void loadObjective();
    void updateWaves(float dt);
    std::vector<PendingEnemy> m_pending;
    std::string m_objTitle = "Clear the range", m_objDone = "Range cleared! Well done.";
    int m_wave = 1, m_waveCount = 1;
    float m_waveDelay = 3.0f, m_waveWait = 0.0f;
    uint32_t m_nextEnemy = kFirstEnemy;
    void reviveAll(); // the demo's loop: everyone alive at the start again, the enemy holding its line
    std::vector<glm::vec3> levelPosts(const char* classname) const; // the positions of that class in the level file
    // G267: the level file, levels/<name>.level.json; KHY_PLATOON_LEVEL=<name> picks one (default "range"; "battle"
    // is the same fight dressed with POLYGON Battle Royale props). A missing one falls back to range.
    std::filesystem::path levelFile() const;
    bool loadCoverLevel(); // cover and props from the level file; false: use the built-in list
    // A pack model (`pack` tried first) with a collider and walked around; `spots` false: a prop, no cover spots.
    // Placed, its half extents come from the model's own bounds (the level's "half" is only the brown block's size).
    void addCover(const char* model, const glm::vec3& pos, float yaw, const glm::vec3& half, const std::string& pack = {}, bool spots = true);
    void addSoldier(uint32_t id, const std::string& name, const glm::vec3& pos, bool enemy);
    Soldier* soldier(uint32_t id);
    const Soldier* soldier(uint32_t id) const;
    std::vector<uint32_t> living(bool enemy) const;

    // Orders.
    void give(khy::OrderKind kind, uint32_t target = 0, const glm::vec3* point = nullptr, bool queue = false);
    void takeCover(const glm::vec3* near = nullptr);
    // Cover spots on the side of each obstacle away from `threat`.
    std::vector<CoverSpot> coverSpots(const glm::vec3& threat) const;
    glm::vec3 threatFor(bool enemy) const;           // where the other side is (its middle)
    int coverObjectNear(const glm::vec3& p, float within) const; // -1: none that close
    bool inCover(const Soldier& s) const;
    void cycleFormation();
    void padSelect(khy::InputMap& in, command_kit::CommandInput::Frame& f, float dt);
    void buildPanel();
    void selectAll();
    void cycleSelection(int step);
    khy::PointerTarget pick(const glm::vec2& pointer) const;
    std::vector<khy::ScreenUnit> screenUnits() const;
    void click(const command_kit::CommandInput::Frame& f);
    void giveContext(const glm::vec2& pointer, bool force, bool queue);
    void giveWheel(int item, const glm::vec2& pointer);
    void pressButton(int button);

    // The fight.
    void handleEvents(const std::vector<khy::ai::AiEvent>& events);
    void shoot(Soldier& from, Soldier& at);
    bool clearShot(const glm::vec3& from, const glm::vec3& to) const;
    void kill(Soldier& s);

    void updateCamera(const command_kit::CommandInput::Frame& f, float dt);
    void centerOnSelection();
    void updateBodies(float dt);
    void updateHud(float dt);
    void runDemo(float dt);

    khy::Application* m_app = nullptr;
    khy::RigidBodyModule* m_rigid = nullptr;
    khy::InputModule* m_input = nullptr;
    khy::ModelModule* m_models = nullptr;
    std::unique_ptr<command_kit::Scenery> m_scenery;
    std::unique_ptr<command_kit::HumanoidKit> m_kit;
    std::unique_ptr<command_kit::CommandHud> m_hud;
    command_kit::CommandInput m_cmd;
    float m_padSelectHeld = -1.0f; // how long the controller's select is held, -1 = not
    int m_formationIndex = 0;      // the panel's copy of m_formation
    std::unique_ptr<khy::DynamicMeshRenderer> m_ring, m_enemyRing, m_hpBack, m_hpFront, m_tracer, m_marker;

    khy::ai::AiWorld m_ai{ 3 };
    khy::OrderBoard m_board;
    std::unique_ptr<khy::AiOrderBridge> m_bridge;
    std::unique_ptr<khy::OrderScript> m_script;
    khy::Selection m_selection;
    khy::Formation m_formation = khy::Formation::Wedge;
    khy::OrderKind m_armed = khy::OrderKind::None; // a button waiting for a target (touch: Attack, Focus)

    std::vector<Soldier> m_soldiers;
    std::vector<CoverObject> m_coverObjects;
    std::vector<Tracer> m_tracers;
    glm::vec3 m_marker3{0.0f};
    float m_markerLeft = 0.0f;
    uint32_t m_nextRoll = 1;

    // The camera (XCOM-like): over the field, looking down at `m_focus`.
    // Every control moves a goal; the view glides to it.
    glm::vec3 m_focus{0.0f, 0.0f, 18.0f}, m_focusGoal{0.0f, 0.0f, 18.0f}; // the squad (z 22) in view, above the command bar
    float m_camYaw = 0.0f, m_camPitch = 50.0f, m_camDistance = 19.0f;
    float m_yawGoal = 0.0f, m_pitchGoal = 50.0f, m_distanceGoal = 19.0f;
    bool m_edgePan = false; // settings: the mouse at the window's edge moves the view
    bool m_windowFocused = true; // edge panning only while the window has the focus
    float m_lastClick = -1.0f; uint32_t m_lastClicked = 0; // a double click on a soldier centres on it

    float m_clock = 0.0f, m_quitAfter = -1.0f;
    bool m_demo = false, m_demoLoop = false, m_announcedClear = false;
    int m_demoStep = 0;
    std::string m_shot;        // KHY_PLATOON_SHOT: a state to take a screenshot of (updateShotHook)
    float m_shotClock = -1.0f; // m_clock at the last hook frame
    void updateShotHook();
    float m_demoTimer = 0.0f;
    uint32_t m_stepTarget = 0;
};

} // namespace platoon
