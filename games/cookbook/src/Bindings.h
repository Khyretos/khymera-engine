#pragma once

// The cookbook's own controls, as a C++ example of binding input
// (docs/cookbook/input.md). tests/test_cookbook.cpp drives this exact
// function with a fake keyboard and gamepad.

#include "khy/InputMap.h"
#include "khy/modules/InputModule.h"

namespace cookbook {

// --8<-- [start:bindings]
inline void addCookbookBindings(khy::InputMap& in) {
    using khy::InputModule;
    using khy::Trigger;

    // A button action: Tab on the keyboard, d-pad right on a pad (View/Back
    // and Start belong to the pause menu every game shares).
    in.defineAction({ "camera.next", "Next camera", "Camera" });
    in.addBinding(InputModule::bind("camera.next", InputModule::key(khy::Key::Tab)));
    in.addBinding(InputModule::bind("camera.next", InputModule::pad(khy::PadButton::DpadRight)));

    // Hold to charge, release to throw: two actions on one key.
    in.defineAction({ "throw.charge", "Charge a throw", "Actions" });
    in.defineAction({ "throw", "Throw", "Actions" });
    in.addBinding(InputModule::bind("throw.charge", InputModule::key(khy::Key::Q), Trigger::Hold));
    in.addBinding(InputModule::bind("throw", InputModule::key(khy::Key::Q), Trigger::Release));

    // A chord: Ctrl+R resets the level; plain R stays free for something else.
    in.defineAction({ "level.reset", "Reset the level", "Game" });
    khy::Binding reset = InputModule::bind("level.reset", InputModule::key(khy::Key::R));
    reset.modifiers.push_back(InputModule::key(khy::Key::LeftCtrl));
    in.addBinding(reset);

    // An axis from two keys and a trigger: zoom in with X or the right
    // trigger (analog: half pulled = half speed), out with the left one.
    in.defineAction({ "zoom", "Zoom", "Camera", "game", khy::ActionType::Axis1D });
    khy::Binding in1 = InputModule::bind("zoom", InputModule::key(khy::Key::X), Trigger::Continuous);
    in.addBinding(in1);
    khy::Binding out1 = InputModule::bind("zoom", InputModule::key(khy::Key::Z), Trigger::Continuous);
    out1.scale = -1.0f;
    in.addBinding(out1);
    khy::Binding padIn = InputModule::bind("zoom", InputModule::padAxis(khy::PadAxis::RightTrigger), Trigger::Continuous);
    padIn.deadzone = 0.1f;
    in.addBinding(padIn);
    khy::Binding padOut = InputModule::bind("zoom", InputModule::padAxis(khy::PadAxis::LeftTrigger), Trigger::Continuous);
    padOut.deadzone = 0.1f;
    padOut.scale = -1.0f;
    in.addBinding(padOut);
}
// --8<-- [end:bindings]

} // namespace cookbook
