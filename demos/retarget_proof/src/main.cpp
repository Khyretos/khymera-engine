#include "kke/Application.h"
#include "kke/modules/AudioModule.h"
#include "kke/modules/DebugControlModule.h"
#include "kke/modules/DemoControlsModule.h"
#include "kke/modules/DemoPanelModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/ModelModule.h"
#include "kke/modules/OrbitCameraModule.h"
#include "kke/modules/StatsModule.h"
#include "kke/modules/UiModule.h"

#include "RetargetProofModule.h"

#include <iostream>

// A proof the PC can film: clips from three packs on two bodies, retargeted by bone slots (task 46d-0).
int main() {
    try {
        kke::Application app("Kreative Kompas Engine - Retarget Proof", 1280, 720);
        app.setMood("playful");
        app.addModule<kke::InputModule>("retarget_proof_input.json");
        app.addModule<kke::DemoControlsModule>();
        app.addModule<kke::UiModule>();
        app.addModule<kke::AudioModule>().setUiVisible(false);
        app.addModule<kke::OrbitCameraModule>(/*distance=*/11.0f, /*pitch=*/-0.55f, /*yaw=*/0.0f, glm::vec3(0.0f, 0.9f, 0.0f));
        app.addModule<kke::ModelModule>();
        app.addModule<kke_proof::RetargetProofModule>();
        app.addModule<kke::DemoPanelModule>("Retarget proof", kke::DemoPanelModule::Side::Right);
        app.addModule<kke::DebugControlModule>().setUiVisible(false);
        app.addModule<kke::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
