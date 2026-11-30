#pragma once

// Controllers a web browser hands over without its "standard" layout (docs/INPUT.md "Controllers in a browser").
//
// The Gamepad API says per pad whether the browser arranged it the standard way (mapping "standard"). When it did
// not, buttons and axes come in the order the device itself reports them, and SDL's one default mapping for browser
// pads, which expects the standard order, scrambles them. These are the layouts such pads commonly report; the pad's
// vendor and the shape of what it reports pick one.

#include <string>

namespace khy::webpads {

// What a browser says about a raw pad, as SDL counts it.
struct Pad {
    unsigned vendor = 0; // USB vendor id, 0 when the browser gives none
    int buttons = 0;
    int axes = 0;
    int hats = 0; // 1 when the d-pad came as a hat (Windows browsers: axis 9 of ten or more)
};

// The fields of an SDL gamepad mapping ("a:b0,b:b1,...", without GUID and name) for that pad.
std::string fallbackMapping(const Pad& pad);

} // namespace khy::webpads
