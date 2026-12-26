# server

Dedicated server scripts only - the server's name, messages, kicks and leaderboards.

What only a dedicated server's scripts can do (docs/SERVER_HOSTING.md). Players are numbered
1..255 as the PlayerJoin hook gives them. server.score and server.top exist only when the
server keeps leaderboards.


## server.kick(player, reason?) -> ok

Removes a player from the server, with a reason; false for no such player.

The player sees the reason.
- `player` (integer): 1..255
- `reason` (string, optional): Default "kicked by the server"
- returns `ok` (boolean): There was such a player

## server.name() -> name

The server's name, as players see it in the server list.

Set in the server's config.
- returns `name` (string): The server's name

## server.say(text)

Sends a message every player sees from the server.

Up to 512 bytes; longer text is cut.
- `text` (string): The message

```lua
server.say("The round starts in 30 seconds")
```

## server.score(board, player, score) -> in

Puts a score on a leaderboard for a player; true when it made the board.

A shared leaderboard hears of it only once the script's call succeeded.
- `board` (string): The board's name
- `player` (integer|string): A player here, or a name
- `score` (integer): A whole number
- returns `in` (boolean): It is on the board

```lua
server.score("laps", player, laps)
```

## server.top(board, n?) -> list

A leaderboard's best scores, best first ({name, score} each, 10 by default).

n is 1..100.
- `board` (string): The board's name
- `n` (integer, optional): How many (default 10)
- returns `list` (table[]): {name, score} each
