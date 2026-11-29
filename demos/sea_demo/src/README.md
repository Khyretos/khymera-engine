# Khymera Sea Demo: src/

The C++ of Khymera Sea Demo. It uses only the engine's API (`kke/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `Battle.cpp`: Guns, cannonballs, damage and the enemy captains (README.md "Battle").
- `Effects.cpp`: Spray, wakes, cannon smoke, fire and splinters (README.md "Effects").
- `SeaDemoModule.cpp`: The sea demo: ships, captains, the camera, the menus (README.md).
- `SeaDemoModule.h`: (no summary line yet)
- `SeaNet.cpp`: Sailing online (README.md "Online"): a simple shared sea, no match.
- `Ships.cpp`: The ship classes and their art (Ships.h).
- `Ships.h`: The ships (README.md "Ships"): five classes from Synty's POLYGON Pirate
- `World.cpp`: The world around the ships (README.md "The world"): a fort island near
- `main.cpp`: Sea: Synty pirate ships on an open sea. Sail, change ship, fight
