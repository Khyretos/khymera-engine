// Rollback Fight (README.md): a one-on-one fighting game online with
// rollback netcode. The fight is Sim.cpp; RollbackFightModule runs it
// offline, through a simulated bad connection, or over the internet.
#include "kke/Application.h"
#include "kke/modules/AudioModule.h"
#include "kke/modules/GameShellModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/ModelModule.h"
#include "kke/modules/SettingsModule.h"
#include "kke/modules/StatsModule.h"
#include "kke/modules/UiModule.h"

#include "RollbackFightModule.h"

#include <iostream>

int main() {
    try {
        kke::Application app("Rollback Fight", 1280, 720);
        app.setMood("arena_night");
        app.addModule<kke::SettingsModule>("settings.json");
        app.addModule<kke::InputModule>("rollback_fight_input.json", 2);
        app.addModule<kke::ModelModule>();
        app.addModule<kke::UiModule>();
        // The shared menus (docs/GAME_SHELL.md): the title's Play lists the modes.
        app.addModule<kke::GameShellModule>("Rollback Fight", "One on one, online, with rollback");
        app.addModule<kke::AudioModule>().setUiVisible(false);
        app.addModule<rbf::RollbackFightModule>();
        app.addModule<kke::StatsModule>().setUiVisible(false);
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << std::endl;
        return 1;
    }
    return 0;
}
