// The destruction demo (README.md): walk up to walls of brick, concrete,
// wood and glass and throw a steel ball at them, or shoot them on the
// range with bullets that really fly. Built from the starter template:
// PlayerModule walks you round (first person), DestructionDemoModule
// holds the scenes and the tools, the yard is scripts/game.lua.
#include "khy/Application.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/AssetWarningModule.h"
#include "khy/modules/UiModule.h"
#include "khy/modules/ThumbnailModule.h"
#if KHY_ENABLE_FEMFX
#include "khy/modules/PhysicsBridgeModule.h"
#include "khy/modules/PhysicsModule.h"
#endif

#include "DestructionDemoModule.h"
#include "PlayerModule.h"

#include <filesystem>
#include <iostream>

int main() {
    try {
        khy::Application app("Khymera Engine - Destruction Demo", 1280, 720);
        // The sky, sun, fog and colour look (assets/moods/playful.yaml): a bright
        // cartoon day. Try "golden_hour", "night" or any mood in assets/moods
        // (docs/MOODS.md), or run with KHY_MOOD=night to try one without editing.
        app.setMood("clear_day"); // sky, sun, clouds and the meadow ambience (the destruction demo had a flat sky, task 218-14)

        app.addModule<khy::SettingsModule>("settings.json"); // graphics, audio, accessibility
        app.addModule<khy::InputModule>("destruction_demo_input.json");       // rebindable controls
        // The controls every demo shares, and the bar that shows them. The
        // player jumps (PlayerModule): a touch button for it, none for crouch (task 131b).
        app.addModule<khy::DemoControlsModule>().uses("jump");
        app.addModule<khy::RigidBodyModule>();                // Jolt physics
        app.addModule<khy::ModelModule>();                    // 3D models (models.* in Lua)
        app.addModule<khy::UiModule>();                       // HUD and menus (ui.* in Lua)
        app.addModule<khy::AssetWarningModule>();             // a red banner while an asset is missing (stand-in poses)
        app.addModule<khy::ThumbnailModule>();                // the tool wheel's pictures
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<khy::GameShellModule>("Destruction", "Break things the way they really break");
        app.addModule<khy::AudioModule>().setUiVisible(false);
#if KHY_ENABLE_FEMFX
        // Things that really break (breakable.* in Lua), with the
        // "everything" build preset.
        app.addModule<khy::PhysicsModule>(/*renderScale=*/1.0f, /*initialObjectCount=*/0).setDrawGround(false);
        app.addModule<khy::PhysicsBridgeModule>();
#endif
        // scripts/*.lua, hot-reloaded: from this game's source folder while
        // you develop, else the copy next to the executable.
        std::error_code ec;
        const bool fromSource = !khy::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        app.addModule<khy::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        app.addModule<starter::PlayerModule>();
        app.addModule<khy_destruct::DestructionDemoModule>();
        app.addModule<khy::DemoPanelModule>("Destruction");
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
