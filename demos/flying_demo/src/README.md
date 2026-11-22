# Flying: src/

The C++ of Flying. It uses only the engine's API (`kke/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `Combat.cpp`: (no summary line yet)
- `Combat.h`: Planes touching each other, bullets, and the town the Dogfight mode
- `Course.cpp`: (no summary line yet)
- `Course.h`: The island the Flying demo happens over, and its ring course
- `Damage.cpp`: Collisions, damage and the Dogfight's guns (README.md "Collisions and
- `Flight.cpp`: (no summary line yet)
- `Flight.h`: The flight model of the Flying demo (README.md "How a plane flies"):
- `FlyNet.cpp`: (no summary line yet)
- `FlyNet.h`: The Flying demo online (README.md "Online", docs/NETWORKING.md): what
- `FlyingModule.cpp`: The flight (README.md "How it works"): the start, the countdown, every
- `FlyingModule.h`: (no summary line yet)
- `Hud.cpp`: The HUD (RmlUi, ui/flying_hud.rml): each player's panel in a corner of
- `Net.cpp`: Online (README.md "Online", docs/NETWORKING.md), like Climb Race:
- `Planes.cpp`: The planes (README.md "The plane"): Synty's POLYGON Stunt Plane when
- `Players.cpp`: Players (README.md "Controllers" and "The start menu"): the actions and
- `Stunts.cpp`: (no summary line yet)
- `Stunts.h`: Stunt scoring for the Flying demo's Stunts mode (README.md "Stunts"):
- `World.cpp`: The island, the sea and the rings (README.md "The island and the
- `main.cpp`: Flying: stunt planes over a generated island. Race through rings,
