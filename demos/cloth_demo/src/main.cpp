#include "khy/Application.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/UiModule.h"
#include "khy/modules/StatsModule.h"

#include "ClothDemoModule.h"

#include <iostream>

// Cloth and hair: fabrics, a bed, nets, a cape and heads of hair on Jolt
// soft bodies, with the engine's clipping protection (khy/Cloth.h,
// khy/Hair.h, docs/CLOTH.md, docs/HAIR.md).
int main() {
    try {
        khy::Application app("Khymera Engine - Cloth Demo", 1280, 720);
        // Soft daylight: fabric reads best in an even light (assets/moods).
        app.setMood("studio");
        app.addModule<khy::DayNightModule>("cloth_demo"); // game.json "dayNight": clouds and a day/night cycle (G247)
        app.camera().farPlane = 120.0f;
        // Controls are actions (keyboard or controller, rebindable); the
        // settings panel is RmlUi (khy::DemoPanelModule, on the right).
        app.addModule<khy::InputModule>("cloth_demo_input.json");
        // The controls every demo shares, and the bar at the bottom that shows them (khy/DemoControls.h).
        app.addModule<khy::DemoControlsModule>();
        app.addModule<khy::UiModule>();
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<khy::GameShellModule>("Cloth and Hair", "Capes, sheets, flags and every hair type");
        app.addModule<khy::OrbitCameraModule>(/*distance=*/8.0f, /*pitch=*/-0.2f, /*yaw=*/0.0f, glm::vec3(0.0f, 1.4f, 0.0f)); // WASD / left stick move it, right stick or right-drag turns it (khy::DemoControlsModule)
        app.addModule<khy_cloth::ClothDemoModule>();
        app.addModule<khy::DemoPanelModule>("Cloth and hair", khy::DemoPanelModule::Side::Right);
        app.addModule<khy::DebugControlModule>().setUiVisible(false);
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
