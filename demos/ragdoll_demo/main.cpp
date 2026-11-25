// The ragdoll demo (README.md, task 219): one reference scene for every kind of fall and hit. The same
// body (the Universal Animation Library mannequin, a powered ragdoll with balance and muscle tone,
// kke/PoweredRagdoll.h) goes down a flight of stairs, is thrown by an explosion into a wall, runs
// into one, takes a light, a heavy and a knockdown hit and gets up, and slides down a slope. Keys 1-5
// pick the scene (6 is eight bodies at once), R plays it again, T slows time, F4 flies the camera
// like a drone. The scenes are Lua (scripts/ragdoll.lua); the numbers are tuning settings in the
// editor (tune.*) and the editor's Ragdolls view (View > Ragdolls).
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

#include <filesystem>
#include <iostream>

int main() {
    try {
        kke::Application app("Kreative Kompas Engine - Ragdoll Demo", 1280, 720);
        app.setMood("clear_day"); // plain daylight: nothing hides how the body lies

        app.addModule<kke::SettingsModule>("settings.json");
        app.addModule<kke::InputModule>("ragdoll_demo_input.json");
        app.addModule<kke::DemoControlsModule>(); // the shared controls and the bar that shows them
        app.addModule<kke::RigidBodyModule>();    // Jolt: the body's bones, the stairs, the walls
        app.addModule<kke::ModelModule>();        // the mannequin (models.*, anim.*, ragdoll.* in Lua)
        app.addModule<kke::UiModule>();
        app.addModule<kke::GameShellModule>("Ragdoll Demo", "Falls, blasts and hits on one body");
        app.addModule<kke::AudioModule>().setUiVisible(false);
        std::error_code ec;
        const bool fromSource = !kke::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec);
        app.addModule<kke::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        app.addModule<kke::DebugControlModule>().setUiVisible(false); // F1 developer tools
        app.addModule<kke::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
