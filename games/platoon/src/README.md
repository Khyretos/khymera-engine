# Platoon: src/

The C++ of Platoon. It uses only the engine's API (`khy/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `PlatoonModule.cpp`: the game: squad and enemies as AI agents, orders, formations, cover, shots, camera, rules
- `PlatoonModule.h`: PlatoonModule: soldiers, cover objects, selection and the order host
- `main.cpp`: Platoon: a squad on a training ground; select soldiers and order them with the
