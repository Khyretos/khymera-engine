# Rollback Fight: src/

The C++ of Rollback Fight. It uses only the engine's API (`kke/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `Draw.cpp`: The fighters as boxes posed from the fight's state, the stage, the hit
- `Hud.cpp`: The HUD (RmlUi, ui/rbf_hud.rml): health, rounds won, the clock, the
- `RollbackFightModule.cpp`: (no summary line yet)
- `RollbackFightModule.h`: Rollback Fight (games/rollback_fight/README.md): a one-on-one fighting
- `Sim.cpp`: (no summary line yet)
- `Sim.h`: The whole fight as plain integers (games/rollback_fight/README.md): what
- `main.cpp`: Rollback Fight (README.md): a one-on-one fighting game online with
