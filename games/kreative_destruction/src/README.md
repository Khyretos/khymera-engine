# Kreative Destruction: src/

The game's C++. It uses only the engine's API (`khy/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `main.cpp`: the game's modules
- `PlayerModule.cpp`, `PlayerModule.h`: the player and its Lua table `player` (walk, swing, strike, hold, pin, carry pose)
- `CarryModule.cpp`, `CarryModule.h`: carrying broken pieces, the Lua table `carry` (docs/SPEC.md M4, D-46)
