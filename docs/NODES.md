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
| Models | Walk a model on the ground | A character controller made of rays: floor, walls (slides along them), steps up to 0.5 m, gravity |
| Make | Remove a box or ball, Where is the box or ball, Set box or ball speed, Put a box or ball at, Colour a box or ball, Resize a box, Resize a ball, Give a box or ball a name, Box or ball named, Make a flat floor; Make a walker, Walk a walker, Where is the walker, Walker is on the ground, Remove a walker | Undo, find and push what Make made; a walker is a character that walks on the level (character.*, docs/SCRIPTING.md "Characters"), drawn as nothing: show a model on it |
| Models | Load a model, Show a model, Play animation, Where is the model, Move a model | Model use |
| Fight | Make a fighter, Give a fighter an enemy mind, Enemy thinks, Fighter swings, Run the fight, Where is the fighter, Fighter's health | A person with a sword and shield (Side 0 yours, Side 1 enemies). An enemy mind decides by itself: walks up, circles, strikes, guards or dodges a swing it sees coming, runs when hurt (combat.brain, docs/COMBAT.md "Enemy AI"). Put Enemy thinks and Run the fight in Every frame, passing Seconds |
| Camera | Camera looks from, Camera follows, Camera back to the player | Camera control |
| Lists | A new empty list, Add to a list, Item of a list, How many in a list | List type |
| Flow | For each | Runs its chain once per item of a list |
| Keys | Action is held / Action was just pressed / Stick or arrows of an action | The game's own named controls (move, jump...), 2D or 3D |
| 2D | 2D background colour, Load a sprite sheet, Show a sprite, Move a sprite, Change sprite cell, Turn a sprite (degrees), Isometric angle of a direction, Move a body, Map of a dungeon, Wall tile of a dungeon, Floor tile of a dungeon, Isometric screen place, Play sprite animation, Remove a 2D thing | Pictures on a 2D screen (across, up) |
| 2D | Make a 2D body, Run with a body, Jump with a body, Speed of a body, Where is the body, Put a body at, Body is on the ground, Two bodies touch | Platformer bodies that fall and slide along tiles |
| 2D | Paint a tile map, Load a Tiled level, Tile of a map, Change a tile | A level from rows of text (one character a tile, rows told apart by \|, top row first) or from a Tiled file; solid tiles hold bodies |
| 2D | Where the dungeon starts / ends, Enemy places of a dungeon, Coin places of a dungeon | A dungeon made in the 2D panel and saved: its places (lists for For each) |
| 2D | 2D camera looks at | Points the 2D view at a place |
| Screen | Show text on screen, Hide text, Show text again | A line of text in the corner with a dark outline (readable on a pale floor); the same Name changes the same line; the Colour pin (red, green, blue, 0 to 1) is white by default |
| Screen | Show a button, Hide a button, When a button is pressed | A button on the screen (Name, Words, place); pressing it starts the event "When a button is pressed", whose Name pin says which button (compare it with Is the same) |

Show a sprite can follow a body (Follows body); Make a 2D body can stay put (a platform or wall); Load a sprite sheet has Smooth for painted pictures.
Sprites and bodies are numbers: keep one in a number variable to use it in a later event.
Text pins are typed without quotes (`move`, not `"move"`).

Variable types now include model, instance (a shown copy) and list.

## play.* in a Blank game

Every game has a basic play world (`ScriptPlay.cpp`): the score nodes work, Say shows a line of text on the screen, Sound plays the
sound. Bring out (`play.spawn`) makes a person (the mannequin, standing idle) or a crate, barrel or ball; Remove, Put at, Push,
Where is it and the lists (`play.all`, `play.blockOf`, `play.blocks`) work on them. Things in a Blank game have no hit reactions
(ragdoll, bat, doors answer false). Put at a prop makes it again at the new place.

## Variables and block pins

The Node Graph inspector (right side) lists the graph's variables when nothing is picked: rename, change the type, the start
value and "one for all", delete, or add one by name. Inside an opened own block it also lists the block's pins (values in and
out): rename, change the type, delete or add. Every change is one undo step.

## A small game from these nodes only

Lesson graph n5 "Arena" (`tests/test_node_lesson.cpp`, `buildArena`) is a whole small 3D game made of the nodes above: a flat floor,
crates and a named gate, a walker with the mannequin on it, a guard and an enemy with an enemy mind, healths on the screen, and E lifting
the gate found by its name. `tools/lessons/check_node_lessons.py --only arena` runs it in a Blank project and takes pictures.

Lesson graph n6 "Base" (`buildBase`) makes the 2D base kit's game (`kits/2d_base`) from 2D nodes only, in a Blank project: Kenney's
pictures loaded as sprite sheets, the level painted from rows of text ("Paint a tile map", `#` = brick), the green bean as a 2D body that
runs and jumps with the camera on it, a sword that goes with it, a red bean, four coins to pick up, a door and the words on screen; E with
the sword on the red bean beats it. `tools/lessons/check_node_lessons.py --only base` runs it with the kit's pictures imported.

## Not covered yet

Clickable screen documents beyond the button node (`ui.onClick` on your own `.rml` page) have no node yet.
