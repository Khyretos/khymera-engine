# The Cookbook Game: src/

The C++ of The Cookbook Game. It uses only the engine's API (`khy/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `Bindings.h`: The cookbook's own controls, as a C++ example of binding input
- `PhysicsRecipes.h`: Physics from C++ (docs/cookbook/physics.md): khy::RigidWorld is Jolt
- `main.cpp`: The cookbook game (docs/cookbook/): the starter template's setup plus
