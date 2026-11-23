# The engine API for games: pages, input, window, pad, overlay, tool panels

These are the pieces a game uses *instead of* SDL, RmlUi and ImGui. They were made by the layering work (tasks 221 to 225).
All of them are in `engine/include/kke/`. A game includes these and nothing from a library.

## `kke::Key` and the input enums (`kke/InputKeys.h`)

Generated from SDL's headers by `tools/input/gen_keys.py`, so the numbers match SDL and saved input files keep working.
`Key` is a **physical position** (a US keyboard's names): `Key::W` is where W sits on a US layout, wherever the player's
layout puts the letter. The other enums: `PadButton` (with `Invalid`), `PadAxis`, `MouseButton`.

## `kke::InputEvent` and `Module::onInput` (`kke/InputEvent.h`)

A module overrides `void onInput(const kke::InputEvent& e)` and switches on `e.type`. Names follow SDL minus the prefix.

| Type | Fields you read |
|---|---|
| `KeyDown`, `KeyUp` | `key`, `repeat` (true while the key is held), `mods` |
| `TextInput` | `text` |
| `TextEditing` | `text` (the word being composed, for Japanese, Chinese ...), `editStart`, `editLength` |
| `MouseMove` | `x`, `y` (window points), `dx`, `dy` |
| `MouseDown`, `MouseUp` | `button`, `clicks`, `x`, `y` |
| `MouseWheel` | `dx`, `dy` |
| `PadButtonDown`, `PadButtonUp` | `device`, `padButton` |
| `PadAxisMove` | `device`, `padAxis`, `value` (-1..1, triggers 0..1) |
| `PadAdded`, `PadRemoved` | `device` |
| `TouchDown`, `TouchUp`, `TouchMove` | `finger`, `x`, `y`, `pressure` |
| `WindowResized`, `WindowMoved`, `WindowFocusGained`, `WindowFocusLost` | resized: new size in `x`, `y` |
| `Quit` | |

Held modifiers are bit flags: `if (e.mods & kke::Mod::Ctrl)` (also `Shift`, `Alt`, `Super`, and `CapsLock`, `NumLock` while they are on).

```cpp
void MyModule::onInput(const kke::InputEvent& e) {
    if (e.type == kke::EventType::KeyDown && !e.repeat && e.key == kke::Key::Space) jump();
    if (e.type == kke::EventType::PadAxisMove && e.padAxis == kke::PadAxis::LeftX) m_steer = e.value;
}
```

For rebindable actions (move, jump, fire) use `InputModule` and the key-bindings file, not raw keys: [INPUT.md](../INPUT.md).

## `kke::Window` (`kke/Window.h`)

What a game asks of the window, in the engine's words:

| Call | Meaning |
|---|---|
| `size(w, h)` | Window size in points, the space the mouse is in |
| `setMouseCaptured(true)` / `mouseCaptured()` | Hide the cursor and keep it put; `MouseMove` keeps giving `dx`, `dy` (mouse look) |
| `heldMods()` | Which modifier keys are held now (`kke::Mod` flags) |
| `setTextInput(on)` / `textInputActive()` | The player is typing into a text field (`TextInput` arrives) |
| `requestClose()` | End the run loop after this frame |
| `setFullscreen`, `applyMode`, `moveToDisplay`, `displays()`, `resolutions()` | Display settings; `KKE_WINDOW=1280x720` pins the size for a run |
| `warpMouse(x, y)`, `injectMouseButton`, `injectKey`, `injectTouch` | Make the engine hear something the player did not do: pad-as-mouse, replays, on-screen buttons. It arrives like the real thing one frame later |

## `kke::VirtualPad` (`kke/VirtualPad.h`)

A gamepad that is not there. A program presses buttons and moves sticks; the engine treats it like a real pad
(`PadAdded` arrives, `InputModule` lists it, bindings read it). For replays and tests (`tools/check_game --pad`).

```cpp
kke::VirtualPad pad;
if (pad.attach()) { pad.setAxis(kke::PadAxis::LeftY, -1.0f); pad.setButton(kke::PadButton::South, true); }
```

## `kke::ui::Page` (`kke/ui/Page.h`)

A menu, HUD or dialog. A page is an `.rml` file plus the values it shows and the handlers its buttons call.

```cpp
kke::ui::Page hud(app, "hud");               // "hud" is the data-model name in the .rml
hud.declare("score", 0);                      // every value the page reads, with a start value
hud.declare("players", kke::ui::Value::list());
hud.on("restart", [&](const kke::ui::Args&) { restart(); });   // data-event-click="restart"
hud.load("ui/hud.rml");
hud.show();
hud.set("score", 120);                        // refreshes the page, only when the value changed
```

In the `.rml`: `{{score}}`, `data-for="p : players"` with `{{p.name}}`, `data-event-click="restart"`, `data-if="..."`.

`ui::Value` is a switch, a number, text, a list (`push`, `at`, `size`) or named fields (`v["name"]`).
`Args` is what a button hands its handler: `data-event-click="pick(3, 'red')"` gives `[3, "red"]`.
Elements by `id=""`: `setText`, `setClass`, `setProperty`, `setAttribute`, `box` (where it is on screen), `has`.

Worked examples: `games/climb_race/Hud.cpp` and `games/party/Hud.cpp`. The RmlUi library is named only in `engine/src/ui/Page.cpp`.

Bigger pieces built on the same layer (moved into the engine from the sandbox): `kke/ui/GraphEditor.h` (the node graph
on screen), `kke/ui/FormPanel.h` (forms that edit values), `kke/ui/PlayPalette.h` (the row of big pictures in play mode).

## `kke::ui::overlay` (`kke/ui/Overlay.h`)

Drawing on top of everything for one frame, for a pad pointer, a crosshair, a hint next to the player. Call the draw
functions while the frame's tool UI is built (`Module::ui`). Points are window points; colours come from `kke::ui::rgba`.

| Call | Meaning |
|---|---|
| `displaySize()`, `mousePos()`, `scale()` | Where things are; multiply sizes by `scale()` so overlays follow the UI scale |
| `circle`, `circleFilled`, `rectFilled`, `text`, `textSize` | Draw |
| `mouseOverToolWindow()`, `toolWantsText()` | Is a tool using the mouse or the keyboard now? (`Application::toolsCaptureMouse()` is the same question for the whole app.) |

## `kke::gui` (`kke/Gui.h`): tool panels

The editor and the developer panels (F1) draw through `kke::gui`, never ImGui itself. The calls are ImGui's with
small first letters (`ImGui::SliderFloat` is `gui::sliderFloat`), so ImGui's documentation still applies; the types are
the engine's (glm vectors, `kke::Key`, colours packed like `ui::rgba`).

| Call | Meaning |
|---|---|
| `gui::begin(title, &open)` ... `gui::end()` | A panel window (call `end` even when `begin` returned false) |
| `gui::text`, `button`, `checkbox`, `sliderFloat`, `inputText`, `combo`, `treeNode`, `beginTable` | The widgets |
| `gui::pushId(...)` / `gui::popId()` | Keep widgets with the same label apart (in a loop) |
| `gui::texture(texture)`, `gui::imageFile(path)` | A `gui::TextureId` for an engine texture or an image file (0: this renderer can't show one in a panel) |
| `gui::image(id, size, uvMin, uvMax, tint)` | Draw that picture, or a part of it (an atlas cell) |
| `gui::windowDrawList()` then `addLine`, `addRectFilled`, `addImage` ... | Draw freely on the panel (graphs, maps, the 2D panel's tiles) |

The ImGui backend is `engine/src/backends/imgui/GuiImGui.cpp`; [BACKENDS.md](../BACKENDS.md) "Write a tool UI backend"
says how to put another library behind it.

## Levels of detail and hair LOD

Nothing to call: far models draw with simpler meshes by themselves ([LOD.md](../LOD.md)). What a game may tune:

| Call | Meaning |
|---|---|
| `models.lodBias([bias])` (`graphics.lodBias`) | How far full detail reaches, 0.25..4, default 2 |
| `models.lodFade([seconds])` (`graphics.lodFade`) | Cross-fade when a model changes level, 0..1 s; **0 by default**, the switch is at once and can't be seen (TD-19) |
| `models.lod(inst)`, `models.lodStats()` | The level an instance is at now; how many are below full detail and the triangles saved |
| `world.setHairLod(lod)` + `world.setHairViewer(camera)` (C++, `kke::HairLod`) | Far heads' hair moves less, then not at all (`nearDistance`, `farDistance`, `farMotion`, `solidDistance`); off by default ([HAIR.md](../HAIR.md)) |

The recipe [levels_of_detail.lua](../cookbook/recipes/levels_of_detail.lua) shows the levels a line of mannequins gets.

## `kke::Application` additions

`toolsCaptureMouse()` replaces `ImGui::GetIO().WantCaptureMouse` in game code. `renderer().size()` and `renderSize()` give
plain numbers for the framebuffer, so games name no Vulkan type.

## Porting a game (the recipe)

```sh
python3 tools/input/migrate_sdl_input.py     # SDL keycodes and events to kke::Key and InputEvent (idempotent)
python3 tools/input/migrate_window_calls.py  # window calls to kke::Window
# by hand: onEvent(SDL_Event) -> onInput(kke::InputEvent); Rml data model -> ui::Page;
#          ImGui::GetIO().WantCaptureMouse -> app->toolsCaptureMouse(); delete the SDL includes
cmake --build build
python3 tools/ci/check_layer.py --update     # shrink the allowlist
```
