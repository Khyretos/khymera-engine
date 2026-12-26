# cblobby

The Chaos Buddies lobby's players and its walk-out

Chaos Buddies' lobby (games/chaos_buddies/src/Versus.cpp, scripts/lobby_room.lua): the colours each joined player picked, and the end of the walk out of the lobby room. A game table, not the engine.

## cblobby.act(i) -> pressed

True once per press of a walking player's act button.

A on a pad, F or Space on the keyboard; scripts/lobby_play.lua slaps or throws with it.

- `i` (integer): the joined player, from 1
- returns `pressed` (boolean): true once for each press

## cblobby.done()

Ends the walk out of the lobby room; the match's own view and split screen come back.

scripts/lobby_room.lua calls it when the walk-out timeline is over (or when there is no room to walk out of).


## cblobby.isOpen() -> open

Whether the lobby card is up.

A script loaded again while the lobby is open shows the room at once.

- returns `open` (boolean): true while the lobby is up

## cblobby.move(i) -> x, y

A walking player's stick.

-1..1 each way with the dead zone taken out; y is forward (away from the camera). 0, 0 when not walking.

- `i` (integer): the joined player, from 1
- returns `x` (number): right is positive
- returns `y` (number): forward is positive

## cblobby.open()

Opens the lobby again.

The win screen's "Back to the lobby" uses it.


## cblobby.options() -> options

Each lobby row's choice, counted from 0.

The match setup picked on the lobby card (room, mode, map, rival, crates, win, time); scripts/setup.lua turns it
into the match's settings.

- returns `options` (table): {room = 0, map = 0, rival = 1, ...}

## cblobby.rerolls() -> count

How many times "Roll again" was pressed on the lobby card.

The Random map's row shows a "Roll again" button; scripts/setup.lua rolls a new seed when this count changes.

- returns `count` (integer): Presses since the game started

## cblobby.roamAllowed(on)

Lets players walk about in the lobby room (Y on a pad, Tab on the keyboard).

scripts/lobby_room.lua turns it on while a room is shown. Each player then toggles between their card and their body;
while walking, the left stick / WASD moves and A / F / Space acts, the d-pad and arrows still drive the card.

- `on` (boolean): true to allow walking about

## cblobby.roaming(i) -> walking

Whether a player walks about now.

i is the joined player, from 1, in the order of cblobby.seats().

- `i` (integer): the joined player, from 1
- returns `walking` (boolean): true while that player has their body

## cblobby.room() -> room

The name of the lobby room picked.

"Site office", "Garage clubhouse" or "Treehouse"; "" when there is no room row.

- returns `room` (string): the room's name

## cblobby.seats() -> seats

Each joined player's lobby colours and body, in seat order.

A list of {main = Vec, trim = Vec, body = "male"|"female"}: the main and second colour and the body each player
picked on their card.

- returns `seats` (table): {{main = Vec, trim = Vec, body = string}, ...}

## cblobby.set(id, value)

Picks a lobby row's choice (from 0), as its arrows do.

For tests and proofs (KHY_OPTION_PROOF=lobbylive). The row's change runs too (the Game row hides Win and Time in
Sandbox). Ids as cblobby.options() lists them.

- `id` (string): The row: room, mode, map, rival, crates, win, time, foes
- `value` (integer): The choice, from 0

## cblobby.setNetTeams(paints?)

Online, a joiner paints every team with the host's colours.

scripts/online.lua passes the host's palette indices, main then trim for each team in cblobby.teams() order
(red, blue, green, yellow, orange, purple, pink, teal). cblobby.teams() and every body painted afterwards use
them. nil goes back to this lobby's own picks.

- `paints` (table, optional): 16 palette indices: main1, trim1, main2, trim2, ...; nil to clear

## cblobby.start()

Presses Start in the open lobby on the next frame (tests).

As KHY_OPTION_LOBBY=start does: the match starts with the lobby's rows and the room's walk out. Nothing while the
lobby is shut. scripts/setup.lua uses it for the 2-PC run's next match (KHY_OPTION_NETCHECK_MATCHES).


## cblobby.teams() -> teams

Each team's main and second colour, never two teams the same.

A table keyed red, blue, green, yellow: {main = Vec, trim = Vec, name = "Red", index = 0, trimIndex = 9}. Red takes
player 1's picks, blue player 2's or the "Other team" lobby row; a team whose main colour is taken gets the next free
one. scripts/_colours.lua hands them to the bases, the HUD, the rival and the allies.

- returns `teams` (table): {red = {main = Vec, trim = Vec, name = string, index = number, trimIndex = number}, blue = ..., green = ..., yellow = ...}
