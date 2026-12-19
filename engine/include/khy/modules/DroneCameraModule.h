#pragma once

#include "khy/DroneCamera.h"
#include "khy/TrailerMove.h"
#include "khy/InputEvent.h"
#include "khy/Module.h"

#include <functional>
#include <string>
#include <vector>

namespace khy {

class InputModule;

// The drone camera in every game (task 217): F4, or the controller's
// Share / Capture button (the PlayStation touchpad press too), lifts a
// free camera off wherever the game's camera is and flies it like a
// camera drone (khy/DroneCamera.h): it speeds up, glides, climbs and
// drops, turns smoothly and goes faster the higher it is. The game keeps
// running underneath (paused too: then it is a photo mode), and the
// same key puts the game's camera back.
//
//   Keyboard and mouse            Controller
//   W A S D   fly level           left stick
//   Space / E up, C / Q down      right trigger up, left trigger down
//   right-drag or arrow keys turn right stick
//   middle-drag slide the view    -
//   wheel, + / -  closer/further  d-pad up / down
//   Shift     faster              click the left stick
//   F4        leave               Share / Capture, or B
//
// While it flies, the game's own "game" actions rest (the player does not
// walk with W A S D under the drone). Application::run() adds it to every
// developer build (like the editor); a shipping game adds it itself if it
// wants a photo mode. The speeds and smoothing are on the pause menu's
// Settings, Controls tab ("Drone camera"), and KHY_DRONE=1 starts flying.
class DroneCameraModule : public Module {
public:
    DroneCameraModule();
    const char* name() const override { return "DroneCamera"; } // in logs and the module list
    bool drawsOnGlTier() const override { return true; } // draws nothing; sets the camera
    std::vector<ModuleDependency> dependencies() const override;
    void init(Application& app) override;
    void afterInit(Application& app) override;
    void frameStart(const UpdateContext& ctx) override;
    void onInput(const InputEvent& event) override;
    void shutdown() override;

    // True while the drone flies.
    bool flying() const { return m_on; }
    // Starts (from where the game's camera is) or stops flying.
    void setFlying(bool on);
    // Called when flying starts or stops (a demo's camera list follows it).
    std::function<void(bool flying)> onChange;
    // Where the ground is, so the drone never goes under it (a terrain's
    // height). Without one it may fly anywhere.
    void setGround(DroneCamera::GroundFn ground) { m_ground = std::move(ground); }
    // Turns the F4 / Share key off (a game with its own camera keys).
    void setToggleKey(bool enabled) { m_toggleKey = enabled; }

    // Trailer shots (G356, khy/TrailerMove.h): the console's "trailer a | b | go [seconds] | off", or Z / X / R while
    // the drone flies. Playing hides every module's panels and puts them back after.
    TrailerMove& trailer() { return m_trailer; }
    // The trailer command: set marks a and b, play, stop.
    std::string trailerCommand(const std::vector<std::string>& args);

    // The drone.
    DroneCamera& drone() { return m_drone; }
    // The drone's settings.
    DroneCamera::Settings& settings() { return m_drone.settings; }

    // The input actions it adds to player 1's map (context "drone"; the
    // toggle in "drone.toggle", always on). Public for the tests.
    static void defineActions(class InputMap& m);

private:
    Application* m_app = nullptr;
    InputModule* m_input = nullptr;
    DroneCamera m_drone;
    DroneCamera::GroundFn m_ground;
    bool m_on = false;
    bool m_toggleKey = true;
    bool m_gameWasOn = true;
    bool m_startFlying = false;
    int m_startDelay = 0;
    float m_keyZoom = 0.0f; // wheel notches seen in events this frame
    TrailerMove m_trailer;
    std::vector<std::pair<Module*, bool>> m_uiBefore; // panels shown before a trailer move hid them
    // Ends a trailer move and shows the panels it hid.
    void endTrailer();
};

} // namespace khy
