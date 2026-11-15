#include "kke/Application.h"
#include "kke/modules/AudioModule.h"
#include "kke/modules/DebugControlModule.h"
#include "kke/modules/DemoPanelModule.h"
#include "kke/modules/DemoControlsModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/OrbitCameraModule.h"
#include "kke/modules/StatsModule.h"
#include "kke/modules/UiModule.h"

#include "ParticlesDemoModule.h"

#include <cstdlib>
#include <iostream>

// Every effect in kke::ParticleLibrary, one at a time or all at once.
int main() {
    try {
        kke::Application app("Kreative Kompas Engine - Particles Demo", 1280, 720);
        // Dusk: fire, sparks and magic glow against a darker sky, and the
        // sun is still low enough to light smoke and confetti from the side.
        app.setMood("dusk");
        app.addModule<kke::InputModule>("particles_demo_input.json");
        // The controls every demo shares, and the bar at the bottom that shows them (kke/DemoControls.h).
        app.addModule<kke::DemoControlsModule>();
        app.addModule<kke::UiModule>();
        app.addModule<kke::AudioModule>().setUiVisible(false);
        auto& orbit = app.addModule<kke::OrbitCameraModule>(/*distance=*/7.0f, /*pitch=*/-0.3f, /*yaw=*/0.5f, glm::vec3(0.0f, 1.2f, 0.0f)); // WASD / left stick move it, right stick or right-drag turns it (kke::DemoControlsModule)
        // KKE_PARTICLES_CLOSE=1: start close to the stone (task 203: a flame's shape, core and edges for a look check).
        if (const char* close = std::getenv("KKE_PARTICLES_CLOSE"); close && close[0] == '1') orbit.setView(glm::vec3(0.0f, 0.62f, 0.0f), 1.5f, -0.12f, 0.5f);
        app.addModule<kke_particles::ParticlesDemoModule>();
        app.addModule<kke::DemoPanelModule>("Particles");
        app.addModule<kke::DebugControlModule>().setUiVisible(false);
        app.addModule<kke::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
