#include "khy/Application.h"
#include "khy/modules/AssetWarningModule.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"

#include "AnimDemoModule.h"
#include "RetargetProofModule.h"

#include <iostream>

// A proof the PC can film: clips from three packs on two bodies, retargeted by bone slots (task 46d-0), and beside it the
// animation tools: a 2D blend space, rest matching and CCD against FABRIK (ENG-G19, from the old animation demo).
int main() {
    try {
        khy::Application app("Khymera Engine - Retarget Proof", 1280, 720);
        app.addModule<khy::DayNightModule>("retarget_proof"); // game.json "dayNight": clouds and a day/night cycle (G247)
        app.setMood("clear_day"); // a real sky (G264, Kees 1 Dec: the plain gradient is boring)
        app.addModule<khy::InputModule>("retarget_proof_input.json");
        app.addModule<khy::DemoControlsModule>();
        app.addModule<khy::UiModule>();
        app.addModule<khy::GameShellModule>("Retarget Proof", "Clips from three packs on two bodies, and the animation tools"); // start menu (G998)
        app.addModule<khy::AssetWarningModule>(); // a red banner while an asset is missing (stand-in poses)
        app.addModule<khy::AudioModule>().setUiVisible(false);
        // Pitch -0.32, not -0.55: the steeper start showed only floor and a strip of sky 10 pixels high (G264).
        app.addModule<khy::OrbitCameraModule>(/*distance=*/11.0f, /*pitch=*/-0.32f, /*yaw=*/0.0f, glm::vec3(0.0f, 0.9f, 0.0f));
        app.addModule<khy::ModelModule>();
        app.addModule<khy_proof::RetargetProofModule>();
        // The animation tools beside the rows (G253: blend space, rest matching, FABRIK against CCD), 16 m to the right;
        // the panel's Animation tools button goes there and back.
        app.addModule<khy_anim::AnimDemoModule>(glm::vec3(16.0f, 0.0f, 0.0f), /*startActive=*/false)
            .setElsewhere(glm::vec3(0.0f, 0.9f, 0.0f), 11.0f, -0.32f, 0.0f);
        app.addModule<khy::DemoPanelModule>("Retarget proof", khy::DemoPanelModule::Side::Right);
        app.addModule<khy::DebugControlModule>().setUiVisible(false);
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
