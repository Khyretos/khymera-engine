// The starter game: copy this folder with tools/new_game to begin your own
// (docs/tutorials/getting-started.md). A game is a list of modules; the
// engine's modules do the heavy lifting, PlayerModule is yours, and the
// level and rules live in Lua (scripts/game.lua), which reloads while the
// game runs.
#include "kke/Application.h"
#include "kke/RuntimeFolder.h"
#include "kke/modules/AudioModule.h"
#include "kke/modules/GameShellModule.h"
#include "kke/DevTools.h"
#include "kke/modules/InGameCodeModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/ModelModule.h"
#include "kke/modules/RigidBodyModule.h"
#include "kke/modules/ScriptModule.h"
#include "kke/modules/SettingsModule.h"
#include "kke/modules/StatsModule.h"
#include "kke/modules/AssetWarningModule.h"
#include "kke/modules/UiModule.h"
#include "kke/modules/VirtualInputModule.h"

#include "PlayerModule.h"
#include "kke/GameManifest.h"

#include <algorithm>
#include <filesystem>
#include <iostream>

int main() {
    try {
        kke::Application app("Starter Game", 1280, 720);
        // The sky, sun, fog and colour look (assets/moods/playful.yaml): a bright
        // cartoon day. Try "golden_hour", "night" or any mood in assets/moods
        // (docs/MOODS.md), or run with KKE_MOOD=night to try one without editing.
        app.setMood("playful");

        app.addModule<kke::SettingsModule>("settings.json"); // graphics, audio, accessibility
        app.addModule<kke::InputModule>("input.json");       // rebindable controls
        // Jolt physics, except in a 2D project (game.json tag "2d", the 2D kits): its bodies are twod.body, and a
        // "Rigid bodies (Jolt)" panel with nothing in it only puzzled someone making a 2D game.
        const kke::GameManifest project = kke::currentProjectManifest({});
        const bool twoD = std::find(project.tags.begin(), project.tags.end(), "2d") != project.tags.end();
        if (!twoD) app.addModule<kke::RigidBodyModule>();
        app.addModule<kke::ModelModule>();                    // 3D models (models.* in Lua)
        app.addModule<kke::UiModule>();                       // HUD and menus (ui.* in Lua)
        app.addModule<kke::AssetWarningModule>();             // a red banner while an asset is missing (stand-in poses)
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<kke::GameShellModule>("Starter Game", "Your game starts here");
        app.addModule<kke::AudioModule>().setUiVisible(false);
        // Things that break (breakable.* in Lua) are Jolt's rigid pieces: boxes, structures that
        // carry their weight (docs/BREAKABLES.md). No FEMFX PhysicsModule here: with it,
        // breakable.* becomes FEMFX's, which has no breakable.structure (task 224, batch 25).
        // scripts/*.lua, hot-reloaded: from this game's source folder while
        // you develop, else the copy next to the executable.
        std::error_code ec;
        const bool fromSource = !kke::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        auto& scripts = app.addModule<kke::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        // The on-screen keyboard and the in-game code editor (docs/VIRTUAL_INPUT.md, docs/IN_GAME_CODE.md).
        // Both start closed; Lua opens them (vkeyboard.show(), codeedit.show()). Developer switches
        // for tests and pictures: KKE_VKEYBOARD=1 opens the keyboard, KKE_CODE_EDIT=game.lua the editor.
        auto& keyboard = app.addModule<kke::VirtualInputModule>();
        keyboard.useGameSettings(scripts.gameFolder()); // game.json "virtualInput": the same one line in every game
        auto& code = app.addModule<kke::InGameCodeModule>();
        if (kke::dev::env("KKE_VKEYBOARD")) keyboard.showKeyboard(true);
        if (const char* file = kke::dev::env("KKE_CODE_EDIT")) {
            code.show(true);
            code.open(file);
        }
        if (!twoD) app.addModule<starter::PlayerModule>(); // the 3D character: it walks on Jolt
        app.addModule<kke::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
