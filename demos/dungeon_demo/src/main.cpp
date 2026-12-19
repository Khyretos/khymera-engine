// The dungeon by torchlight demo (README.md, task 133c): a cellar and a
// cave hall built from Synty's POLYGON_Dungeon pieces, in near-total
// darkness. You take a torch off the wall and walk through: its flame is
// the light, with shadows (ray-traced on a GPU that has ray queries, shadow
// maps otherwise), bounced light off the walls (instant light probes) and a
// little haze round the flame. The level, the torch and the lamps you can
// light are Lua (scripts/dungeon.lua); the player is the starter game's
// (games/template/PlayerModule), built from that folder, not copied.
#include "khy/Application.h"
#include "khy/RuntimeFolder.h"
#include "khy/DevTools.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/LobbyModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/NetModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/CalloutModule.h"
#include "khy/modules/UiModule.h"

#include "Coop.h"         // task 179: a second player on the same screen
#include "Online.h"       // task 181: friends on other PCs
#include "PlayerModule.h" // games/template: the starter game's player

#include <filesystem>
#include <iostream>
#include <string_view>

int main() {
    try {
        khy::Application app("Khymera Engine - Dungeon by Torchlight", 1280, 720);
        // Dark until the script sets the demo's own mood (moods/dungeon.yaml:
        // no sky, no sun, almost no fill; the light is what you carry).
        app.setMood("cave");

        app.addModule<khy::SettingsModule>("settings.json");     // graphics, audio, accessibility
        app.addModule<khy::InputModule>("dungeon_demo_input.json"); // rebindable controls
        app.addModule<khy::DemoControlsModule>();                 // the controls every demo shares, and the bar that shows them
        app.addModule<khy::RigidBodyModule>();                    // Jolt: the character, the walls, the crates
        app.addModule<khy::ModelModule>();                        // the Synty pieces (models.* in Lua)
        app.addModule<khy::UiModule>();                           // HUD and menus
        app.addModule<khy::CalloutModule>();                      // "E  TAKE" on the thing (task 207)
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        // KHY_OPTION_SPAR=auto plays a fight by itself (scripts/sparring.lua): it starts at once, not on
        // the title menu, which waited for a click with nothing to say so (task 201, Kees: "it takes 2 to 3
        // minutes"). Like the flying demo's autopilot and the goblin horde's bot.
        const char* spar = khy::dev::env("KHY_OPTION_SPAR");
        const bool autoFight = spar && std::string_view(spar) == "auto";
        auto& shell = app.addModule<khy::GameShellModule>("Dungeon by Torchlight", "Take the torch and find your way through the dark");
        shell.setStartOnTitle(!autoFight);
        app.setIntroEnabled(!autoFight); // and no logo first: a fight that films itself starts on frame one
        app.addModule<khy::AudioModule>().setUiVisible(false);
        // Task 181: online co-op. Play > Host online on the title menu (friends see "Join <name>"
        // on theirs), or KHY_NET=host / KHY_NET=join:ADDRESS. Up to four players.
        khy::net::NetConfig net;
        net.gameId = "dungeon_demo";
        net.maxPlayers = 12; // 4 PCs, each with a split-screen partner, and the host's sparring partner
        app.addModule<khy::NetModule>(net);
        // scripts/*.lua, hot-reloaded: from this demo's source folder while
        // you develop, else the copy next to the executable.
        std::error_code ec;
        const bool fromSource = !khy::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        app.addModule<khy::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        // You start at the foot of the cellar stairs, facing in (-Z);
        // dungeon.lua moves him to the map's start once it is built.
        // Task 181b: every player's body is solid to the others' (split screen and online).
        auto& you = app.addModule<starter::PlayerModule>();
        you.spawn = glm::vec3(0.0f, 0.1f, 0.0f);
        you.solidToCharacters = true;
        // Task 179: local co-op. A second controller pressing A joins during the game (the toast
        // says so): the partner walks in beside you with a torch of their own, on half the window.
        app.addModule<khy::LobbyModule>("dungeon_lobby.json");
        app.addModule<dungeon::PartnerModule>();
        app.addModule<dungeon::CoopModule>();
        app.addModule<dungeon::RemoteBodySlot<0>>();
        app.addModule<dungeon::RemoteBodySlot<1>>();
        app.addModule<dungeon::RemoteBodySlot<2>>();
        app.addModule<dungeon::OnlineModule>();
        app.addModule<khy::DebugControlModule>().setUiVisible(false); // F1 developer tools
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
