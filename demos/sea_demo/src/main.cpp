// Sea: Synty pirate ships on an open sea. Sail, change ship, fight
// broadsides with arcing cannon fire, splinter a wooden fort, or sail with
// a friend online (see SeaDemoModule.h and README.md).
#include "khy/Application.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/LobbyModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/NetModule.h"
#if KHY_ENABLE_FEMFX
#include "khy/modules/PhysicsModule.h"
#endif
#include "khy/modules/SettingsModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"

#include "SeaDemoModule.h"

#include <iostream>

int main() {
    try {
        khy::Application app("Khymera Engine - Sea Demo", 1280, 720);
        // A bright day over open water (assets/moods/clear_day.yaml): the
        // sky and its clouds reflected in every swell.
        app.setMood("clear_day");
        app.addModule<khy::DayNightModule>("sea_demo"); // game.json "dayNight": clouds and a day/night cycle (G247)

        app.addModule<khy::SettingsModule>("settings.json");
        // Controls are actions (keyboard, mouse or a controller, remappable).
        app.addModule<khy::InputModule>("sea_demo_input.json");
        // A ship keeps the sailing layout (left stick sails and steers, L2
        // aims, R2 fires); the bar shows it (khy::DemoControlsModule).
        app.addModule<khy::DemoControlsModule>(khy::DemoControlsModule::Layout::Own);
#if KHY_ENABLE_FEMFX
        // The island fort's palisade (World.cpp): FEMFX wood that splinters.
        app.addModule<khy::PhysicsModule>(/*renderScale=*/1.0f, /*initialObjectCount=*/0).setDrawGround(false);
#endif
        app.addModule<khy::ModelModule>();
        app.addModule<khy::UiModule>();
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<khy::GameShellModule>("Sea", "Sail, fight and sink pirate ships");
        // Plays the mood's ambience loop (the mood names it; BUG-079).
        app.addModule<khy::AudioModule>().setUiVisible(false);
        app.addModule<khy::LobbyModule>("sea_lobby.json");
        // Online: Host / Join in the start menu (or KHY_NET=host, KHY_NET=join:ADDRESS).
        khy::net::NetConfig net;
        net.gameId = "sea_demo";
        net.maxPlayers = 16; // up to 4 at each screen, and the host's enemy ships
        app.addModule<khy::NetModule>(net);
        app.addModule<khy_sea::SeaDemoModule>();
        // The settings panel (RmlUi, pad/keyboard/mouse): wind, waves, guns, enemies.
        app.addModule<khy::DemoPanelModule>("Sea");
        app.addModule<khy::DebugControlModule>().setUiVisible(false);
        app.addModule<khy::StatsModule>().setUiVisible(false);
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
