# Rollback Fight: src/

The C++ of Rollback Fight. It uses only the engine's API (`khy/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `Draw.cpp`: The fighters as boxes posed from the fight's state, the stage, the hit
- `Hud.cpp`: The HUD (RmlUi, ui/rbf_hud.rml): health, rounds won, the clock, the
- `RollbackFightModule.cpp`: The rollback fighting game: two players over khy::net::RollbackLink (or a bot), replays, the HUD
- `RollbackFightModule.h`: Rollback Fight (games/rollback_fight/README.md): a one-on-one fighting
- `Sim.cpp`: The deterministic fight simulation rollback saves, loads and re-runs: no floats, no clocks, no pointers
- `Sim.h`: The whole fight as plain integers (games/rollback_fight/README.md): what
- `main.cpp`: Rollback Fight (README.md): a one-on-one fighting game online with
