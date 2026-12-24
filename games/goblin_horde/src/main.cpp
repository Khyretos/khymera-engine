// Goblin Horde: hold the old fort against waves of goblins (see
// HordeModule.h and README.md).
#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/modules/AssetWarningModule.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/LobbyModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/NetModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"

#include "HordeModule.h"

#include <filesystem>
#include <iostream>

int main() {
    try {
        khy::Application app("Goblin Horde", 1280, 720);
        // Sundown on the hill: a low orange sun, long shadows (assets/moods/sunset.yaml).
        app.setMood("sunset");

        app.addModule<khy::SettingsModule>("settings.json");
        app.addModule<khy::InputModule>("horde_input.json");
        app.addModule<khy::RigidBodyModule>();
        app.addModule<khy::ModelModule>();
        app.addModule<khy::UiModule>();
        app.addModule<khy::AssetWarningModule>(); // a red banner while an asset is missing (stand-in poses)
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        auto& shell = app.addModule<khy::GameShellModule>("Goblin Horde", "Hold the ruins against the horde");
        // The bot fighting by itself (headless checks): no title menu over it.
        shell.setStartOnTitle(!khy::dev::flag("KHY_HORDE_BOT") && !khy::dev::flag("KHY_HORDE_LINEUP"));
        app.addModule<khy::AudioModule>().setUiVisible(false);
        // The start menu: players join on any controller and pick who they are.
        app.addModule<khy::LobbyModule>("horde_lobby.json");
        // Online: Host / Join in the start menu (or KHY_NET=host, KHY_NET=join:ADDRESS).
        khy::net::NetConfig net;
        net.gameId = "goblin_horde";
        net.maxPlayers = 16; // up to 4 at each screen
        app.addModule<khy::NetModule>(net);
        // scripts/*.lua (daynight.lua): day and night and clouds, hot-reloaded from the source folder while you develop.
        const bool fromSource = khy::sourceFolderUsable(GAME_SCRIPTS_SOURCE); // a download or an exported game runs its own copy, never the source tree's
        app.addModule<khy::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        app.addModule<horde::HordeModule>();
        app.addModule<khy::StatsModule>().setUiVisible(false);
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
