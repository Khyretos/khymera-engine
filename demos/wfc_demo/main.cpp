// The world builder demo (README.md, task 162): Wave Function Collapse
// (khy/Wfc.h, docs/WFC.md) builds a dungeon from Synty's POLYGON_Dungeon
// pieces and a town block from POLYGON_City pieces. The solver runs on a
// worker thread (wfc.start), so the game keeps its frame rate; the pieces
// then appear in the order the solver decided them, so you watch the grid
// collapse, and you can walk through what it made. A new seed builds a new
// one. The rules, the tiles and the building are Lua (scripts/wfc_world.lua);
// the player is the starter game's (games/template/PlayerModule).
#include "khy/Application.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"

#include "PlayerModule.h" // games/template: the starter game's player

#include <filesystem>
#include <iostream>

int main() {
    try {
        khy::Application app("Khymera Engine - World Builder (Wave Function Collapse)", 1280, 720);
        app.setMood("cave"); // until the script sets the scene's own

        app.addModule<khy::SettingsModule>("settings.json");  // graphics, audio, accessibility
        app.addModule<khy::InputModule>("wfc_demo_input.json"); // rebindable controls
        app.addModule<khy::DemoControlsModule>();              // the controls every demo shares, and the bar that shows them
        app.addModule<khy::RigidBodyModule>();                 // Jolt: the character, the walls, the crates
        app.addModule<khy::ModelModule>();                     // the Synty pieces (models.* in Lua)
        app.addModule<khy::UiModule>();                        // HUD and menus
        app.addModule<khy::GameShellModule>("World Builder", "Wave Function Collapse builds a dungeon and a town block from pieces");
        app.addModule<khy::AudioModule>().setUiVisible(false);
        std::error_code ec;
        const bool fromSource = !khy::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        app.addModule<khy::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        app.addModule<starter::PlayerModule>().spawn = glm::vec3(0.0f, 0.1f, 0.0f); // wfc_world.lua moves him to the start
        app.addModule<khy::DebugControlModule>().setUiVisible(false); // F1 developer tools
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
