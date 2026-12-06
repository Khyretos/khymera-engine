#pragma once
// One call that shows the player through what is in front of the camera (TASKS 1.41: one camera for Chaos Buddies,
// Kreative Destruction and the starter game). After rig.update, every frame:
//
//   khy::showThroughWalls(app.lighting(), player, rig);
//
// It puts the rig's see-through circle (CameraRig::cutout) in khy::Lighting::cutouts[player], which the model, rubble
// and box shaders read (shaders/camera_cutout.glsl). Kees 2026-11-25 23:21: the camera never moves on its own; what
// is in the way is hidden instead.
#include "khy/Application.h"
#include "khy/CameraRig.h"

#include <algorithm>

namespace khy {

// Puts `rig`'s see-through circle in `lighting` for `player` (0 to 3; clamped).
inline void showThroughWalls(Lighting& lighting, int player, const CameraRig& rig) {
    CameraRig::Cutout c = rig.cutout();
    if (lighting.cutoutsPaused) c.radius = c.screenShare = c.outside = 0.0f; // the editor's free camera: nothing hidden
    const int last = int(lighting.cutouts.size()) - 1;
    lighting.cutouts[size_t(std::clamp(player, 0, last))] = c;
    // Which layers it may hide (CameraRig::Settings::seeThroughLayers): only while it is on.
    lighting.seeThroughLayers = c.radius > 0.0f ? rig.settings.seeThroughLayers : 0u;
    lighting.seeThroughBlend = c.radius > 0.0f && rig.settings.seeThroughBlend;
}

} // namespace khy
