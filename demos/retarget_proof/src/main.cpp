#include "khy/Application.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"

#include "RetargetProofModule.h"

#include <iostream>

// A proof the PC can film: clips from three packs on two bodies, retargeted by bone slots (task 46d-0).
int main() {
    try {
        khy::Application app("Khymera Engine - Retarget Proof", 1280, 720);
        app.setMood("clear_day"); // a real sky (G264, Kees 1 Dec: the plain gradient is boring)
        app.addModule<khy::InputModule>("retarget_proof_input.json");
        app.addModule<khy::DemoControlsModule>();
        app.addModule<khy::UiModule>();
        app.addModule<khy::AudioModule>().setUiVisible(false);
        app.addModule<khy::OrbitCameraModule>(/*distance=*/11.0f, /*pitch=*/-0.55f, /*yaw=*/0.0f, glm::vec3(0.0f, 0.9f, 0.0f));
        app.addModule<khy::ModelModule>();
        app.addModule<khy_proof::RetargetProofModule>();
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
