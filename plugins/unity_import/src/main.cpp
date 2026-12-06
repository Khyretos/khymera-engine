#include "khy/Application.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"

#include "UnityImportDemoModule.h"

#include <iostream>

// Kees's Unity Asset Store packs as the engine reads them: clips on their own
// skeleton and retargeted onto our mannequin, every model, the animal packs
// roaming a meadow, and the particle systems rebuilt for our particles.
int main() {
    try {
        khy::Application app("Khymera Engine - Unity Import Demo", 1280, 720);
        app.setMood("playful");
        app.addModule<khy::DayNightModule>("unity_import_demo"); // game.json "dayNight": clouds and a day/night cycle (G247)
        app.addModule<khy::InputModule>("unity_import_demo_input.json");
        // The controls every demo shares, and the bar at the bottom that shows them (khy/DemoControls.h).
        app.addModule<khy::DemoControlsModule>();
        app.addModule<khy::UiModule>();
        app.addModule<khy::AudioModule>().setUiVisible(false);
        app.addModule<khy::OrbitCameraModule>(/*distance=*/6.0f, /*pitch=*/-0.2f, /*yaw=*/0.0f, glm::vec3(0.0f, 1.0f, 0.0f)); // WASD / left stick move it, right stick or right-drag turns it (khy::DemoControlsModule)
        app.addModule<khy::ModelModule>();
        app.addModule<khy_unity::UnityImportDemoModule>();
        app.addModule<khy::DemoPanelModule>("Unity import", khy::DemoPanelModule::Side::Right);
        app.addModule<khy::DebugControlModule>().setUiVisible(false);
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
