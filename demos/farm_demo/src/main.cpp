// The wildlife farm: you are a dog, and the animals around you live their
// own lives on the AI core (see FarmModule.h, README.md, docs/AI.md).
#include "khy/Application.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"

#include "FarmModule.h"

#include <filesystem>
#include <iostream>

int main() {
    try {
        khy::Application app("Khymera Engine - Farm", 1280, 720);
        // Morning on the farm (assets/moods/morning.yaml).
        app.setMood("clear_day");
        app.addModule<khy::DayNightModule>("farm_demo"); // game.json "dayNight": clouds and a day/night cycle (G247)
        app.camera().farPlane = 300.0f;
        app.camera().fovDegrees = 55.0f;
        app.addModule<khy::InputModule>("farm_input.json");
        // The controls every demo shares, and the bar at the bottom that shows them (khy/DemoControls.h).
        app.addModule<khy::DemoControlsModule>();
        app.addModule<khy::UiModule>();
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<khy::GameShellModule>("Farm", "Animals that learn and a navigation mesh");
        // Plays the mood's ambience loop (BUG-086).
        app.addModule<khy::AudioModule>().setUiVisible(false);
        app.addModule<khy::ModelModule>();
        // The HUD and settings (RmlUi). F1 is the farm's "what they think".
        app.addModule<khy::DemoPanelModule>("Farm").setDeveloperPanelsKey(false);
        app.addModule<farm::FarmModule>();
        // scripts/farm.lua paints the land (grass, dirt paths between the gates, mud in the pig pen: G259); change
        // it in the editor and the running farm repaints. An exported farm runs its own copy of the scripts.
        const bool fromSource = khy::sourceFolderUsable(GAME_SCRIPTS_SOURCE); // a download or an exported game runs its own copy, never the source tree's
        app.addModule<khy::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED).setUiVisible(false); // the Scripts panel: F1 developer tools
        app.addModule<khy::StatsModule>().setUiVisible(false);
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
