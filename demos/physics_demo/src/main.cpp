#include "kke/Application.h"
#include "kke/modules/AudioModule.h"
#include "kke/modules/GameShellModule.h"
#include "kke/modules/SoundVisualizerModule.h"
#include "kke/Log.h"
#include "kke/modules/ModelModule.h"
#include "kke/modules/RigidBodyModule.h"
#include "kke/modules/UiModule.h"
#include "kke/modules/DebugControlModule.h"
#include "kke/modules/DemoPanelModule.h"
#include "kke/modules/DemoControlsModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/StatsModule.h"
#if KKE_ENABLE_FEMFX
#include "kke/modules/PhysicsBridgeModule.h"
#include "kke/modules/PhysicsModule.h"
#include "PhysicsDemoModule.h"
#include "BodiesLab.h"
#include "kke/modules/DebugDrawModule.h"
#include "PlayerModule.h" // games/template: the starter game's player
#endif

#include <iostream>

// A dedicated physics demo — deliberately separate from kke_demo_game,
// not another module bolted onto that one. The reason is concrete, not
// stylistic: PhysicsModule's real-world simulation units (a 100-unit
// floor, gravity=9.88, objects falling from height 5) don't share a
// sensible camera with kke_demo_game's small-scale content (a unit
// cube at orbit distance 3.5) without a render-time scale hack shrinking
// everything down to nearly invisible. This demo instead gives the
// camera its own distance/angle suited to the real scale, and asks
// PhysicsModule to render at that real scale (renderScale=1.0) rather
// than fight the mismatch. See docs/HISTORY.md "Physics: AMD FEMFX integration"
// for how this
// simulation itself was built and verified — this file is just the
// demo-specific setup: the player you walk around with (task 135) and
// how many objects to drop.
//
// Requires KKE_ENABLE_FEMFX=ON (this whole file compiles to nothing
// useful otherwise — see the #if below). Not built unless FEMFX is
// enabled, matching how the physics parts of kke_demo_game are gated.
int main() {
#if !KKE_ENABLE_FEMFX
    std::cerr << "physics_demo requires -DKKE_ENABLE_FEMFX=ON -- this build was configured without it.\n";
    return 1;
#else
    try {
        kke::Application app("Kreative Kompas Engine - Physics Demo", 1280, 720);
        // A neutral backdrop so the physics is what you look at (assets/moods/studio.yaml).
        app.setMood("studio");

        // Controls are actions (keyboard, mouse or controller, rebindable).
        app.addModule<kke::InputModule>("physics_demo_input.json");
        // The controls every demo shares, and the bar at the bottom that shows them (kke/DemoControls.h).
        app.addModule<kke::DemoControlsModule>();
        // You walk a character among the soft bodies, with a camera that
        // follows him (task 135, Kees 2026-11-13: on the phone "the camera
        // is not tied to the character"). He is the starter game's player
        // (games/template/PlayerModule: the mannequin, Jolt's character
        // controller, kke::CameraRig, walls never between him and the
        // camera), built from that folder, not copied. Jolt holds him and
        // the floor he walks on; PhysicsBridgeModule lets FEMFX pieces
        // land on him and bump off him.
        app.addModule<kke::RigidBodyModule>();
        app.addModule<kke::ModelModule>();

        // renderScale=1.0: real physics units, matching the camera
        // above rather than the 0.02 shrink kke_demo_game needs.
        // initialObjectCount=6: enough to be visibly "several things
        // happening," spread out (see PhysicsModule::init()'s own
        // spawn loop) so they don't all land in one overlapping pile.
        // Its own ImGui "Physics" window is a developer panel (F1 tools);
        // players get the RmlUi panel below.
        // The floor is 40 m wide, drawn and walked on alike (PhysicsDemoModule
        // gives Jolt the same floor), so he can walk around everything.
        auto& physics = app.addModule<kke::PhysicsModule>(/*renderScale=*/1.0f, /*initialObjectCount=*/6);
        physics.setUiVisible(false);
        physics.setGroundWidth(kke_physics_demo::PhysicsDemoModule::kFloorWidth);
        app.addModule<kke::PhysicsBridgeModule>();
        // He starts a few steps behind the first objects, facing them (-Z).
        app.addModule<starter::PlayerModule>().spawn = glm::vec3(0.0f, 0.1f, 7.0f);
        app.addModule<kke::AudioModule>(); // impacts and breaks make sound
        app.addModule<kke::SoundVisualizerModule>();

        // A real demonstration of multi-light support (see docs/HISTORY.md
        // "Lighting"), not just a single hardcoded light left at its
        // default -- a cool-toned fill light from roughly the
        // opposite side of the default warm key light, low intensity,
        // so it softens shadowed faces without washing out the real
        // directional shading the key light provides.
        kke::Light& fillLight = app.lighting().lights[1];
        fillLight.enabled = true;
        fillLight.isDirectional = true;
        fillLight.direction = glm::normalize(glm::vec3(0.6f, -0.3f, 0.5f));
        fillLight.color = glm::vec3(0.55f, 0.65f, 0.85f); // cool blue-ish fill
        fillLight.intensity = 0.35f;

        // The panel (RmlUi, kke::DemoPanelModule) replaces the mouse-only
        // Material Grid: materials, scenes and the debris budget from a
        // controller (View), the keyboard (F3) or the mouse.
        app.addModule<kke::UiModule>();
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<kke::GameShellModule>("Physics", "Break, bend and crush things");
        // The Bodies lab scene (task 182): FEM muscle cages, a chipping
        // shield, a bending sword, an arrow through a thigh, and what it costs.
        app.addModule<kke::DebugDrawModule>();
        app.addModule<kke_physics_demo::BodiesLabModule>();
        app.addModule<kke_physics_demo::PhysicsDemoModule>();
        // F1 is the player's developer-panels key already (PlayerModule):
        // with the panel's own F1 too, one press would show and hide them.
        app.addModule<kke::DemoPanelModule>("Physics").setDeveloperPanelsKey(false);
        app.addModule<kke::DebugControlModule>();
        app.addModule<kke::StatsModule>();

        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }

    return 0;
#endif
}
