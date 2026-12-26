# Backends: the libraries behind the engine

Adding or migrating one? Follow the step-by-step guide: [BACKEND-MODULE-GUIDE.md](BACKEND-MODULE-GUIDE.md).

A game talks to the engine's API (`khy/...`). The libraries (SDL, Jolt, miniaudio, ENet, RmlUi, ImGui,
Vulkan) sit behind it, so one can be updated or swapped without touching a game. Rule: a game or demo never
includes a library header (`python3 tools/ci/check_layer.py` enforces it; its allowlist only shrinks).

Each subsystem has **one small interface in `khy/`**, **one backend that implements it**, and nothing else
knows the library. Keep an interface thin: what a game needs, in the engine's words, no library types.

## Where each one stands

| Subsystem | Interface (what a backend implements) | Backend today | Swap by |
|---|---|---|---|
| Window and input | `khy/Window.h`, `khy/InputKeys.h` (Key, PadButton, PadAxis, MouseButton), `khy/InputEvent.h`, `khy/InputDevices.h`, `khy/VirtualPad.h`, `khy/Platform.h` (environment, clipboard, URL, programs, clock) | SDL, `src/backends/sdl/` (`Window.cpp`, `InputEvent.cpp`, `InputDevices.cpp`, `PadReader.*`, `VirtualPad.cpp`, `GlFrame.cpp`, ...) and `src/platform/desktop/` | write those files for the new library; `toInputEvent` is the heart of it |
| Audio | `khy/AudioBackend.h`: `AudioOutput`, `AudioInput`, a decoder, bundled as an `AudioBackend` | miniaudio, `src/backends/miniaudio/` (browser: `src/backends/webaudio/`) | `registerAudioBackend("mine", backend)`, then `KHY_AUDIO_BACKEND=mine` or the CMake default `KHY_AUDIO_BACKEND` |
| Network | `khy/net/Transport.h`: `ITransport` (host, connect, send, poll, stats), `khy/net/TransportRegistry.h` (by name) | ENet, `src/backends/enet/` (`EnetTransport`; WebSocket, Loopback, Secure also implement the interface) | `registerTransport("mine", factory)`, then `NetModule::setTransport("mine")` (see below) |
| Physics | `khy/PhysicsBackend.h`: `PhysicsBackend` (what a backend implements); `khy/RigidWorld.h` is what games call and forwards to it | Jolt, `src/backends/jolt/` (`JoltWorld.cpp`, `JoltCloth.*`) | write a `PhysicsBackend`, register it by name (`registerPhysicsBackend`), pick it with `RigidWorld::Settings::backend`, the `KHY_PHYSICS` variable or the CMake option `KHY_PHYSICS_BACKEND` |
| 2D physics | `khy/RigidWorld2D.h` | Box2D | one file, `src/RigidWorld2D.cpp` |
| Render | `khy/rhi/*`: `Device` (buffers, textures, samplers, bind groups, pipelines), `CommandList` (draw, dispatch, copy, barrier), `khy/Renderer.h` (frame, passes, sizes) | Vulkan + VMA, `src/backends/render/vulkan/` (the only folder that names them); GL ES `rhi/GlDevice.h` for the browser | write a `rhi::Device`, a `rhi::CommandList` and a `Renderer` (see below). `check_layer.py` lists what still names Vulkan outside the backend (its `render_backend` list only shrinks) |
| UI (game) | `khy/ui/Element.h`: `Element`, `Document`, `ElementEvent`, `Mesh`; `khy/ui/Page.h`: `Page`, `Value`; `UiModule` (`load`, `loadText`, `documents`, `running`) | RmlUi, `src/backends/rmlui/` (the only folder that includes or names it: `RmlElement.cpp`, `RmlPage.cpp`, `UiModule.cpp`, the Vulkan renderer, text, filters, screen reader, touch overlay) | write the files of that folder for the new library (see below) |
| UI (tools) | `khy/Gui.h` (`khy::gui`: the immediate-mode tool UI the editor and every F1 panel use: windows, widgets, tables, drawing, docking, the 3D handles), `khy/EditorUi.h` (theme, fonts, icon widgets); `khy/ui/Panel.h`, `Overlay.h`, `Tools.h` sit on top | ImGui + ImGuizmo, `src/backends/imgui/` (the only folder that includes them; `check_layer.py` pins it) | write the files in `src/backends/imgui/` for the new library (see below) |

## How swappable is each one, honestly

`check_layer.py` pins four libraries to their backend files inside the engine too, so replacing one means replacing exactly
those files and nothing else:

| Library | Only these files include it | Swap work |
|---|---|---|
| miniaudio | `src/backends/miniaudio/` | a folder implementing `AudioOutput`, `AudioInput` and a decoder, registered by name |
| Jolt | `src/backends/jolt/` | a second class implementing `PhysicsBackend` in its own folder, registered next to "jolt" in `src/backends/PhysicsBackends.cpp` (the `Rigid*` tests are the conformance suite) |
| Box2D | `src/RigidWorld2D.cpp` | one file |
| ENet | `src/backends/enet/` (`EnetTransport.cpp`, and `DirectoryNet.cpp`, the directory server's own sockets) | a transport (below); LAN search and the relay stay ENet-only |
| SDL | `src/backends/sdl/` and `src/platform/` (the window, events, pads, the clock), apart from the files in the `pending` list of `tools/ci/layer_allowlist.json` (only `backends/rmlui/UiModule.cpp`, the game UI's glue); that list only shrinks. The replay tape (`backends/sdl/TestHarness.*`) records the window system's own events, so it lives in the backend; `Application.cpp` reaches it through `Window` (`postQuit`, `pumpEvents`, `background`, `safeArea`) and `khy/RawEvent.h` | the window and input backend |

ImGui is behind `khy/Gui.h` and lives only in `src/backends/imgui/` (pinned there by the layer check, see "Write a tool UI
backend" below). Vulkan and VMA are included only in `src/backends/render/vulkan/`; the files that still name Vulkan outside it
shrink bundle by bundle (`check_layer.py --report`, see "Write a render backend" below).

### The other libraries (each pinned to the files that use it)

`tools/ci/check_layer.py` fails when any of these appears in a game, a demo or any other engine file. They are small, one job each,
and already live in the files named here; moving a file into `src/backends/<lib>/` later is a rename plus one line in the script.

| Library | Job | Only these files include it |
|---|---|---|
| OpenXR | headset | `src/backends/render/vulkan/Xr.cpp` |
| yaml-cpp | YAML data files | `src/DataFile.cpp` |
| Tracy | profiler zones | `src/Profiler.cpp` |
| FSR 2 (ffx) | upscaling | `src/backends/render/vulkan/Fsr2Pass.cpp` |
| bc7enc | texture compression | `src/TextureCompress.cpp` |
| Steam Audio | spatial sound | `src/SteamAudioSpatializer.cpp` |
| meshoptimizer | mesh LOD | `src/MeshLod.cpp` |
| cgltf | glTF and VRM reading | `src/GltfAsset.cpp`, `src/Vrm.cpp` |
| ufbx | FBX reading | `src/ModelAsset.cpp` |
| Opus, Speex, RNNoise | voice chat | `src/voice/` |
| Monocypher | signing, secure transport | `src/net/`, `src/server/RelayService.cpp`, `CookedFile`, `License`, `PackSeal` |
| SPIRV-Cross | GL shaders | `src/rhi/GlShaderCross.cpp` |
| AMD FEMFX | soft bodies (deformable, breakable) | `src/backends/femfx/` |
| Detour | navigation mesh and crowds | `src/ai/NavMesh.cpp`, `src/ai/Crowd.cpp` |
| SQLite, libpq, Valkey | the stores | `src/storage/` |

**Part of the engine's vocabulary, not behind a layer:** glm (maths), nlohmann::json (`Json` in headers), Lua (`lua_State` in
`khy/LuaAux.h` and the script modules) and spdlog/fmt (`khy/Log.h`, `fmt::join`). Games use these through the engine's headers.

**Soft bodies (AMD FEMFX)** live in `src/backends/femfx/` (`PhysicsModule*.cpp`, `SoftBodyLabScene.cpp`, `FemfxTypes.h`). The public
headers (`khy/modules/PhysicsModule.h`, `khy/SoftBodyLabScene.h`) hold only the opaque handles of `khy/SoftScene.h` (`SoftScene`,
`SoftMesh`, `SoftBody`); `FemfxTypes.h` turns them into the solver's types (`fm(handle)`, `soft(ptr)`). `check_layer.py` fails on
`AMD::` or an `Fm...` name anywhere else. Built only with `-DKHY_ENABLE_FEMFX=ON`.

**Known leaks (allowlisted, they only shrink):** the Vulkan and SDL names in the legacy `engine/include/engine/*.h` headers (the Vulkan
thread and the window backend own those).


## How to write a backend (audio, as the model)

1. Read the interface header. Everything a backend must do is in it, with the thread each call comes from.
2. Make the folder `engine/src/backends/<library>/` (audio: `MiniaudioBackend.cpp`). Only files in it include the library.
3. Implement every method of the interface and a function that returns your `AudioBackend` (output, input and decoder
   factories; any may be left empty). Return false and a reason when something is missing (no sound card): the game then
   runs without it, it never crashes.
4. Register it by name in `engine/src/backends/AudioBackends.cpp` (next to `"miniaudio"`, behind your CMake option), list the
   folder in `engine/CMakeLists.txt` and link the library there. Pick it with `KHY_AUDIO_BACKEND=name` or the CMake default.
   Pin the library to the folder in `tools/ci/check_layer.py`.
5. Run the tests: `khy_tests` covers the engine side, so a new backend only needs the same results.

Names follow what a thing does (`start`, `stop`, `name`), enums are used where a choice exists, and a setting
a player may change lives in data (`settings.json`, the key bindings file), never in a backend.


## Write a transport (network)

A transport moves bytes between game instances; the replication code above it (`NetSession.h`) never knows which library it is.

1. Implement `khy::net::ITransport` (`khy/net/Transport.h`): `host`, `connect`, `send`, `disconnect`, `poll`, `stats`, `address`,
   `port`, `close`, `backendName`. Two channels: `Reliable` (ordered, exactly once) and `Unreliable` (may be lost, never retried).
   `poll` never blocks: it sends what is queued and appends `Connected`, `Disconnected` and `Received` events.
2. Put the file in `engine/src/backends/<library>/` (ENet's is `engine/src/backends/enet/EnetTransport.cpp`), list it in
   `engine/CMakeLists.txt` and pin the library to the folder in `tools/ci/check_layer.py`.
3. Register it: `khy::net::registerTransport("mine", [] { return std::make_unique<MyTransport>(); });` from a module's `init`
   (built-in names are added by `src/net/TransportRegistry.cpp`).
4. Pick it: `netModule.setTransport("mine")`. LAN search and the relay need ENet features and stay off with another transport
   (the log says so); everything else works.
5. Test it: `tests/test_transport_registry.cpp` has `checkTransportRoundTrip(server, client)`, the same connect, send two reliable
   messages and get them in order that every transport must pass. Copy the registration test for yours.

## Write a physics backend

`khy::RigidWorld` (`khy/RigidWorld.h`) is what games call; it makes a `khy::PhysicsBackend` (`khy/PhysicsBackend.h`) and forwards every
call to it. Implement that class: add and remove bodies, step, ray and shape casts, contacts, and as much of the optional groups
(ragdolls, joints, characters, cloth, hair, vehicles) as the library can. Those groups have do-nothing defaults in the interface,
and `supports(Feature)` says what is real: the engine asks and a game works without what is missing. Jolt's `JoltWorld`
(`src/backends/jolt/`) is the model.

1. Put your class in its own folder `src/backends/<library>/` and add a `make<Library>Backend(settings)` function.
2. Register it by name in `src/backends/PhysicsBackends.cpp` (next to `"jolt"`, guarded by your CMake option).
3. Choose it with `RigidWorld::Settings::backend = "name"`, the `KHY_PHYSICS=name` variable, or the CMake default `KHY_PHYSICS_BACKEND`.
4. Pin the library to the folder in `tools/ci/check_layer.py`.

`PhysicsBackend.h` and the class declaration in `src/backends/jolt/JoltWorld.h` are written from `RigidWorld.h` by
`python3 tools/physics/gen_physics_backend.py` (`--check` fails when they are out of date): add a function to `RigidWorld.h`, run
the script, implement it. The engine's own tests (`khy_tests`, the `Rigid*` suites) are the conformance suite;
`tests/test_physics_golden.cpp` pins the Jolt backend's results bit for bit. `convexHullTriangles` (the end of `RigidWorld.h`) is a free
function the active backend defines too.

## Write a UI backend (game UI)

Every menu, HUD, lobby, editor UI tab and script card talks to the engine's UI types, never to RmlUi. All of RmlUi is in
`engine/src/backends/rmlui/`; `tools/ci/check_layer.py` fails when any other file includes an RmlUi header or names `Rml::`
(forward declarations count), and `tools/ci/test_check_layer.py` pins that the list is empty.

What a backend implements:

1. **`khy::ui::Element` and `khy::ui::Document`** (`khy/ui/Element.h`, today `RmlElement.cpp`). They are handles, like pointers:
   cheap to copy, empty when a lookup found nothing, `const` is about the handle. An element has an id, a tag, attributes, style
   properties (`setProperty` returns false for one the library does not take), markup and text, classes, a parent and children
   (`add(tag)`, `remove`), its box in UI pixels (`box(Area)`, `edges(Area)`, the CSS box model), form values, scrolling, focus,
   `animate(property, to, seconds, Curve, Ease)`, and `listen(event, fn)` that returns an id for `unlisten`. A listener must stop
   by itself when its element goes (RmlUi's backend frees them in `rml::collectListeners`, once a frame). A document can show,
   hide, come to the front or back, close, and tell its source, title, view size and dp ratio.
2. **`<draw>` and `Element::onDraw(Mesh&)`**: an element that draws triangles each frame (the graph editor's wires). The backend
   registers the tag and turns `Mesh` (points in the element's own pixels, colours 0..1) into the library's geometry.
3. **`khy::ui::Page`** (`khy/ui/Page.h`, today `RmlPage.cpp`): declared values (`Value`: bool, number, text, lists, objects),
   handlers by event name with their arguments (`pick(3, 'red')` gives `[3, "red"]`), `onChange` for inputs that write back, and
   the same element calls by id. A value change shows next frame.
4. **`UiModule`** (`src/backends/rmlui/UiModule.cpp`): starts and stops the library, lays out and draws every frame, feeds it input
   (`onInput`), and gives the engine `load(path)`, `loadText(markup, name)`, `documents()`, `running()`, `hovered()`, `focused()`,
   `size()`. `native()` hands the library's context to the backend's own files only (`rml::context` in `RmlBackend.h`).
5. **The screen reader tree** (`khy/UiAccess.h`): the backend builds `AccessTree` from its pages (`RmlAccess.h`, `UiAccess.cpp`).

The markup is the one thing a backend brings with it: games ship `.rml` and `.rcss` today, so a new library needs a converter or
its own files beside them. Swap the folder's files in `engine/CMakeLists.txt`. The conformance suite is `khy_tests` (the `Page*`,
`UiElement*`, `DemoPanel*`, `MenuFit*`, `UiAccess*` suites) plus the screenshots in the TEST sheet of task 221.

To add an engine call a module needs (say `Element::offsetParent`): declare it in `khy/ui/Element.h` in plain words, implement it in
`RmlElement.cpp`, and use it. Never reach past the facade with `native()` outside the backend folder.

## Write a window and input backend

Everything is in `engine/src/backends/sdl/`. The window library turns its events into `khy::InputEvent` (`InputEvent.cpp`, `toInputEvent`:
keys, text, mouse, pad, joystick, touch, window focus and resize, dropped files, with the system's timestamp) and implements the `Window`
helpers (`Window.cpp`: mouse capture, size, held keys and modifiers, text input, the file dialog, injected events), the device list
(`InputDevices.cpp`, `PadReader.*`), the virtual pads for tests (`VirtualPad.cpp`) and the OpenGL context (`GlFrame.cpp`). The operating
system services (`khy/Platform.h`: environment, clipboard, open a URL, start a program, the clock) are `src/platform/desktop/`. No other
engine file includes SDL (the layer check fails on one), apart from the pending list above.
Key, pad button and pad axis numbers are `khy/InputKeys.h`, generated by `tools/input/gen_keys.py` with a `static_assert` per name
against the library's numbers: for a library with other numbers, change the generator's table and the asserts become the mapping.


## Write a tool UI backend (editor and developer panels)

Everything the editor and the F1 panels draw goes through `khy/Gui.h` (namespace `khy::gui`). Its calls are Dear ImGui's, renamed
to the engine's style (`ImGui::SliderFloat` is `gui::sliderFloat`, `ImGui::GetCursorScreenPos` is `gui::cursorScreenPos`) and typed
with the engine's types: `glm::vec2`/`vec4` for points, sizes and colours, `uint32_t` colours packed like `khy::ui::rgba`,
`khy::Key` and `khy::MouseButton` for input, plain `int` flags from the named numbers in the header (`gui::WindowFlags::NoTitleBar`).
No file outside `engine/src/backends/imgui/` includes `imgui.h`, `imgui_internal.h` or `ImGuizmo.h`: `tools/ci/check_layer.py`
fails on one, with no allowlist (the `PINS` table).

The ImGui backend is these files:

| File | What it does |
|---|---|
| `GuiImGui.cpp` | every `khy::gui` call, one line each; the docking queries (`gui::dock`), the text box hooks, `gui::gizmo` on ImGuizmo |
| `GuiFlagChecks.inc` | a `static_assert` per flag: an ImGui update that moves a number fails to compile here, never in a panel |
| `ImGuiTypes.h` | the conversions (`iv`/`gv` for vectors, `imFont`, `imguiKey` from `khy::Key`) |
| `DebugUi.cpp` | the host (`DebugUi.h`, in `src/backends/render/vulkan/` because it takes Vulkan handles): context, ImGui's Vulkan/GL renderers, frame begin and end, the layout file, and the window side on the engine's own `Window` and `InputEvent` (keys, mouse, typed text, focus, pointer shapes, clipboard through `khy::platform`, the window's text input while a field is typed in). It includes no window library, so the SDL backend can change under it |
| `EditorUi.cpp` | `khy/EditorUi.h`: the five themes, the fonts with their icon ranges, the icon widgets and tooltips |
| `TooltipAudit.cpp` | ImGui's item hooks for the editor's tooltip audit (`khy/TooltipAudit.h`) |
| `test_editor_ui.cpp` | the backend's own test (fonts, theme contrast, `ui::line` pixels), built into `khy_tests` |

To put another immediate-mode library behind the tools:

1. Make `engine/src/backends/<library>/` and implement every function in `khy/Gui.h`, `khy/EditorUi.h` and `DebugUi.h`.
   Keep the meaning: `begin` is paired with `end` even when it returns false, `beginChild`/`endChild` the same; ids come from the
   label after `##`; a flag your library lacks is ignored, not an error. `gui::dock` and `gui::gizmo` may return false or do
   nothing when the library has no docking or handles: the editor then shows floating panels and no handles.
2. Swap the file list in `engine/CMakeLists.txt` (`src/backends/imgui/*.cpp`) and the library targets in the root `CMakeLists.txt`.
3. Add the new folder to `PINS` in `tools/ci/check_layer.py`, so the library stays inside it.
4. Run `khy_tests`, then open the editor and go through every view (Scene, Code, Graph, Procedural, Animation, Assets, UI) and
   the F1 panels: the panels call only `khy::gui`, so what draws the same on both backends is done.

Keys reach the tool UI as `khy::Key`, which names the key's place on the keyboard (US layout): Ctrl+Z is the key where Z is on a
US keyboard, also on AZERTY.

When a panel needs something `khy/Gui.h` does not have, add it there and in the backend (one line in `GuiImGui.cpp`); never
include the library in the panel.

## Write a render backend

Everything that draws talks to the render hardware interface (`khy/rhi/`), never to Vulkan. Vulkan and VMA are included only in
`engine/src/backends/render/vulkan/`; `python3 tools/ci/check_layer.py` counts the Vulkan names and backend includes each other file
still has (`render_backend` in `tools/ci/layer_allowlist.json`), and a count may only go down.

A UI library's own Vulkan renderer (RmlUi's render interface, ImGui's host) lives with that library in a `vulkan/` folder of its
backend (`src/backends/rmlui/vulkan/`, `src/backends/imgui/vulkan/`): those folders may name both, and a second render backend
adds a sibling folder beside them.

What a render backend implements:

1. `rhi::Device` (`khy/rhi/Device.h`): `createBuffer` (with `Memory::Device` or `Upload`, usage bits such as `kStorageBuffer`,
   `kIndirect`, `kRayInput`; `gpuAddress()` when the hardware traces rays), `createSampler`, `createShaderModule`,
   `createBindGroupLayout` / `createBindGroup` / `writeBindGroup` / `releaseBindGroup`, `createGraphicsPipeline`,
   `createComputePipeline`, `waitIdle`, `maxPushConstantBytes`. Handles (`BindGroup`, `BufferRef`, `TextureRef`, `RenderPassRef`)
   are plain 64-bit numbers: the backend decides what they mean.
2. `rhi::CommandList` (`khy/rhi/CommandList.h`): bind a pipeline and groups, push constants, draw (also indexed and indirect),
   dispatch, `copyBuffer`, `fillBuffer` and `barrier(after, before)` with the engine's stage bits (`kComputeWrite`,
   `kVertexRead`, `kTransferWrite`, ...). One barrier call is one memory barrier; keep it that cheap.
3. `khy::Renderer` (`khy/Renderer.h`): the frame (begin, the scene pass, the overlay pass, present), sizes and viewports,
   `scenePass()` / `shadowPass()` / `overlayPass()` as `RenderPassRef`s that pipelines are made for, and the GPU zones the
   profiler shows.

How a module uses it (`src/modules/ParticleModule.cpp` is the short model): it makes buffers, a bind group layout, a group and a
compute pipeline from `app.gpu()` in `init`; in `onCompute(const ComputeContext&)` it binds, pushes, dispatches and calls
`list.barrier(rhi::kComputeWrite, rhi::kVertexRead)`; in `render(const RenderContext&)` it draws with `*ctx.list`. A
`khy::Pipeline` is made with `app.gpu()` and `app.scenePass()`.

To check a backend: `khy_tests` (the `Rhi*` suites are the conformance tests for device and command list, the rest render real
frames), then the demos the TEST file of each render bundle lists (water, particles, split-screen racing, physics, bodies lab,
jiggle, cloth, crowd) with pixel diffs and frame times against Vulkan.

4. The device's housekeeping on `rhi::Device`: `name()` (the GPU's name), `usedMemoryMb()`, `collectUploads()` once a frame,
   `savePipelineCache()` and `pipelineStats()`. The defaults do nothing, so a new backend can start without them.

**Application's two halves.** `src/Application.cpp` is the game loop: modules, input, settings, the benchmark, the replay. It
reaches the renderer only through `khy::Renderer` (`renderer()`) and `rhi::Device` (`gpu()`). The Vulkan half,
`src/backends/render/vulkan/ApplicationVulkan.cpp`, starts the device (`startVulkan`, `startVulkanResources`), draws the frame
(`drawVulkanFrame`: views, shadows, lighting and every module's draws) and owns the passes. Application's backend objects are
`BackendPtr<T>` members: they are deleted in that file, so the header and the game loop need only the type's name. A second
render backend writes its own `Application<Backend>.cpp` with the same functions.

Still in the Vulkan folder's reach: `khy::Texture` and the sky (they take the Vulkan device), the model module's texture
upload, the RmlUi and ImGui renderers (moving into their `vulkan/` folders) and the editor modules that include `DebugUi.h`.
`check_layer.py --report` shows the current list.
