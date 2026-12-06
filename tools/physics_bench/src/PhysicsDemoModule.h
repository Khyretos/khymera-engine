#pragma once

#include "khy/Module.h"

namespace khy_physics_bench {

class BodiesLabModule;

// The physics bench's controls and panel: walk the starter game's player
// among soft and breakable things (khy::PhysicsModule, FEMFX) and drop
// more in front of him, from a controller, the keyboard, the mouse or a
// phone's touch controls. The panel is RmlUi (khy::DemoPanelModule);
// PhysicsModule's own ImGui "Physics" window stays an F1 developer panel.
// The keys are the shared demo layout (khy/DemoControls.h):
//
//   R2 / left click     drop a tetrahedron of the chosen material in front
//   X / F               drop the chosen scene
//   d-pad / Q, 1-9      choose the material
//   LB RB / Tab         choose the scene
//   hold Y / R          clear everything
//
// The last scene, "Bodies lab", is BodiesLab.h (task 182): there 1-4 run
// its cases, R2 / a left click runs the chosen one again, E / Y changes how
// many people stand there.
//
// On a phone the panel starts folded and the touch buttons are the ones
// above plus jump (task 135), so the view stays free.
class PhysicsDemoModule : public khy::Module {
public:
    // The floor's width (m): drawn by PhysicsModule, walked on in Jolt.
    static constexpr float kFloorWidth = 40.0f;

    const char* name() const override { return "PhysicsDemo"; }
    bool drawsOnGlTier() const override { return true; } // draws nothing itself
    std::vector<khy::ModuleDependency> dependencies() const override;
    void init(khy::Application& app) override;
    void update(const khy::UpdateContext& ctx) override;

private:
    void addFloor();
    void dropInFront();
    void applyMaterial();
    void setItemList(bool lab); // Material, or the lab's Case
    void spawnChosenScene();
    khy::Application* m_app = nullptr;
    BodiesLabModule* m_lab = nullptr; // the Bodies lab scene, when the demo has it
    bool m_labWasOn = false;
    int m_material = 0;
    int m_scene = 0;
    int m_debris = 200;
    int m_seed = 1; // the panel's copy of the world fracture seed
    bool m_touchSeen = false; // the panel was folded for fingers once
};

} // namespace khy_physics_bench
