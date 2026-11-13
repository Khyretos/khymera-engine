# games

The games made with the engine. Each folder is one game with its own
README and `game.json`; the build puts the programs in `bin/games/`.

| Game | What it is |
|---|---|
| `showcase/` | `kke_demo`: a walkable course where every spot shows one part of the engine. With the editor open it is `kke_editor`. |
| `template/` | The starting point for your own game (`tools/new_game NAME` copies it). |
| `first_lua_game/` | A small game written only in Lua, run by `kke_demo`. |
| `biomes/` | A camera flight through three landscapes. |
| `character_creator/` | Make a person with sliders. |
| `climb_race/` | A speed-climbing race up a generated mountain face. |
| `cookbook/` | The C++ half of the [cookbook](../docs/cookbook/index.md) recipes. |
| `duel/` | A one-on-one fist fight in a boxing ring. |
| `goblin_horde/` | Hold a fort against waves of goblins. |
| `party/` | Short minigames for friends on one screen. |
| `pet_companion/` | You and your dog in a garden. |
| `platoon/` | A squad of six on a training ground. |
| `racing/` | Five kinds of race on vehicle physics. |
| `rollback_fight/` | A side-on fighting game with rollback netcode. |
| `sandbox/` | A toy box over your own asset packs. |
| `tennis/` | Singles and doubles on a hard court. |
| `command_kit/` | Not a game: the order-giving library that `pet_companion` and `platoon` share. |

`my_games.cmake` lists the games you make with `tools/new_game` (one line each).
Feature demos are in [demos/](../demos/README.md); the whole map is
[docs/WHERE_IS_WHAT.md](../docs/WHERE_IS_WHAT.md).
