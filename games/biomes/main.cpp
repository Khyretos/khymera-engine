// Biome showcase (ENG-F87, games/biomes/README.md): three landscapes made
// from Synty's NatureBiomes packs with the engine's terrain, erosion,
// rivers, biome painting, scattering and grass, each flown through by the
// camera. The whole level is Lua (scripts/biomes.lua); no player.
#include "kke/Application.h"
#include "kke/RuntimeFolder.h"
#include "kke/modules/AudioModule.h"
#include "kke/modules/GameShellModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/ModelModule.h"
#include "kke/modules/RigidBodyModule.h"
#include "kke/modules/ScriptModule.h"
#include "kke/modules/SettingsModule.h"
#include "kke/modules/StatsModule.h"
#include "kke/modules/UiModule.h"

#include <filesystem>
#include <iostream>

int main() {
    try {
        kke::Application app("Khymera Biomes", 1280, 720);
        app.setMood("clear_day"); // each biome sets its own (mood.set in the script)

        app.addModule<kke::SettingsModule>("settings.json");
        app.addModule<kke::InputModule>("input.json");
        app.addModule<kke::RigidBodyModule>(); // the terrain's collision and the trunks
        app.addModule<kke::ModelModule>();     // the packs' trees, rocks and flowers
        app.addModule<kke::UiModule>();
        // The shared pause menu (docs/GAME_SHELL.md): Esc or Start pauses the flight and
        // opens Settings (the WATER and WEATHER sliders) instead of quitting.
        app.addModule<kke::GameShellModule>("Biomes", "Meadow, alpine valley, desert").setStartOnTitle(false); // the flight starts at once
        app.addModule<kke::AudioModule>().setUiVisible(false);
        std::error_code ec;
        const bool fromSource = !kke::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        app.addModule<kke::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        app.addModule<kke::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
