// Kreative Destruction (task 224): an incremental demolition game. You tear
// houses down, carry the pieces to the skip and get paid; the money buys
// better tools and the levels make you stronger (docs/SPEC.md). Made from the
// starter template: the engine's modules do the heavy lifting, PlayerModule
// walks you round, and the job site and rules live in Lua (scripts/), which
// reloads while the game runs.
#include "kke/Application.h"
#include "kke/RuntimeFolder.h"
#include "kke/modules/AudioModule.h"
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

#include "CarryModule.h"
#include "PlayerModule.h"

#include <filesystem>
#include <iostream>

int main() {
    try {
        kke::Application app("Kreative Destruction", 1280, 720);
        // The sky, sun, fog and colour look (assets/moods/playful.yaml): a bright
        // cartoon day. Try "golden_hour", "night" or any mood in assets/moods
        // (docs/MOODS.md), or run with KKE_MOOD=night to try one without editing.
        app.setMood("clear_day"); // a bright working day (docs/DECISIONS.md D-12)

        app.addModule<kke::SettingsModule>("settings.json"); // graphics, audio, accessibility
        app.addModule<kke::InputModule>("kreative_destruction_input.json");       // rebindable controls
        app.addModule<kke::RigidBodyModule>();                // Jolt physics
        app.addModule<kke::ModelModule>();                    // 3D models (models.* in Lua)
        app.addModule<kke::UiModule>();                       // HUD and menus (ui.* in Lua)
        app.addModule<kke::AssetWarningModule>();             // a red banner while an asset is missing (stand-in poses)
        app.addModule<kke::ThumbnailModule>();                // tool bar pictures (models.icon)
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        auto& shell = app.addModule<kke::GameShellModule>("Kreative Destruction", "Don't forget your helmet");
        // G156 (Kees 2026-11-28): the MVP's levels from the main menu's Play. The scripts start the level:
        // hook "PlayMode" (mode id), town.lua for "town"; the tutorial is where the game starts anyway.
        shell.addMode({ "tutorial", "Tutorial: the hut", "Your first job: knock the wooden hut down, carry the pieces to the skip, get paid" });
        shell.addMode({ "town", "The town", "Huts and brick houses on steel posts: buy bigger tools and take it all down" });
        // M10: progress is saved (scripts/save.lua); this starts over.
        shell.addMode({ "new", "New game", "Start over: your money, tools, stats and skills go back to the start" });
        shell.onPlay = [&app](const std::string& mode) {
            if (auto* scripts = app.getModule<kke::ScriptModule>(); scripts && scripts->hasVm()) scripts->vm().callHook("PlayMode", mode);
        };
        app.addModule<kke::AudioModule>().setUiVisible(false);
        // No FEMFX PhysicsModule here: with it, breakable.* is FEMFX's, which has no breakable.structure
        // (the hut). Jolt's rigid pieces are what this game breaks.
        // scripts/*.lua, hot-reloaded: from this game's source folder while
        // you develop, else the copy next to the executable.
        std::error_code ec;
        const bool fromSource = !kke::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        app.addModule<kke::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        app.addModule<starter::PlayerModule>();
        app.addModule<starter::CarryModule>(); // carry.* in Lua: pieces to the skip
        app.addModule<kke::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
