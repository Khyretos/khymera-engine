# Khymera Character Creator: src/

The C++ of Khymera Character Creator. It uses only the engine's API (`khy/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `main.cpp`: The character creator on its own (khy::CharacterCreatorModule,
