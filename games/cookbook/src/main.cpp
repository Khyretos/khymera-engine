// The cookbook game (docs/cookbook/): the starter template's setup plus
// every common camera (CookbookPlayer) and animation recipes on a real
// skeleton (Mannequin). Its scripts/ show the Lua side: switching cameras,
// a scripted camera path and screen shake. The docs quote this code, and
// CI builds and runs it, so the recipes can't quietly go stale.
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

#include "CookbookPlayer.h"
#include "Mannequin.h"

#include <filesystem>
#include <iostream>

int main() {
    try {
        khy::Application app("Khymera Cookbook", 1280, 720);
        // A bright cartoon sky behind every recipe (assets/moods/playful.yaml).
        app.setMood("clear_day"); // a real sky (G264, Kees 1 Dec: the plain gradient is boring)

        app.addModule<khy::SettingsModule>("settings.json");
        app.addModule<khy::InputModule>("input.json");
        app.addModule<khy::RigidBodyModule>();
        app.addModule<khy::ModelModule>();
        app.addModule<khy::UiModule>();
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<khy::GameShellModule>("Cookbook", "Every recipe in the cookbook, live");
        app.addModule<khy::AudioModule>().setUiVisible(false);
        std::error_code ec;
        const bool fromSource = !khy::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        app.addModule<khy::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        app.addModule<cookbook::CookbookPlayer>();
        app.addModule<cookbook::Mannequin>();
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
