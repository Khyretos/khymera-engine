// Biome showcase (ENG-F87, games/biomes/README.md): three landscapes made
// from Synty's NatureBiomes packs with the engine's terrain, erosion,
// rivers, biome painting, scattering and grass, each flown through by the
// camera. The whole level is Lua (scripts/biomes.lua); no player.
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

#include <filesystem>
#include <iostream>

int main() {
    try {
        khy::Application app("Khymera Biomes", 1280, 720);
        app.setMood("clear_day"); // each biome sets its own (mood.set in the script)

        app.addModule<khy::SettingsModule>("settings.json");
        app.addModule<khy::InputModule>("input.json");
        app.addModule<khy::RigidBodyModule>(); // the terrain's collision and the trunks
        app.addModule<khy::ModelModule>();     // the packs' trees, rocks and flowers
        app.addModule<khy::UiModule>();
        // The shared pause menu (docs/GAME_SHELL.md): Esc or Start pauses the flight and
        // opens Settings (the WATER and WEATHER sliders) instead of quitting.
        app.addModule<khy::GameShellModule>("Biomes", "Meadow, alpine valley, desert").setStartOnTitle(false); // the flight starts at once
        app.addModule<khy::AudioModule>().setUiVisible(false);
        std::error_code ec;
        const bool fromSource = !khy::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        app.addModule<khy::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
