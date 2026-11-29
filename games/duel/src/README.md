# Duel: src/

The C++ of Duel. It uses only the engine's API (`khy/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `DuelModule.cpp`: The duel: a one-on-one fist fight, best of three rounds, on khy::Combatant's rules
- `DuelModule.h`: DuelModule: the fighters, the rounds and the HUD of the one-on-one fist fight
- `Hud.cpp`: The fight HUD (RmlUi, ui/duel_hud.rml): both corners' health and stamina
- `SparringBot.cpp`: The sparring bot: tactics from the engine AI core (data/boxer.yml), reflexes timed here
- `SparringBot.h`: SparringBot: the red corner when nobody plays it (khy::ai tactics, local reflexes)
- `main.cpp`: Duel: a one-on-one fist fight in a ring against a sparring bot or a
