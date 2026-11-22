# Platoon: src/

The C++ of Platoon. It uses only the engine's API (`kke/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `PlatoonModule.cpp`: (no summary line yet)
- `PlatoonModule.h`: (no summary line yet)
- `main.cpp`: Platoon: a squad on a training ground; select soldiers and order them with the
