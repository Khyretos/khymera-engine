#pragma once

#include "khy/InputMap.h"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace khy {

// The one control layout every demo shares (task 131, docs/INPUT.md "Demo
// controls"): the usual third-person game layout, so a player who knows
// one game knows every demo.
//
//   What               Controller                 Keyboard and mouse
//   walk / move view   left stick                 W A S D
//   camera             right stick                mouse (right-drag in viewers)
//   sprint             click the left stick       hold Shift
//                      (ends when the stick rests)
//   main action        R2 (one press, one shot)   left click
//   aim                L2                         right mouse
//   second action      X                          F
//   interact           Y (a quick press)          E
//   jump               A                          Space
//   crouch             B                          C
//   item before/after  d-pad left / right         Z / X or Q, 1-9 (pick one)
//   tool wheel         hold LB                    hold G (point with the
//                      (point with the right      mouse, let go to take it)
//                      stick, let go to take it)
//   camera closer      d-pad up / down            mouse wheel
//   scene before/after tap LB / RB                Page Up / Tab
//   start the scene    hold Y                     R
//   again
//   first/third person click the right stick      V
//   demo settings      View                       F3
//   pause menu         Start                      Esc
//   controls bar       -                          H
//
// A demo never picks keys of its own for these: it reads the actions
// ("fire", "use", "item.next"...) and says on the bar what they do
// (khy::DemoControlsModule). Extra actions a demo really needs go on keys
// and buttons this layout leaves free (audit() checks).
//
// Pure logic, unit-tested (tests/test_demo_controls.cpp).
namespace demo_controls {

// The actions this layout adds to InputModule::defineCharacterActions.
inline constexpr const char* kUse = "use";             // second action: set it off, drop another
inline constexpr const char* kItemNext = "item.next";  // d-pad right, X or Q
inline constexpr const char* kItemPrev = "item.prev";  // d-pad left, Z
inline constexpr const char* kSceneNext = "scene.next"; // RB, Tab
inline constexpr const char* kScenePrev = "scene.prev"; // a tap of LB, Page Up
inline constexpr const char* kReset = "reset";         // R, hold Y
inline constexpr const char* kCloser = "camera.closer"; // d-pad up (+1) / down (-1), held
inline constexpr const char* kBar = "controls.bar";    // H: the controls bar big or small
// The tool wheel (task 220, khy/ToolWheel.h): held, every item on a ring; the pointing actions are on only while it is
// open (their context, kWheelContext, is switched on and "game" off, so the camera stands still).
inline constexpr const char* kWheel = "item.wheel";         // hold LB, hold G
inline constexpr const char* kWheelMouse = "wheel.mouse";   // the mouse's move while it is open
inline constexpr const char* kWheelStick = "wheel.stick";   // the right stick while it is open
inline constexpr const char* kWheelContext = "wheel";
// "item.1" .. "item.9": the number keys.
std::string itemAction(int index); // 0-based: itemAction(0) == "item.1"

// Defines the whole layout on `m` (InputModule::defineCharacterActions
// plus the actions above). Safe to call twice: an action that already
// has bindings keeps them.
void define(InputMap& m);

// The actions every demo must have bound on both the keyboard/mouse and
// a controller ("look", the mouse, stands for "look.rate" on a controller).
const std::vector<std::string>& basics();

// What's wrong with a map, one line each (empty = fine):
//  - a basic action with no keyboard/mouse or no controller binding;
//  - two actions on the same key or button at the same time, in contexts
//    that are on together during play ("game", "panel"; "ui" is for menus
//    only). A press and a hold on one button clash (the press fires as
//    the hold starts); a tap and a hold, or a plain key and a Ctrl+key,
//    are different presses and fine;
//  - a chord whose modifier another action holds on its own (Shift+Tab
//    while Shift is sprint). Pairs in `allowed` (each
//    "a|b", either order; "pause.*" matches every action starting with
//    "pause.") are fine too: a demo whose drone mode reads the sticks that
//    walking reads while walking is off, a pause menu's own actions.
// `basics` false skips the first check (a vehicle demo's own layout).
std::vector<std::string> audit(const InputMap& m, const std::vector<std::string>& allowed = {}, bool basics = true);

// Every binding as text lines, "action  label  context  key-or-button
// trigger", sorted by action: the controls report each demo writes
// (KHY_CONTROLS_REPORT) and the test prints.
std::vector<std::string> describe(const InputMap& m);
std::string describe(const InputSource& s); // one key, button or axis as text

// Whether `s` is a keyboard/mouse source (else a controller, joystick,
// gyro or touch one).
bool isKeyboardMouse(const InputSource& s);

// The on-screen buttons of a demo on a touch screen (task 131b): only
// buttons that do something now. The actions of the bar's shown prompts
// (`prompted`, in order, each once) that a finger can press
// (TouchControls::buttonActions: no stick, no menu key), then item.next
// when the demo has items, scene.next when it has scenes, and reset last
// (a demo with more than the six slots loses it first). A viewer demo
// never gets jump or crouch unless a prompt uses them.
std::vector<std::string> touchButtons(const InputMap& m, const std::vector<std::string>& prompted, bool items, bool scenes);

// The words on those buttons (task 131c), for TouchControls::setButtonLabels:
// each button says what the bar says it does now, the label of the first
// shown prompt (action, label) with its action, first letter capital
// ("light the torch" -> "Light the torch"). item.next with no prompt of
// its own names the item it picks ("Next: Particles", `itemsNext`), else
// says "Next " and the item list's title ("Next character").
// A button no prompt names keeps its action's own label (left out).
std::vector<std::pair<std::string, std::string>> touchLabels(const std::vector<std::string>& buttons,
                                                             const std::vector<std::pair<std::string, std::string>>& prompts,
                                                             const std::string& itemsTitle = {}, const std::string& itemsNext = {});

// A list the d-pad and the number keys walk through: tools, effects,
// characters, scenes. Pure: index maths only.
struct Cycle {
    // The index after `step` from `current` among `count`, wrapping round.
    static int step(int current, int count, int step);
    // From a map's actions this frame: item.next/prev (or scene.next/prev
    // when `scenes`) and, for items, item.1..9. Returns the new index, or
    // `current` when nothing was pressed.
    static int fromInput(const InputMap& m, int current, int count, bool scenes);
};

} // namespace demo_controls
} // namespace khy
