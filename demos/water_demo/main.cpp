#include "kke/Application.h"
#include "kke/modules/DebugControlModule.h"
#include "kke/modules/DemoPanelModule.h"
#include "kke/modules/GameShellModule.h"
#include "kke/modules/DemoControlsModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/OrbitCameraModule.h"
#include "kke/modules/RigidBodyModule.h"
#include "kke/modules/StatsModule.h"
#include "kke/modules/UiModule.h"

#include "WaterDemoModule.h"

#include <cstdlib>
#include <iostream>
#include <string>

// A tank of water with crates in it: kke::MpmWater + kke::WaterBodyLink +
// kke::FluidSurfaceRenderer's clear water. See WaterDemoModule.h.
int main() {
    try {
        kke::Application app("Kreative Kompas Engine - Water Demo", 1280, 720);
        // Bright and clear, so the water's colour and what's under it read (assets/moods/clear_day.yaml).
        app.setMood("clear_day");
        app.addModule<kke::InputModule>("water_demo_input.json");
        // The controls every demo shares, and the bar at the bottom that shows them (kke/DemoControls.h).
        app.addModule<kke::DemoControlsModule>();
        app.addModule<kke::UiModule>();
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<kke::GameShellModule>("Water", "Break a dam, float crates, make waves");
        // KKE_WATER_VIEW=close: low over the water, as a player looks at a puddle (look checks).
        const char* view = std::getenv("KKE_WATER_VIEW");
        const bool close = view && std::string(view) == "close";
        app.addModule<kke::OrbitCameraModule>(/*distance=*/close ? 1.5f : 4.6f, /*pitch=*/close ? -0.22f : -0.5f, /*yaw=*/3.5f,
                                              close ? glm::vec3(-0.3f, 0.1f, 0.0f) : glm::vec3(0.0f, 0.4f, 0.0f)); // WASD / left stick move it, right stick or right-drag turns it (kke::DemoControlsModule)
        app.addModule<kke::RigidBodyModule>();
        app.addModule<kke_water::WaterDemoModule>();
        app.addModule<kke::DemoPanelModule>("Water");
        app.addModule<kke::DebugControlModule>().setUiVisible(false);
        app.addModule<kke::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
