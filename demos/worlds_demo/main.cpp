// The world algorithms showcase (README.md, task 165): one demo, one scene per world-building
// algorithm (heightfield land, the voxel field, marching cubes, dual contouring, far land, Wave
// Function Collapse tiled and from a sample, dual-grid kits, the dungeon generator, the building
// grammar and city, deformable zones), several small demos in each. Each scene is one Lua file
// (scripts/scene_NN_<name>.lua) written to be read: it is the docs example for its engine brick
// (docs/PROCEDURAL_WORLDS.md section 7 "165"). scripts/worlds.lua is the frame round them. The
// player is the starter game's; the city scene uses the crowd demo's town generator ("city"),
// compiled in from its pure-data sources, as ./khy gen does.
#include "khy/Application.h"
#include "khy/RuntimeFolder.h"
#include "khy/Gen.h"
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

#include "CityGen.h"      // demos/crowd_demo: the "city" generator (task 156)
#include "PlayerModule.h" // games/template: the starter game's player
#include "WorldsCity.h"   // city.kit: the city scene's buildings in the real kit pieces (task 165b)

#include <filesystem>
#include <iostream>

int main() {
    try {
        khy::Application app("Khymera Engine - World Algorithms", 1280, 720);
        app.setMood("clear_day"); // until a scene sets its own

        // gen.run("city", ...) and gen.start("city", ...) from the city scene.
        khy_crowd::registerCityGenerator(khy::gen::registry());

        app.addModule<khy::SettingsModule>("settings.json");     // graphics, audio, accessibility
        app.addModule<khy::InputModule>("worlds_demo_input.json"); // rebindable controls
        app.addModule<khy::DemoControlsModule>();                 // the controls every demo shares, and the bar that shows them
        app.addModule<khy::RigidBodyModule>();                    // Jolt: the character, voxel chunks, walls, breakables
        app.addModule<khy::ModelModule>();                        // the Synty pieces (models.* in Lua)
        app.addModule<khy::UiModule>();                           // the panel and menus
        app.addModule<khy::GameShellModule>("World Algorithms", "Every way Khymera builds worlds, one scene per algorithm: terrain, voxels, marching cubes, dual contouring, far land, WFC, kits, dungeons, cities, deformable zones");
        app.addModule<khy::AudioModule>().setUiVisible(false);
        std::error_code ec;
        const bool fromSource = !khy::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        app.addModule<khy::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        app.addModule<worlds::WorldsCityModule>();                // city.kit: the town's buildings in the Synty kit (TownDresser)
        app.addModule<starter::PlayerModule>().spawn = glm::vec3(0.0f, 4.0f, 10.0f); // each demo moves the player to its own start
        app.addModule<khy::DebugControlModule>().setUiVisible(false); // F1 developer tools
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
