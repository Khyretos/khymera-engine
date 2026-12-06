// Party: a show of minigames for friends on one screen and online (see
// PartyModule.h and README.md).
#include "khy/Application.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/LobbyModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/NetModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"
#include "khy/modules/VoiceHudModule.h"
#include "khy/modules/VoiceModule.h"

#include "PartyModule.h"

#include <iostream>

int main() {
    try {
        khy::Application app("Party", 1280, 720);
        // Each minigame sets its own mood (Minigame::mood); the menu is at sunset.
        app.setMood("sunset");
        app.addModule<khy::DayNightModule>("party"); // game.json "dayNight": clouds and a day/night cycle (G247)

        app.addModule<khy::SettingsModule>("settings.json");
        app.addModule<khy::InputModule>("party_input.json");
        app.addModule<khy::RigidBodyModule>();
        app.addModule<khy::ModelModule>(); // people (People.h), when the Synty City pack is there
        app.addModule<khy::UiModule>();
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<khy::GameShellModule>("Party", "Minigames with friends");
        app.addModule<khy::AudioModule>().setUiVisible(false);
        app.addModule<khy::LobbyModule>("party_lobby.json");
        // Online: Host / Join in the start menu (or KHY_NET=host, KHY_NET=join:ADDRESS).
        khy::net::NetConfig net;
        net.gameId = "party";
        net.maxPlayers = 12; // everyone at every screen, and the host's CPU beans (NetParty.cpp: a Round holds 12 seats)
        app.addModule<khy::NetModule>(net);
        // Proximity voice chat: beans near you are heard from where they
        // stand, and fade out across the arena; push to talk by default
        // (docs/NETWORKING.md "Voice").
        khy::VoiceModule::Settings voice;
        voice.channel = khy::net::VoiceChannel::Proximity;
        voice.hearingRange = 30.0f;
        voice.mouthHeight = 1.2f; // a bean's face (people are taller, but close enough)
        app.addModule<khy::VoiceModule>(voice);
        // The pause menu: Esc, or Back on a controller (Pause.cpp).
        app.addModule<khy::DemoPanelModule>("Menu", khy::DemoPanelModule::Side::Right).setWidth(360.0f);
        app.addModule<party::PartyModule>();
        // Who is talking and from where, and a mute for each nearby slot (pause menu).
        app.addModule<khy::VoiceHudModule>();
        app.addModule<khy::StatsModule>().setUiVisible(false);
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
