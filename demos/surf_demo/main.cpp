// The surf demo (README.md, S-1207): a beach where breaking waves come in sets, stand up and peel along their crest,
// the same for every player because each computes them from the session's shared clock (khy/SurfWave.h). Surfers
// paddle out, catch a wave, pop up, carve along the shoulder and wipe out with the board on its leash
// (khy/SurfRider.h); the barrel, foam and spray are drawn by the sea's own water shader (khy/SurfBreakers.h).
// Online, friends hang out on the beach and in the lineup and talk with nearby
// voice chat; V watches another surfer. The beach is Lua (scripts/surf_beach.lua); the spot and the board are data
// files the editor's View > Surf spot edits, live (surf/).
#include "khy/Application.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/NetModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"
#include "khy/modules/VoiceHudModule.h"
#include "khy/modules/VoiceModule.h"

#include <filesystem>
#include <iostream>

int main() {
    try {
        khy::Application app("Khymera Engine - Surf", 1280, 720);
        app.setMood("clear_day"); // a bright day: the sky in every face of every wave
        app.addModule<khy::DayNightModule>("surf_demo"); // game.json "dayNight"

        app.addModule<khy::SettingsModule>("settings.json");
        app.addModule<khy::InputModule>("surf_demo_input.json");
        app.addModule<khy::DemoControlsModule>(); // move / look and the bar that shows the controls
        app.addModule<khy::RigidBodyModule>(); // the beach, and the boards and surfers drawn as plain shapes
        app.addModule<khy::ModelModule>();
        app.addModule<khy::UiModule>();
        app.addModule<khy::GameShellModule>("Surf", "Catch waves with friends");
        app.addModule<khy::AudioModule>().setUiVisible(false);
        // Online: KHY_NET=host, KHY_NET=join:ADDRESS, or the developer tools' Network panel (F1). Nothing about the
        // waves is sent (the shared clock does that): only each surfer's state (net.setState) and voice.
        khy::net::NetConfig net;
        net.gameId = "surf_demo";
        net.maxPlayers = 16; // docs/SURF.md frame budget: 16 surfers
        app.addModule<khy::NetModule>(net);
        // Nearby voice chat: a surfer in the lineup is heard from where they sit, fading out across the bay.
        khy::VoiceModule::Settings voice;
        voice.channel = khy::net::VoiceChannel::Proximity;
        voice.hearingRange = 45.0f;
        voice.mouthHeight = 0.9f; // sitting on a board, most of the time
        app.addModule<khy::VoiceModule>(voice);
        const bool fromSource = khy::sourceFolderUsable(GAME_SCRIPTS_SOURCE); // a download or an exported game runs its own copy, never the source tree's
        app.addModule<khy::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        // Who is talking and from where, and a mute for each (pause menu).
        app.addModule<khy::VoiceHudModule>();
        app.addModule<khy::DebugControlModule>().setUiVisible(false); // F1 developer tools
        app.addModule<khy::StatsModule>().setUiVisible(false);
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
