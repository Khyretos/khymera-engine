# Goblin Horde: src/

The C++ of Goblin Horde. It uses only the engine's API (`khy/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `Art.cpp`: (no summary line yet)
- `Art.h`: The art: Synty characters and props found in the asset folder (packs
- `Foes.cpp`: The horde: goblins and bosses from data/foes.yml, dressed in Goblin War
- `Heroes.cpp`: The players: who they are (picked in the start menu), how they fight
- `HordeModule.cpp`: The flow of a game of Goblin Horde: the start menu, the waves, the
- `HordeModule.h`: (no summary line yet)
- `Hud.cpp`: The HUD (RmlUi, ui/horde_hud.rml): a panel per player at this screen in
- `Net.cpp`: Online (README.md "Online", docs/NETWORKING.md). Player 1 sets Online to
- `Roster.cpp`: (no summary line yet)
- `Roster.h`: Everything in the fight that is data (data/foes.yml, heroes.yml,
- `Shots.cpp`: What flies and what bursts: arrows and bolts (the players' and the
- `main.cpp`: Goblin Horde: hold the old fort against waves of goblins (see
