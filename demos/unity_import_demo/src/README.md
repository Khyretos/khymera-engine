# Khymera Unity Import Demo: src/

The C++ of Khymera Unity Import Demo. It uses only the engine's API (`khy/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `CloseUp.cpp`: (no summary line yet)
- `CloseUp.h`: The Unity import demo's close-up of an animal's head (KHY_UNITY_CLOSE=1,
- `UnityImportDemoModule.cpp`: (no summary line yet)
- `UnityImportDemoModule.h`: (no summary line yet)
- `UnityStore.cpp`: (no summary line yet)
- `UnityStore.h`: The Unity Asset Store library (assets/unity-store/<pack>/, unpacked by
- `main.cpp`: Kees's Unity Asset Store packs as the engine reads them: clips on their own
