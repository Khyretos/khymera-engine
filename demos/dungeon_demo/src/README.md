# Khymera Dungeon by Torchlight: src/

The C++ of Khymera Dungeon by Torchlight. It uses only the engine's API (`kke/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `Coop.cpp`: Task 179: two players in the dungeon on one screen (Coop.h).
- `Coop.h`: Task 179: local co-op in the dungeon, two players on one screen.
- `Online.cpp`: Task 181: online co-op in the dungeon (Online.h).
- `Online.h`: Task 181: online co-op in the dungeon, a friend on another PC (docs/NETWORKING.md, README.md
- `main.cpp`: The dungeon by torchlight demo (README.md, task 133c): a cellar and a
