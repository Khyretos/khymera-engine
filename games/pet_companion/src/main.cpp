// Pet Companion: you and a dog in a garden; tell it what to do with the
// mouse, a controller or a finger (README.md, docs/COMMANDS.md).
#include "khy/Application.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"

#include "PetModule.h"

#include <filesystem>
#include <iostream>

int main() {
    try {
        khy::Application app("Pet Companion", 1280, 720);
        // A sunny day out with the pet (assets/moods/clear_day.yaml).
        app.setMood("clear_day");

        app.addModule<khy::SettingsModule>("settings.json");
        app.addModule<khy::InputModule>("pet_companion_input.json");
        app.addModule<khy::RigidBodyModule>();
        app.addModule<khy::ModelModule>();
        app.addModule<khy::UiModule>();
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<khy::GameShellModule>("Pet Companion", "Train your dog");
        app.addModule<khy::AudioModule>().setUiVisible(false);
        // scripts/*.lua (order.* and the Ordered / OrderDone events),
        // hot-reloaded from the source folder while you develop.
        std::error_code ec;
        const bool fromSource = !khy::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        app.addModule<khy::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        app.addModule<pet_companion::PetModule>();
        app.addModule<khy::StatsModule>().setUiVisible(false);
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
