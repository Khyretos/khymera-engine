# engine

The engine library, `kke_engine`, that every game, demo, tool and test links.

| Folder | What is in it |
|---|---|
| `include/kke/` | The public headers: one per module or system (`Application.h`, `Window.h`, ...). |
| `src/` | Their implementation. |
| `shaders/` | GLSL shaders; the build compiles them into `bin/runtime/shaders/`. |
| `api/` | The Lua API as data (`kke_lua_api.json`, `lua/`): the source of the API reference and the Lua checker. |
| `schemas/` | FlatBuffers schemas (`scene.fbs`). |
| `generated/` | Files made by tools and kept in git (baked data). |
| `third_party_impl/` | The one `.cpp` file each single-header library needs (stb, cgltf). |

How a game is built from the engine's modules: the [README](../README.md); the code tour for assistants and contributors: [docs/AI_GUIDE.md](../docs/AI_GUIDE.md).
The whole map: [docs/WHERE_IS_WHAT.md](../docs/WHERE_IS_WHAT.md).
