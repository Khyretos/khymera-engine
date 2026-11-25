# Add or migrate a backend module (a "Lego piece")

This guide is for someone who has never seen this engine, including a small local model. Follow it in order. Do one numbered
step, check it, then do the next. When a step says "stop", stop and read the named file before you go on.

It builds on [BACKENDS.md](BACKENDS.md) (what each subsystem looks like today). This page is the **procedure**: which files to
make, what to put in them, how to prove they work.

> Paths below are the ones after the task 221 bundles (RmlUi, ImGui, SDL) are merged. Where the older tree still differs, the
> text says so.

## 0. The five rules

1. **Games and the engine's own modules talk only to the engine layer** (`kke/...` headers). A library header (SDL, Jolt, Box3D,
   RmlUi, ImGui, Vulkan, miniaudio, ENet) is included in **one backend folder and nowhere else**.
2. **The engine layer speaks the engine's words**: glm vectors, `uint32_t`, `std::string`, plain enums. Never a library type in a
   `kke/` header, not even as a pointer or a forward declaration.
3. **Keep it small.** The interface has what a game needs, no more. A new call must be wanted by something that exists.
4. **Never silence a check.** No new warnings, no entry in an allowlist, no skipped test. The allowlists only shrink.
5. **Prove it.** A backend is done when the tests pass and you have run something that uses it and saved the evidence (step 9).

## 1. What a Lego piece is

```
 game / demo / editor / Lua      <- uses only kke/... (the engine layer)
        |
 kke/<Interface>.h               <- the engine's words, no library types
        |
 engine/src/backends/<library>/         <- the ONLY place the library is included
        |
 the library (Jolt, Box3D, SDL ...)
```

Swapping a piece means: write a second backend folder that implements the same interface, change which folder the build uses, and
nothing above the line changes. If you have to change a game to make your backend work, the interface is wrong: fix the
interface, not the game.

## 2. Find the interface you implement

| Subsystem | The interface (read it first) | Backend today | Real example to copy |
|---|---|---|---|
| Physics (3D) | `kke/PhysicsBackend.h`: `PhysicsBackend` (written from `kke/RigidWorld.h`, which games call) | `engine/src/backends/jolt/JoltWorld.cpp` (`class JoltWorld`) | Jolt; the second backend goes in its own folder beside it |
| Audio | `kke/AudioBackend.h`: `AudioOutput`, `AudioInput`, a decoder, bundled as `AudioBackend` and registered by name | `engine/src/backends/miniaudio/MiniaudioBackend.cpp` (browser: `backends/webaudio/`), registry `engine/src/backends/AudioBackends.cpp` | miniaudio (smallest, start here to learn the shape) |
| Network | `kke/net/Transport.h`: `ITransport`; `kke/net/TransportRegistry.h` | `engine/src/backends/enet/EnetTransport.cpp` | chosen by name at run time, like physics and audio |
| Window and input | `kke/Window.h`, `kke/InputEvent.h`, `kke/InputKeys.h`, `kke/Platform.h` | `engine/src/backends/sdl/` and `engine/src/platform/desktop/` | SDL (task 221, bundle `task221-sdl-backend`) |
| Game UI | `kke/ui/Element.h`, `kke/ui/Page.h`, `kke/UiAccess.h`, `UiModule` | `engine/src/backends/rmlui/` | RmlUi (bundle `task221-rmlui`) |
| Tool UI (editor, F1 panels) | `kke/Gui.h`, `kke/EditorUi.h`, `kke/DebugUi.h` | `engine/src/backends/imgui/` | ImGui (bundle `task221-imgui-backend`) |
| Render | `kke/rhi/*` | `engine/src/rhi/Vulkan*` | see `docs/plans/rhi.md`; not a first piece |

Read the header of your subsystem end to end now. Write down, in a scratch file, a list of **every** function and type in it. That
list is your to-do list: each one must exist in your backend (an unsupported one returns false or a safe default, see step 5).

## 3. Folder layout

```
engine/
  include/kke/<Interface>.h                 the engine layer: already exists for every subsystem above
  src/backends/<library>/                   your backend, one folder (jolt, miniaudio, enet, sdl, rmlui, imgui: one per library)
      <Library>Thing.cpp                    implements the interface (this is where the library is included)
      <Library>Types.h                      private conversions: glm <-> library types (not in include/)
      <Library>FlagChecks.inc               optional: one static_assert per library constant you rely on
  CMakeLists.txt                            the file list that picks which folder is built
tests/
  test_<area>_<library>.cpp                 your own tests, listed in tests/CMakeLists.txt
tools/ci/check_layer.py                     the rule that keeps the library inside the folder
docs/BACKENDS.md                            one paragraph for your piece
```

Rules for the folder:

- Everything that includes the library goes in it. Helper headers that include the library are **private** (not under
  `engine/include/`).
- A file outside the folder never includes anything from the folder.
- Name files after what they do and the library (`Box3dWorld.cpp`, not `Impl2.cpp`).

## 4. Step by step

**How to find a place in a file: use `find`, never page; to see which names a file defines, use `symbols <file> [word]`.** `find <text> [file or folder]` answers `file:line` for every match
(for example `find KKE_ENABLE_JOLT engine/CMakeLists.txt`: the line numbers come back at once). Then `read` that file with `start`
(a few lines before the match) and `count` (about 40). A file is long: reading it from the top in blocks wastes your whole
budget. To change a few lines of a file use `edit` (the old text, then the new text) or `insert`; `write` replaces the whole file and is refused when it would lose most of a long one. To run a check use `check layer` (never `run`). If a read says CUT, it tells you the line to go on from; if you read the same file a few times, you are paging: stop and `find`.

### Step 1: read, then list

Read the interface header and the existing backend's folder (`files engine/src/backends/jolt`). Open the existing backend's biggest
file and `find` where each interface function is implemented (for example `find ::step engine/src/backends/jolt/JoltWorld.cpp`). You will mirror that, one function at a time.

### Step 2: decide how much you will support

Every interface has a **core** (must work) and **optional features** (the interface says so, for physics it is
`RigidWorld::supports(Feature)`). Write the core first. For each optional feature you leave out:

- `supports(feature)` returns `false` for it;
- the function itself still exists (the program must link) and does something safe: returns an empty result, `false`, or `kNoBody`.
- the engine and games already check `supports()` before they use a feature.

Do **not** implement cloth, vehicles, hair and so on until the core passes its tests.

### Step 3: add the library to the build

**Box3D:** the library is already fetched for you, so skip 1 and 2. Root `CMakeLists.txt` has the block "Box3D (MIT, ...)" and the
option `KKE_ENABLE_BOX3D` (default OFF); its licence is `third_party/LICENSES/Box3D-MIT.txt`. Do 3 and 4. The library's own files
(read them, they are the library's documentation) are in the build folder after the first configure with the option on:
`<build>/_deps/box3d-src/include/box3d/box3d.h` and the other headers beside it (a C API, every name starts with `b3`;
`<build>` is the folder with `CMakeCache.txt`). Files in the build folder can be read with `read`, `find` and `symbols` even when `build/` is a link to another disk (use the path as the tools print it); they cannot be written. **Nearly every function is in `box3d.h`**; `types.h` only holds the structs, enums and
ids it uses. Do not look for functions one by one in `types.h`: run `symbols <path of box3d.h>` once (add a word such as `Body`, `Shape`
or `World` to narrow it), and `find <name> <the box3d include folder>` for the rest.

For any other library:

1. In the root `CMakeLists.txt`, find how an existing backend library is fetched: `find FetchContent_Declare CMakeLists.txt`, then
   read around the lines for `JoltPhysics` or `box2d`. Copy the block for your library: pinned version or commit, license comment, options that turn off the library's
   own tests, samples and demos. Keep a copy of its licence in `third_party/LICENSES/` and add a row to `docs/DEPENDENCIES.md`.
2. Make a build **option** that turns your backend on (physics: `KKE_ENABLE_BOX3D`, default OFF, next to `KKE_ENABLE_JOLT`). The
   option that says which backend a world uses by default is `KKE_PHYSICS_BACKEND` (root `CMakeLists.txt`, default `jolt`).
3. In `engine/CMakeLists.txt`, add your folder's files in an `if(KKE_ENABLE_BOX3D)` block next to the `if(KKE_ENABLE_JOLT)` one
   (run `find KKE_ENABLE_JOLT engine/CMakeLists.txt`: the `if(KKE_ENABLE_JOLT)` blocks are listed with their lines; read about 40 lines
   from the first one), set the define the code tests (`KKE_ENABLE_BOX3D=1`, as Jolt does with
   `target_compile_definitions(kke_engine PUBLIC KKE_ENABLE_JOLT=1)`), and link the library with `target_link_libraries(kke_engine
   PRIVATE box3d)`. Keep Jolt **on**: a second physics backend is added *beside* Jolt (the rest of the physics code is built in
   the Jolt block); both are in one program and the registry picks one by name. A build with Box3D and no Jolt is not supported.
4. Configure and build **with the default** first, then with your option on:

   ```
   cmake -S . -B build/box3d -DKKE_ENABLE_BOX3D=ON      # or add -DKKE_ENABLE_BOX3D=ON to the build folder you already have
   ./kke build kke_tests                                 # the agent command; or: cmake --build <build> --target kke_tests
   ```

   The first build is long. Build only what you need (`kke_tests`, then your demo's target); do not rebuild everything for every edit.

### Step 4: teach the layer check about your library

Open `tools/ci/check_layer.py`.

1. Add the include pattern to the `LIBS` table (for example `"box3d": re.compile(r"^box3d/")`; the pattern matches the path in
   `#include <box3d/box3d.h>`).
2. Pin it to your folder: add `"box3d": ["engine/src/backends/box3d/"]` to `BACKEND_HOMES` (the engine's files may include it
   only there). Games, demos and anything else outside `engine/src/` are checked automatically: they may not include it at all.
3. Add one line to `tools/ci/test_check_layer.py` that checks your include is recognised (copy the Jolt line).
4. Run `python3 tools/ci/check_layer.py`. It must print `OK`.

### Step 5: write the backend, smallest piece first

Work in this order and **build after every item**:

1. The class or factory that creates and destroys the library's world/context. The program links; nothing is called yet.
2. The simplest read/write function (for physics: `gravity()`, `bodyCount()`).
3. One create path (physics: `add(BodyDesc)` for a Box, then Sphere, then Capsule), with the matching `remove`.
4. The step function (physics: `step(float dt)`) and the getters (`position`, `rotation`, `velocity`).
5. Queries (physics: `raycast`, `bodiesInBox`).
6. Contacts and events the interface reports.
7. Everything else in your to-do list, each either implemented or a safe stub with `supports()` false.

Conventions to keep while writing:

- Convert at the border and only there: `glm::vec3` in, library vector inside, `glm::vec3` out (one `toLib()` / `fromLib()` pair in
  `<Library>Types.h`). Check axis handedness and units (the engine is Y-up, metres, kilograms, seconds).
- No exceptions across the interface; a failure is a return value plus a log line (`log::get("Physics")->warn(...)`).
- Thread rules are written in the interface header next to each call; obey them.
- Ids are plain integers; keep a table from engine id to the library's handle, and make a stale id harmless (`exists(id)` is false).
- Do not add a global the engine can see. State lives in the backend's private `struct Impl` (`std::unique_ptr<Impl> m`).

### Step 6: selection: how the engine picks your piece

Two honest cases:

- **Chosen at build time** (window, UI): the file list in `engine/CMakeLists.txt` plus the CMake option from step 3.
  The choice lives in data you can see: the option value in the CMake preset (`CMakePresets.json`).
- **Chosen by name when the thing is made** (physics, audio, network transports): register in code and pick by a string from data.
  Physics: add `registerPhysicsBackend("box3d", ...)` in `engine/src/backends/PhysicsBackends.cpp` (inside `#if KKE_ENABLE_BOX3D`),
  then a world uses it when `RigidWorld::Settings::backend == "box3d"`, or the environment has `KKE_PHYSICS=box3d`, or the CMake
  default `KKE_PHYSICS_BACKEND` says so. `RigidWorld::backendName()` tells which one is running; the engine logs it at debug level.
  Audio: `registerAudioBackend("mine", AudioBackend{...})`, picked by `KKE_AUDIO_BACKEND=mine` or the CMake default `KKE_AUDIO_BACKEND`.
  Network:

  ```cpp
  kke::net::registerTransport("mine", [] { return std::make_unique<MyTransport>(); }); // from a module's init
  netModule.setTransport("mine");                                                     // name read from settings
  ```

  Copy that pattern if you add a piece that can be swapped while the program runs. For everything else, do not invent a new
  registry: keep to the build option.

### Step 7: tests

1. Run the **existing** suites for your subsystem against your backend. They are the conformance tests; a correct backend gives
   the same results. For physics: `RigidWorld*`, `RigidJoints*`, `RigidBreakables*` (files `tests/test_rigid_world.cpp`,
   `test_rigid_joints.cpp`, `test_rigid_breakables.cpp`).
   Ones that need an optional feature you did not implement must skip through `supports()`, not be deleted. If a test only
   fails by a small float difference, say so in the report; never loosen a test to make it pass without writing why.
2. Write your own small test file `tests/test_<area>_<library>.cpp` and list it in `tests/CMakeLists.txt`. Test at least: it
   creates and destroys cleanly, the simplest observable behaviour (a box dropped lands at rest on a static ground), and that an
   unsupported feature says `supports(...) == false`.
3. Run the whole suite once at the end: `KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1 xvfb-run -a bin/tests/kke_tests` (a build with no GPU
   skips the tests that need one). Zero failures that were not failing before you started. Run only the failing ones while you
   fix them.

### Step 8: docs

1. `docs/BACKENDS.md`: add your row to "Where each one stands" and a short "Write a ... backend" paragraph only if it adds a
   lesson the existing paragraphs do not.
2. A header comment at the top of each backend file: one paragraph, what it implements, the library and its licence.
3. If you added an engine call, document it where the interface is declared (a one-line comment in plain words) and regenerate the
   API index: `python3 tools/editor/gen_cpp_api.py` (then `--check` and `--ratchet` must pass: a new public name with no
   comment fails the ratchet).

### Step 9: evidence

Run something real on your backend and keep the proof:

1. A demo or game that uses the piece (`./kke demo <name>` or `./kke game <name>`), with a log that shows the backend name.
2. A short video or screenshots (what to look for goes in the report).
3. The test output (`N tests passed, 0 failed`) and `python3 tools/ci/check_layer.py` printing OK.

Write them into a `TEST-<task>.md` with three headings: **Where** (paths), **How to run** (exact commands), **What to look for**. Start from `tools/templates/TEST-job-sheet.md`, which carries the log check below.

## 5. The real examples, and what each teaches

| Piece | Files | What to copy from it |
|---|---|---|
| miniaudio | `engine/src/backends/miniaudio/MiniaudioBackend.cpp` (one file; the browser has `backends/webaudio/WebAudioBackend.cpp`) | the smallest complete backend: interface in `kke/AudioBackend.h`, a `miniaudioBackend()` function that returns the factories, registered by name in `AudioBackends.cpp`, "no sound card" returns false with a reason, never a crash |
| SDL (window and input) | `engine/src/backends/sdl/{Window,InputEvent,InputDevices,PadReader,VirtualPad,GlFrame}.cpp`, `engine/src/platform/desktop/PlatformDesktop.cpp`, `tools/input/gen_keys.py` | translate the library's events into the engine's `InputEvent` in one function (`toInputEvent`); engine key numbers are generated with a `static_assert` per name against the library's numbers, so a library with other numbers only changes the generator table |
| RmlUi (game UI) | `engine/src/backends/rmlui/{RmlElement,RmlPage,UiModule,UiAccess}.cpp`, `kke/ui/Element.h` | the engine invented **handles** (`Element`, `Document`) so no RmlUi type leaks; a listener must stop when its element goes; `native()` is for the backend's own files only |
| ImGui (tool UI) | `engine/src/backends/imgui/{GuiImGui.cpp,GuiFlagChecks.inc,ImGuiTypes.h,DebugUi.cpp,EditorUi.cpp}`, `kke/Gui.h` | the facade is the library's calls renamed to the engine's style with engine types, so porting a panel is mechanical (`tools/gui/port_imgui.py`); `GuiFlagChecks.inc` makes a library update fail to compile in the backend, never in a panel; `PINS` has no allowlist |
| Jolt (physics) | `engine/src/backends/jolt/JoltWorld.{h,cpp}` (about 2000 lines) and `JoltCloth.*`, registered in `engine/src/backends/PhysicsBackends.cpp` | the model for a physics backend, and for a backend chosen by name; see section 6 |
| ENet (network) | `engine/src/backends/enet/EnetTransport.cpp` (and `DirectoryNet.cpp`), `kke/net/TransportRegistry.h`, `tests/test_transport_registry.cpp` | the one piece registered and chosen by name; `checkTransportRoundTrip(server, client)` is the conformance test every transport must pass |

The pattern in all of them: **interface in `kke/`, one backend folder, the layer check pins the library to the folder, the existing
tests are the conformance suite.** When you are unsure how to do something, open the same step in the nearest example and copy its
shape.

## 6. Worked checklist: add a second physics backend (for example Box3D)

Physics is the hardest piece, so it has a ladder. Do each rung, build, run its test, and only then go up. Do not skip rungs.
Jolt stays; you **add** a backend beside it.

**Facts about the physics layer you need**

- Games call `kke::RigidWorld` (`kke/RigidWorld.h`). It makes a `kke::PhysicsBackend` (`kke/PhysicsBackend.h`) and forwards every
  call to it, so nothing above the line changes when the backend does. You implement `PhysicsBackend`.
- `PhysicsBackend.h` and `engine/src/backends/jolt/JoltWorld.h` are **written by a script** from the function declarations in
  `RigidWorld.h`: `python3 tools/physics/gen_physics_backend.py` (`--check` in CI). Never edit them by hand. To add a call, add it to
  `RigidWorld.h` (with a comment in plain words), run the script, then implement it in every backend.
- The functions of the optional groups (ragdolls, joints, characters, cloth, hair, vehicles) have do-nothing defaults in
  `PhysicsBackend`: you only override what the library can do, and `supports(Feature)` says which groups are real.
  **Everything else is pure virtual**: the compiler lists what is missing. That list is your to-do.
- `class JoltWorld final : public PhysicsBackend` (`engine/src/backends/jolt/JoltWorld.h`) is the shape to copy: a constructor
  taking `RigidWorld::Settings`, `backendName()`, the overrides, a private `struct Impl` holding all the library's state
  (so the header never includes the library), and a `make<Library>Backend(settings)` function at the end of the `.cpp`.
- Ids are `BodyId` (`uint32_t`), `kNoBody` means none. A body has a `Motion` (Static, Kinematic, Dynamic) and a `Shape` (Box,
  Sphere, Capsule, ConvexHull, Mesh, HeightField, Compound). Describe a body with `BodyDesc` and create it with `add(desc)`.
- `convexHullTriangles` (end of `RigidWorld.h`) is a free function that Jolt's `JoltWorld.cpp` defines. Jolt always stays in the
  build, so you do not define it again; call it if you need hulls.
- The engine's tests drive physics only through `RigidWorld`, so if your backend behaves, the tests pass. To run the suite on
  your backend, set `KKE_PHYSICS=box3d` in the environment (tests that build a `RigidWorld` then get it).

**The ladder**

1. **Skeleton**: `engine/src/backends/box3d/Box3dWorld.h/.cpp` with `class Box3dWorld final : public PhysicsBackend`, every pure
   virtual implemented as a stub (`return {}` or nothing), `supports()` false for everything, `backendName()` returning
   `"box3d"`, `makeBox3dBackend`, the CMake block, the registration, the `check_layer.py` pin. The program links and starts; many
   `RigidWorld*` tests fail with `KKE_PHYSICS=box3d` (expected) and **all pass with the default**. Commit point.
2. **Rung A, a falling box**: the constructor (world, gravity, threads from `Settings`), `add` for `Shape::Box`, `Motion::Dynamic`
   and `Static`, `step`, `position`, `rotation`, `exists`, `bodyCount`, `remove`. Test: `RigidWorld.BoxFallsAndRestsOnTheGround`.
3. **Rung B, more shapes and bulk**: Sphere, Capsule, `remove(span)`, `velocity`, `setVelocity`, `addImpulse`, `addVelocity`,
   `setTransform`, `mass`, `centerOfMass`, `isActive`/`activeBodies`/sleeping. Tests: `ManyBodiesGoInOneCall`,
   `ManyBodiesSleepWhenSettled`, `BodiesSwitchBetweenDynamicAndKinematic`.
4. **Rung C, queries**: `raycast`, `bodiesInBox`, the oriented-box query. Test: `RaycastHitsTheGround`.
5. **Rung D, contacts**: `takeContacts` (materials, impulses). Those feed sounds and effects.
6. **Rung E, static level**: `Mesh` and `HeightField` bodies, `staticTriangles`. Tests: `StaticTriangleMeshCollides`,
   `TerrainHeightFieldMatchesTheTerrain`.
7. **Rung F, determinism**: `stateHash` must be bit-for-bit repeatable run to run. Test: `StateHashFollowsTheSimulationBitForBit`.
   (A different value from Jolt's is fine; the same twice is required.) `tests/test_physics_golden.cpp` pins **Jolt's** value only.
8. **Rung G, the rest, only if the library can**: joints, characters, ragdolls: override them and make `supports` say true. Everything
   left out stays at the do-nothing default and says false.

**What a bowling demo needs** (it is the proof of the whole guide): a static lane (Box, Static), ten pins (Capsule or Box, Dynamic, with a
mass), a ball (Sphere, Dynamic, `addVelocity` to throw), friction and restitution from `BodyDesc`, `position`/`rotation` every
frame to draw, and `isActive`/`velocity` to count pins that fell. That is rungs A to C only. Run it with the backend chosen by name:
`KKE_PHYSICS=box3d ./kke demo <name>`. If the demo needs anything higher, the interface is missing a call: add it in `RigidWorld.h`
(step 5 rules, then the script), do not reach into the library from the demo.

**Done means**: `check_layer.py` OK with `box3d` pinned and `gen_physics_backend.py --check` OK, the rung tests above pass with
`KKE_PHYSICS=box3d`, the default (Jolt) build still passes everything, the bowling demo runs with `RigidWorld::backendName()` showing
`box3d`, and there is a video.

## 7. If you are stuck

- A compile error mentions a library type in a `kke/` header: it leaked. Move the type into the backend folder and change the
  header to engine words.
- The layer check names a file: that file includes the library. Move the include into the backend folder (add a function to the
  interface if the file needs the behaviour).
- A test fails in a way you cannot explain: run only that test (`--gtest_filter='RigidWorld.Name'`), print the values, compare with
  the Jolt build of the same test. A different number usually means a unit (metres vs centimetres), an axis, or a missing
  conversion at the border.
- The same thing fails five times: stop and write down what you know, then ask. Do not loosen the test.
- Never edit a test to make it pass unless the test is wrong, and then say why in the report.

## 8. Final checklist (copy this into your report and tick it)

- [ ] I read the interface header and wrote the list of everything in it
- [ ] The library is included only in `engine/src/backends/<library>/` (layer check OK, library pinned, no allowlist change)
- [ ] The default backend still builds and passes everything
- [ ] The new backend builds with its option; the existing conformance suites pass or skip through `supports()`
- [ ] My own test file is listed in `tests/CMakeLists.txt` and passes
- [ ] No new warnings, no skipped checks, no loosened tests
- [ ] The backend logs its name at start
- [ ] `docs/BACKENDS.md` has my row; the API index is regenerated and `--check` passes
- [ ] A demo or game ran on it; video or screenshots and the commands are in `TEST-<task>.md` (Where / How to run / What to look for)
- [ ] Every capture's run log passed `python3 tools/ci/check_capture_log.py LOG` (no stand-in poses, no missing assets)
- [ ] Anything I could not do is listed, with the reason
