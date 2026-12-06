// Racing: oval races, drifting and drag on Jolt's vehicle physics, with
// damage you can see (see RacingModule.h and README.md).
#include "khy/Application.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/LobbyModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/NetModule.h"
#if KHY_ENABLE_FEMFX
#include "khy/modules/PhysicsModule.h"
#endif
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"

#include "RacingModule.h"

#include <iostream>

int main() {
    try {
        khy::Application app("Racing", 1280, 720);
        // Each track sets its own mood (tracks/*.yaml, "mood:").
        app.setMood("golden_hour");
        app.addModule<khy::DayNightModule>("racing"); // game.json "dayNight": clouds and a day/night cycle (G247)

        app.addModule<khy::SettingsModule>("settings.json");
        app.addModule<khy::InputModule>("racing_input.json");
        app.addModule<khy::RigidBodyModule>();
#if KHY_ENABLE_FEMFX
        // The car bodies' crumpling (Crumple.cpp): FEMFX solids, nothing of its own drawn.
        app.addModule<khy::PhysicsModule>(/*renderScale=*/1.0f, /*initialObjectCount=*/0).setDrawGround(false);
#endif
        app.addModule<khy::ModelModule>();
        app.addModule<khy::UiModule>();
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<khy::GameShellModule>("Racing", "Circuits, rally stages and a destruction derby");
        app.addModule<khy::AudioModule>().setUiVisible(false);
        app.addModule<khy::LobbyModule>("racing_lobby.json");
        // Online: Host / Join in the start menu (or KHY_NET=host, KHY_NET=join:ADDRESS).
        khy::net::NetConfig net;
        net.gameId = "racing";
        net.maxPlayers = 24; // every car a person drives: up to 4 at each screen
        app.addModule<khy::NetModule>(net);
        app.addModule<racing::RacingModule>();
        app.addModule<khy::StatsModule>().setUiVisible(false);
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
