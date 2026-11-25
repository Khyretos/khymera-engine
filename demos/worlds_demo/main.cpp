// The world algorithms showcase (README.md, task 165): one demo, one scene per world-building
// algorithm (heightfield land, the voxel field, marching cubes, dual contouring, far land, Wave
// Function Collapse tiled and from a sample, dual-grid kits, the dungeon generator, the building
// grammar and city, deformable zones), several small demos in each. Each scene is one Lua file
// (scripts/scene_NN_<name>.lua) written to be read: it is the docs example for its engine brick
// (docs/PROCEDURAL_WORLDS.md section 7 "165"). scripts/worlds.lua is the frame round them. The
// player is the starter game's; the city scene uses the crowd demo's town generator ("city"),
// compiled in from its pure-data sources, as ./kke gen does.
#include "kke/Application.h"
#include "kke/RuntimeFolder.h"
#include "kke/Gen.h"
#include "kke/modules/AudioModule.h"
#include "kke/modules/DebugControlModule.h"
#include "kke/modules/DemoControlsModule.h"
#include "kke/modules/GameShellModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/ModelModule.h"
#include "kke/modules/RigidBodyModule.h"
#include "kke/modules/ScriptModule.h"
#include "kke/modules/SettingsModule.h"
#include "kke/modules/StatsModule.h"
#include "kke/modules/UiModule.h"

#include "CityGen.h"      // demos/crowd_demo: the "city" generator (task 156)
#include "PlayerModule.h" // games/template: the starter game's player
#include "WorldsCity.h"   // city.kit: the city scene's buildings in the real kit pieces (task 165b)

#include <filesystem>
#include <iostream>

int main() {
    try {
        kke::Application app("Kreative Kompas Engine - World Algorithms", 1280, 720);
        app.setMood("clear_day"); // until a scene sets its own

        // gen.run("city", ...) and gen.start("city", ...) from the city scene.
        kke_crowd::registerCityGenerator(kke::gen::registry());

        app.addModule<kke::SettingsModule>("settings.json");     // graphics, audio, accessibility
        app.addModule<kke::InputModule>("worlds_demo_input.json"); // rebindable controls
        app.addModule<kke::DemoControlsModule>();                 // the controls every demo shares, and the bar that shows them
        app.addModule<kke::RigidBodyModule>();                    // Jolt: the character, voxel chunks, walls, breakables
        app.addModule<kke::ModelModule>();                        // the Synty pieces (models.* in Lua)
        app.addModule<kke::UiModule>();                           // the panel and menus
        app.addModule<kke::GameShellModule>("World Algorithms", "Every way KKE builds worlds, one scene per algorithm: terrain, voxels, marching cubes, dual contouring, far land, WFC, kits, dungeons, cities, deformable zones");
        app.addModule<kke::AudioModule>().setUiVisible(false);
        std::error_code ec;
        const bool fromSource = !kke::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        app.addModule<kke::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        app.addModule<worlds::WorldsCityModule>();                // city.kit: the town's buildings in the Synty kit (TownDresser)
        app.addModule<starter::PlayerModule>().spawn = glm::vec3(0.0f, 4.0f, 10.0f); // each demo moves the player to its own start
        app.addModule<kke::DebugControlModule>().setUiVisible(false); // F1 developer tools
        app.addModule<kke::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
