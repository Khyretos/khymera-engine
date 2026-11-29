# Khymera Melt Demo: src/

The C++ of Khymera Melt Demo. It uses only the engine's API (`khy/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `MeltDemoModule.cpp`: (no summary line yet)
- `MeltDemoModule.h`: (no summary line yet)
- `main.cpp`: Lava poured onto a meltable block: khy::ParticleFluid + khy::MeltVolume.
