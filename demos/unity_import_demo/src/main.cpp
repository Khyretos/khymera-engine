#include "kke/Application.h"
#include "kke/modules/AudioModule.h"
#include "kke/modules/DebugControlModule.h"
#include "kke/modules/DemoPanelModule.h"
#include "kke/modules/DemoControlsModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/ModelModule.h"
#include "kke/modules/OrbitCameraModule.h"
#include "kke/modules/StatsModule.h"
#include "kke/modules/UiModule.h"

#include "UnityImportDemoModule.h"

#include <iostream>

// Kees's Unity Asset Store packs as the engine reads them: clips on their own
// skeleton and retargeted onto our mannequin, every model, the animal packs
// roaming a meadow, and the particle systems rebuilt for our particles.
int main() {
    try {
        kke::Application app("Kreative Kompas Engine - Unity Import Demo", 1280, 720);
        app.setMood("playful");
        app.addModule<kke::InputModule>("unity_import_demo_input.json");
        // The controls every demo shares, and the bar at the bottom that shows them (kke/DemoControls.h).
        app.addModule<kke::DemoControlsModule>();
        app.addModule<kke::UiModule>();
        app.addModule<kke::AudioModule>().setUiVisible(false);
        app.addModule<kke::OrbitCameraModule>(/*distance=*/6.0f, /*pitch=*/-0.2f, /*yaw=*/0.0f, glm::vec3(0.0f, 1.0f, 0.0f)); // WASD / left stick move it, right stick or right-drag turns it (kke::DemoControlsModule)
        app.addModule<kke::ModelModule>();
        app.addModule<kke_unity::UnityImportDemoModule>();
        app.addModule<kke::DemoPanelModule>("Unity import", kke::DemoPanelModule::Side::Right);
        app.addModule<kke::DebugControlModule>().setUiVisible(false);
        app.addModule<kke::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << std::endl;
        return 1;
    }
    return 0;
}
