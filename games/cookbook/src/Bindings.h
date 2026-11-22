#pragma once

// The cookbook's own controls, as a C++ example of binding input
// (docs/cookbook/input.md). tests/test_cookbook.cpp drives this exact
// function with a fake keyboard and gamepad.

#include "kke/InputMap.h"
#include "kke/modules/InputModule.h"

namespace cookbook {

// --8<-- [start:bindings]
inline void addCookbookBindings(kke::InputMap& in) {
    using kke::InputModule;
    using kke::Trigger;

    // A button action: Tab on the keyboard, d-pad right on a pad (View/Back
    // and Start belong to the pause menu every game shares).
    in.defineAction({ "camera.next", "Next camera", "Camera" });
    in.addBinding(InputModule::bind("camera.next", InputModule::key(kke::Key::Tab)));
    in.addBinding(InputModule::bind("camera.next", InputModule::pad(kke::PadButton::DpadRight)));

    // Hold to charge, release to throw: two actions on one key.
    in.defineAction({ "throw.charge", "Charge a throw", "Actions" });
    in.defineAction({ "throw", "Throw", "Actions" });
    in.addBinding(InputModule::bind("throw.charge", InputModule::key(kke::Key::Q), Trigger::Hold));
    in.addBinding(InputModule::bind("throw", InputModule::key(kke::Key::Q), Trigger::Release));

    // A chord: Ctrl+R resets the level; plain R stays free for something else.
    in.defineAction({ "level.reset", "Reset the level", "Game" });
    kke::Binding reset = InputModule::bind("level.reset", InputModule::key(kke::Key::R));
    reset.modifiers.push_back(InputModule::key(kke::Key::LeftCtrl));
    in.addBinding(reset);

    // An axis from two keys and a trigger: zoom in with X or the right
    // trigger (analog: half pulled = half speed), out with the left one.
    in.defineAction({ "zoom", "Zoom", "Camera", "game", kke::ActionType::Axis1D });
    kke::Binding in1 = InputModule::bind("zoom", InputModule::key(kke::Key::X), Trigger::Continuous);
    in.addBinding(in1);
    kke::Binding out1 = InputModule::bind("zoom", InputModule::key(kke::Key::Z), Trigger::Continuous);
    out1.scale = -1.0f;
    in.addBinding(out1);
    kke::Binding padIn = InputModule::bind("zoom", InputModule::padAxis(kke::PadAxis::RightTrigger), Trigger::Continuous);
    padIn.deadzone = 0.1f;
    in.addBinding(padIn);
    kke::Binding padOut = InputModule::bind("zoom", InputModule::padAxis(kke::PadAxis::LeftTrigger), Trigger::Continuous);
    padOut.deadzone = 0.1f;
    padOut.scale = -1.0f;
    in.addBinding(padOut);
}
// --8<-- [end:bindings]

} // namespace cookbook
