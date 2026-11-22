#include "PhysicsDemoModule.h"

#include "BodiesLab.h"

#include "kke/Application.h"
#include "kke/DemoControls.h"
#include "kke/modules/DemoControlsModule.h"
#include "kke/modules/DemoPanelModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/MaterialGridModule.h"
#include "kke/modules/PhysicsBridgeModule.h"
#include "kke/modules/PhysicsModule.h"
#include "kke/modules/RigidBodyModule.h"
#include "kke/TouchControls.h"

#include "PlayerModule.h"
#include "kke/Random.h"

#include <cstdio>
#include <string>
#include <typeindex>
#include <vector>

namespace kke_physics_demo {

namespace {

using Scene = kke::PhysicsModule::Scene;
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

std::vector<kke::ModuleDependency> PhysicsDemoModule::dependencies() const {
    return { { std::type_index(typeid(kke::PhysicsModule)), true, "the soft bodies it spawns" },
             { std::type_index(typeid(kke::InputModule)), true, "controller and keyboard controls" },
             { std::type_index(typeid(kke::RigidBodyModule)), true, "the floor the player walks on" },
             { std::type_index(typeid(kke::PhysicsBridgeModule)), false, "FEMFX pieces bumping into the player" },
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
    auto* rigid = m_app->getModule<kke::RigidBodyModule>();
    kke::RigidWorld::BodyDesc floor;
    floor.shape = kke::RigidWorld::Shape::Box;
    floor.motion = kke::RigidWorld::Motion::Static;
    floor.halfExtents = glm::vec3(0.5f * kFloorWidth, 0.5f, 0.5f * kFloorWidth);
    floor.position = glm::vec3(0.0f, -0.5f, 0.0f);
    const kke::RigidWorld::BodyId id = rigid->world().add(floor);
    if (auto* bridge = m_app->getModule<kke::PhysicsBridgeModule>()) bridge->ignore(id);
}

// A tetrahedron of the chosen material a few steps in front of the player,
// high enough to fall and bounce; near the middle of the floor without one.
void PhysicsDemoModule::dropInFront() {
    auto* physics = m_app->getModule<kke::PhysicsModule>();
    const auto* player = m_app->getModule<starter::PlayerModule>();
    if (!player) {
        physics->spawnTetrahedronHere();
        return;
    }
    const glm::vec3 at = player->position() + player->facing() * 2.5f + glm::vec3(0.0f, 4.0f, 0.0f);
    physics->spawnTetrahedron(at, physics->selectedMaterial());
}

void PhysicsDemoModule::init(kke::Application& app) {
    m_app = &app;
    auto* physics = app.getModule<kke::PhysicsModule>();
    m_debris = static_cast<int>(physics->debrisBudget());
    applyMaterial();
    addFloor();
    // The engine's ImGui windows are developer tools: hidden until F1
    // (PlayerModule's key; the panel's own F1 is off, see main.cpp).
    app.debugUi().setVisible(false);

    // The controls every demo shares (kke/DemoControls.h): R2 / a left
    // click drops a tetrahedron, X / F the chosen scene, the d-pad or the
    // number keys pick the material, LB/RB or Tab the scene, R clears.
    BodiesLabModule* lab = app.getModule<BodiesLabModule>();
    m_lab = lab;
    if (auto* c = app.getModule<kke::DemoControlsModule>()) {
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
        c->onPress(kke::demo_controls::kUse, "drop the chosen scene", [this] { spawnChosenScene(); });
        c->onPress(kke::demo_controls::kReset, "clear everything", [physics, lab] {
            if (lab) lab->tearDown();
            physics->clearAll();
        });
        if (lab) {
            c->onPress("fire", "run the case again", [lab] { lab->runChosen(); }, inLab);
            c->onPress("interact", "1, 2, 4 or 8 people", [lab] { lab->nextBodyCount(); }, inLab);
        }
        c->relabel("fire", "Drop a tetrahedron");
        c->relabel(kke::demo_controls::kUse, "Drop the chosen scene");
        c->relabel(kke::demo_controls::kReset, "Clear everything");
    }

    // A phone: the buttons this demo uses, nothing it doesn't (crouch and
    // interact do nothing here), so they leave the view free. Jump is the
    // mannequin's (PlayerModule reads it).
    if (auto* c = app.getModule<kke::DemoControlsModule>()) {
        c->touchButtons({ "fire", kke::demo_controls::kUse, "interact", "jump", kke::demo_controls::kItemNext, kke::demo_controls::kSceneNext,
                          kke::demo_controls::kReset });
        c->uses("jump");
    }

    auto* panel = app.getModule<kke::DemoPanelModule>();
    if (!panel) return;
    auto& s = panel->section("Physics");
    s.text("{fire} drop one  {use} drop the scene  {item.next} material  {scene.next} next scene  {reset} clear");
    std::vector<std::string> materials;
    materials.reserve(static_cast<size_t>(kke::MaterialGridModule::presetCount()));
    for (int i = 0; i < kke::MaterialGridModule::presetCount(); ++i) materials.push_back(kke::MaterialGridModule::presetLabel(i));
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
    s.slider("Fracture seed", kke::DemoPanelModule::Ref<int>([this, physics] {
                 m_seed = static_cast<int>(physics->fractureWorldSeed());
                 return m_seed <= 999 ? &m_seed : nullptr;
             }),
             1, 999, [this, physics] { physics->setFractureWorldSeed(static_cast<uint32_t>(m_seed)); });
    s.text([physics] { return "Fracture seed " + std::to_string(physics->fractureWorldSeed()); })
        .showIf([physics] { return physics->fractureWorldSeed() > 999; });
    // The next seed in a series from the session seed: a replay picks the same one.
    s.button("New fracture seed", [physics] {
        const uint64_t next = kke::splitmix64(kke::deriveSeed(kke::sessionSeed(), "fracture.new") + physics->fractureWorldSeed());
        physics->setFractureWorldSeed(1u + static_cast<uint32_t>(next % 999u));
    });
    s.note("Most broken pieces kept at once (0 = no limit). Past it the oldest sleeping piece goes. Each awake piece costs about "
           "0.2 ms per step on one core.");
    s.text([physics] {
        const kke::PhysicsModule::PanelStats st = physics->panelStats();
        char buf[260];
        std::snprintf(buf, sizeof(buf), "Objects %zu. Step %.2f ms avg, %.2f ms max (%.0f ticks/s). Pieces %u (%u awake), %u faces drawn. %.0f fps",
                      physics->objectCount(), st.stepMsAvg, st.stepMsMax, static_cast<double>(st.ticksPerSecond), st.pieces, st.awakePieces,
                      st.facesDrawn, static_cast<double>(st.framesPerSecond));
        return std::string(buf);
    });
    s.text("Simulation can't keep up: running in slow motion").showIf([physics, this] {
        return m_app->fixedStepsLastFrame() >= m_app->maxFixedStepsPerFrame() && physics->panelStats().ticksPerSecond < 55.0f;
    });
    s.note("Lava and melting: run melt_demo.");
}

void PhysicsDemoModule::setItemList(bool lab) {
    auto* c = m_app->getModule<kke::DemoControlsModule>();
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
    materials.reserve(static_cast<size_t>(kke::MaterialGridModule::presetCount()));
    for (int i = 0; i < kke::MaterialGridModule::presetCount(); ++i) materials.push_back(kke::MaterialGridModule::presetLabel(i));
    c->items("Material", materials, [this] { return m_material; }, [this](int i) {
        m_material = i;
        applyMaterial();
    });
}

void PhysicsDemoModule::applyMaterial() {
    m_app->getModule<kke::PhysicsModule>()->selectedMaterial() = kke::MaterialGridModule::presetMaterial(m_material);
}

void PhysicsDemoModule::update(const kke::UpdateContext&) {
    // Playing with fingers (a phone from the start, a touch screen once
    // touched): fold the panel once, so it doesn't cover the view on an
    // upright phone (task 135). A tap on its title opens it again.
    const auto* input = m_app->getModule<kke::InputModule>();
    const bool touch = input->promptStyle(0) == kke::PromptStyle::Touch;
    if (touch && !m_touchSeen) {
        if (auto* panel = m_app->getModule<kke::DemoPanelModule>(); panel && panel->state() == kke::DemoPanelModule::State::Open)
            panel->setState(kke::DemoPanelModule::State::Collapsed);
    }
    m_touchSeen = touch;
    // Started in the lab (KKE_OPTION_LAB): the scene list says so too.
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
    m_app->getModule<kke::PhysicsModule>()->spawnScene(kScenes[m_scene].scene);
}

} // namespace kke_physics_demo
