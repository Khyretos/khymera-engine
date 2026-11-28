# Khymera Jiggle Demo: src/

The C++ of Khymera Jiggle Demo. It uses only the engine's API (`kke/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `JiggleDemoModule.cpp`: (no summary line yet)
- `JiggleDemoModule.h`: (no summary line yet)
- `main.cpp`: Jiggle physics: a jelly with balls bouncing on it (kke::JellyBody) and a
