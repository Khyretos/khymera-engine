# Backends: the libraries behind the engine

A game talks to the engine's API (`kke/...`). The libraries (SDL, Jolt, miniaudio, ENet, RmlUi, ImGui,
Vulkan) sit behind it, so one can be updated or swapped without touching a game. Rule: a game or demo never
includes a library header (`python3 tools/ci/check_layer.py` enforces it; its allowlist only shrinks).

Each subsystem has **one small interface in `kke/`**, **one backend that implements it**, and nothing else
knows the library. Keep an interface thin: what a game needs, in the engine's words, no library types.

## Where each one stands

| Subsystem | Interface (what a backend implements) | Backend today | Swap by |
|---|---|---|---|
| Input | `kke/InputKeys.h` (Key, PadButton, PadAxis, MouseButton), `kke/InputEvent.h` | SDL, `src/InputEvent.cpp`, `src/Window.cpp` | write `toInputEvent` for the new window library |
| Audio | `kke/AudioBackend.h`: `AudioOutput`, `AudioInput`, `decodeAudio` | miniaudio, `src/backends/audio/MiniaudioBackend.cpp` (browser: `WebAudioBackend.cpp`) | replace the backend file in `engine/CMakeLists.txt` |
| Network | `kke/net/Transport.h`: `ITransport` (host, connect, send, poll, stats), `kke/net/TransportRegistry.h` (by name) | ENet `EnetTransport`; WebSocket, Loopback, Secure also implement it | `registerTransport("mine", factory)`, then `NetModule::setTransport("mine")` (see below) |
| Physics | `kke/RigidWorld.h` | Jolt, `src/backends/physics/jolt/` (`JoltWorld.cpp`, `JoltCloth.*`) | write `RigidWorld`'s core, say what else you do in `supports(Feature)`; swap the file set in `engine/CMakeLists.txt` |
| 2D physics | `kke/RigidWorld2D.h` | Box2D | one file, `src/RigidWorld2D.cpp` |
| Render | `kke/rhi/*` (command list, device, bind groups, pipelines) | Vulkan (`rhi/Vulkan*`), GL ES in `docs/plans/rhi.md` | rhi plan: R1i (frame context), R2. Games ask `renderer().size()` / `renderSize()` (plain numbers) and record compute through `Module::onCompute(ComputeContext)`; no game names a Vulkan type or includes a Vulkan header |
| UI (game) | `kke/ui/Page.h`: `Page`, `Value`, `ElementEvent` | RmlUi, `src/ui/Page.cpp` (the only file that names it; `UiModule` and the tool pages `GraphEditor`, `FormPanel`, `PlayPalette` sit beside it) | write `Page` for the new library (see below) |
| UI (tools) | `kke/Gui.h` (`kke::gui`: the immediate-mode tool UI the editor and every F1 panel use: windows, widgets, tables, drawing, docking, the 3D handles), `kke/EditorUi.h` (theme, fonts, icon widgets); `kke/ui/Panel.h`, `Overlay.h`, `Tools.h` sit on top | ImGui + ImGuizmo, `src/backends/imgui/` (the only folder that includes them; `check_layer.py` pins it) | write the files in `src/backends/imgui/` for the new library (see below) |

## How swappable is each one, honestly

`check_layer.py` pins four libraries to their backend files inside the engine too, so replacing one means replacing exactly
those files and nothing else:

| Library | Only these files include it | Swap work |
|---|---|---|
| miniaudio | `src/backends/audio/` | one file implementing `AudioOutput`, `AudioInput`, `decodeAudio` |
| Jolt | `src/backends/physics/jolt/` | `RigidWorld` is a concrete class whose implementation is the backend: write the same class in new files (the `Rigid*` tests are the conformance suite) |
| Box2D | `src/RigidWorld2D.cpp` | one file |
| ENet | `src/net/EnetTransport.cpp` and `src/server/DirectoryNet.cpp` (the directory server's own sockets) | a transport (below); LAN search and the relay stay ENet-only |

SDL (57 engine files), RmlUi (29) and ImGui (66) are used by many engine modules, the editor and the tool windows, so they are
**not** yet one file each: a game is safe from them (it uses `Page`, `Panel`, `InputEvent`), but replacing one means rewriting those
modules. Vulkan (44 engine files) goes the same way, behind `kke/rhi/` (docs/plans/rhi.md). Narrowing these is future work; the layer
check will pin each library to its backend files once it gets there.

## How to write a backend (audio, as the model)

1. Read the interface header. Everything a backend must do is in it, with the thread each call comes from.
2. Make `engine/src/backends/<subsystem>/<Library>Backend.cpp`. It is the only file that includes the library.
3. Implement every method of the interface and the `make...` factory functions. Return false and a reason
   when something is missing (no sound card): the game then runs without it, it never crashes.
4. Put the file in `engine/CMakeLists.txt` in place of the shipped one and link the library there.
5. Run the tests: `kke_tests` covers the engine side, so a new backend only needs the same results.

Names follow what a thing does (`start`, `stop`, `name`), enums are used where a choice exists, and a setting
a player may change lives in data (`settings.json`, the key bindings file), never in a backend.


## Write a transport (network)

A transport moves bytes between game instances; the replication code above it (`NetSession.h`) never knows which library it is.

1. Implement `kke::net::ITransport` (`kke/net/Transport.h`): `host`, `connect`, `send`, `disconnect`, `poll`, `stats`, `address`,
   `port`, `close`, `backendName`. Two channels: `Reliable` (ordered, exactly once) and `Unreliable` (may be lost, never retried).
   `poll` never blocks: it sends what is queued and appends `Connected`, `Disconnected` and `Received` events.
2. Put the file in `engine/src/net/` and list it in `engine/CMakeLists.txt` (next to `EnetTransport.cpp`).
3. Register it: `kke::net::registerTransport("mine", [] { return std::make_unique<MyTransport>(); });` from a module's `init`
   (built-in names are added by `src/net/TransportRegistry.cpp`).
4. Pick it: `netModule.setTransport("mine")`. LAN search and the relay need ENet features and stay off with another transport
   (the log says so); everything else works.
5. Test it: `tests/test_transport_registry.cpp` has `checkTransportRoundTrip(server, client)`, the same connect, send two reliable
   messages and get them in order that every transport must pass. Copy the registration test for yours.

## Write a physics backend

Implement `kke::RigidWorld` (`kke/RigidWorld.h`): add and remove bodies, step, ray and shape casts, joints, contacts. Say what else
you can do in `supports(Feature)` (cloth, soft bodies, ragdolls): the engine asks and a game works without what is missing. Jolt's
files in `src/backends/physics/jolt/` are the model. Swap the file set in `engine/CMakeLists.txt`; the backend is chosen at build
time. The engine's own tests (`kke_tests`, the `Rigid*` suites) are the conformance suite.

## Write a UI backend (game UI)

`kke::ui::Page` (`kke/ui/Page.h`) is what a game's menus and HUD use: declare named values, handlers by event name, load a markup file,
show and hide, set values, `listen` to element events, ask where an element is (`box`, `over`). `src/ui/Page.cpp` is the whole RmlUi
side. A backend that keeps those calls and their meaning (a value change shows next frame; a text input writes back through
`onChange`) runs every game's UI. The markup language is the one thing a backend brings: games ship `.rml` today, so a new
library needs a converter or its own files next to them. `UiModule` (context, input, rendering) is the other half to replace.

## Write an input backend

The window library turns its events into `kke::InputEvent` (`src/InputEvent.cpp`, `toInputEvent`) and implements the `Window`
helpers (`src/Window.cpp`: mouse capture, size, held modifiers, text input, injected events) and the device list (`InputDevices`).
Key, pad button and pad axis numbers are `kke/InputKeys.h`, generated by `tools/input/gen_keys.py` with a `static_assert` per name
against the library's numbers: for a library with other numbers, change the generator's table and the asserts become the mapping.


## Write a tool UI backend (editor and developer panels)

Everything the editor and the F1 panels draw goes through `kke/Gui.h` (namespace `kke::gui`). Its calls are Dear ImGui's, renamed
to the engine's style (`ImGui::SliderFloat` is `gui::sliderFloat`, `ImGui::GetCursorScreenPos` is `gui::cursorScreenPos`) and typed
with the engine's types: `glm::vec2`/`vec4` for points, sizes and colours, `uint32_t` colours packed like `kke::ui::rgba`,
`kke::Key` and `kke::MouseButton` for input, plain `int` flags from the named numbers in the header (`gui::WindowFlags::NoTitleBar`).
No file outside `engine/src/backends/imgui/` includes `imgui.h`, `imgui_internal.h` or `ImGuizmo.h`: `tools/ci/check_layer.py`
fails on one, with no allowlist (the `PINS` table).

The ImGui backend is these files:

| File | What it does |
|---|---|
| `GuiImGui.cpp` | every `kke::gui` call, one line each; the docking queries (`gui::dock`), the text box hooks, `gui::gizmo` on ImGuizmo |
| `GuiFlagChecks.inc` | a `static_assert` per flag: an ImGui update that moves a number fails to compile here, never in a panel |
| `ImGuiTypes.h` | the conversions (`iv`/`gv` for vectors, `imFont`, `imguiKey` from `kke::Key`) |
| `DebugUi.cpp` | the host (`kke/DebugUi.h`): context, SDL3 + Vulkan/GL backends, frame begin and end, the layout file |
| `EditorUi.cpp` | `kke/EditorUi.h`: the five themes, the fonts with their icon ranges, the icon widgets and tooltips |
| `TooltipAudit.cpp` | ImGui's item hooks for the editor's tooltip audit (`kke/TooltipAudit.h`) |
| `test_editor_ui.cpp` | the backend's own test (fonts, theme contrast, `ui::line` pixels), built into `kke_tests` |

To put another immediate-mode library behind the tools:

1. Make `engine/src/backends/<library>/` and implement every function in `kke/Gui.h`, `kke/EditorUi.h` and `kke/DebugUi.h`.
   Keep the meaning: `begin` is paired with `end` even when it returns false, `beginChild`/`endChild` the same; ids come from the
   label after `##`; a flag your library lacks is ignored, not an error. `gui::dock` and `gui::gizmo` may return false or do
   nothing when the library has no docking or handles: the editor then shows floating panels and no handles.
2. Swap the file list in `engine/CMakeLists.txt` (`src/backends/imgui/*.cpp`) and the library targets in the root `CMakeLists.txt`.
3. Add the new folder to `PINS` in `tools/ci/check_layer.py`, so the library stays inside it.
4. Run `kke_tests`, then open the editor and go through every view (Scene, Code, Graph, Procedural, Animation, Assets, UI) and
   the F1 panels: the panels call only `kke::gui`, so what draws the same on both backends is done.

When a panel needs something `kke/Gui.h` does not have, add it there and in the backend (one line in `GuiImGui.cpp`); never
include the library in the panel.
