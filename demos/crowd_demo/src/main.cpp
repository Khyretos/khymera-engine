#include "khy/Application.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/BigCrowdModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/LoadingBarModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"

#include "CrowdDemoModule.h"
#include "LimpKills.h"

#include <filesystem>
#include <iostream>

// Crowds: thousands of POLYGON City people in a small town, and a plane of
// up to two million the GPU moves itself (khy::BigCrowdModule,
// docs/BIG_CROWDS.md, demos/crowd_demo/README.md).
int main() {
    try {
        khy::Application app("Khymera Engine - Crowds", 1280, 720);
        // A bright day (assets/moods/clear_day.yaml); the panel's Light picks another.
        app.setMood("clear_day");
        app.camera().farPlane = 800.0f;
        app.addModule<khy::InputModule>("crowd_demo_input.json");
        // The controls every demo shares, and the bar at the bottom that shows them (khy/DemoControls.h).
        app.addModule<khy::DemoControlsModule>();
        app.addModule<khy::UiModule>();
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<khy::GameShellModule>("Crowds", "A town of thousands, a plane of millions");
        // The free camera (Camera: Free): mouse or a controller's sticks.
        auto& orbit = app.addModule<khy::OrbitCameraModule>(/*distance=*/60.0f, /*pitch=*/-0.5f, /*yaw=*/0.6f, glm::vec3(0.0f, 0.0f, 0.0f));
        // orbit: WASD / left stick move it, right stick or right-drag turns it (khy::DemoControlsModule).
        orbit.setDistanceLimits(2.0f, 3000.0f);
        app.addModule<khy::ModelModule>();
        app.addModule<khy::BigCrowdModule>();
        // Jolt, for the wild edge's kills that go limp (row 30, LimpKills.h): the island's ground gets a height field
        // in it (terrain.*). KHY_OPTION_CROWD_RAGDOLL_KILLS=off: no physics world at all, as before.
        if (khy_crowd::LimpKills::modeFromEnv() != khy_crowd::LimpKills::Mode::Off) app.addModule<khy::RigidBodyModule>();
        // The island, the sea and the weather round both scenes (scripts/island.lua).
        std::error_code ec;
        const bool fromSource = !khy::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        app.addModule<khy::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        app.addModule<khy_crowd::CrowdDemoModule>();
        app.addModule<khy::DemoPanelModule>("Crowds");
        // The bar over the menu while the town goes up a little each frame (task 217).
        app.addModule<khy::LoadingBarModule>();
        app.addModule<khy::DebugControlModule>().setUiVisible(false);
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
