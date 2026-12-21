#pragma once
// The far plane the auto camera borrows (G899 step 7). ScriptModule::autoFrameCamera frames a whole scene for a game
// that has not placed its camera yet, and draws further when the scene is bigger than the camera's range. Once the game
// takes the camera, its own range comes back: a game that asked for 900 m (KD look.lua, camera.range) drew 2,646 m for
// the rest of the run after a town was moved into a scene file, so a mountain past its range stood behind the street.
// A range the game set itself after the raise is kept.
//
// Used by khy::ScriptModule (autoFrameCamera) and tests/test_auto_camera_range.cpp.

#include <algorithm>

namespace khy {

// What the auto camera did to the far plane: the game's own range from before, and the one it set (0 = none raised).
struct AutoCameraRange {
    float before = 0.0f;
    float ours = 0.0f;

    // The far plane to use when the auto camera frames something `need` metres deep, with `now` on the camera. The game's
    // range is remembered the first time, and again whenever it has set a new one since.
    float raise(float now, float need) {
        if (ours <= 0.0f || now != ours) before = now;
        ours = std::max(now, need);
        return ours;
    }

    // The game took the camera: the far plane it should draw with. Its own range when it is still the one the auto camera
    // set, else what the game set since. Nothing is borrowed after this.
    float handBack(float now) {
        const float back = (ours > 0.0f && now == ours) ? before : now;
        ours = 0.0f;
        return back;
    }
};

} // namespace khy
