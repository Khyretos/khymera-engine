#include "khy/Application.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/UiModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/StatsModule.h"

#include "JiggleDemoModule.h"

#include <iostream>

// Jiggle physics: a jelly with balls bouncing on it (khy::JellyBody) and a
// character with soft-tissue bones (khy::JiggleRig, khy::JiggleSkin).
int main() {
    try {
        khy::Application app("Khymera Engine - Jiggle Demo", 1280, 720);
        // A bright cartoon sky for bouncy things (assets/moods/playful.yaml).
        app.setMood("clear_day"); // a real sky (G262, Kees 1 Dec: "the plain plane is boring")

        app.addModule<khy::DayNightModule>("jiggle_demo"); // game.json "dayNight": clouds and a day/night cycle (G247)
        app.camera().farPlane = 100.0f;
        // Controls are actions (keyboard or controller, rebindable); the
        // settings panel is RmlUi (khy::DemoPanelModule, on the right).
        app.addModule<khy::InputModule>("jiggle_demo_input.json");
        // The controls every demo shares, and the bar at the bottom that shows them (khy/DemoControls.h).
        app.addModule<khy::DemoControlsModule>();
        app.addModule<khy::UiModule>();
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<khy::GameShellModule>("Jiggle", "Soft bodies that bounce and settle");
        app.addModule<khy::OrbitCameraModule>(/*distance=*/2.6f, /*pitch=*/-0.45f, /*yaw=*/0.5f, glm::vec3(0.0f, 0.3f, 0.0f)); // WASD / left stick move it, right stick or right-drag turns it (khy::DemoControlsModule)
        app.addModule<khy::ModelModule>();
        app.addModule<khy_jiggle::JiggleDemoModule>();
        app.addModule<khy::DemoPanelModule>("Jiggle physics", khy::DemoPanelModule::Side::Right);
        app.addModule<khy::DebugControlModule>().setUiVisible(false);
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
