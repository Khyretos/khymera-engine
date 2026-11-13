#include "PhysicsDemoModule.h"

#include "kke/Application.h"
#include "kke/DemoControls.h"
#include "kke/modules/DemoControlsModule.h"
#include "kke/modules/DemoPanelModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/MaterialGridModule.h"
#include "kke/modules/PhysicsModule.h"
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
constexpr int kSceneCount = static_cast<int>(sizeof(kScenes) / sizeof(kScenes[0]));

} // namespace

std::vector<kke::ModuleDependency> PhysicsDemoModule::dependencies() const {
    return { { std::type_index(typeid(kke::PhysicsModule)), true, "the soft bodies it spawns" },
             { std::type_index(typeid(kke::InputModule)), true, "controller and keyboard controls" } };
}

void PhysicsDemoModule::init(kke::Application& app) {
    m_app = &app;
    auto* physics = app.getModule<kke::PhysicsModule>();
    m_debris = static_cast<int>(physics->debrisBudget());
    applyMaterial();

    // The controls every demo shares (kke/DemoControls.h): R2 / a left
    // click drops a tetrahedron, X / F the chosen scene, the d-pad or the
    // number keys pick the material, LB/RB or Tab the scene, R clears.
    if (auto* c = app.getModule<kke::DemoControlsModule>()) {
        std::vector<std::string> materials;
        for (int i = 0; i < kke::MaterialGridModule::presetCount(); ++i) materials.push_back(kke::MaterialGridModule::presetLabel(i));
        c->items("Material", materials, [this] { return m_material; }, [this](int i) {
            m_material = i;
            applyMaterial();
        });
        std::vector<std::string> scenes;
        for (const auto& sc : kScenes) scenes.push_back(sc.label);
        c->scenes(scenes, [this] { return m_scene; }, [this](int i) { m_scene = i; });
        c->onPress("fire", "drop a tetrahedron", [physics] { physics->spawnTetrahedronHere(); });
        c->onPress(kke::demo_controls::kUse, "drop the chosen scene", [this] { spawnChosenScene(); });
        c->onPress(kke::demo_controls::kReset, "clear everything", [physics] { physics->clearAll(); });
        c->relabel("fire", "Drop a tetrahedron");
        c->relabel(kke::demo_controls::kUse, "Drop the chosen scene");
        c->relabel(kke::demo_controls::kReset, "Clear everything");
    }

    auto* panel = app.getModule<kke::DemoPanelModule>();
    if (!panel) return;
    auto& s = panel->section("Physics");
    s.text("{fire} drop one  {use} drop the scene  {item.next} material  {scene.next} next scene  {reset} clear");
    std::vector<std::string> materials;
    for (int i = 0; i < kke::MaterialGridModule::presetCount(); ++i) materials.push_back(kke::MaterialGridModule::presetLabel(i));
    s.choice("Material", &m_material, materials, [this] { applyMaterial(); });
    s.button("Spawn tetrahedron", [physics] { physics->spawnTetrahedronHere(); });
    std::vector<std::string> scenes;
    for (const auto& sc : kScenes) scenes.push_back(sc.label);
    s.choice("Scene", &m_scene, scenes);
    s.button("Spawn scene", [this] { spawnChosenScene(); });
    s.button("Clear all", [physics] { physics->clearAll(); });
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

void PhysicsDemoModule::applyMaterial() {
    m_app->getModule<kke::PhysicsModule>()->selectedMaterial() = kke::MaterialGridModule::presetMaterial(m_material);
}

void PhysicsDemoModule::spawnChosenScene() {
    m_app->getModule<kke::PhysicsModule>()->spawnScene(kScenes[m_scene].scene);
}

} // namespace kke_physics_demo
