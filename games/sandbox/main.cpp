#include "khy/Application.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/SoundVisualizerModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/DebugDrawModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/ThumbnailModule.h"
#include "khy/modules/UiModule.h"
#if KHY_ENABLE_JOLT
#include "khy/modules/RigidBodyModule.h"
#endif

#include "SandboxModule.h"
#if KHY_ENABLE_FEMFX
#include "khy/modules/PhysicsBridgeModule.h"
#include "khy/modules/PhysicsModule.h"
#endif

#include <filesystem>
#include <iostream>
#include <vector>

// The sandbox: finds your asset packs, lets you build with them and break
// what you built. See SandboxModule.h and docs/HISTORY.md "Sandbox".
//
//   sandbox                             the sandbox's own level
//   sandbox games/my_game [level]       edit games/my_game/scenes/<level>.scene.json
//                                       with the game's models/ (docs/SCENES.md)
int main(int argc, char** argv) {
    try {
        // Before Application: it may switch to the executable's folder
        // (enterRuntimeDirectory), and a relative game path means the
        // folder it was typed in.
        std::string game;
        if (argc > 1) {
            std::error_code ec;
            const std::filesystem::path abs = std::filesystem::absolute(argv[1], ec);
            game = ec ? std::string(argv[1]) : abs.lexically_normal().string();
        }
        khy::Application app("Khymera Engine - Sandbox", 1280, 720);
        // A bright day to build in (assets/moods/clear_day.yaml).
        app.setMood("clear_day");
        app.addModule<khy::DayNightModule>("sandbox"); // game.json "dayNight": clouds and a day/night cycle (G247)
        app.window().setQuitOnEscape(false); // Esc puts the tool down, then opens the pause menu
        app.camera().farPlane = 300.0f;

        // Walk mode's controls (rebindable, controllers included) and the
        // pause menu's.
        app.addModule<khy::InputModule>("sandbox_input.json");
        auto& camera = app.addModule<khy::OrbitCameraModule>(/*distance=*/14.0f, /*pitch=*/-0.6f, /*yaw=*/2.6f, glm::vec3(0.0f));
        camera.setControls(khy::OrbitCameraModule::Controls::Editor);
        camera.setDistanceLimits(1.0f, 120.0f);
        std::vector<khy::Module*> panels{ &camera };
        app.addModule<khy::ModelModule>();
        app.addModule<khy::ThumbnailModule>(); // pictures in the Assets panel
        // Before SandboxModule: its update() clears last frame's lines,
        // then the sandbox adds this frame's.
        app.addModule<khy::DebugDrawModule>();
#if KHY_ENABLE_JOLT
        // Jolt: ragdolls in every build (the bat in Play mode), landing on
        // a floor and on the placed pieces (SandboxModule gives it those).
        panels.push_back(&app.addModule<khy::RigidBodyModule>());
#endif
        panels.push_back(&app.addModule<khy::AudioModule>()); // bonks, ragdoll thuds, impacts and breaks
        panels.push_back(&app.addModule<khy::SoundVisualizerModule>());
#if KHY_ENABLE_FEMFX
        // Real units, nothing spawned at start; it draws the ground slab.
        auto& physics = app.addModule<khy::PhysicsModule>(/*renderScale=*/1.0f, /*initialObjectCount=*/0);
        physics.setDrawGround(false); // the sandbox draws a grid; placed floor tiles are the visible ground
        panels.push_back(&physics);
        // FEMFX <-> Jolt: breaking props land on ragdolls, rolling props
        // and the walker, and push them (docs/PHYSICS_BRIDGE.md).
        panels.push_back(&app.addModule<khy::PhysicsBridgeModule>());
#endif
        // RmlUi: the node graph editor (Look, in Play mode).
        app.addModule<khy::UiModule>();
        // The menus every game shares (docs/GAME_SHELL.md): a title with
        // the two ways to play, pause, settings and controls. Before the
        // sandbox, so Esc reaches the menu before the sandbox puts the
        // tool down (SandboxModule::escWouldCancel).
        app.addModule<khy::GameShellModule>("Sandbox", "Drag things in, then bonk, shoot, burn and melt them");
        auto& sandbox = app.addModule<khy_sandbox::SandboxModule>();
        if (!game.empty()) sandbox.setGame(game, argc > 2 ? argv[2] : "");
        panels.push_back(&app.addModule<khy::DebugControlModule>());
        panels.push_back(&app.addModule<khy::StatsModule>());
        sandbox.setEnginePanels(panels);
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
