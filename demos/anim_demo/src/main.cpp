#include "khy/Application.h"
#include "khy/modules/AssetWarningModule.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"

#include "AnimDemoModule.h"

#include <iostream>

// The animation tools side by side: a 2D blend space, rest matching and
// CCD against FABRIK (ENG-G19).
int main() {
    try {
        khy::Application app("Khymera Engine - Animation Demo", 1280, 720);
        app.setMood("playful");
        app.addModule<khy::InputModule>("anim_demo_input.json");
        // The controls every demo shares, and the bar at the bottom that shows them (khy/DemoControls.h).
        app.addModule<khy::DemoControlsModule>();
        app.addModule<khy::UiModule>();
        app.addModule<khy::AssetWarningModule>(); // a red banner while an asset is missing (stand-in poses)
        app.addModule<khy::AudioModule>().setUiVisible(false);
        app.addModule<khy::OrbitCameraModule>(/*distance=*/7.5f, /*pitch=*/-0.3f, /*yaw=*/0.6f, glm::vec3(0.0f, 1.0f, 0.0f)); // WASD / left stick move it, right stick or right-drag turns it (khy::DemoControlsModule)
        app.addModule<khy::ModelModule>();
        app.addModule<khy_anim::AnimDemoModule>();
        app.addModule<khy::DemoPanelModule>("Animation", khy::DemoPanelModule::Side::Right);
        app.addModule<khy::DebugControlModule>().setUiVisible(false);
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
