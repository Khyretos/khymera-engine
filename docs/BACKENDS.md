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
| Network | `kke/net/Transport.h`: `ITransport` (host, connect, send, poll, stats) | ENet `EnetTransport`; WebSocket, Loopback, Secure also implement it | add an `ITransport`, pick it where `NetModule` makes one |
| Physics | `kke/RigidWorld.h` | Jolt, `src/backends/physics/jolt/` (`JoltWorld.cpp`, `JoltCloth.*`) | write `RigidWorld`'s core, say what else you do in `supports(Feature)`; swap the file set in `engine/CMakeLists.txt` |
| 2D physics | `kke/RigidWorld2D.h` | Box2D | one file, `src/RigidWorld2D.cpp` |
| Render | `kke/rhi/*` (command list, device, bind groups, pipelines) | Vulkan (`rhi/Vulkan*`), GL ES in `docs/plans/rhi.md` | rhi plan: R1i (frame context), R2. Games ask `renderer().size()` / `renderSize()` (plain numbers); the only Vulkan type a game still names is `compute(VkCommandBuffer)` in two GPU demos (jiggle, cloth) |
| UI (game) | `kke/modules/UiModule.h` | RmlUi | in progress: a UI interface so RmlUi is one backend |
| UI (tools) | ImGui in the editor and debug panels | ImGui | editor only; games never see it |

## How to write a backend (audio, as the model)

1. Read the interface header. Everything a backend must do is in it, with the thread each call comes from.
2. Make `engine/src/backends/<subsystem>/<Library>Backend.cpp`. It is the only file that includes the library.
3. Implement every method of the interface and the `make...` factory functions. Return false and a reason
   when something is missing (no sound card): the game then runs without it, it never crashes.
4. Put the file in `engine/CMakeLists.txt` in place of the shipped one and link the library there.
5. Run the tests: `kke_tests` covers the engine side, so a new backend only needs the same results.

Names follow what a thing does (`start`, `stop`, `name`), enums are used where a choice exists, and a setting
a player may change lives in data (`settings.json`, the key bindings file), never in a backend.
