#include "khy/Application.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"

#include "WaterDemoModule.h"

#include <cstdlib>
#include <iostream>
#include <string>

// A tank of water with crates in it: khy::MpmWater + khy::WaterBodyLink +
// khy::FluidSurfaceRenderer's clear water. See WaterDemoModule.h.
int main() {
    try {
        khy::Application app("Khymera Engine - Water Demo", 1280, 720);
        // Bright and clear, so the water's colour and what's under it read (assets/moods/clear_day.yaml).
        app.setMood("clear_day");
        app.addModule<khy::DayNightModule>("water_demo"); // game.json "dayNight": clouds and a day/night cycle (G247)
        app.addModule<khy::InputModule>("water_demo_input.json");
        // The controls every demo shares, and the bar at the bottom that shows them (khy/DemoControls.h).
        app.addModule<khy::DemoControlsModule>();
        app.addModule<khy::UiModule>();
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<khy::GameShellModule>("Water", "Break a dam, float crates, make waves");
        // KHY_WATER_VIEW=close: low over the water, as a player looks at a puddle (look checks).
        const char* view = std::getenv("KHY_WATER_VIEW");
        const bool close = view && std::string(view) == "close";
        app.addModule<khy::OrbitCameraModule>(/*distance=*/close ? 1.5f : 4.6f, /*pitch=*/close ? -0.22f : -0.5f, /*yaw=*/3.5f,
                                              close ? glm::vec3(-0.3f, 0.1f, 0.0f) : glm::vec3(0.0f, 0.4f, 0.0f)); // WASD / left stick move it, right stick or right-drag turns it (khy::DemoControlsModule)
        app.addModule<khy::RigidBodyModule>();
        app.addModule<khy_water::WaterDemoModule>();
        app.addModule<khy::DemoPanelModule>("Water");
        app.addModule<khy::DebugControlModule>().setUiVisible(false);
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
