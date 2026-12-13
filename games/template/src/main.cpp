// The starter game: copy this folder with tools/new_game to begin your own
// (docs/tutorials/getting-started.md). A game is a list of modules; the
// engine's modules do the heavy lifting, PlayerModule is yours, and the
// level and rules live in Lua (scripts/game.lua), which reloads while the
// game runs.
#include "khy/Application.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/DevTools.h"
#include "khy/modules/InGameCodeModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/InputScreenModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/AssetWarningModule.h"
#include "khy/modules/UiModule.h"
#include "khy/modules/VirtualInputModule.h"

#include "PlayerModule.h"
#include "khy/GameManifest.h"
#include "khy/Log.h"

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <string>

int main() {
    try {
        khy::Application app("Starter Game", 1280, 720);
        // The sky, sun, fog and colour look (assets/moods/playful.yaml): a bright
        // cartoon day. Try "golden_hour", "night" or any mood in assets/moods
        // (docs/MOODS.md), or run with KHY_MOOD=night to try one without editing.
        app.setMood("playful");

        app.addModule<khy::SettingsModule>("settings.json"); // graphics, audio, accessibility
        app.addModule<khy::InputModule>("input.json");       // rebindable controls
        // Jolt physics, except in a 2D project (game.json tag "2d", the 2D kits): its bodies are twod.body, and a
        // "Rigid bodies (Jolt)" panel with nothing in it only puzzled someone making a 2D game.
        // The project: KHY_PROJECT_DIR (the launcher), else the game folder of a KHY_SCRIPTS_DIR run (G269: a 2D Lua game's
        // proof run, KHY_SCRIPTS_DIR=games/scribble_dungeon/scripts, read no game.json, so it got Jolt and the unused 3D
        // player, whose start spot over nothing stopped every test run on the spawn guard). ScriptModule takes the same
        // folder (KHY_SCRIPTS_DIR, its gameFolder() one up).
        std::string scriptsRun;
        if (const char* d = khy::dev::env("KHY_SCRIPTS_DIR"); d && *d) {
            std::filesystem::path dir(d);
            if (!dir.has_filename()) dir = dir.parent_path(); // "games/x/scripts/"
            std::error_code err;
            if (std::filesystem::is_regular_file(dir.parent_path() / "game.json", err)) scriptsRun = dir.parent_path().string();
        }
        const khy::GameManifest project = khy::currentProjectManifest(scriptsRun);
        const bool twoD = std::find(project.tags.begin(), project.tags.end(), "2d") != project.tags.end();
        if (!twoD) app.addModule<khy::RigidBodyModule>();
        // Clouds and a day/night cycle when the game.json has a "dayNight" block (G247; nothing without one). Not in 2D.
        // The block is the running project's (KHY_PROJECT_DIR), not this host's own folder.
        khy::DayNightModule::Options dayNight;
        std::string dayNightWhy;
        if (!twoD && !project.dayNightJson.empty()) {
            if (khy::DayNightModule::parseOptions(project.dayNightJson, dayNight, &dayNightWhy)) app.addModule<khy::DayNightModule>(dayNight);
            else khy::log::get("DayNight")->warn("game.json: {}", dayNightWhy);
        }
        app.addModule<khy::ModelModule>();                    // 3D models (models.* in Lua)
        app.addModule<khy::UiModule>();                       // HUD and menus (ui.* in Lua)
        app.addModule<khy::AssetWarningModule>();             // a red banner while an asset is missing (stand-in poses)
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<khy::GameShellModule>("Starter Game", "Your game starts here");
        // The advanced controls screen: every device live, any number of bindings per action, triggers, chords (the pause
        // menu's Controls > Advanced).
        app.addModule<khy::InputScreenModule>();
        app.addModule<khy::AudioModule>().setUiVisible(false);
        // Things that break (breakable.* in Lua) are Jolt's rigid pieces: boxes, structures that
        // carry their weight (docs/BREAKABLES.md). No FEMFX PhysicsModule here: with it,
        // breakable.* becomes FEMFX's, which has no breakable.structure (task 224, batch 25).
        // scripts/*.lua, hot-reloaded: from this game's source folder while
        // you develop, else the copy next to the executable.
        std::error_code ec;
        const bool fromSource = !khy::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        auto& scripts = app.addModule<khy::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        // The on-screen keyboard and the in-game code editor (docs/VIRTUAL_INPUT.md, docs/IN_GAME_CODE.md).
        // Both start closed; Lua opens them (vkeyboard.show(), codeedit.show()). Developer switches
        // for tests and pictures: KHY_VKEYBOARD=1 opens the keyboard, KHY_CODE_EDIT=game.lua the editor.
        auto& keyboard = app.addModule<khy::VirtualInputModule>();
        keyboard.useGameSettings(scripts.gameFolder()); // game.json "virtualInput": the same one line in every game
        auto& code = app.addModule<khy::InGameCodeModule>();
        if (khy::dev::env("KHY_VKEYBOARD")) keyboard.showKeyboard(true);
        if (const char* file = khy::dev::env("KHY_CODE_EDIT")) {
            code.show(true);
            code.open(file);
        }
        if (!twoD) app.addModule<starter::PlayerModule>(); // the 3D character: it walks on Jolt
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
