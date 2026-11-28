# Khymera Audio Demo: src/

The C++ of Khymera Audio Demo. It uses only the engine's API (`kke/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `AudioDemoModule.cpp`: (no summary line yet)
- `AudioDemoModule.h`: (no summary line yet)
- `main.cpp`: Every case the audio engine handles, one station each: rooms, walls,
