#include "WebPads.h"

namespace khy::webpads {

namespace {

constexpr unsigned kSony = 0x054c;

// The d-pad: a hat, a pair of axes after the six stick and trigger axes (Linux), or four buttons.
std::string dpad(const Pad& p) {
    if (p.hats > 0) return "dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,";
    if (p.axes >= 8) return "dpleft:-a6,dpright:+a6,dpup:-a7,dpdown:+a7,";
    if (p.buttons >= 19) return "dpup:b15,dpdown:b16,dpleft:b17,dpright:b18,";
    return {};
}

} // namespace

std::string fallbackMapping(const Pad& p) {
    const std::string left = "leftx:a0,lefty:a1,";
    // The right stick is the third and fourth axis, except where the browser numbers raw axes by their HID usage
    // (Windows, ten or more axes: Z is the third, Rz the sixth).
    const std::string right = p.axes >= 10 ? "rightx:a2,righty:a5," : "rightx:a2,righty:a3,";

    // Linux's Xbox-style order: eight axes with the triggers between the sticks, eleven buttons.
    if (p.axes == 8 && p.buttons <= 11 && p.hats == 0)
        return "a:b0,b:b1,x:b2,y:b3,leftshoulder:b4,rightshoulder:b5,back:b6,start:b7,guide:b8,leftstick:b9,rightstick:b10," + left +
               "lefttrigger:a2,rightx:a3,righty:a4,righttrigger:a5," + dpad(p);

    // PlayStation pads, raw: square, cross, circle, triangle on Windows; the kernel's order on Linux.
    if (p.vendor == kSony) {
        if (p.axes == 8)
            return "a:b0,b:b1,y:b2,x:b3,leftshoulder:b4,rightshoulder:b5,back:b8,start:b9,guide:b10,leftstick:b11,rightstick:b12," + left +
                   "lefttrigger:a2,rightx:a3,righty:a4,righttrigger:a5," + dpad(p);
        return "x:b0,a:b1,b:b2,y:b3,leftshoulder:b4,rightshoulder:b5,lefttrigger:b6,righttrigger:b7,back:b8,start:b9,leftstick:b10,"
               "rightstick:b11,guide:b12,touchpad:b13," +
               left + right + dpad(p);
    }

    // The Android gamepad order (8BitDo in D-input mode and many Bluetooth pads): fifteen buttons or more, with two
    // unused places among the face buttons, and the triggers as buttons too.
    if (p.buttons >= 15)
        return "a:b0,b:b1,x:b3,y:b4,leftshoulder:b6,rightshoulder:b7,lefttrigger:b8,righttrigger:b9,back:b10,start:b11,guide:b12,"
               "leftstick:b13,rightstick:b14," +
               left + right + dpad(p);

    // The old DirectInput order of twelve or thirteen buttons.
    return "y:b0,b:b1,a:b2,x:b3,leftshoulder:b4,rightshoulder:b5,lefttrigger:b6,righttrigger:b7,back:b8,start:b9,leftstick:b10,"
           "rightstick:b11,guide:b12," +
           left + right + dpad(p);
}

} // namespace khy::webpads
