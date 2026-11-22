# Duel: src/

The C++ of Duel. It uses only the engine's API (`kke/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `DuelModule.cpp`: (no summary line yet)
- `DuelModule.h`: (no summary line yet)
- `Hud.cpp`: The fight HUD (RmlUi, ui/duel_hud.rml): both corners' health and stamina
- `SparringBot.cpp`: (no summary line yet)
- `SparringBot.h`: (no summary line yet)
- `main.cpp`: Duel: a one-on-one fist fight in a ring against a sparring bot or a
