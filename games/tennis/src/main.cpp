// Tennis: a FEMFX rubber ball, a CPU opponent or friends on one screen,
// and a sport center with ten courts to walk around online, challenge
// people and watch their matches (see TennisModule.h and README.md).
#include "khy/Application.h"
#include "khy/modules/AssetWarningModule.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/InteractionModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/LobbyModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/NetModule.h"
#include "khy/modules/PhysicsModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"
#include "khy/modules/VoiceHudModule.h"
#include "khy/modules/VoiceModule.h"

#include "TennisModule.h"

#include <iostream>

int main() {
    try {
        khy::Application app("Tennis", 1280, 720);
        // An open-air sport center on a bright day (assets/moods/clear_day.yaml).
        app.setMood("clear_day");
        app.addModule<khy::DayNightModule>("tennis"); // game.json "dayNight": clouds and a day/night cycle (G247)

        app.addModule<khy::SettingsModule>("settings.json");
        app.addModule<khy::InputModule>("tennis_input.json");
        app.addModule<khy::RigidBodyModule>();                 // people, fences, the stands (Jolt)
        // The balls: FEMFX rubber, one per court. No ground slab of its own
        // (the courts are drawn by the game) and no starting objects.
        app.addModule<khy::PhysicsModule>(/*renderScale=*/1.0f, /*initialObjectCount=*/0).setDrawGround(false);
        app.addModule<khy::ModelModule>();
        app.addModule<khy::UiModule>().useGameSettings("tennis"); // game.json "hud": players move, size and hide the HUD
        app.addModule<khy::AssetWarningModule>(); // a red banner while an asset is missing (stand-in poses)
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<khy::GameShellModule>("Tennis", "Singles, doubles and the sport center");
        app.addModule<khy::AudioModule>().setUiVisible(false);
        app.addModule<khy::LobbyModule>("tennis_lobby.json");
        // Online: the sport center. Everyone in it is a player; a host's CPU
        // players are its guests.
        khy::net::NetConfig net;
        net.gameId = "tennis";
        net.maxPlayers = 128;
        app.addModule<khy::NetModule>(net);
        // Proximity voice chat (docs/NETWORKING.md "Voice"): people near you
        // are heard from where they stand; hold V or LB to talk. The court
        // next door (18 m) is faint, the far end of the center silent.
        khy::VoiceModule::Settings voice;
        voice.channel = khy::net::VoiceChannel::Proximity;
        voice.hearingRange = 30.0f;
        app.addModule<khy::VoiceModule>(voice);
        app.addModule<khy::DemoPanelModule>();
        app.addModule<khy::InteractionModule>(); // the sport center's gates: outline + "E Play on court 3" (task 208)
        app.addModule<tennis::TennisModule>();
        // Who is talking and from where, and a mute for each (pause menu).
        app.addModule<khy::VoiceHudModule>();
        app.addModule<khy::StatsModule>().setUiVisible(false);
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
