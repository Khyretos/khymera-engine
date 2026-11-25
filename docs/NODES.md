# Game nodes

The node editor can build a small game without any Lua. Every node below is a
labelled function of the `node` Lua table (`engine/src/GameNodes.cpp`), so a
saved graph is ordinary Lua after `compileGraph`.

## How a saved graph joins the game

- Save a graph as `graphs/<name>.graph.json` inside the project folder.
- `ScriptModule::scanGraphs` compiles every graph in that folder and loads it
  like a script, under the source name `<name>.graph.json`.
- With hot reload on (dev builds) an edited graph reloads by itself.
- A graph that does not compile is reported with its node, never loaded halfway.
- File reads go through the isolation guard (see `ISOLATION.md`).

## A model owns a graph

Set `owner` in the graph file (the editor name of a model, such as the
mannequin). Each event then starts with `me = node.owned("<name>")`, so graph
variables are kept per owner. A graph with no owner is shared (variable key 0).

## Nodes

| Group | Node | Does |
|---|---|---|
| Event | Every frame | Runs about 60 times a second; pin Seconds is the last frame time |
| Keys | Key is held down / Key was just pressed | Yes or no for one key |
| Keys | Walk direction (W A S D) | A place: across, up, along (keys or left stick) |
| Values | Across / Up / Along of a place, Length of a place, Turn towards | Split a place into numbers |
| Make | Make a box / Make a ball | Solid shapes with place, size, colour |
| Models | Load a model, Show a model, Play animation, Where is the model, Move a model | Model use |
| Camera | Camera looks from, Camera follows, Camera back to the player | Camera control |
| Lists | A new empty list, Add to a list, Item of a list, How many in a list | List type |
| Flow | For each | Runs its chain once per item of a list |

Variable types now include model, instance (a shown copy) and list.

## Not covered yet

2D (`twod`) and UI (`ui`) nodes; editing variables and block pins in the
Node Graph tab (gap notes G20 to G23).
