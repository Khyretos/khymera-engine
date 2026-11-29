# Racing: src/

The C++ of Racing. It uses only the engine's API (`khy/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `Cameras.cpp`: The cameras. Each player has their own (Y on a controller, C on the
- `Cars.cpp`: (no summary line yet)
- `Cars.h`: (no summary line yet)
- `Controllers.cpp`: Any controller drives (Kees, 2026-09-28: "any type of controller, even a
- `Crumple.cpp`: Crumpling bodies on FEMFX (the build's KHY_ENABLE_FEMFX): each car's body
- `Damage.cpp`: Damage and effects: hits dent the body where they land and hurt the car
- `Derby.cpp`: The destruction derby: a walled dirt pen, everyone starting round the
- `Driving.cpp`: Driving: each car's Jolt vehicle, its players' pedals or its CPU
- `Hud.cpp`: The race HUD (khy::ui::Page, ui/racing_hud.rml): each player's place, lap and
- `Lobby.cpp`: The start menu (khy::LobbyModule): each player picks a name, a car, its
- `Net.cpp`: Racing online (README.md "Online", docs/NETWORKING.md): player 1 sets
- `NetRace.cpp`: (no summary line yet)
- `NetRace.h`: Racing online (docs/NETWORKING.md, games/racing/README.md "Online"):
- `Race.cpp`: The race: the tracks (tracks/*.yaml, Track.h) built into the world, the
- `RacingModule.cpp`: Racing: the module's frame (see RacingModule.h). The physics tick
- `RacingModule.h`: (no summary line yet)
- `Sound.cpp`: Engines and tyres (khy::EngineSound, docs/AUDIO.md "Engines and tyres"):
- `Track.cpp`: (no summary line yet)
- `Track.h`: (no summary line yet)
- `main.cpp`: Racing: oval races, drifting and drag on Jolt's vehicle physics, with
