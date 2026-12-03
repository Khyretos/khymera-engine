# Battle Test: src/

The C++ of Battle Test. It uses only the engine's API (`khy/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `main.cpp`: the list of modules, the starter game's (the player's body is the shared `khy_player`).
