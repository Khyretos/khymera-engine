# players

The players on one screen (split screen)

G517: players 1 to 4 on one screen, each on their own devices with their own camera and part of the window
(games/template/animation/LocalPlayers.h, a game adds them with starter::addLocalPlayers). players[i] is player i's
table with the whole player.* API (players[1] has the same functions as player; scripts see engine tables
through read-only views, so compare functions, not tables); nil until they join. With a lobby in the game a
controller pressing A joins; hooks PlayerJoined (i) and PlayerLeft (i). KHY_OPTION_PLAYERS=<n> brings n-1 standing
players in at the start. Game table, not the engine.


## players.count() -> n

How many play now (1 to 4).

Player 1 and the others who joined and have not left.

- returns `n` (integer): Players in

## players.join() -> i

Brings the next player in standing still (on no device); nil when all are in.

For pictures, tests and a game's own join screen. They come in beside player 1 and get players[i].

- returns `i` (integer): The new player's index, or nil

## players.leave(i)

Takes player i (2 to 4) out; the window splits again.

Their body leaves the world (it can join again); players[i] becomes nil and hook PlayerLeft (i) runs.

- `i` (integer): The player (2 to 4)

## players.max() -> n

How many may play (the game's addLocalPlayers).

1 to 4.

- returns `n` (integer): The most players

## players.split(on)

Off shows one view, player 1's (a lobby, a cut scene); on splits again.

The default is on: one view per player in.

- `on` (boolean): true splits, false one view

## players.view(i) -> x, y, w, h

Player i's part of the window (0..1 from the top left), for a HUD or a minimap.

The whole window (0, 0, 1, 1) while one plays or the split is off; 0, 0, 0, 0 for a player who is not in.
A player in a window of their own (players.windows): that window's place beside the main one, x from 1,
where the HUD is drawn over it (a panel placed there shows in their window).

- `i` (integer): The player (1 to 4)
- returns `x` (number): Left
- returns `y` (number): Top
- returns `w` (number): Width
- returns `h` (number): Height

## players.window(i) -> id

The window player i is shown in, 0 the main one (window.close, window.place).

G640: the id of player i's own window while separate windows are on; 0 for the main window.

- `i` (integer): The player (1 to 4)
- returns `id` (integer): The window's id, 0 the main one

## players.windows(on?) -> on

Whether players 2 to 4 get OS windows of their own; true or false switches.

G640: each player after the first in a window of their own (on the next screen when there is one), opened as
they join and closed as they leave; closing one takes that player out. The "Local players" setting and
KHY_OPTION_LOCAL_WINDOWS=1 turn it on at the start. false when windows can't open here (the GL tier, a VR
headset): the game stays on split screen. players.view(i) then gives each window's place beside the main one,
where the HUD is drawn over it.

- `on` (boolean, optional): true separate windows, false split screen
- returns `on` (boolean): Separate windows now
