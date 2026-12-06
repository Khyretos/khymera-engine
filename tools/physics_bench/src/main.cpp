#include "khy/Application.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/SoundVisualizerModule.h"
#include "khy/Log.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/UiModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/StatsModule.h"
#if KHY_ENABLE_FEMFX
#include "khy/modules/PhysicsBridgeModule.h"
#include "khy/modules/PhysicsModule.h"
#include "PhysicsDemoModule.h"
#include "BodiesLab.h"
#include "khy/modules/DebugDrawModule.h"
#include "PlayerModule.h" // games/template: the starter game's player
#endif

#include <iostream>

// The FEMFX physics bench (was the physics demo; G261, Kees 2026-12-06: the demo goes, its benchmark and the
// Bodies lab stay as this tool). Deliberately separate from khy_demo_game,
// not another module bolted onto that one. The reason is concrete, not
// stylistic: PhysicsModule's real-world simulation units (a 100-unit
// floor, gravity=9.88, objects falling from height 5) don't share a
// sensible camera with khy_demo_game's small-scale content (a unit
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
// Requires KHY_ENABLE_FEMFX=ON (this whole file compiles to nothing
// useful otherwise — see the #if below). Not built unless FEMFX is
// enabled, matching how the physics parts of khy_demo_game are gated.
int main() {
#if !KHY_ENABLE_FEMFX
    std::cerr << "khy_physics_bench requires -DKHY_ENABLE_FEMFX=ON -- this build was configured without it.\n";
    return 1;
#else
    try {
        khy::Application app("Khymera Engine - Physics Bench", 1280, 720);
        // A neutral backdrop so the physics is what you look at (assets/moods/studio.yaml).
        app.setMood("studio");

        // Controls are actions (keyboard, mouse or controller, rebindable).
        app.addModule<khy::InputModule>("physics_bench_input.json");
        // The controls every demo shares, and the bar at the bottom that shows them (khy/DemoControls.h).
        app.addModule<khy::DemoControlsModule>();
        // You walk a character among the soft bodies, with a camera that
        // follows him (task 135, Kees 2026-11-13: on the phone "the camera
        // is not tied to the character"). He is the starter game's player
        // (games/template/PlayerModule: the mannequin, Jolt's character
        // controller, khy::CameraRig, walls never between him and the
        // camera), built from that folder, not copied. Jolt holds him and
        // the floor he walks on; PhysicsBridgeModule lets FEMFX pieces
        // land on him and bump off him.
        app.addModule<khy::RigidBodyModule>();
        app.addModule<khy::ModelModule>();

        // renderScale=1.0: real physics units, matching the camera
        // above rather than the 0.02 shrink khy_demo_game needs.
        // initialObjectCount=6: enough to be visibly "several things
        // happening," spread out (see PhysicsModule::init()'s own
        // spawn loop) so they don't all land in one overlapping pile.
        // Its own ImGui "Physics" window is a developer panel (F1 tools);
        // players get the RmlUi panel below.
        // The floor is 40 m wide, drawn and walked on alike (PhysicsDemoModule
        // gives Jolt the same floor), so he can walk around everything.
        auto& physics = app.addModule<khy::PhysicsModule>(/*renderScale=*/1.0f, /*initialObjectCount=*/6);
        physics.setUiVisible(false);
        physics.setGroundWidth(khy_physics_bench::PhysicsDemoModule::kFloorWidth);
        app.addModule<khy::PhysicsBridgeModule>();
        // He starts a few steps behind the first objects, facing them (-Z).
        app.addModule<starter::PlayerModule>().spawn = glm::vec3(0.0f, 0.1f, 7.0f);
        app.addModule<khy::AudioModule>(); // impacts and breaks make sound
        app.addModule<khy::SoundVisualizerModule>();

        // A real demonstration of multi-light support (see docs/HISTORY.md
        // "Lighting"), not just a single hardcoded light left at its
        // default -- a cool-toned fill light from roughly the
        // opposite side of the default warm key light, low intensity,
        // so it softens shadowed faces without washing out the real
        // directional shading the key light provides.
        khy::Light& fillLight = app.lighting().lights[1];
        fillLight.enabled = true;
        fillLight.isDirectional = true;
        fillLight.direction = glm::normalize(glm::vec3(0.6f, -0.3f, 0.5f));
        fillLight.color = glm::vec3(0.55f, 0.65f, 0.85f); // cool blue-ish fill
        fillLight.intensity = 0.35f;

        // The panel (RmlUi, khy::DemoPanelModule) replaces the mouse-only
        // Material Grid: materials, scenes and the debris budget from a
        // controller (View), the keyboard (F3) or the mouse.
        app.addModule<khy::UiModule>();
        // G261: a tool, not a game: no title screen or menus (the title froze a benchmark run until Play was pressed).
        // The Bodies lab scene (task 182): FEM muscle cages, a chipping
        // shield, a bending sword, an arrow through a thigh, and what it costs.
        app.addModule<khy::DebugDrawModule>();
        app.addModule<khy_physics_bench::BodiesLabModule>();
        app.addModule<khy_physics_bench::PhysicsDemoModule>();
        // F1 is the player's developer-panels key already (PlayerModule):
        // with the panel's own F1 too, one press would show and hide them.
        app.addModule<khy::DemoPanelModule>("Physics").setDeveloperPanelsKey(false);
        app.addModule<khy::DebugControlModule>();
        app.addModule<khy::StatsModule>();

        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }

    return 0;
#endif
}
