// The walking tour demo (README.md, task 122): a character from the Synty
// packs walks over sand dunes, up stone stairs, past ruins, sideways through
// a tight hallway and along a narrow wall top, rings a bell it reaches up to
// and picks a lantern up off the ground. The body reacts to all of it with
// the starter player's procedural layer (games/template/animation/PlayerGestures.h):
// lean into the hill, a hand on the wall, the shoulders turned, the arms out
// for balance, the knees bent to pick up. The level and the tour are Lua
// (scripts/walk.lua); the player is the starter game's, built from that
// folder, not copied.
#include "kke/Application.h"
#include "kke/RuntimeFolder.h"
#include "kke/modules/AudioModule.h"
#include "kke/modules/DebugControlModule.h"
#include "kke/modules/DemoControlsModule.h"
#include "kke/modules/GameShellModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/InteractionModule.h"
#include "kke/modules/ModelModule.h"
#include "kke/modules/RigidBodyModule.h"
#include "kke/modules/ScriptModule.h"
#include "kke/modules/SettingsModule.h"
#include "kke/modules/StatsModule.h"
#include "kke/modules/UiModule.h"

#include "PlayerModule.h" // games/template: the starter game's player

#include <filesystem>
#include <iostream>

int main() {
    try {
        kke::Application app("Kreative Kompas Engine - Walking Tour", 1280, 720);
        // Late afternoon until the script's clock takes over (walk.lua).
        app.setMood("golden_hour");

        app.addModule<kke::SettingsModule>("settings.json");     // graphics, audio, accessibility
        app.addModule<kke::InputModule>("walk_demo_input.json"); // rebindable controls
        app.addModule<kke::DemoControlsModule>();                 // the controls every demo shares, and the bar that shows them
        app.addModule<kke::RigidBodyModule>();                    // Jolt: the character, the stone, the bell, the vases
        app.addModule<kke::ModelModule>();                        // the Synty pieces and the character (models.* in Lua)
        app.addModule<kke::UiModule>();                           // HUD and menus
        app.addModule<kke::InteractionModule>();                  // walk up to the bell, the lantern, the brazier: outline + "E Ring the bell" (task 208)
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<kke::GameShellModule>("Walking Tour", "Over the dunes, through the ruins, to the fire");
        app.addModule<kke::AudioModule>().setUiVisible(false);
        // scripts/*.lua, hot-reloaded: from this demo's source folder while
        // you develop, else the copy next to the executable.
        std::error_code ec;
        const bool fromSource = !kke::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        app.addModule<kke::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        // You start at the camp on the dunes, facing the ruins (-Z);
        // walk.lua puts the feet on the sand once the dunes are made.
        app.addModule<starter::PlayerModule>().spawn = glm::vec3(0.0f, 2.0f, 18.0f);
        app.addModule<kke::DebugControlModule>().setUiVisible(false); // F1 developer tools
        app.addModule<kke::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
