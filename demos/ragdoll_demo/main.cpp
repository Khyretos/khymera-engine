// The ragdoll demo (README.md, task 219): one reference scene for every kind of fall and hit. The same
// body (the Universal Animation Library mannequin, a powered ragdoll with balance and muscle tone,
// khy/PoweredRagdoll.h) goes down a flight of stairs, is thrown by an explosion into a wall, runs
// into one, takes a light, a heavy and a knockdown hit and gets up, and slides down a slope. Keys 1-5
// pick the scene (6 is eight bodies at once), R plays it again, T slows time, F4 flies the camera
// like a drone. The scenes are Lua (scripts/ragdoll.lua); the numbers are tuning settings in the
// editor (tune.*) and the editor's Ragdolls view (View > Ragdolls).
#include "khy/Application.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/AudioModule.h"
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
        khy::Application app("Khymera Engine - Ragdoll Demo", 1280, 720);
        app.setMood("clear_day"); // plain daylight: nothing hides how the body lies

        app.addModule<khy::SettingsModule>("settings.json");
        app.addModule<khy::InputModule>("ragdoll_demo_input.json");
        app.addModule<khy::DemoControlsModule>(); // the shared controls and the bar that shows them
        app.addModule<khy::RigidBodyModule>();    // Jolt: the body's bones, the stairs, the walls
        app.addModule<khy::ModelModule>();        // the mannequin (models.*, anim.*, ragdoll.* in Lua)
        app.addModule<khy::UiModule>();
        app.addModule<khy::GameShellModule>("Ragdoll Demo", "Falls, blasts and hits on one body");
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
