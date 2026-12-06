// Climb Race: race a rival up a generated mountain face, choosing every
// hold yourself (see ClimbRaceModule.h and README.md).
#include "khy/Application.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/LobbyModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/NetModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"

#include "ClimbRaceModule.h"

#include <iostream>

int main() {
    try {
        khy::Application app("Climb Race", 1280, 720);
        // Late afternoon sun raking across the rock face (assets/moods/golden_hour.yaml);
        // each mountain then sets its own (mountains/*.yaml, "mood:").
        app.setMood("golden_hour");
        // Clouds and a day/night cycle that starts at golden hour (G247).
        khy::DayNightModule::Options day;
        day.hour = 17.0f;
        day.dayLength = 900.0f;
        app.addModule<khy::DayNightModule>(day);

        app.addModule<khy::SettingsModule>("settings.json");
        app.addModule<khy::InputModule>("climb_race_input.json");
        app.addModule<khy::RigidBodyModule>();
        app.addModule<khy::ModelModule>();
        app.addModule<khy::UiModule>();
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<khy::GameShellModule>("Climb Race", "Race up the mountain");
        app.addModule<khy::AudioModule>().setUiVisible(false);
        app.addModule<khy::LobbyModule>("climb_race_lobby.json");
        // Online: Host / Join in the start menu (or KHY_NET=host, KHY_NET=join:ADDRESS).
        khy::net::NetConfig net;
        net.gameId = "climb_race";
        net.maxPlayers = 16; // every climber a player: up to 4 at each screen, and the host's CPU climbers
        app.addModule<khy::NetModule>(net);
        app.addModule<climb_race::ClimbRaceModule>();
        app.addModule<khy::StatsModule>().setUiVisible(false);
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
