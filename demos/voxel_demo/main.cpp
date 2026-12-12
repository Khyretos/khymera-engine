// The voxel demo (README.md, task 164): voxel worlds (khy/VoxelField.h,
// khy/Isosurface.h, docs/VOXELS.md) you dig and build in, beside the
// heightfield terrain: a hill with caves and ledges in a round hole cut in
// the terrain, a cut-stone ruin meshed sharp (dual contouring), a block plot
// (greedy meshing) and the same small hill at 0.5 m and 0.25 m cells with
// what each costs. Every world is made at the start on worker threads; after
// that only digs and builds change it, and only where it is marked
// deformable. The worlds, the tools and the tour are Lua
// (scripts/voxels.lua); the player is the starter game's.
#include "khy/Application.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DayNightModule.h"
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
        khy::Application app("Khymera Engine - Voxels", 1280, 720);
        app.addModule<khy::DayNightModule>("voxel_demo"); // game.json "dayNight": clouds and a day/night cycle (G247)
        app.setMood("clear_day"); // until the script sets the scene's own

        app.addModule<khy::SettingsModule>("settings.json");    // graphics, audio, accessibility
        app.addModule<khy::InputModule>("voxel_demo_input.json"); // rebindable controls
        app.addModule<khy::DemoControlsModule>();                // the controls every demo shares, and the bar that shows them
        app.addModule<khy::RigidBodyModule>();                   // Jolt: the character, every voxel chunk's mesh, the crumbs
        app.addModule<khy::ModelModule>();                       // the Synty pieces (models.* in Lua)
        app.addModule<khy::UiModule>();                          // HUD and menus
        app.addModule<khy::GameShellModule>("Voxels", "Dig and build in voxel worlds: caves, cut stone, blocks, and two cell sizes side by side");
        app.addModule<khy::AudioModule>().setUiVisible(false);
        std::error_code ec;
        const bool fromSource = !khy::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        app.addModule<khy::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        app.addModule<starter::PlayerModule>().spawn = glm::vec3(0.0f, 8.0f, 34.0f); // voxels.lua moves him to the first place
        app.addModule<khy::DebugControlModule>().setUiVisible(false); // F1 developer tools
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
