// Procedural animation demo: creatures walking without clips, looking at
// you and reacting to hits (see ProceduralDemoModule.h and README.md).
#include "khy/Application.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"

#include "ProceduralDemoModule.h"

#include <iostream>

int main() {
    try {
        khy::Application app("Khymera Engine - Procedural Animation", 1280, 720);
        // A fresh morning for the creatures to walk in (assets/moods/morning.yaml).
        app.setMood("morning");
        app.addModule<khy::DayNightModule>("procedural_demo"); // game.json "dayNight": clouds and a day/night cycle (G247)

        app.addModule<khy::SettingsModule>("settings.json");
        app.addModule<khy::RigidBodyModule>();
        // Controls are actions (mouse, keyboard or controller, rebindable);
        // the panel is RmlUi (khy::DemoPanelModule). A controller aims with
        // the crosshair: the left stick moves the view, the right one turns it.
        app.addModule<khy::InputModule>("procedural_demo_input.json");
        // The controls every demo shares, and the bar at the bottom that shows them (khy/DemoControls.h).
        app.addModule<khy::DemoControlsModule>();
        app.addModule<khy::UiModule>();
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<khy::GameShellModule>("Procedural Animation", "Gaits, looking around, reaching and ragdolls");
        // Plays the mood's ambience loop (BUG-086).
        app.addModule<khy::AudioModule>().setUiVisible(false);
        auto& camera = app.addModule<khy::OrbitCameraModule>(6.5f, -0.4f, -0.6f, glm::vec3(0.5f, 0.3f, 0.0f));
        // camera: WASD / left stick move it, right stick or right-drag turns it (khy::DemoControlsModule).
        camera.setPadPan(true);
        app.addModule<procedural_demo::ProceduralDemoModule>();
        auto& panel = app.addModule<khy::DemoPanelModule>("Procedural animation");
        panel.setPadCrosshair(true);
        panel.setState(khy::DemoPanelModule::State::Collapsed); // the tour's card speaks first; F3 opens it
        app.addModule<khy::StatsModule>().setUiVisible(false);
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
