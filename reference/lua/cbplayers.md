# cbplayers

Chaos Buddies' players on this screen: teams and cameras

Chaos Buddies' local players (games/chaos_buddies/src/Versus.cpp, G517): which team each joined player plays on and where their camera looks. players[i] (the engine's local players) has the rest. A game table, not the engine.

## cbplayers.camera(i) -> pos, forward

Where player i's camera is and where it looks (their aim).

scripts/_people.lua gives it to players 2 to 4 as person.eye(); minimap.lua turns each player's map with it.

- `i` (integer): the player on this screen, from 1
- returns `pos` (Vec): the camera's position; nil while player i is not in
- returns `forward` (Vec): the way it looks, length 1

## cbplayers.sameTeam(i) -> same

True when player i plays on player 1's team.

Joined in the lobby (press A on another pad): players 2 and 4 play the other team, player 3 player 1's. Joined
while a match runs: player 1's team. Player 1 is always true.

- `i` (integer): the player on this screen, from 1
- returns `same` (boolean): true on player 1's team
