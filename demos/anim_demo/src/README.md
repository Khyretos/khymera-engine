# Khymera Animation Demo: src/

The C++ of Khymera Animation Demo. It uses only the engine's API (`kke/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `main.cpp`: The animation tools side by side: a 2D blend space, rest matching and
