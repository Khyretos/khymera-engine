#include "khy/Application.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"
#include "khy/modules/InputModule.h"

#include "BackdropModule.h"
#include "InputScreen.h"
#include "ShowcaseModule.h"

#include <iostream>

// The RmlUi showcase: main menu, settings (that really change the
// engine), inventory with drag & drop, HUD, dialogue/chat and a loading
// screen, over a small lit 3D scene. See ShowcaseModule.h and ui/*.rml.
int main() {
    try {
        khy::Application app("Khymera Engine - UI Showcase", 1280, 720);
        // A calm neutral backdrop for a test bench (assets/moods/studio.yaml).
        app.setMood("studio");
        app.window().setQuitOnEscape(false); // Esc = back to the main menu (see ShowcaseModule)

        auto& camera = app.addModule<khy::OrbitCameraModule>(/*distance=*/9.0f, /*pitch=*/-0.35f, /*yaw=*/-0.6f, glm::vec3(0.0f, 0.6f, 0.0f));
        camera.setAutoOrbit(true, 6.0f);
        app.addModule<khy_demo::BackdropModule>();
        app.addModule<khy::InputModule>("input.json");
        app.addModule<khy::UiModule>();
        app.addModule<khy::SettingsModule>("settings.json");
        app.addModule<khy::AudioModule>().setUiVisible(false); // the Audio tab's volumes have a reader
        app.addModule<khy_demo::InputScreen>();
        app.addModule<khy_demo::ShowcaseModule>();
        app.addModule<khy::DebugControlModule>();
        app.addModule<khy::StatsModule>();

        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
