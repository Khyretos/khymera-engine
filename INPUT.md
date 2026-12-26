# Input

Everything a player presses goes through **actions** (`khy::InputMap`),
modelled on Escape from Tarkov's binding screen. Games never ask "is W
down?"; they ask "how much is `move`?", "was `jump` pressed?", "is
`crouch` on?". Players can bind **anything to anything**, any number of
times, and nothing is hardcoded except Esc (so nobody can lock themselves
out of the menu).

| Piece | What it does | Where |
|---|---|---|
| `khy::InputDevices` | Every keyboard, mouse, gamepad and raw joystick SDL sees; stable identities; sensors; rumble/LED; rebinding capture | `engine/include/khy/InputDevices.h` |
| `khy::InputMap` | Actions, bindings, triggers, chords, analog shaping, contexts, JSON | `engine/include/khy/InputMap.h` (pure logic, 13 tests) |
| `khy::InputModule` | Owns both, one map per local player, loads/saves `input.json`, standard character actions, left-handed preset, UI navigation actions, virtual test devices | `engine/include/khy/modules/InputModule.h` |
| Input screen | Live tester for every peripheral + the bindings editor | `khy::InputScreenModule` (`engine/include/khy/modules/InputScreenModule.h`, `engine/ui/input_screen.rml`); Controls → Advanced controls |

## Bindings

A binding = a **source**, optional **modifiers**, a **trigger**, and shaping.

**Sources** (anything SDL reports): keyboard keys (by physical position,
named by your layout), mouse buttons 1-32, wheel up/down/left/right, mouse
motion X/Y, gamepad buttons (incl. paddles R4/L4/R5/L5, QAM/Share/Misc,
touchpad click), gamepad axes (whole or either half), raw joystick buttons,
axes (whole or half) and hat directions on **any** device (HOTAS, wheels,
pedals, button boxes), gyro pitch/yaw/roll, accelerometer, touchpad X/Y.

**Triggers** (per binding, so one key can do several things):

| Trigger | Fires | Example |
|---|---|---|
| Press | on the down edge; held while down | Jump |
| Release | on the up edge | throw on release |
| Hold | once held for `holdTime` (default 0.35 s); held until release | Tarkov hold-to-lean |
| Tap | on release if shorter than `tapTime` | reload |
| DoubleTap | second press within `doubleTapWindow` | quick reload (drop mag) |
| Continuous | the whole time (and analog value) | move, sprint (hold) |
| Toggle | each press flips it | crouch, sprint on L3 |

Rules that make this robust:

- **Tap waits for a double tap** only when that same input also has a
  DoubleTap binding, and fires when the window runs out. A double tap
  never also fires the single tap.
- **Tap + Hold on one key** work together (tap = toggle lean, hold = hold
  lean): the tap fires only if released before `tapTime`, the hold only
  after `holdTime`.
- **Chords**: modifiers are any sources that must be held (Ctrl+E, LB+A,
  a HOSAS "shift" button, a pedal). The most specific chord wins: while
  Alt is held, Alt+T fires and a plain T binding stays quiet.
- **Axes and buttons interchange**: half a stick or a trigger past its
  `threshold` presses a button action; keys drive axes with a `scale`
  (W = +1, S = -1 on `move.y`). Two keys held on one axis sum and clamp.
- **Shaping** on analog sources: `deadzone` (radial for stick pairs), a
  response `curve` (value^curve: >1 = finer near the centre), `invert`, and
  `scale` (sensitivity).
- **Contexts**: every action belongs to one ("game", "ui", "vehicle"...);
  disable a context and its bindings go silent (menus open, rebinding in
  progress, typing in a text field).
- **Conflicts** (same input, same modifiers, same trigger, two actions in
  one context) are shown in red but allowed: sometimes it's what you want.

## Devices and identical twins (HOSAS)

Each device gets a stable key:
`vendor:product` + serial number, or the **USB port** (Linux: the sysfs
topology, e.g. `pci0000:00/0000:00:14.0/usb1/1-2/1-2:1.0`, not
`/dev/input/eventN`, which changes between boots; Windows: the HID
instance path), or the path, or the name + an ordinal. Bindings to a raw
joystick name that device, so two identical sticks keep separate bindings.

Identical devices are grouped and numbered **#1/#2 by port**, so the same
stick stays #1 as long as it stays in the same USB port. In the Input
screen, touch a stick and its card lights up; give it a name ("Left
stick"); if you swapped ports, press **Swap twin** and the two trade names
and bindings. Names and swaps live in `input.json` under `devices`.

Gamepads are also raw joysticks, so buttons SDL doesn't map into its
standard layout (extra paddles on some pads) are still bindable as raw
buttons; the capture prefers the standard name when there is one.

**Steam Controller (2026)**: SDL 3.4 maps its R4/L4/R5/L5 as paddles and
QAM as Misc 1, with gyro. Khymera turns on SDL's Steam HIDAPI driver
(`SDL_HINT_JOYSTICK_HIDAPI_STEAM`). If Steam Input is running for the game
you'll see "Steam Virtual Gamepad" instead (the real device is hidden by
Steam): turn Steam Input off for the game to use the gyro and paddles
directly.

## Controller connected card

When a controller is plugged in (or taken out) while a game runs, a lower third slides in at the bottom right for
4 seconds and says what it is (`khy::ControllerNotice`, drawn by `GameShellModule`):

- a **title** for its kind: PlayStation controller, Xbox controller, Nintendo Switch controller, Steam Deck, Steam
  Controller, Controller (any other pad), Racing wheel, Flight stick, Throttle, Arcade stick, Guitar controller,
  Drum kit, Dance pad, Joystick (anything else: button boxes, pedals);
- the **name** the system gives it (or the name the player gave it on the input screen);
- in smaller letters its **id**: its number among the connected controllers, its USB vendor:product, and for
  identical twins (four of the same stick) which one it is (`#2 of 4`, see "Devices and identical twins");
- a small **picture**: the controller's own from Kenney's Input Prompts (CC0, `assets/prompts/kenney/`): PlayStation 5 /
  4 / 3, Xbox Series / 360, Switch Pro or Joy-Cons, GameCube, Steam Deck, Steam Controller (2026 or 2015), a plain pad
  for any other pad, a joystick for flight sticks, throttles and arcade sticks (files named after the device: `ps5.png`,
  `xbox.png`, `steam_controller_2026.png`, `joystick_arcade.png`, ...); a wheel, guitar, drum kit or dance pad
  (the pack has none) gets a plain drawn shape.

A card that goes says "... disconnected" with the unplugged picture. Several at once queue. Controllers already in
when the game starts get no card. Every kind gets a card and every kind can be bound to anything (see Bindings):
the card never decides what may play.

**Off**: Settings, Controls, "Controller connected card" (`controls.controllerNotice`, on by default).

**Own look**: the engine's card is a base to build on.

```cpp
auto& shell = *app.getModule<khy::GameShellModule>();
shell.setControllerNoticeStyle(R"(
    #ctl-card { left: 24dp; right: auto; top: 24dp; bottom: auto; background-color: #201010ee; border-right-color: #ff6040; }
    #ctl-card.ctl-wheel #ctl-title { color: #ffcf5c; }
)");
shell.controllerNotice().icons["wheel"] = "/games/my_game/ui/wheel.png"; // own picture ("" hides it)
shell.controllerNotice().options.seconds = 6.0f;
shell.controllerNotice().options.goneCards = false;
```

Ids to style: `#ctl-card` (classes `.ctl-<family>` and `.ctl-gone`), `#ctl-pic`, `#ctl-icon`, `#ctl-title`,
`#ctl-name`, `#ctl-id`, and the drawn shapes `.ctl-shape`. A picture path without a leading `/` is under the button
prompts' root. The card slides by setting `right` and `opacity` on `#ctl-card`.

**Test runs**: `KHY_CONTROLLER_NOTICE=start,virtual` also gives cards for the controllers in at the start and for
virtual test pads, so `KHY_VIRTUAL_INPUT_LATE=2:pad KHY_CONTROLLER_NOTICE=virtual` shows one being plugged in two
seconds in. `KHY_CONTROLLER_NOTICE_SECONDS` sets how long a card stays.

## Free the mouse

Every game: `F6` (the `cursor.free` action, context `cursor`, under Menus in
the controls screen) brings the mouse cursor back while a game has grabbed
it, so menus, panels and the editor are reachable. While it is free, the
mouse's buttons, motion and wheel reach no action (the camera stays still,
nothing fires). `F6` again, a click in the game view that is not on a menu
or the HUD's buttons, any controller button, or the game grabbing the mouse
itself takes it back; the click that takes it back is not a shot
(`InputModule::cursorFree()` / `setCursorFree()`, task 208).

## Rebinding (capture)

Click **+ Add** (or press A on it). Hold any modifiers first, press the
input, release: the last input pressed becomes the binding and the others
still held become its modifiers. Axis actions also accept moving the mouse,
moving a stick (binds both axes of it) or turning the controller (gyro).
Esc cancels. The button that opened the capture (pad A) is ignored until
released. While listening, the game and UI contexts are off so nothing
else reacts.

**Which key does what**: on the Controls page, click a key or a mouse button on the keyboard picture. A line on a dark
pill in the picture's heading says what it does, in the player's language ("E Interact / push"), or "Nothing is bound
to it", and the focus goes to the first action on it, ready to rebind. The controller picture works the same: click a
button or a stick (a stick is its axes and its click). `KHY_MAIN_MENU=controls KHY_MENU_PICK_KEY=<scancode>` (or `KHY_MENU_PICK_PAD=<spot>`, 15 = the bottom
face button) opens it that way for a screenshot.

## Left-handed

`InputModule::mirrorKeyboard()` (the **Left-handed keys** button) moves
every keyboard binding to its mirror image across the keyboard: WASD ->
O K L ;, Q/E -> P/I, R -> U, Left Shift/Ctrl/Alt -> Right Shift/Ctrl/Alt,
1 -> 0. Left/right move directions are swapped back so left stays left.
Mouse and controller bindings are untouched (swap mouse buttons in the OS
as usual). Press again to mirror back. Or bind every action by hand.

## Controller navigation of menus

The "ui" context has `ui.up/down/left/right` (D-pad and left stick),
`ui.accept` (A), `ui.back` (B), `ui.prev/next` (LB/RB). `UiModule` turns
them into RmlUi focus moves and clicks (spatial navigation: RCSS
`nav: auto`, and `tab-index: auto` so Accept clicks), with key repeat
after 0.4 s. Keys aren't bound to ui.* by default because the keyboard
already reaches RmlUi directly (arrows, Enter, Tab, Esc); add them for a
custom layout. Back and prev/next are the game's to interpret.

## Demo controls

Every demo uses one layout, the usual third-person game one, so a player
who knows one demo (or any third-person game) knows them all
(`khy/DemoControls.h`, `khy::DemoControlsModule`, task 131):

| What | Controller | Keyboard and mouse |
|---|---|---|
| Walk, or move the view | left stick | W A S D |
| Camera | right stick | the mouse (a right-drag in the viewer demos) |
| Sprint | click the left stick (stops when the stick rests) | hold Shift |
| Main action: shoot, throw, play | R2, one press is one shot | left click |
| Aim | L2 | right mouse button |
| Second action: set it off, drop another | X | F |
| Interact: get in, show, call | Y (a quick press) | E |
| Jump | A | Space |
| Next / previous item (tool, effect, character) | d-pad right / left | X or Q / Z, or 1-9 for one |
| Tool wheel: every item on a ring | hold LB, point with the right stick, let go | hold G, point with the mouse, let go |
| Camera closer / further | d-pad up / down | mouse wheel |
| Next / previous scene | RB / a tap of LB | Tab / Page Up |
| Start the scene again | hold Y for a second | R |
| First / third person | click the right stick | V |
| Demo settings | View | F3 |
| Pause menu (Controls page: rebind, Reset) | Start | Esc |
| Controls bar big / small | | H |

Button names are positions: on a PlayStation pad X is Square, Y is
Triangle, A is Cross; R2 and L2 are RT and LT on an Xbox pad.

**The bar.** `khy::DemoControlsModule` draws a bar at the bottom of the
screen (RmlUi) that always says what the buttons do right now, with the
picture of each button for the device in the player's hands, and lights a
button up for a moment when it is pressed (and while it is held), so the
player sees that the game heard it. It shows the item and scene pickers
("Tool: Grenade 6/7"), the demo's prompts and notes, then the basics
(walk, camera, settings, menu). H makes it small; `KHY_CONTROLS_BAR=small`
or `off` starts it so (captures).

**The tool wheel** (task 220, `khy/ToolWheel.h`). Holding LB (0.3 s; a tap of
LB is still the scene before) or G opens a ring with every item of the demo's
`items()` list round the middle of the screen. The right stick or the mouse
points at one, it lights up and its name shows in the middle; letting go takes
it. The mouse brought back to the middle is "never mind" (the item it opened on
stays); a flicked stick let go to the middle keeps its pick. While it is open
the "game" context is off, so the camera and the tool stand still, and the
pointing actions (`wheel.mouse`, `wheel.stick`, context `wheel`) are on. The
crosshair hides meanwhile (`UiModule::setCrosshairCovered`); a game that draws its
own checks `UiModule::crosshairCovered()`.

**A demo** adds the module after `InputModule` and hangs its own jobs on
the shared actions; it never picks keys of its own for them:

```cpp
app.addModule<khy::InputModule>("my_demo_input.json");
app.addModule<khy::DemoControlsModule>();
// in the demo module's init():
auto& c = *app.getModule<khy::DemoControlsModule>();
c.items("Tool", { "Steel ball", "Pistol", "Grenade" },
        [this] { return m_tool; }, [this](int t) { m_tool = t; });
c.onPress("fire", "make a wave", [this] { makeWave(); });
c.prompt("use", "set it off", [this] { return m_tool == 2; });
c.relabel("use", "Set the charges off"); // the Controls page's name
// in update(): if (c.pressed("use")) detonate();
```

A demo written in Lua does the same from its script (task 133c):

```lua
controls.prompts { { "interact", "light the torch" }, { "fire", "strike" } } -- its buttons on the bar
controls.note("Lights lit: 2 of 6")                                          -- a line under them ({action} for a picture)
if controls.pressed("interact") then lightIt() end
```

`pressed()` and `held()` leave out a click that landed on a menu or the
settings panel. With a `khy::OrbitCameraModule` (the viewer demos) the
module turns on the camera's walk controls (`setWalkControls`): the left
stick and WASD move the view, the right stick and a right-drag turn it
(a one-finger drag on a touch screen), the left click stays the demo's.
A demo whose camera follows something calls `setWalkMoves(false)`.

**Touch buttons** (task 131b). On a phone a demo shows a button only
for what it does right now: the actions of the prompts on its bar (in
the order they were added), what it names with `uses("jump")` (an action
another module reads straight from the map, like destruction_demo's
player), "next item" when it has items, "next scene" when it has scenes,
and reset last (`demo_controls::touchButtons`, six at most). They follow
the scene and the tool: the jiggle demo's jelly shows its jelly buttons,
the body scene its jump. A viewer with nothing to press (anim_demo)
shows only the stick and the look drag. A demo that wants its own list
calls `touchButtons({ ... })` (physics_demo). `Layout::Own` demos keep
`InputModule::setTouchLayout`.

Each button says what its prompt on the bar says (task 131c,
`demo_controls::touchLabels`): the dungeon's scene.next reads "Shadows:
ray-traced", not "Next scene". The words follow the
prompts every frame, C++ (`prompt()`, `onPress()`) and Lua
(`controls.prompts{...}`) alike, through `TouchControls::setButtonLabels`,
which changes only the words: a finger on a button or the stick keeps
holding it. item.next with no prompt of its own names the item it picks ("Next:
Particles"); a button no prompt names keeps its
action's own label.

A vehicle keeps its own layout, the way flight and sailing games do:
`DemoControlsModule(Layout::Own)` adds no actions and only checks for
clashes (flying_demo, sea_demo). The sea demo still puts aim, fire,
throw and the pickers on L2, R2, X and the d-pad.

**The check.** `demo_controls::audit` reports a basic action with no
key or no controller button, two actions on the same key or button at
once (a press and a hold clash, as the press fires when the hold starts;
a tap and a hold, or Q and Ctrl+Q, are different presses; "ui" menu
actions don't count), and a chord on a key another action holds alone
(Shift+Tab while Shift sprints). That is why "previous" is Z and the key
left of 1, not Shift+Q and Shift+Tab, and why Y interacts on a quick
press (a tap) while holding it starts the scene again. A demo lists the pairs it shares on purpose
with `allowShared("drone.up", "jump")` (`"fly.*"` matches a prefix).
`KHY_CONTROLS_REPORT=<file>` makes a demo write every binding, its
touch buttons and the findings once it runs (a touch button that nothing
reads, no prompt, list, `pressed()`/`held()` or `uses()`, is a finding,
and so is a touch button whose words are not its prompt's); `tools/ci/check_demo_controls.sh` runs every demo
so and fails on a finding, and `tests/test_demo_controls.cpp` checks the
layout itself (one press one shot, the sprint stopping at rest, hold Y).

## Drone camera

Every developer build has a free camera that flies like a camera drone
(khy::DroneCameraModule, task 217): **F4**, or the controller's **Share /
Capture** button (the PlayStation touchpad press), lifts it off wherever
the game's camera is; the same button (or B) puts the game's camera back.
The game keeps running underneath, and while paused it is a photo mode.

| | Keyboard and mouse | Controller |
|---|---|---|
| fly level | W A S D | left stick |
| up / down | Space or E / C or Q | right trigger / left trigger |
| turn | right-drag, or the arrow keys | right stick |
| slide the view | middle-drag | - |
| closer / further | wheel, + / - | d-pad up / down |
| faster | Shift | click the left stick |

It speeds up and glides to a stop instead of starting and stopping dead,
keeps the picture level, turns smoothly and goes faster the higher it is
(khy/DroneCamera.h has how). The speeds and every smoothing time are on
Settings, Controls, "Drone camera"; `KHY_DRONE=1` starts flying, and
`KHY_DRONE_SPEED`, `_ACCEL`, `_BRAKE`, `_TURN`, `_LOOK` set them for one
run. Its actions live in the "drone" context, so the player does not walk
under it, and the toggle in "drone.toggle", which is always on. A game
that wants its ground respected calls `setGround()` (the crowd demo does);
`setToggleKey(false)` takes the key back for a game's own use.

## Button prompts

Prompts show a picture of the button to press, on the device the player
is actually using: Space on the keyboard, A on an Xbox pad, Cross on a
DualSense, B (same place) on a Switch pad, the Deck's own buttons on a
Steam Deck, a tap on a touch screen. Pick up another device and every
prompt changes by itself. The pictures are **Xelu's Free Controller &
Key Prompts** (CC0, by Nicolae "Xelu" Berbece; `assets/prompts/xelu/`,
imported by `tools/prompts/import_xelu.sh`).

![The same prompts on each device](cookbook/media/prompts.jpg)

| Piece | What it does | Where |
|---|---|---|
| `khy::ButtonPrompts` | Action or button -> glyph files and RmlUi markup; pure mapping, unit-tested | `engine/include/khy/ButtonPrompts.h`, `tests/test_button_prompts.cpp` |
| `InputModule::promptStyle(player)` | Which glyphs each player sees: follows the device they touched last | `khy/modules/InputModule.h` |
| `<prompt>` | RmlUi element for any document; redraws when the device changes | `UiModule` |
| `input.prompt`, `input.promptText`, `input.glyph`, `input.style`, `InputStyle` hook | The same for Lua | [SCRIPTING.md](SCRIPTING.md) |

**Which device.** A key, a mouse click or a real mouse push means
keyboard; a pad button, or a stick or trigger pushed past half, means that
pad's make (SDL's pad type; the Deck and the Steam Controller by their
USB ids; any pad SDL can't name gets Xbox glyphs); a finger on the screen
means touch. In split screen each player follows the devices assigned to
them. Phones start as touch, a Steam Deck as the Deck, everything else as
keyboard. `KHY_PROMPT_STYLE=xbox|playstation|switch|steamdeck|steamcontroller|keyboard|touch`
forces one (developer builds; screenshots); games can offer the same as a
setting with `InputModule::forcePromptStyle`.

**Which button.** A prompt for an action shows its binding for that
device, so rebinding changes the prompt: modifiers first (Ctrl + S), an
axis the keyboard drives shows its keys (W A S D), a stick shows the
stick. An action with nothing bound on that device shows nothing. `ui.*`
actions on the keyboard show the keys RmlUi answers to (Enter, Esc,
arrows, Tab). On touch, a Button action is a real on-screen button (see
"Touch screens") unless the game names a gesture for it
(`prompts().setTouchGesture("jump", "swipe_up")`). Buttons that
aren't actions have names: `a b x y` (by position, so `a` is Cross on a
DualSense and B on a Switch), `lb rb lt rt ls rs start back guide
dpad_up ... l4 r4 l5 r5`, `key:Space`, `mouse:left`, `touch:tap`
(`hold`, `double_tap`, `swipe_up`, `zoom_in`, ...).

In RML:

```html
<prompt action="jump" label="Jump"/>
<prompt button="a" label="Join"/>             <!-- "press A to join" -->
<prompt text="{jump} jump, hold {sprint} to run"/>
<prompt action="ui.accept" label="Ready" player="2"/>
```

In C++ (a HUD bound with `data-rml="hint"` instead of `{{hint}}`):

```cpp
auto* in = app.getModule<khy::InputModule>();
hud.hint = in->promptText("{move} move  ·  {jump} jump  ·  hold {sprint} to run");
// A pad that was just plugged in, before it belongs to anyone:
khy::PromptStyle s = khy::InputModule::promptStyleFor(device);
std::string join = in->prompts().rml(in->prompts().namedGlyphs(s, "a"), "Press to join");
```

Glyphs are 1.6em square, inline with the text. To make them bigger
without changing the text, give the images a font size:
`#hint img { font-size: 15dp; }` draws them 24dp high.
Keys without a picture (F13, `\`) are drawn as key caps
(`.khy-prompt-key`). The engine copies the keyboard (dark and light),
Xbox Series, PS5, Switch, Steam Deck, Steam Controller and gesture sets
next to every game; the pack's other sets (PS3/PS4, Xbox 360/One, Wii,
Stadia, Luna, VR, arrows) stay in the repository for games that want them.

## Touch screens

One finger is the mouse: SDL's touch-to-mouse emulation turns it into
mouse motion and left-button events, so ImGui, RmlUi and click/drag code
work with a finger unchanged. Two fingers are gestures:
`khy::TouchGestures` (`khy/TouchGestures.h`) turns raw
`SDL_EVENT_FINGER_*` into two-finger drag, pinch and twist, and
`OrbitCameraModule` uses them (drag turns the view, pinch zooms, twist
spins it). One finger over time is gestures too (ENG-F47,
`khy::GestureRecognizer`): `tap`, `double_tap`, `long_press`, `swipe_up`,
`swipe_down`, `swipe_left`, `swipe_right` and `two_finger_tap`, from the raw
fingers on the game (not on the HUD or the touch controls), in pixels
(swipes at least 70 px within 0.45 s, mostly along one axis; taps within
0.25 s and 18 px). `InputModule::bindGesture("swipe_up", "jump")` (Lua
`input.gesture("swipe_up", "jump")`) presses the action for one frame per
gesture and the touch prompts show the gesture's picture;
`input.gestures()` lists this frame's (`{kind, x, y}`). A finger that is
part of a pinch or twist makes none. The sandbox's Play mode also plays with a gamepad as a
pointer; see docs/PLAY_TO_MAKE.md "Fingers and controllers".

In the touch style the prompts are the buttons: every Button action in a
hint (`<prompt action="fire" label="shoot"/>`, `promptText("{jump} jump")`,
`input.promptText` in Lua) is drawn as a coloured pill with its label on
it, and a finger on it holds that action down until it lifts
(`InputMap::setScreenButton`), several fingers several buttons. In
`promptText` the words after a placeholder, up to the next one or
punctuation (` · `, `,`, `;`, `|`, `.`, `:`, brackets, two spaces), are its
label; more than three words (or 22 letters) is a sentence, so the button
takes the action's own label and the sentence stays text beside it. An
action bound to a mouse button (select, order to the crosshair) means
"here, on the scene": on a touch screen that is a tap on the scene, so it
shows the tap picture, never a button. Each action
keeps one of five colours (its place among the map's actions), so buttons
next to each other differ. A press on a button is not also a click in
the game. Axes (move, look) keep their picture. `KHY_PROMPT_STYLE=touch`
shows the buttons on a PC, where the mouse presses them.

Besides the hints, every game has on-screen controls: a stick, a look
drag, buttons and a pause button, which players move, resize and rebind
([TOUCH.md](TOUCH.md)).

## Phone, PC and console

Menus are made for one kind of screen at a time, so a phone's menus don't
fight a PC's (`khy/UiProfile.h`, `Application::uiProfile()`):

| Profile | Chosen for | Standard margin |
|---|---|---|
| `phone` | the `android` and `ios` targets | 2.5% of the short side |
| `console` | `steam-deck`, `handheld-pc` (TVs, pads) | 5% (a TV's title-safe area) |
| `desktop` | everything else | none |

`KHY_UI_PROFILE=phone|desktop|console` picks one by hand (with
`KHY_WINDOW=720x1600` a PC shows a phone's layout).

- **Safe area.** Menus (RmlUi) and the F1 panels (ImGui's work area) keep
  to `Application::uiSafeRect()`: the system's safe area (a notch, rounded
  corners, the status and navigation bars, `SDL_GetWindowSafeArea`) shrunk
  by the profile's margin. Nothing a menu puts at `left: 0` or `bottom: 0`
  is cut off. The RmlUi context *is* that rectangle, so a point from SDL
  (window points) goes through `UiModule::toContext()` before it's compared
  with `GetAbsoluteOffset()`; `toPoints()` goes back.
- **Per-screen layouts.** Every document's body gets `khy-phone`,
  `khy-desktop` or `khy-console`, and `khy-portrait` or `khy-landscape`, so
  one RCSS file lays a menu out per screen:
  `body.khy-phone.khy-portrait .btn { width: 22%; }`. While the on-screen
  touch controls show, the body also has `khy-touch`, so a HUD can keep
  its corner panels clear of the stick, the buttons and pause
  (`body.khy-touch #meters { bottom: auto; top: 76dp; }`). Lua reads the
  profile with `ui.profile()`.
- **One menu at a time on small screens.** On a phone or console the
  marketplace's game list folds into a "Games" button instead of sharing
  the screen with the game's own panel; the command demos' order bar
  drops its key line (its buttons are tapped) and stacks its hint under
  it.

## Split screen

`InputModule(path, players)` creates one map per player;
`assignDevices(player, {refs})` gives each player their devices. A binding
to "any gamepad" then means "any of *this player's* gamepads".

Drawing: `Application::views()` takes one camera per player, each drawn
into its part of the window (`khy/Viewports.h`: `splitScreen(1..4)`,
side by side or stacked for two, quarters for three and four, and
`pictureInPicture(corner)` for a small view over the others, like a map
or a rear-view mirror). Empty means the one camera over the whole
window, as before. Every module's `render()` runs once per view with
that view's camera, viewport and `RenderContext::viewIndex`; a module
that writes camera-dependent GPU data in `render()` keeps one copy per
view (ModelModule's culled instance lists, DebugDraw's camera-facing
lines). The UI overlay covers the whole window once. Limits: at most 4
views, and the screen-space liquid surface (`FluidSurface`, melt demo)
draws only without split screen.

A first-person body (`khy/FirstPersonBody.h`) folds its head away so it
doesn't fill its own camera. That fold is a pose modifier on the body's
model, so on a split screen the other players would see it headless
(Chaos Buddies 1.29). `ModelModule::setModifierViews(body, 1u << view)`
keeps the modifier to the owner's view: the other views draw a twin the
module keeps in step, posed as the clip has it, head and all (one more
skinning while the screen is split; nothing with one view).
```cpp
models->setPoseModifier(body, [this](std::vector<glm::mat4>& bones, float) { fp.modify(bones, firstPerson); });
models->setModifierViews(body, 1u << uint32_t(inputPlayer)); // player 1 is view 0, player 2 view 1
```

In `khy_demo` (Split screen panel, or `KHY_SPLIT=2..4`): players 2-4 each
take the next controller, in the order they were plugged in; player 1
keeps the keyboard, mouse and every controller nobody else took. A
player without a controller runs the parkour lane on their own, so split
screen can be seen without any controllers. Extra players play in third
person without foot/hand IK (like network players). "Overhead view"
(`KHY_OVERHEAD=1`) adds a picture-in-picture of player 1 from above.

### A window per player (G640)

`Application::openWindow(title, width, height, display)` opens another OS
window from the same game (the next screen when there is one) and returns
its id, 1 and up; `View::window` puts a view in it (`rect` is then a part
of that window). One frame draws every window's views: the renderer lays
the windows side by side in one picture (`khy/Viewports.h`
`windowCanvas`), each window shows its own part through the tone map, and
each has its own swapchain, so all of them run at the game's frame rate.
An extra window never makes the main one wait: when its screen has no
free image yet it shows the next frame instead. `windowFrames(id)` counts
the frames each one showed; `tools/two_windows` (`khy_two_windows`) is the
proof with a camera per window.

- Events: `InputEvent::window` says where a key, mouse, touch or text event
  happened (0 the main window); pads say 0. The engine's own UI (menus,
  pages, tool panels) and `Window::mouseState()` hear the main window only.
- Closing: the player's close button on an extra window sends
  `EventType::WindowClosed` (with its id) to every module, then the
  window closes; the run goes on. `closeWindow(id)` closes one from code.
- Drawing over an extra window (a player's HUD):
  `VulkanRenderer::setWindowOverlay` draws in that window's own pass,
  after its picture.
- Not there: the GL tier (`openWindow` returns 0, keep split screen), a VR
  headset, and the single-view effects (TAA, FSR 2, screen-space GI and
  reflections, contact shadows, the cloud and fog passes), which stay off
  while extra windows are open, as with split screen.

Games that start on a menu let the players join themselves instead:
`khy::LobbyModule` ([LOBBY.md](LOBBY.md)) seats each controller that
presses A, shows "press A to join" when one is plugged in, and assigns
the devices with `applyInput()`.

## Haptics

Controllers rumble through `khy::HapticMixer` (khy/Haptics.h, ENG-F48):
one per local player, many sources at once, mixed every frame and sent to
the pads that player uses (the assigned ones; with one player and none
assigned, every connected pad). Two motors in the body (low = heavy,
high = buzzy) and, on pads that have them, one in each trigger.

```lua
input.haptic("impact")             -- a preset, strength 1
input.haptic("explosion", 0.6, 2)  -- strength 0.6, player 2
input.hapticLevel("engine", rpm / maxRpm)  -- a steady source: set it as it changes, 0 stops it
input.rumble(0.8, 0.3, 0.25)       -- low, high, seconds
input.rumbleTriggers(0, 0.7, 0.1)  -- left, right trigger motor, seconds
input.stopHaptics()                -- everything, for player 1
input.vibration(0.5)               -- the player's strength (0 = off); also the setting controls.vibration
```

Presets: `impact`, `light`, `explosion`, `footstep`, `heartbeat`,
`alarm`, `shoot`, `brake`, `engine`, `rain`. One-shots add up and clip
at full strength; a level keeps going until set to 0. The setting
`controls.vibration` (0 to 1.5, default 1) scales everything, and 0 turns
it off: offer it in your options menu (some players can't use rumble).
The virtual pad (`KHY_VIRTUAL_INPUT=pad`) logs what it is asked to do,
so a headless run shows the haptics a game sends.

## The pad thread

On Linux desktops the engine reads every joystick and gamepad on a thread
of its own (`engine/src/backends/sdl/PadReader.h`, task PF6b). That thread calls
`SDL_UpdateJoysticks()` about 500 times a second (`KHY_PAD_HZ`), copies
each device's buttons, axes, hats, gyro and touchpads, and the frame reads
that copy in `InputDevices::poll()`. Rumble and LED requests are queued
and sent by the thread.

Why: SDL holds one joystick lock for the whole of `SDL_UpdateJoysticks()`,
and every `SDL_GetJoystick*`/`SDL_GetGamepad*` call takes the same lock.
Usually the update takes microseconds. On soucouyant, for about a minute
after a GameCube adapter was plugged in again, it took ~15 ms a call, and
sandbox and tennis had ~20 frames each that waited that long in the
"events" stage. Reading on the main thread only moves that wait, so the
thread does both the update and the reads, and the frame never touches
SDL's lock for pads. A press is at most ~2 ms old when the frame reads it.

- `KHY_PAD_THREAD=0` reads on the main thread as before (A/B); `=1` turns
  the thread on where it is off by default (Windows, macOS, Android, web:
  not measured there yet).
- Virtual joysticks (`KHY_VIRTUAL_INPUT`, tests, pad scripts) are read on
  the main thread, so a scripted press lands on the same frame every run.
- Code that opens its own `SDL_Gamepad` should read
  `InputModule::devices()` instead of calling SDL every frame (the sandbox
  does); the gamepad type is kept from when the device opened
  (`Device::padType`).
- Test: `InputDevices.ThePadThreadKeepsTheFrameFromWaitingOnASlowController`
  holds SDL's joystick lock for 50 ms on another thread and checks that
  `poll()` stays under 5 ms.

## Controllers in a browser

A web export reads controllers through the browser's Gamepad API (SDL's Emscripten driver).

- A browser shows a pad only after one of its buttons has been pressed on the page, so it always arrives after the
  start, like a pad plugged in late. The engine starts the joystick subsystem on the main thread there (no early
  start), so it hears about the pad.
- A pad the browser arranges the standard way (Xbox, PlayStation, 8BitDo in X-input mode) works as it is. One it does
  not (`mapping` empty: 8BitDo in D-input mode, some Bluetooth, raw PlayStation or DirectInput pads) gets a layout
  from its maker and what it reports: `engine/src/backends/sdl/WebPads.cpp`. The log names the pad and the mapping it
  got. Those layouts are the common ones, not a database of every device: a pad with swapped buttons can be rebound in
  the controls menu.
- Pads are read while the game is on screen, also when the keyboard focus is on the page around its frame. Keys need
  the focus: the website's demo page gives it to the game when it loads.
- Browser shortcuts (Ctrl+W, Ctrl+T, F11, Esc leaving pointer lock) stay the browser's.
- `index.html?KHY_INPUT_LOG=1` logs every key, pad button and stick the engine sees (the browser's console).
- Test: `tools/website/web-demos/pads.sh <site address>` (Chromium and Firefox with emulated pads) and
  `tests/test_web_pads.cpp`.

## Testing without hardware

`KHY_VIRTUAL_INPUT=hosas,pad` attaches two identical virtual flight sticks
and a virtual gamepad with gyro (SDL virtual joysticks; `pad,pad,pad`
attaches three gamepads); `KHY_VIRTUAL_INPUT_LATE=<s>:<spec>` plugs them
in s seconds in, to test hot-plugging;
`KHY_VIRTUAL_INPUT_ANIMATE=1` moves them (sticks sweep, buttons cycle,
gyro turns; the pad avoids menu buttons). CI runs every demo this way.
`KHY_VIRTUAL_PAD_SCRIPT="8:back,9:dpad_down,9.6:dpad_right,12:leftx=1,13:leftx=0"`
plays presses on the first virtual pad: `<seconds>:<button>` taps a
button for 0.1 s (the names ButtonPrompts knows: `a`, `back`, `lb`,
`dpad_down`, ...), `<seconds>:<button>*<hold>` holds it for `hold`
seconds (`5:a*1.5`), `<seconds>:<axis>=<value>` holds a stick or trigger
(`leftx`, `righty`, `rt`, ...) until the next change; a trigger's value
goes from 0 (let go) to 1 (pulled all the way). That drives a
game's menus and controls headless, for screenshots and checks.
`KHY_LEFT_HANDED=1` starts `khy_demo` mirrored.

## Files

`input.json` next to the game:

```json
{ "version": 1,
  "devices": { "aliases": { "231d:0200/port:...1-2:1.0": "Left stick" }, "swapped": {} },
  "players": [ { "version": 1, "bindings": [
      { "action": "jump", "source": { "kind": "key", "code": 44 }, "trigger": "press" },
      { "action": "reload.quick", "source": { "kind": "key", "code": 21 }, "trigger": "doubleTap" },
      { "action": "ammo.check", "source": { "kind": "key", "code": 23 },
        "modifiers": [ { "kind": "key", "code": 226 } ], "trigger": "press" } ] } ] }
```

JSON or YAML (`input.yml` works too, and stays YAML when the engine saves
it; see [DATA_FILES.md](DATA_FILES.md)). Written atomically (temp file +
rename). Unknown actions and malformed entries are skipped, never fatal;
actions a file doesn't mention keep their defaults (so a game update can
add actions without resetting anyone's bindings).

## Short presses and fixed ticks (G63)

`pressed(action)` is true for one frame. Lua's `Tick` runs at a fixed 60 Hz, so a frame between two ticks (a high frame rate, a quick tap) used to be missed, and a low frame rate gave two ticks the same press. `input.pressed` inside `Tick` now reads `InputMap::pressedInTick`: a press is held until a tick has read it, and read once. Keys and mouse buttons that go down and up before a frame is read (`InputDevices::Device::keysTapped`) still count as held for that frame. C++ code that polls `pressed` from `fixedUpdate` should use `pressedInTick` and call `InputMap::endTick()` after the tick. `input.pressed`, `held`, `value` and `axis` on an action nobody defined warn once in Problems with the `input.define` line to add.
