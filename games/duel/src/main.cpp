// Duel: a one-on-one fist fight in a ring against a sparring bot or a
// second player (see DuelModule.h and README.md).
#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/modules/AssetWarningModule.h"
#include "kke/modules/AudioModule.h"
#include "kke/modules/DebugDrawModule.h"
#include "kke/modules/GameShellModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/ModelModule.h"
#include "kke/modules/RigidBodyModule.h"
#include "kke/modules/SettingsModule.h"
#include "kke/modules/StatsModule.h"
#include "kke/modules/UiModule.h"
#include "kke/Platform.h"
#include "kke/modules/VirtualInputModule.h"

#include "DuelModule.h"

#include <iostream>

int main() {
    try {
        kke::Application app("Duel", 1280, 720);
        // A gym fight under the lights at night (assets/moods/arena_night.yaml).
        app.setMood("arena_night");

        app.addModule<kke::SettingsModule>("settings.json");
        app.addModule<kke::InputModule>("duel_input.json");
        app.addModule<kke::RigidBodyModule>();
        app.addModule<kke::ModelModule>();
        app.addModule<kke::DebugDrawModule>(); // the hitbox view (F3)
        app.addModule<kke::UiModule>();
        app.addModule<kke::AssetWarningModule>(); // a red banner while an asset is missing (stand-in poses)
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<kke::GameShellModule>("Duel", "A one-on-one fist fight");
        app.addModule<kke::AudioModule>().setUiVisible(false);
        // The on-screen keyboard (docs/VIRTUAL_INPUT.md): closed until Lua or a player opens it; KKE_VKEYBOARD=1 opens it for tests and pictures.
        auto& keyboard = app.addModule<kke::VirtualInputModule>();
        keyboard.useGameSettings(kke::platform::programFolder() + "/marketplace/duel"); // game.json "virtualInput", the copy next to the program
        if (kke::dev::env("KKE_VKEYBOARD")) keyboard.showKeyboard(true);
        app.addModule<duel::DuelModule>();
        app.addModule<kke::StatsModule>().setUiVisible(false);
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
