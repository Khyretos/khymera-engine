// The walking tour demo (README.md, task 122): a character from the Synty
// packs walks over sand dunes, up stone stairs, past ruins, sideways through
// a tight hallway and along a narrow wall top, rings a bell it reaches up to
// and picks a lantern up off the ground. The body reacts to all of it with
// the starter player's procedural layer (games/template/animation/PlayerGestures.h):
// lean into the hill, a hand on the wall, the shoulders turned, the arms out
// for balance, the knees bent to pick up. The level and the tour are Lua
// (scripts/walk.lua); the player is the starter game's, built from that
// folder, not copied.
#include "khy/Application.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/DebugDrawModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/InteractionModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"

#include "LocalPlayers.h" // players 2-4 on this screen (G517)
#include "PlayerModule.h" // games/template: the starter game's player

#include <filesystem>
#include <iostream>

int main() {
    try {
        khy::Application app("Khymera Engine - Walking Tour", 1280, 720);
        // Late afternoon until the script's clock takes over (walk.lua).
        app.setMood("golden_hour");
        app.addModule<khy::DayNightModule>("walk_demo"); // game.json "dayNight": clouds and a day/night cycle (G247)

        app.addModule<khy::SettingsModule>("settings.json");     // graphics, audio, accessibility
        app.addModule<khy::InputModule>("walk_demo_input.json"); // rebindable controls
        app.addModule<khy::DemoControlsModule>();                 // the controls every demo shares, and the bar that shows them
        app.addModule<khy::RigidBodyModule>();                    // Jolt: the character, the stone, the bell, the vases
        app.addModule<khy::ModelModule>();                        // the Synty pieces and the character (models.* in Lua)
        app.addModule<khy::UiModule>();                           // HUD and menus
        app.addModule<khy::InteractionModule>();                  // walk up to the bell, the lantern, the brazier: outline + "E Ring the bell" (task 208)
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<khy::GameShellModule>("Walking Tour", "Over the dunes, through the ruins, to the fire");
        app.addModule<khy::AudioModule>().setUiVisible(false);
        // scripts/*.lua, hot-reloaded: from this demo's source folder while
        // you develop, else the copy next to the executable.
        std::error_code ec;
        const bool fromSource = !khy::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        app.addModule<khy::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        // You start at the camp on the dunes, facing the ruins (-Z);
        // walk.lua puts the feet on the sand once the dunes are made.
        app.addModule<khy::DebugDrawModule>();                    // lines for PlayerModule::showSoles (KHY_SOLE_VIEW=1): how the feet find the ground
        auto& walker = app.addModule<starter::PlayerModule>();
        walker.spawn = glm::vec3(0.0f, 2.0f, 18.0f);
        // G540: over rubble, as Chaos Buddies (small pieces walked through and pushed aside, big ones stepped on)
        walker.smoothEdges = true;
        walker.rubbleGlide = true;
        walker.rubblePassMass = 6.0f;
        starter::addLocalPlayers(app, 4); // up to 4 on this screen: players.join() or KHY_OPTION_PLAYERS=4 (no lobby here)
        app.addModule<khy::DebugControlModule>().setUiVisible(false); // F1 developer tools
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
