#include "khy/Application.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/SoundVisualizerModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"

#include "AudioDemoModule.h"

#include <iostream>

// Every case the audio engine handles, one station each: rooms, walls,
// doors, falling crates, footsteps, binaural, pings. See
// AudioDemoModule.h and docs/AUDIO.md "Audio demo".
int main() {
    try {
        khy::Application app("Khymera Engine - Audio Demo", 1280, 720);
        // A clear day in an open field, so the sounds are the story (assets/moods/clear_day.yaml).
        app.setMood("clear_day");
        app.addModule<khy::DayNightModule>("audio_demo"); // game.json "dayNight": clouds and a day/night cycle (G247)
        app.camera().farPlane = 200.0f;
        // Controls are actions (keyboard or controller, rebindable); the
        // demo's panel is RmlUi (khy::DemoPanelModule, on the right).
        app.addModule<khy::InputModule>("audio_demo_input.json");
        // The controls every demo shares, and the bar at the bottom that shows them (khy/DemoControls.h).
        app.addModule<khy::DemoControlsModule>();
        app.addModule<khy::UiModule>();
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<khy::GameShellModule>("Audio Demo", "Sound stations: rooms, echoes, pings and music");
        app.addModule<khy::OrbitCameraModule>(/*distance=*/9.0f, /*pitch=*/-0.55f, /*yaw=*/0.4f, glm::vec3(0.0f, 1.6f, 0.0f)); // WASD / left stick move it, right stick or right-drag turns it (khy::DemoControlsModule)
        app.addModule<khy::RigidBodyModule>();
        app.addModule<khy::ModelModule>();
        app.addModule<khy::AudioModule>();
        app.addModule<khy::SoundVisualizerModule>().settings.enabled = true;
        app.addModule<khy_audio_demo::AudioDemoModule>();
        app.addModule<khy::DemoPanelModule>("Audio demo", khy::DemoPanelModule::Side::Right).setWidth(370.0f);
        app.addModule<khy::DebugControlModule>().setUiVisible(false);
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
