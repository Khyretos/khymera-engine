#include "khy/Application.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/UiModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/StatsModule.h"

#include "MeltDemoModule.h"

#include <iostream>

// Lava poured onto a meltable block: khy::ParticleFluid + khy::MeltVolume.
int main() {
    try {
        khy::Application app("Khymera Engine - Melt Demo", 1280, 720);
        // Blue hour: the hot, glowing melt reads best against a darker sky (assets/moods/dusk.yaml).
        app.setMood("dusk");
        // Controls are actions (keyboard or controller, rebindable); the
        // settings panel is RmlUi (khy::DemoPanelModule).
        app.addModule<khy::InputModule>("melt_demo_input.json");
        // The controls every demo shares, and the bar at the bottom that shows them (khy/DemoControls.h).
        app.addModule<khy::DemoControlsModule>();
        app.addModule<khy::UiModule>();
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<khy::GameShellModule>("Melt", "Heat things until they flow");
        // Plays the mood's ambience loop (the mood names it; BUG-079).
        app.addModule<khy::AudioModule>().setUiVisible(false);
        app.addModule<khy::OrbitCameraModule>(/*distance=*/2.8f, /*pitch=*/-0.35f, /*yaw=*/0.6f, glm::vec3(0.0f, 0.45f, 0.0f)); // WASD / left stick move it, right stick or right-drag turns it (khy::DemoControlsModule)
        app.addModule<khy_melt::MeltDemoModule>();
        app.addModule<khy::DemoPanelModule>("Melt");
        app.addModule<khy::DebugControlModule>().setUiVisible(false);
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
