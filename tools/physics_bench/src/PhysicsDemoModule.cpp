#include "PhysicsDemoModule.h"

#include "BodiesLab.h"

#include "khy/Application.h"
#include "khy/DemoControls.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/MaterialGridModule.h"
#include "khy/modules/PhysicsBridgeModule.h"
#include "khy/modules/PhysicsModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/TouchControls.h"

#include "PlayerModule.h"
#include "khy/Random.h"

#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <typeindex>
#include <vector>

namespace khy_physics_bench {

namespace {

using Scene = khy::PhysicsModule::Scene;
// The scenes worth a button (LavaMelt is kept for the scripted benchmark
// only; real melting lives in demos/melt_demo).
const struct { Scene scene; const char* label; } kScenes[] = {
    { Scene::BreakTest, "Break test" },   { Scene::GlassSheet, "Glass sheet" },          { Scene::Brick, "Brick" },
    { Scene::RubberBall, "Rubber ball" }, { Scene::CarCrash, "Car crash" },              { Scene::FracturableCube, "Fracturable cube" },
    { Scene::PlasticCube, "Plastic cube" },
};

// The last scene in the list: the soft-body lab (BodiesLab.h), not a
// PhysicsModule scene.
constexpr const char* kBodiesLabLabel = "Bodies lab";
constexpr int kSceneCount = static_cast<int>(sizeof(kScenes) / sizeof(kScenes[0]));

} // namespace

std::vector<khy::ModuleDependency> PhysicsDemoModule::dependencies() const {
    return { { std::type_index(typeid(khy::PhysicsModule)), true, "the soft bodies it spawns" },
             { std::type_index(typeid(khy::InputModule)), true, "controller and keyboard controls" },
             { std::type_index(typeid(khy::RigidBodyModule)), true, "the floor the player walks on" },
             { std::type_index(typeid(khy::PhysicsBridgeModule)), false, "FEMFX pieces bumping into the player" },
             { std::type_index(typeid(starter::PlayerModule)), false, "the player things drop in front of" },
             { std::type_index(typeid(BodiesLabModule)), false, "the Bodies lab scene" } };
}

// FEMFX has its own floor plane at y = 0 (PhysicsModule draws it); Jolt,
// where the player walks, needs one too. A static box with its top at
// y = 0, as wide as the drawn floor: walk off the edge and you fall and
// start again (PlayerModule). The bridge leaves it out:
// FEMFX already has the plane, and a 100 m box mirrored into it would
// only cost time.
void PhysicsDemoModule::addFloor() {
    auto* rigid = m_app->getModule<khy::RigidBodyModule>();
    khy::RigidWorld::BodyDesc floor;
    floor.shape = khy::RigidWorld::Shape::Box;
    floor.motion = khy::RigidWorld::Motion::Static;
    floor.halfExtents = glm::vec3(0.5f * kFloorWidth, 0.5f, 0.5f * kFloorWidth);
    floor.position = glm::vec3(0.0f, -0.5f, 0.0f);
    const khy::RigidWorld::BodyId id = rigid->world().add(floor);
    if (auto* bridge = m_app->getModule<khy::PhysicsBridgeModule>()) bridge->ignore(id);
}

// A tetrahedron of the chosen material a few steps in front of the player,
// high enough to fall and bounce; near the middle of the floor without one.
void PhysicsDemoModule::dropInFront() {
    auto* physics = m_app->getModule<khy::PhysicsModule>();
    const auto* player = m_app->getModule<starter::PlayerModule>();
    if (!player) {
        physics->spawnTetrahedronHere();
        return;
    }
    const glm::vec3 at = player->position() + player->facing() * 2.5f + glm::vec3(0.0f, 4.0f, 0.0f);
    physics->spawnTetrahedron(at, physics->selectedMaterial());
}

void PhysicsDemoModule::init(khy::Application& app) {
    m_app = &app;
    auto* physics = app.getModule<khy::PhysicsModule>();
    m_debris = static_cast<int>(physics->debrisBudget());
    applyMaterial();
    addFloor();
    // The engine's ImGui windows are developer tools: hidden until F1
    // (PlayerModule's key; the panel's own F1 is off, see main.cpp).
    app.setPanelsVisible(false);

    // The controls every demo shares (khy/DemoControls.h): R2 / a left
    // click drops a tetrahedron, X / F the chosen scene, the d-pad or the
    // number keys pick the material, LB/RB or Tab the scene, R clears.
    BodiesLabModule* lab = app.getModule<BodiesLabModule>();
    m_lab = lab;
    if (auto* c = app.getModule<khy::DemoControlsModule>()) {
        auto inLab = [lab] { return lab && lab->active(); };
        auto notInLab = [lab] { return !lab || !lab->active(); };
        // The number keys (and the d-pad) pick the material; in the lab they
        // run a case each. The shared controls hold one list, so the list is
        // swapped when the lab starts or stops (update()).
        setItemList(false);
        std::vector<std::string> scenes;
        for (const auto& sc : kScenes) scenes.push_back(sc.label);
        if (lab) scenes.push_back(kBodiesLabLabel);
        c->scenes(scenes, [this] { return m_scene; }, [this](int i) { m_scene = i; });
        c->onPress("fire", "drop a tetrahedron", [this] { dropInFront(); }, notInLab);
        c->onPress(khy::demo_controls::kUse, "drop the chosen scene", [this] { spawnChosenScene(); });
        c->onPress(khy::demo_controls::kReset, "clear everything", [physics, lab] {
            if (lab) lab->tearDown();
            physics->clearAll();
        });
        if (lab) {
            c->onPress("fire", "run the case again", [lab] { lab->runChosen(); }, inLab);
            c->onPress("interact", "1, 2, 4 or 8 people", [lab] { lab->nextBodyCount(); }, inLab);
        }
        c->relabel("fire", "Drop a tetrahedron");
        c->relabel(khy::demo_controls::kUse, "Drop the chosen scene");
        c->relabel(khy::demo_controls::kReset, "Clear everything");
    }

    // A phone: the buttons this demo uses, nothing it doesn't (crouch and
    // interact do nothing here), so they leave the view free. Jump is the
    // mannequin's (PlayerModule reads it).
    if (auto* c = app.getModule<khy::DemoControlsModule>()) {
        c->touchButtons({ "fire", khy::demo_controls::kUse, "interact", "jump", khy::demo_controls::kItemNext, khy::demo_controls::kSceneNext,
                          khy::demo_controls::kReset });
        c->uses("jump");
    }

    auto* panel = app.getModule<khy::DemoPanelModule>();
    if (!panel) return;
    auto& s = panel->section("Physics");
    s.text("{fire} drop one  {use} drop the scene  {item.next} material  {scene.next} next scene  {reset} clear");
    std::vector<std::string> materials;
    materials.reserve(static_cast<size_t>(khy::MaterialGridModule::presetCount()));
    for (int i = 0; i < khy::MaterialGridModule::presetCount(); ++i) materials.push_back(khy::MaterialGridModule::presetLabel(i));
    s.choice("Material", &m_material, materials, [this] { applyMaterial(); });
    s.button("Spawn tetrahedron", [this] { dropInFront(); });
    std::vector<std::string> scenes;
    for (const auto& sc : kScenes) scenes.push_back(sc.label);
    if (lab) scenes.push_back(kBodiesLabLabel);
    s.choice("Scene", &m_scene, scenes);
    s.button("Spawn scene", [this] { spawnChosenScene(); });
    s.button("Clear all", [physics, lab] {
        if (lab) lab->tearDown();
        physics->clearAll();
    });
    s.slider("Debris budget", &m_debris, 0, 500, [this, physics] { physics->setDebrisBudget(static_cast<uint32_t>(m_debris)); });
    // The world's fracture seed (was only in the ImGui Physics window,
    // BUG-082): the same seed breaks the same way again (HW-014).
    // The slider covers 1-999; a bigger seed (typed into the ImGui
    // Physics window) shows as text instead.
    s.slider("Fracture seed", khy::DemoPanelModule::Ref<int>([this, physics] {
                 m_seed = static_cast<int>(physics->fractureWorldSeed());
                 return m_seed <= 999 ? &m_seed : nullptr;
             }),
             1, 999, [this, physics] { physics->setFractureWorldSeed(static_cast<uint32_t>(m_seed)); });
    s.text([physics] { return "Fracture seed " + std::to_string(physics->fractureWorldSeed()); })
        .showIf([physics] { return physics->fractureWorldSeed() > 999; });
    // The next seed in a series from the session seed: a replay picks the same one.
    s.button("New fracture seed", [physics] {
        const uint64_t next = khy::splitmix64(khy::deriveSeed(khy::sessionSeed(), "fracture.new") + physics->fractureWorldSeed());
        physics->setFractureWorldSeed(1u + static_cast<uint32_t>(next % 999u));
    });
    s.note("Most broken pieces kept at once (0 = no limit). Past it the oldest sleeping piece goes. Each awake piece costs about "
           "0.2 ms per step on one core.");
    s.text([physics] {
        const khy::PhysicsModule::PanelStats st = physics->panelStats();
        char buf[260];
        std::snprintf(buf, sizeof(buf), "Objects %zu. Step %.2f ms avg, %.2f ms max (%.0f ticks/s). Pieces %u (%u awake), %u faces drawn. %.0f fps",
                      physics->objectCount(), st.stepMsAvg, st.stepMsMax, static_cast<double>(st.ticksPerSecond), st.pieces, st.awakePieces,
                      st.facesDrawn, static_cast<double>(st.framesPerSecond));
        return std::string(buf);
    });
    // Held up for a second after the last frame that couldn't keep up (G633: it came and went every few frames, and each
    // time the rows under it moved)
    auto slowUntil = std::make_shared<std::chrono::steady_clock::time_point>();
    s.text("Simulation can't keep up: running in slow motion").showIf([physics, this, slowUntil] {
        const auto now = std::chrono::steady_clock::now();
        if (m_app->fixedStepsLastFrame() >= m_app->maxFixedStepsPerFrame() && physics->panelStats().ticksPerSecond < 55.0f)
            *slowUntil = now + std::chrono::seconds(1);
        return now < *slowUntil;
    });
    s.note("Lava and melting: run melt_demo.");
}

void PhysicsDemoModule::setItemList(bool lab) {
    auto* c = m_app->getModule<khy::DemoControlsModule>();
    if (!c) return;
    if (lab && m_lab) {
        BodiesLabModule* l = m_lab;
        c->items("Case", BodiesLabModule::caseLabels(), [l] { return l->chosenCase(); }, [l](int i) {
            l->chooseCase(i);
            l->runChosen();
        });
        return;
    }
    std::vector<std::string> materials;
    materials.reserve(static_cast<size_t>(khy::MaterialGridModule::presetCount()));
    for (int i = 0; i < khy::MaterialGridModule::presetCount(); ++i) materials.push_back(khy::MaterialGridModule::presetLabel(i));
    c->items("Material", materials, [this] { return m_material; }, [this](int i) {
        m_material = i;
        applyMaterial();
    });
}

void PhysicsDemoModule::applyMaterial() {
    m_app->getModule<khy::PhysicsModule>()->selectedMaterial() = khy::MaterialGridModule::presetMaterial(m_material);
}

void PhysicsDemoModule::update(const khy::UpdateContext&) {
    // Playing with fingers (a phone from the start, a touch screen once
    // touched): fold the panel once, so it doesn't cover the view on an
    // upright phone (task 135). A tap on its title opens it again.
    const auto* input = m_app->getModule<khy::InputModule>();
    const bool touch = input->promptStyle(0) == khy::PromptStyle::Touch;
    if (touch && !m_touchSeen) {
        if (auto* panel = m_app->getModule<khy::DemoPanelModule>(); panel && panel->state() == khy::DemoPanelModule::State::Open)
            panel->setState(khy::DemoPanelModule::State::Collapsed);
    }
    m_touchSeen = touch;
    // Started in the lab (KHY_OPTION_LAB): the scene list says so too.
    const bool labOn = m_lab && m_lab->active();
    if (labOn && !m_labWasOn) m_scene = kSceneCount;
    if (labOn != m_labWasOn) setItemList(labOn);
    m_labWasOn = labOn;
}

void PhysicsDemoModule::spawnChosenScene() {
    if (m_scene >= kSceneCount) {
        if (m_lab) m_lab->setUp();
        return;
    }
    if (m_lab && m_lab->active()) m_lab->tearDown();
    m_app->getModule<khy::PhysicsModule>()->spawnScene(kScenes[m_scene].scene);
}

} // namespace khy_physics_bench
