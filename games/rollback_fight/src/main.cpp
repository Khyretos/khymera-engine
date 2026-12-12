// Rollback Fight (README.md): a one-on-one fighting game online with
// rollback netcode. The fight is Sim.cpp; RollbackFightModule runs it
// offline, through a simulated bad connection, or over the internet.
#include "khy/Application.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"

#include "RollbackFightModule.h"

#include <iostream>

int main() {
    try {
        khy::Application app("Rollback Fight", 1280, 720);
        app.setMood("arena_night");
        app.addModule<khy::DayNightModule>("rollback_fight"); // game.json "dayNight": clouds and a day/night cycle (G247)
        app.addModule<khy::SettingsModule>("settings.json");
        app.addModule<khy::InputModule>("rollback_fight_input.json", 2);
        app.addModule<khy::ModelModule>();
        app.addModule<khy::UiModule>();
        // The shared menus (docs/GAME_SHELL.md): the title's Play lists the modes.
        app.addModule<khy::GameShellModule>("Rollback Fight", "One on one, online, with rollback");
        app.addModule<khy::AudioModule>().setUiVisible(false);
        app.addModule<rbf::RollbackFightModule>();
        app.addModule<khy::StatsModule>().setUiVisible(false);
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
