#include "kke/Application.h"
#include "kke/RuntimeFolder.h"
#include "kke/modules/BigCrowdModule.h"
#include "kke/modules/DebugControlModule.h"
#include "kke/modules/DemoPanelModule.h"
#include "kke/modules/GameShellModule.h"
#include "kke/modules/DemoControlsModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/LoadingBarModule.h"
#include "kke/modules/ModelModule.h"
#include "kke/modules/OrbitCameraModule.h"
#include "kke/modules/ScriptModule.h"
#include "kke/modules/StatsModule.h"
#include "kke/modules/UiModule.h"

#include "CrowdDemoModule.h"

#include <filesystem>
#include <iostream>

// Crowds: thousands of POLYGON City people in a small town, and a plane of
// up to two million the GPU moves itself (kke::BigCrowdModule,
// docs/BIG_CROWDS.md, demos/crowd_demo/README.md).
int main() {
    try {
        kke::Application app("Kreative Kompas Engine - Crowds", 1280, 720);
        // A bright day (assets/moods/clear_day.yaml); the panel's Light picks another.
        app.setMood("clear_day");
        app.camera().farPlane = 800.0f;
        app.addModule<kke::InputModule>("crowd_demo_input.json");
        // The controls every demo shares, and the bar at the bottom that shows them (kke/DemoControls.h).
        app.addModule<kke::DemoControlsModule>();
        app.addModule<kke::UiModule>();
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<kke::GameShellModule>("Crowds", "A town of thousands, a plane of millions");
        // The free camera (Camera: Free): mouse or a controller's sticks.
        auto& orbit = app.addModule<kke::OrbitCameraModule>(/*distance=*/60.0f, /*pitch=*/-0.5f, /*yaw=*/0.6f, glm::vec3(0.0f, 0.0f, 0.0f));
        // orbit: WASD / left stick move it, right stick or right-drag turns it (kke::DemoControlsModule).
        orbit.setDistanceLimits(2.0f, 3000.0f);
        app.addModule<kke::ModelModule>();
        app.addModule<kke::BigCrowdModule>();
        // The island, the sea and the weather round both scenes (scripts/island.lua).
        std::error_code ec;
        const bool fromSource = !kke::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        app.addModule<kke::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        app.addModule<kke_crowd::CrowdDemoModule>();
        app.addModule<kke::DemoPanelModule>("Crowds");
        // The bar over the menu while the town goes up a little each frame (task 217).
        app.addModule<kke::LoadingBarModule>();
        app.addModule<kke::DebugControlModule>().setUiVisible(false);
        app.addModule<kke::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
