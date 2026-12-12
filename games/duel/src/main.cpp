// Duel: a one-on-one fist fight in a ring against a sparring bot or a
// second player (see DuelModule.h and README.md).
#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/modules/AssetWarningModule.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/DebugDrawModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"
#include "khy/Platform.h"
#include "khy/modules/VirtualInputModule.h"

#include "DuelModule.h"

#include <iostream>

int main() {
    try {
        khy::Application app("Duel", 1280, 720);
        // A gym fight under the lights at night (assets/moods/arena_night.yaml).
        app.setMood("arena_night");
        app.addModule<khy::DayNightModule>("duel"); // game.json "dayNight": clouds and a day/night cycle (G247)

        app.addModule<khy::SettingsModule>("settings.json");
        app.addModule<khy::InputModule>("duel_input.json");
        app.addModule<khy::RigidBodyModule>();
        app.addModule<khy::ModelModule>();
        app.addModule<khy::DebugDrawModule>(); // the hitbox view (F3)
        app.addModule<khy::UiModule>();
        app.addModule<khy::AssetWarningModule>(); // a red banner while an asset is missing (stand-in poses)
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<khy::GameShellModule>("Duel", "A one-on-one fist fight");
        app.addModule<khy::AudioModule>().setUiVisible(false);
        // The on-screen keyboard (docs/VIRTUAL_INPUT.md): closed until Lua or a player opens it; KHY_VKEYBOARD=1 opens it for tests and pictures.
        auto& keyboard = app.addModule<khy::VirtualInputModule>();
        keyboard.useGameSettings(khy::platform::programFolder() + "/marketplace/duel"); // game.json "virtualInput", the copy next to the program
        if (khy::dev::env("KHY_VKEYBOARD")) keyboard.showKeyboard(true);
        app.addModule<duel::DuelModule>();
        app.addModule<khy::StatsModule>().setUiVisible(false);
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
