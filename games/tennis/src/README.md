# Tennis: src/

The C++ of Tennis. It uses only the engine's API (`khy/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `Ball.cpp`: (no summary line yet)
- `Ball.h`: (no summary line yet)
- `Bench.cpp`: The busiest case (KHY_TENNIS_BENCH=singles or doubles): a showcase and a
- `Bot.cpp`: (no summary line yet)
- `Bot.h`: The CPU player (pure logic, no engine: tests/test_tennis.cpp checks its
- `Center.cpp`: The sport center (README.md "The sport center"): everyone at this screen
- `Court.cpp`: (no summary line yet)
- `Court.h`: A tennis court's measurements and the sport center's layout (pure data,
- `Hud.cpp`: The HUD (khy::ui::Page, ui/tennis_hud.rml): the scoreboard top right (who
- `Lobby.cpp`: The start menu (khy::LobbyModule): players join with A and pick a name
- `Marks.cpp`: What helps you read the ball: a soft shadow on the court straight under
- `Net.cpp`: Tennis online (README.md "Online", NetTennis.h): player 1 sets Online
- `NetTennis.cpp`: (no summary line yet)
- `NetTennis.h`: Tennis online (README.md "Online", docs/NETWORKING.md): what goes over
- `Netting.cpp`: (no summary line yet)
- `Netting.h`: The net as a thing that gives (task 199, Kees: "a real net"): pure maths,
- `Play.cpp`: The match: serving, moving, hitting, and the umpire (Rules.h) deciding
- `Replay.cpp`: Replays: the last seconds of a match are kept, one frame per fixed step
- `Rules.cpp`: (no summary line yet)
- `Rules.h`: Tennis rules (pure logic, unit-tested in tests/test_tennis.cpp): the
- `Scene.cpp`: The sport center (Court.h's layout): ten courts with their lines, nets,
- `Shot.cpp`: (no summary line yet)
- `Shot.h`: Where a ball goes (pure maths, unit-tested in tests/test_tennis.cpp):
- `Strings.cpp`: (no summary line yet)
- `Strings.h`: A racket's strings: FEMFX elastic, like the ball.
- `TennisModule.cpp`: (no summary line yet)
- `TennisModule.h`: (no summary line yet)
- `main.cpp`: Tennis: a FEMFX rubber ball, a CPU opponent or friends on one screen,
