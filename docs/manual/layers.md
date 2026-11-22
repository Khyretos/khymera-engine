# Layers and backends

The engine has three layers. A game only ever touches the top one.

```
  your game / demo        main.cpp, modules, Lua, RML        includes only  kke/...
  ------------------------------------------------------------------------------
  the engine API          engine/include/kke/                Key, InputEvent, Window, ui::Page,
                                                              RigidWorld, AudioBackend, ITransport ...
  ------------------------------------------------------------------------------
  backends                engine/src/...                     SDL, Jolt, miniaudio, ENet, RmlUi,
                                                              ImGui, Vulkan (GL ES), Box2D, Lua
```

**Why.** A library update, or replacing one library by another (Jolt by Box3D, RmlUi by another UI toolkit, ENet by
another transport), must never force a rewrite of a game. Third parties can also write a backend without touching games.

**The rule, enforced.** `python3 tools/ci/check_layer.py` fails when a game or demo includes a third-party header.
Files not yet moved are in `tools/ci/layer_allowlist.json`, which only ever shrinks (`--report` shows what is left,
`--update` after you remove one).

## Which library is behind which part

The table, the interface headers and "how to write a backend" are in [BACKENDS.md](../BACKENDS.md). In short:

| Subsystem | A game uses | Backend today |
|---|---|---|
| Input | `kke/InputKeys.h`, `kke/InputEvent.h`, `Module::onInput` | SDL |
| Window | `kke::Window` (size, fullscreen, mouse capture, injected input) | SDL |
| Audio | `kke/AudioBackend.h`, `AudioModule`, the `audio` Lua table | miniaudio |
| Network | `kke/net/Transport.h` (`ITransport`), `NetModule` | ENet (also WebSocket, loopback, secure) |
| Physics | `kke/RigidWorld.h`, `RigidBodyModule` | Jolt; Box2D for 2D |
| UI (players) | `kke/ui/Page.h`, `UiModule`, `.rml`/`.rcss` files | RmlUi |
| UI (developers) | `kke/ui/Overlay.h`, debug panels | ImGui (the editor and panels only) |
| Render | `Renderer::size()`, `kke/rhi/*` | Vulkan; GL ES planned ([plans/rhi.md](../plans/rhi.md)) |
| Scripting | the Lua tables ([API](../reference/lua-api.md)) | Lua 5.5 |

## The shape of a good interface

Rules the engine follows when it makes one (Kees, 2026-11-21):

- **Keep it simple.** One small interface per subsystem, one backend that implements it, nothing else knows the library.
- **Copy what people know.** Input events are named like SDL's, minus the prefix, so what you know carries over.
- **Short, plain names** that say what the thing does.
- **Enums for every choice** (keys, pad buttons, event types, scene moods); a setting a player may change lives in **data**
  (`settings.json`, the key bindings file), never in a backend.
- **Everything autocompletes** in the editor's code tab, because the API index is made from the code.
- **Fail soft.** A backend that cannot do something (no sound card) says so and returns false; the game runs without it.
- `glm` stays as the engine's maths library.

## Writing a backend (the model: audio)

1. Read the interface header; it lists everything a backend must do and which thread calls it.
2. Make `engine/src/backends/<subsystem>/<Library>Backend.cpp`. It is the only file that includes the library.
3. Implement every method and the `make...` factory functions.
4. Replace the shipped file in `engine/CMakeLists.txt` and link your library there.
5. Run `kke_tests`: a new backend needs the same results.

The per-subsystem "write a backend" pages (`docs/backends/<subsystem>.md`) are written by the engine layering work (task 221);
this page and BACKENDS.md link to them as they land.

## What is not behind the layer yet

`check_layer.py --report` is the truth. At this writing games still include SDL in 21 files, RmlUi in 28 and ImGui in 6;
the public headers still expose SDL (10 files), RmlUi (7), ImGui (2) and Vulkan (40). Those numbers fall as the porting
threads finish (task 223), and the allowlist is the list of what is left.
