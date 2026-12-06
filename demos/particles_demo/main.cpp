#include "khy/Application.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"

#include "ParticlesDemoModule.h"

#include <cstdlib>
#include <iostream>

// Every effect in khy::ParticleLibrary, one at a time or all at once.
int main() {
    try {
        khy::Application app("Khymera Engine - Particles Demo", 1280, 720);
        // Dusk: fire, sparks and magic glow against a darker sky, and the
        // sun is still low enough to light smoke and confetti from the side.
        app.setMood("dusk");
        app.addModule<khy::DayNightModule>("particles_demo"); // game.json "dayNight": clouds and a day/night cycle (G247)
        app.addModule<khy::InputModule>("particles_demo_input.json");
        // The controls every demo shares, and the bar at the bottom that shows them (khy/DemoControls.h).
        app.addModule<khy::DemoControlsModule>();
        app.addModule<khy::UiModule>();
        app.addModule<khy::AudioModule>().setUiVisible(false);
        auto& orbit = app.addModule<khy::OrbitCameraModule>(/*distance=*/7.0f, /*pitch=*/-0.3f, /*yaw=*/0.5f, glm::vec3(0.0f, 1.2f, 0.0f)); // WASD / left stick move it, right stick or right-drag turns it (khy::DemoControlsModule)
        // KHY_PARTICLES_CLOSE=1: start close to the stone (task 203: a flame's shape, core and edges for a look check).
        if (const char* close = std::getenv("KHY_PARTICLES_CLOSE"); close && close[0] == '1') orbit.setView(glm::vec3(0.0f, 0.62f, 0.0f), 1.5f, -0.12f, 0.5f);
        app.addModule<khy_particles::ParticlesDemoModule>();
        app.addModule<khy::DemoPanelModule>("Particles");
        app.addModule<khy::DebugControlModule>().setUiVisible(false);
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
