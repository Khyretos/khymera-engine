// The ropes and chains demo (README.md, task 153): five scenes of things held by links. Chains hang from
// a beam and swing when a ball goes through them, a wrecking ball on a linked chain knocks a stack of
// crates over (the chain of task 144d), planks tied end to end make a rope bridge that sags under
// falling crates, a seat swings on two chains, and crates hang and tug on slack ropes. Every link is
// a body and every tie a joint (Lua physics.joint), so links collide with each other and the world.
// Keys 1-5 pick the scene, R plays it again, T slows time, F4 flies the camera like a drone. The
// scenes are Lua (scripts/ropes.lua); the numbers are tuning settings in the editor (tune.*).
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

#include <filesystem>
#include <iostream>

int main() {
    try {
        khy::Application app("Khymera Engine - Ropes and Chains", 1280, 720);
        app.addModule<khy::DayNightModule>("ropes_demo"); // game.json "dayNight": clouds and a day/night cycle (G247)
        app.setMood("clear_day"); // plain daylight: every link readable

        app.addModule<khy::SettingsModule>("settings.json");
        app.addModule<khy::InputModule>("ropes_demo_input.json");
        app.addModule<khy::DemoControlsModule>(); // the shared controls and the bar that shows them
        app.addModule<khy::RigidBodyModule>();    // Jolt: the links, the planks, the crates
        app.addModule<khy::ModelModule>();        // models.* in Lua (none needed: the links are plain shapes)
        app.addModule<khy::UiModule>();
        app.addModule<khy::GameShellModule>("Ropes and Chains", "Chains, a wrecking ball, a rope bridge, a swing and tied crates");
        app.addModule<khy::AudioModule>().setUiVisible(false);
        const bool fromSource = khy::sourceFolderUsable(GAME_SCRIPTS_SOURCE); // a download or an exported game runs its own copy, never the source tree's
        app.addModule<khy::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        app.addModule<khy::DebugControlModule>().setUiVisible(false); // F1 developer tools
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
