// The voxel demo (README.md, task 164): voxel worlds (kke/VoxelField.h,
// kke/Isosurface.h, docs/VOXELS.md) you dig and build in, beside the
// heightfield terrain: a hill with caves and ledges in a round hole cut in
// the terrain, a cut-stone ruin meshed sharp (dual contouring), a block plot
// (greedy meshing) and the same small hill at 0.5 m and 0.25 m cells with
// what each costs. Every world is made at the start on worker threads; after
// that only digs and builds change it, and only where it is marked
// deformable. The worlds, the tools and the tour are Lua
// (scripts/voxels.lua); the player is the starter game's.
#include "kke/Application.h"
#include "kke/RuntimeFolder.h"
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

#include "PlayerModule.h" // games/template: the starter game's player

#include <filesystem>
#include <iostream>

int main() {
    try {
        kke::Application app("Kreative Kompas Engine - Voxels", 1280, 720);
        app.setMood("clear_day"); // until the script sets the scene's own

        app.addModule<kke::SettingsModule>("settings.json");    // graphics, audio, accessibility
        app.addModule<kke::InputModule>("voxel_demo_input.json"); // rebindable controls
        app.addModule<kke::DemoControlsModule>();                // the controls every demo shares, and the bar that shows them
        app.addModule<kke::RigidBodyModule>();                   // Jolt: the character, every voxel chunk's mesh, the crumbs
        app.addModule<kke::ModelModule>();                       // the Synty pieces (models.* in Lua)
        app.addModule<kke::UiModule>();                          // HUD and menus
        app.addModule<kke::GameShellModule>("Voxels", "Dig and build in voxel worlds: caves, cut stone, blocks, and two cell sizes side by side");
        app.addModule<kke::AudioModule>().setUiVisible(false);
        std::error_code ec;
        const bool fromSource = !kke::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        app.addModule<kke::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        app.addModule<starter::PlayerModule>().spawn = glm::vec3(0.0f, 8.0f, 34.0f); // voxels.lua moves him to the first place
        app.addModule<kke::DebugControlModule>().setUiVisible(false); // F1 developer tools
        app.addModule<kke::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
