// The destruction demo (README.md): walk up to walls of brick, concrete,
// wood and glass and throw a steel ball at them, or shoot them on the
// range with bullets that really fly. Built from the starter template:
// PlayerModule walks you round (first person), DestructionDemoModule
// holds the scenes and the tools, the yard is scripts/game.lua.
#include "kke/Application.h"
#include "kke/RuntimeFolder.h"
#include "kke/modules/AudioModule.h"
#include "kke/modules/DemoControlsModule.h"
#include "kke/modules/DemoPanelModule.h"
#include "kke/modules/GameShellModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/ModelModule.h"
#include "kke/modules/RigidBodyModule.h"
#include "kke/modules/ScriptModule.h"
#include "kke/modules/SettingsModule.h"
#include "kke/modules/StatsModule.h"
#include "kke/modules/AssetWarningModule.h"
#include "kke/modules/UiModule.h"
#include "kke/modules/ThumbnailModule.h"
#if KKE_ENABLE_FEMFX
#include "kke/modules/PhysicsBridgeModule.h"
#include "kke/modules/PhysicsModule.h"
#endif

#include "DestructionDemoModule.h"
#include "PlayerModule.h"

#include <filesystem>
#include <iostream>

int main() {
    try {
        kke::Application app("Destruction Demo", 1280, 720);
        // The sky, sun, fog and colour look (assets/moods/playful.yaml): a bright
        // cartoon day. Try "golden_hour", "night" or any mood in assets/moods
        // (docs/MOODS.md), or run with KKE_MOOD=night to try one without editing.
        app.setMood("clear_day"); // sky, sun, clouds and the meadow ambience (the destruction demo had a flat sky, task 218-14)

        app.addModule<kke::SettingsModule>("settings.json"); // graphics, audio, accessibility
        app.addModule<kke::InputModule>("destruction_demo_input.json");       // rebindable controls
        // The controls every demo shares, and the bar that shows them. The
        // player jumps (PlayerModule): a touch button for it, none for crouch (task 131b).
        app.addModule<kke::DemoControlsModule>().uses("jump");
        app.addModule<kke::RigidBodyModule>();                // Jolt physics
        app.addModule<kke::ModelModule>();                    // 3D models (models.* in Lua)
        app.addModule<kke::UiModule>();                       // HUD and menus (ui.* in Lua)
        app.addModule<kke::AssetWarningModule>();             // a red banner while an asset is missing (stand-in poses)
        app.addModule<kke::ThumbnailModule>();                // the tool wheel's pictures
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<kke::GameShellModule>("Destruction", "Break things the way they really break");
        app.addModule<kke::AudioModule>().setUiVisible(false);
#if KKE_ENABLE_FEMFX
        // Things that really break (breakable.* in Lua), with the
        // "everything" build preset.
        app.addModule<kke::PhysicsModule>(/*renderScale=*/1.0f, /*initialObjectCount=*/0).setDrawGround(false);
        app.addModule<kke::PhysicsBridgeModule>();
#endif
        // scripts/*.lua, hot-reloaded: from this game's source folder while
        // you develop, else the copy next to the executable.
        std::error_code ec;
        const bool fromSource = !kke::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        app.addModule<kke::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        app.addModule<starter::PlayerModule>();
        app.addModule<kke_destruct::DestructionDemoModule>();
        app.addModule<kke::DemoPanelModule>("Destruction");
        app.addModule<kke::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
