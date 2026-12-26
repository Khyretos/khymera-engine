# khy/modules/DroneCameraModule.h

The drone camera in every game (task 217): F4, or the controller's Share / Capture button (the PlayStation touchpad press too), lifts a free camera off wherever the game's camera is and flies it like a camera drone (khy/DroneCamera.h): it speeds up, glides, climbs and drops, turns smoothly and goes faster the higher it is. The game keeps running underneath (paused too: then it is a photo mode), and the same key puts the game's camera back.

- `class DroneCameraModule : public Module`: While it flies, the game's own "game" actions rest (the player does not walk with W A S D under the drone). Application::run() adds it to every developer build (like the editor); a shipping game adds it itself if it wants a photo mode. The speeds and smoothing are on the pause menu's Settings, Controls tab ("Drone camera"), and KHY_DRONE=1 starts flying.
- `bool flying() const`: True while the drone flies.
- `void setFlying(bool on)`: Starts (from where the game's camera is) or stops flying.
- `std::function<void(bool flying)> onChange`: Called when flying starts or stops (a demo's camera list follows it).
- `void setGround(DroneCamera::GroundFn ground)`: Where the ground is, so the drone never goes under it (a terrain's height). Without one it may fly anywhere.
- `void setToggleKey(bool enabled)`: Turns the F4 / Share key off (a game with its own camera keys).
- `TrailerMove& trailer()`: Trailer shots (G356, khy/TrailerMove.h): the console's "trailer a | b | go [seconds] | off", or Z / X / R while the drone flies. Playing hides every module's panels and puts them back after.
- `std::string trailerCommand(const std::vector<std::string>& args)`: The trailer command: set marks a and b, play, stop.
- `DroneCamera& drone()`: The drone.
- `DroneCamera::Settings& settings()`: The drone's settings.
- `static void defineActions(class InputMap& m)`: The input actions it adds to player 1's map (context "drone"; the toggle in "drone.toggle", always on). Public for the tests.
