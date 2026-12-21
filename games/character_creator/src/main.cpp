#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/modules/CharacterCreatorModule.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/UiModule.h"

#include <iostream>

// The character creator on its own (khy::CharacterCreatorModule,
// docs/HUMANS.md): the base other games build their own screen from.
// Done prints the share code; a game would bake the character
// (CharacterCreatorModule::bakeSkinned) and send the code to the others.
int main() {
    try {
        khy::Application app("Khymera Engine - Character Creator", 1280, 720);
        // An even studio light shows a face's shape best (assets/moods).
        app.setMood("studio");
        app.addModule<khy::DayNightModule>("character_creator"); // game.json "dayNight": clouds and a day/night cycle (G247)
        app.setPanelsVisible(false); // the creator is the whole screen
        app.addModule<khy::InputModule>("character_creator_input.json");
        app.addModule<khy::ModelModule>();
        app.addModule<khy::UiModule>();
        app.addModule<khy::GameShellModule>("Character Creator", "Make a person, save it and share it as a short code"); // start menu (G998)
        auto& orbit = app.addModule<khy::OrbitCameraModule>(/*distance=*/4.0f, /*pitch=*/-0.08f, /*yaw=*/3.14159265f,
                                                            glm::vec3(0.4f, 0.9f, 0.0f));
        orbit.setDistanceLimits(0.4f, 8.0f);
        orbit.setPadControls(true);
        auto& creator = app.addModule<khy::CharacterCreatorModule>();
        creator.onDone([&creator](const khy::HumanLook&) {
            khy::log::get("CharacterCreator")->info("share code: {}", creator.shareCode());
        });
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
