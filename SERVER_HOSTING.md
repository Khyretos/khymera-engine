# Server hosting

Anyone who makes or plays a Khymera game can run a server for it: on the PC
they play on, on an old laptop in a cupboard, or in Docker on a €5 VPS.
One command, one config file, no accounts, no paid services. Paid or
managed hosting can plug in later; nothing depends on it.

This page is the design (issue #41 and its children) and the manual for
what is built. Status per part is at the end.

## What the good examples do

| Game | What makes hosting easy | What we take |
|---|---|---|
| **Valheim** | One executable, a handful of flags (`-name -port -world -password -public`); one UDP port (2456, +1 for the browser); `-crossplay` switches to a relay so nobody forwards ports | Flags for the few things everyone sets; one port; a relay as the no-port-forwarding option |
| **Core Keeper** | The server prints a **Game ID**; players paste it and join through a relay, no port forwarding | A short join code that works through home routers (our relay is self-hostable instead of Steam's) |
| **Necesse** | `-nogui` for headless boxes; one UDP port (14159); `server.cfg` with port, slots, password, MOTD | Headless by default; one plain config file; UDP only |
| **7 Days to Die** | `serverconfig.xml` for everything; `serveradmin.xml` for admins, allow list and bans; telnet and a web dashboard, **localhost-only unless given a password** | A separate access file; remote admin off (or local) until secured |

And the lessons from their pain points: Necesse rewrites its config on
shutdown (edits get lost), so **Khymera never writes the config file**; 7 Days
to Die's telnet was open by default in older versions, so **remote admin
is off by default**; Valheim and Core Keeper's easy mode depends on Steam
or PlayFab, so **our relay and directory are programs anyone can run**.

## Run one

```sh
./tools/khy_server                                   # server.json in the folder you start it from, or defaults
./tools/khy_server --name "Kees's world" --port 27960 --password hunter2 --max-players 16
KHY_SERVER_NAME="Kees's world" ./tools/khy_server    # same, as environment (Docker)
```

```sh
docker compose -f build-setup/docker/server/docker-compose.yml up -d   # docs below
```

Settings come from, later winning: built-in defaults, `server.json`,
`KHY_SERVER_*` environment variables, command-line flags. The server
prints what it ended up with (the password as `***`) and every problem it
found in the file, with the line to fix, and refuses to start on a
setting it can't use rather than guessing.

```json
{
  "name": "Kees's world",
  "game": "khy",
  "port": 27960,
  "maxPlayers": 16,
  "password": "",
  "motd": "Be nice. Backups at 04:00.",
  "roles": ["players", "physics", "leaderboard"],
  "scene": "scenes/forest_trail.json",
  "saveDir": "save",
  "directories": [],
  "public": false,
  "clientScores": false,
  "fogOfWar": false,
  "interestRadius": 0,
  "playerDeltas": false,
  "storage": "sqlite:save/server.db",
  "backups": 5,
  "backupMinutes": 60,
  "worldSave": true,
  "returnPlayers": true
}
```

Every setting also has a variable (`KHY_SERVER_NAME`, `_GAME`, `_PORT`,
`_MAX_PLAYERS`, `_PASSWORD`, `_MOTD`, `_ROLES` as `a,b`, `_SCENE`,
`_SAVE_DIR`, `_DIRECTORIES`, `_DIRECTORY_PORT`, `_PUBLIC`,
`_CLIENT_SCORES`, `_FOG_OF_WAR`, `_STORAGE`, `_BACKUPS`, `_BACKUP_MINUTES`, `_WORLD_SAVE`, `_RETURN_PLAYERS`, `_INTEREST_RADIUS`, `_PLAYER_DELTAS`) and a flag (`./tools/khy_server --help`). `KHY_SERVER_CONFIG`
or `--config` picks another file. `interestRadius` (metres, 0 = off) and
`playerDeltas` make a full server cheaper: each player is sent only who
is near, and players go as changes since what each client acked
(docs/NETWORKING.md, row 81; the storm test measures the difference). For the `physics` role the models of the
scene come from the asset folder (`KHY_ASSETS_DIR`, as for the games).

Players join with the game's Network panel (address and password, or a
click in its **Internet servers** list, see below) or
`KHY_NET=join:ADDRESS KHY_NET_PASSWORD=...`. A dedicated server has no
player of its own, so all `maxPlayers` slots are for players. It may be
up to 254; past a few dozen, put players in groups (docs/SCRIPTING.md
"Groups") so each is sent only its own court or room.

Console (stdin, or `docker attach khy-server`): `help`, `status`,
`players`, `kick <id|name> [reason]`, `ban <id|name|address> [reason]`,
`unban <name|address>`, `bans`, `admin <name>`, `allow <name>`,
`say <text>`, `mute <id|name>`, `unmute <id|name>` (voice), `top [board]`,
`seen <name>`, `world [reset]`, `save`, `backup`, `stop`. `Ctrl+C` and `docker stop`
(SIGTERM) stop it cleanly: players are told, everything is saved and
backed up. The leaderboards and players are also saved every minute.

## Saves

What a server remembers lives in its store (docs/STORAGE.md; by default
the one file `saveDir/server.db`, or a Valkey / PostgreSQL server shared
by many game servers):

- **Players**: everyone who has been here, by name (case folded): first
  and last visit, number of visits, time played, and where they were
  when they left. `seen kees` in the console:
  `Kees: 3 visits, played 41 min, first 2 days ago, last 5 min ago; left at 12.0, 0.0, -3.5`.
- **Leaderboards** (the `leaderboard` role). A `leaderboards.json` from
  before storage is imported on the first start and renamed
  `leaderboards.json.imported`.
- **Backups**: every `backupMinutes` (60) and on stop, a copy of the
  whole store goes to `saveDir/backups/server-<date>-<time>.db` (UTC); the
  newest `backups` (5) are kept, `0` turns them off. `backup` in the
  console makes one now. A copy is one SQLite file: to restore, stop the
  server and copy it over `server.db`. A Valkey or PostgreSQL store is
  backed up with that database's own tools (RDB snapshots, `pg_dump`);
  the server says so at start.
- **The access list** stays a file (`access.json`), so an owner can edit
  it by hand like 7DTD's `serveradmin.xml`.

- **Server scripts** (the `scripts` role) save with the same `store.*`
  games use (docs/SCRIPTING.md "Saving"), in the server's store, in the
  game's own collection: `store.save("world.day", day)` in an `sv_`
  script survives restarts and lands in the backups.

- **The world** (`"worldSave": true`, the default; `--no-world-save` or
  `KHY_SERVER_WORLD_SAVE=false` turns it off). The server saves it
  without any script asking: every minute, on `save`, and on stop. That
  covers what the scripts spawned and is still there, where it lies and
  how it moves, and for a breakable the bonds that broke and where its
  pieces lie. Each object is known by its script and how many that script
  had spawned before it (`sv_level.lua#3`), so a restarted server matches
  them up:
  - What a script spawns again as it starts takes its saved state: the
    crate lies where it fell, and the wall is still broken (its `Break`
    hook doesn't run again).
  - What no script spawns again by the end of `Init` (a box a player
    built during play) is rebuilt for its script, which gets the
    `Restore(id, kind, key)` hook to pick it up again.
  - What a script removed during play comes back if the script spawns it
    again at start. A script that wants it gone for good keeps that in
    `store.*`.

  `world` in the console shows what was restored. `world reset` deletes
  the save, so the next start is fresh.
- **Returning players** (`"returnPlayers": true`, the default;
  `--no-return`) start where they left. The server tells the game where
  (the same message as a move check's correction), and refuses the
  player's states until the game reports being there, for at most 10 s;
  after that a game that ignores it starts where it is. Games that handle
  corrections (`NetModule::onCorrection`, as Showcase does) need nothing
  more.

## Roles: what a server does

A developer (or a server owner, where the game allows) picks what a
server computes. Every role is a small piece of the server with its own
settings; a server runs any mix.

| Role | What it does | Status |
|---|---|---|
| `players` | Joins, player states, snapshots, speed limits (docs/NETWORKING.md); passes each player's game events on to the others, as a host would; relays voice chat to whoever should hear it (nearby, team, everyone) | built |
| `physics` | Owns the world: loads the scene's collision headlessly (`loadSceneCollision`) and refuses moves through walls and flights (`WorldMoveCheck`). With `"fogOfWar": true` each player is only sent the players they could see or hear, so a wallhack has nothing to draw (docs/ANTI_CHEAT.md). Simulating replicated bodies on the server is next | built (collision + move checks) |
| `leaderboard` | Named boards: each player's best score, top 10 per reply, kept in the server's store ("Saves" below). Verified boards take only runs the server replayed itself ("Verified runs" below). Several game servers can share one leaderboard server ("Shared leaderboards" below) | built (#46) |
| `directory` | A server list: servers with `"public": true` register and send a heartbeat; games ask it for the list. Anyone can run one (a friend group, a modding community, a studio) | built (the game's Network panel lists its servers; see below) |
| `scripts` | The game's server scripts (`sv_*.lua`, `sh_*.lua`) run headless: what they spawn shows up for every player, `net.send` works both ways, scores go on the leaderboards from the server's side | built (#43) |
| `relay` | Join codes: servers register and get a short code; players type it; the relay introduces them for a hole punch and passes packets on when that fails. Anyone can run one | built (#44) |
| `crashes` | Keeps the crash reports (and Windows minidumps) games send when their players opted in, in `saveDir/crashes/<day>/<player>/`; limits per file and in all (`"crashes": {"maxFileKB", "maxTotalMB"}`). Never passed on to other players (docs/CRASH_REPORTS.md "A server for them") | built |
| `relay` matchmaking | The relay also pairs players who queue for a match, close ratings first; seat 0 hosts and gets a join code, the others join it ("Matchmaking" below) | built (F58) |
| `rollback` / `lockstep` | Rollback runs peer to peer on the players' machines (khy/net/RollbackLink.h): no server role needed. Lockstep (RTS) | rollback built (F55); lockstep planned |
| `persistence` | Players, leaderboards and the world in the store, backups on a schedule: every server does it ("Saves" below) | built (#45) |

The `players`, `physics`, `leaderboard`, `scripts` and `crashes` roles share the
game port; a server with only `directory` has no players at all.

## Verified runs

A verified board takes a time only when the server has played the run
back itself and it came out the same (docs/DETERMINISM.md, "Verifying a
run"). The player sends the replay; the server queues it, starts the
game in verify mode on it, reads the verdict and, when it is verified,
puts the score from the run's own claims on the board. A doctored time,
an edited input or a run in another setup is rejected and kept in
`<saveDir>/runs` for review.

```json
"roles": ["players", "leaderboard"],
"verify": {
  "command": ["/opt/game/racing"],
  "env": { "KHY_SKIP_INTRO": "1" },
  "jobs": 2,
  "timeoutSeconds": 300,
  "maxReplayKB": 2048,
  "queue": 32,
  "keepRuns": true,
  "boards": [
    { "board": "kompas-oval-3", "score": "finish.s0", "scale": 1000, "lowerIsBetter": true,
      "require": { "race": "oval-race/kompas-speedway/3/normal" } }
  ]
}
```

- `command` is the game, the same build and data the players have (a
  replay only plays back on its own build). The server adds `KHY_REPLAY`
  and `KHY_REPLAY_VERIFY` to its environment. A server without a GPU
  runs it on Mesa's software Vulkan (lavapipe: `VK_ICD_FILENAMES` in
  `env`); verify mode draws one frame in 60.
- `score` is the claim that holds the score, times `scale` (seconds to
  milliseconds). `require` lists claims the run must have made before it,
  with these values: racing claims `race` at the green light as
  event/track/laps/damage, so a 1-lap sprint never lands on a 3-lap board.
  When a run holds several races, the best one in the board's setup counts.
- One run per player at a time; uploads past `maxReplayKB`, or with a
  full `queue`, are refused at once. A verify that takes longer than
  `timeoutSeconds` is killed and the run rejected.
- A verified board takes no plain score submits, even with `clientScores`.
- Verifying needs a Linux or macOS server for now.

Games send a run as `kEventRunUpload` parts (`splitRun`,
khy/server/Leaderboard.h; a new upload number for each run, at most
`kRunPartsPerSecond` parts a second, since a server drops a player's
events past 60 a second; a run whose parts stop coming for 30 s is
refused with how many went missing) and get a
`RunResult` back: queued, then verified (score and place) or rejected
(why). A game uses `khy::server::RunSender` (khy/server/RunSender.h): its own
connection, so an offline game can send a time trial; `update()` each
frame, `statusText()` for the player. Racing's "send your time" is the
example (games/racing/README.md "Verified times"). A game must never
send while a replay plays (`Application::replaying()`), or the server's
own verify would send the run again. To send a saved replay by hand:

```sh
khy_send_run localhost:27960 kompas-oval-3 run.khyreplay --name Kees --game racing
# queued: the server is verifying the run
# verified: 37683 on kompas-oval-3, place 1
```

## Browser players

A `khy_server` also takes players whose game runs in a web browser
(docs/WEB.md): beside ENet on UDP `port` it listens for WebSocket on TCP
`port`, and they play in the same game as everyone else
(NETWORKING.md "Browser players"). Open TCP `port` as well as UDP, or turn
it off with `--no-browsers` (`"browsers": false`, `KHY_SERVER_BROWSERS=0`).

A page served over https (itch.io, your own site) may only open `wss://`,
which needs a certificate. Put a web server that has one in front of the
game port; [Caddy](https://caddyserver.com) (Apache-2.0) gets the
certificate by itself:

```
play.example.org {
    reverse_proxy /kk 127.0.0.1:27960
}
```

Players then join `wss://play.example.org/kk`. The server takes a
player's address from the proxy's `X-Forwarded-For` (only from a proxy on
the same machine), so bans and logs see the player, not the proxy. Pages on plain http (a
LAN party, `web/serve.py`) join `ws://server:27960/` directly.

## Join codes

Like Core Keeper's Game ID: the server gets a short code, players type it,
and nobody opens a port on their router. The difference: the **relay** that
makes it work is a `khy_server` role anyone can run (a friend with a VPS,
a community, a studio), not a Steam or PlayFab service.

```sh
./tools/khy_server --roles relay                                   # on a machine with open UDP 27970-28034
./tools/khy_server --name "Kees's world" --relay relay.example.org # at home: prints "join code K7M-Q2P@relay.example.org"
```

Players type `K7M-Q2P@relay.example.org` in the Multiplayer panel's
Address box (or just `K7M-Q2P` when their game has the relay set:
`KHY_NET_RELAY`, or the game's own default), or `KHY_NET=join:K7M-Q2P@relay.example.org`.
A game that hosts gets a code the same way when a relay is set.

What happens (`khy/net/Relay.h`, `khy/server/RelayService.h`):

1. The server registers with the relay from its game socket every 10 s.
   The relay answers with a code and remembers where the server's
   router is. The code is kept in `saveDir/relay.json`, so it stays the
   same across restarts (and the relay's restarts).
2. A player's game asks the relay for the code. The relay tells it where
   the server is and the server's encryption key, and tells the server
   who is coming.
3. Both send a few small packets at each other at once. Most home
   routers then let them talk directly (a UDP hole punch): the relay is
   out of the picture.
4. If nothing gets through in 1.5 s (strict routers, many mobile
   networks), the player connects to the relay, which passes every
   packet on through a port of its own for that player
   (`relayPort + 1` and up, `relaySlots` of them, 64 by default).

The relay can't read or change the game: the traffic is encrypted end to
end with the server's key ("Encryption" in docs/NETWORKING.md), and the
player checks that key against the one the relay gave. Trusting a relay
means trusting it to give the right key and address, so play through
relays you (or your community) run.

| Setting | Variable | Flag | Meaning |
|---|---|---|---|
| `relay` | `KHY_SERVER_RELAY` | `--relay HOST[:PORT]` | get a join code from this relay |
| `relayName` | `KHY_SERVER_RELAY_NAME` | `--relay-name HOST[:PORT]` | the relay as players reach it, when this server reaches it by another name: join codes end in it |
| `relayPort` | `KHY_SERVER_RELAY_PORT` | `--relay-port N` | the relay role's port (27970) |
| `relaySlots` | `KHY_SERVER_RELAY_SLOTS` | `--relay-slots N` | players relayed at once, one UDP port each above `relayPort` (64) |

Console: `code` shows the join code. A relay's `status` shows how many
servers it knows and how many players it is relaying.

| Datagram | From → to | Carries |
|---|---|---|
| Register | server → relay | game, a secret (only its owner can keep or free a code), the code it had, its key |
| Registered | relay → server | the code, the address the relay sees |
| Lookup | player → relay | the code, the game; padded to 200 bytes |
| Found / Refused | relay → player | a token, the server's address and key / why not |
| Introduce | relay → server | the token, the player's address, their slot port |
| Punch | player ↔ server | the token (the hole punch) |
| Open | server → slot port | the token: opens the server's router toward the relay |
| Bye | server → relay | the secret: the code is free at once |


**Browser players** join with a code too: the relay listens on TCP with
its UDP port number (27970) and joins for them (NETWORKING.md "Browser
players"). Open TCP 27970 as well as the UDP range; `--no-browsers` (or
`"browsers": false`) turns it off. A page served over https needs the
relay behind a TLS proxy (`wss://`), like a server.

## Matchmaking

"Find a match", with no server that runs the game: the relay keeps a
queue per game, mode ("ranked", "casual") and match size, and puts
together players whose ratings are close. A ticket's window starts at
100 rating points and widens by 50 for every second it waits (up to
3000), so after a while anyone plays anyone rather than nobody. The
player who waited longest is seat 0: it hosts and registers a join
code on the same relay, and the relay hands the code to the others, who
join it like any code (a hole punch, or through the relay). The match
itself is then an ordinary hosted game or rollback match.

```sh
./tools/khy_server --roles relay        # join codes and matchmaking, UDP 27970
```

In a game, `khy::net::RollbackOnline::findMatch(name, rating)` does it
all; `khy::net::MatchSearch` (khy/net/Matchmaking.h) is the player's side
for other kinds of games. games/rollback_fight has a Find a match button.

| Datagram | From → to | Carries |
|---|---|---|
| Queue | player → relay, every second | game, mode, match size, rating, name, a ticket (random), seat 0's join code once it has one; padded to 200 bytes |
| Queued | relay → player | how many are searching, how long this one has waited |
| Matched | relay → player | the match, its seat, every name, seat 0's code (once known) |
| Leave | player → relay | the ticket: out of the queue, or done with the match |

What it guards against: a ticket belongs to the address that started it;
an address has at most 8 tickets and the relay 20,000; Queues are
rate-limited and padded (no amplification); a ticket that goes quiet
for 5 s is forgotten, and a match whose host never reports a code within
15 s is undone, the others queued again with their waiting time kept.
A relay without matchmaking (older) doesn't answer, and the search fails
after 5 s with "no answer from the matchmaker".

## Scripts

The `scripts` role runs a game's server scripts with no GPU, as the
player who hosts a game runs them in theirs (docs/SCRIPTING.md). Put the
game's `scripts/` folder next to the server, or point `"scripts"`
(`KHY_SERVER_SCRIPTS`, `--scripts DIR`) at it:

```sh
./tools/khy_server --roles players,scripts,leaderboard --scripts games/my_game/scripts --scene scenes/arena.json
```

- **Which files**: `sv_*.lua` and `sh_*.lua`, in name order. Other
  scripts are the players' (menus, the camera, input) and don't load.
- **The world**: with a `scene`, its collision is loaded (as for the
  `physics` role); without one the world is empty and scripts build
  their own floor. It steps 60 times a second; players are capsules in
  it, so they push what scripts spawn.
- **What they can use**: `hook`, `timer`, `shared`, `Vec`, `khy.*`,
  `physics.*` (bodies are replicated: every player builds a copy, moving
  ones travel in snapshots, late joiners get the ones still there),
  `net.*` (`role()` is `"server"`; `send(name, data [, player])` to
  everyone or one player; a player's `net.send` arrives in the
  `NetMessage` hook; `handle(name, fn)` answers the players'
  `net.call`, all or nothing: a refused or failed call's sends, spawns,
  removes, kicks, scores, synced table changes and `store.*` saves never
  happen, docs/SCRIPTING.md "Calls"; `table(name)` keeps a synced table
  the players watch, docs/SCRIPTING.md "Synced tables") and `server.*`: `name()`, `say(text)`,
  `kick(player, reason)`, `score(board, player, score)` (the cheat-proof
  way to post scores: the server decides them) and `top(board [, n])`.
  `breakable.*` (`box`, `remove`, `broken`, `pieces`, `count`, `blast`):
  the pre-cut boxes of a game without FEMFX (docs/BREAKABLES.md "Without
  FEMFX"). They break on the server, and every player's copy breaks
  along the same bonds (docs/NETWORKING.md "Breakables"). The players'
  game has to be built without FEMFX for these; FEMFX breakables aren't
  on the server.
- **Hooks**: `Init`, `Think(dt)`, `Tick(dt, tick)`, `Contact(c)`,
  `NetMessage(name, data, from)`, `PlayerJoin(id, name)`,
  `PlayerLeave(id, name)`, `Break(id)`, `Restore(id, kind, key)` (world
  saves, "Saves" above), `Shutdown`.
- **Same sandbox as in a game**: no files, no OS, a memory cap, and a
  runaway loop stops that script, not the server. A broken script is
  reported in the log and the others run on.
- **Console**: `scripts` (each one's state and bodies), `reload [file]`
  (after an edit; new files are picked up too), `lua <code>` (runs one
  line on the server).

```lua
-- sv_race.lua: the server times the race, so nobody can post a fake time.
local started = {}
hook.Add("NetMessage", "race", function(name, data, from)
    if name == "start" then started[from] = khy.time() end
    if name == "finish" and started[from] then
        local ms = math.floor((khy.time() - started[from]) * 1000)
        server.score("race", from, ms)
        net.send("time", { ms = ms }, from)
        started[from] = nil
    end
end)
```

**Leaderboards from a game**: the messages are game events
(`khy/server/Leaderboard.h`). Send `kEventLeaderboardQuery` with
`encode(LeaderboardQuery{"race", 10})`; the answer comes back to you alone
as `kEventLeaderboardReply` (`decodeLeaderboardReply`). A
`kEventLeaderboardSubmit` from a player counts only on a server with
`"clientScores": true`, under that player's own name; its reply is the new
top 10 or why not. Higher is better, unless the board is set
lower-is-better (race times).

Why roles and not one big server: a phone game's leaderboard shouldn't
need a physics world, a 64-player sandbox may want physics on one box and
chat and leaderboards on another, and a jam game wants all of it in the
same process on the host's PC. The same code runs in the game (host a
game = client + server in one process, as today), in `khy_server`, and in
Docker.

## Servers helping each other

- **Directory**: servers register with one or more directories they list
  in `directories`; the directory keeps a server while heartbeats arrive
  (every 10 s, dropped after 30 s) and answers list queries with name,
  game, address, players/max, whether it has a password, and its roles.
  In a game, the title's **Play online** page and the Network panel's
  **Internet servers** ask a directory for the servers of that game (name,
  players/max, a password or not) and join one with a press (or
  `KHY_NET=list[:NAME]` from the command line); servers of another protocol version or
  full ones can't be picked. A game in a browser asks the same
  directory over WebSocket on TCP 27950 (open both UDP and TCP 27950;
  `--no-browsers` turns the TCP side off) and can only pick servers that
  take browser players. Which directory: the game sets
  `NetModule::directories`, or `KHY_DIRECTORIES=host:port[,host:port]`;
  the player can type another. The default list is empty: no Khymera-run
  service is required.
- **Shared leaderboard**: several game servers post to one leaderboard
  server ("Shared leaderboards" below).
- **Linked worlds** (later): servers that own neighbouring areas and hand
  players over (Valheim/7DTD don't do this; MMO-ish games want it).

## Shared leaderboards

Ten arenas, one board: each game server sends its scores to one
leaderboard server, and players on any arena see the same top 10.

On the leaderboard server (roles `players` and `leaderboard`):
```json
"roles": ["players", "leaderboard"],
"serviceKey": "<a long random secret, at most 64 characters>"
```
On each game server:
```json
"roles": ["players", "scripts"],
"leaderboardServer": "scores.example.org:27961",
"serviceKey": "<the same secret>"
```
- The game server links as `service:<its name>` and sends the key. A wrong
  key is refused and logged on both sides; the key itself is never
  logged or shown by `describe`. Keep it in `server.json` or in
  `KHY_SERVER_SERVICE_KEY`, not on the command line.
- Every score that goes on the game server's boards (`server.score` from
  its scripts, or a player's score when `clientScores` is on) goes on to
  the shared board. While the link is down, up to 1000 scores wait and go
  when it comes back (retried every 10 s).
- A player's top-10 question is answered by the leaderboard server. The
  game server keeps a copy of each board that follows the shared one
  (refreshed every 30 s and after every new score), so `server.top` in its
  scripts sees the shared ranking too.
- Verified boards stay on the server that replays the runs; they are not
  forwarded.
- Don't set a join password on the leaderboard server: game servers join
  it like a player would.

## Security

Designed in from the first piece; hardened as the parts grow.

- **Untrusted input everywhere**: every packet is range-checked and
  fuzz-tested (docs/NETWORKING.md); a client sending malformed packets,
  server-only messages or too many events is dropped.
- **Password**: optional, checked at join; compared in constant time; the
  server never logs or prints it.
- **Access file** (`saveDir/access.json`, like 7DTD's `serveradmin.xml`):
  admins, bans (by name and address), an optional allow list. The console
  edits it; it is written atomically (temp file + rename) so a crash
  can't leave half a file. Edit it by hand only while the server is stopped.
  With a mistake in it (a missing comma, an entry that isn't a name) the
  server doesn't start and says what is wrong: it never runs without your
  bans, and never saves over a file it couldn't read.
- **No remote admin by default**: the console is stdin. A remote admin
  channel, when it comes, is off unless given a password and, even then,
  listens on localhost unless told otherwise.
- **Movement and physics authority** with the `physics` role: moves
  through walls and flights are refused (docs/NETWORKING.md).
- **Scores**: players can't send scores unless the owner turns on
  `clientScores` (then a cheater can post any score under their own name,
  never someone else's). Games that care send scores from the server's
  side, with a server script (`server.score`, "Scripts" above), or
  use verified boards: the server replays the run ("Verified runs" above).
- **Directories** list what servers say about themselves; a directory
  lists a server at the address its heartbeats come from (never one the
  packet names), keeps at most 8 servers per address and 4096 in all,
  rate-limits heartbeats and queries per address, and never answers a
  heartbeat. Queries must be padded to 512 bytes and an answer is at most
  1200, so a spoofed query can't turn it into a traffic amplifier.
- **Files**: the server never writes `server.json`; `access.json` is
  replaced atomically, the store is a database (a crash loses at most
  the last moments, never the file). Damaged entries in
  a leaderboard are skipped and reported, the rest still counts; a damaged
  `access.json` stops the server from starting.
- **The Docker image** runs as an unprivileged user and holds no asset
  packs.
- **Encryption**: every connection, always (docs/NETWORKING.md
  "Encryption"): X25519 + XChaCha20-Poly1305, the server's key in
  `saveDir/server.key` (owner-only), its fingerprint in the log. The
  password travels encrypted.
- **Relays** (the `relay` role): a code is only good while its server is
  registered, and only its server (holding the secret from its first
  Register) can keep, move or free it. Lookups are rate-limited per
  address and must be padded, and every answer is smaller, so a relay
  can't be used to guess codes quickly or as an amplifier. Only a player
  who looked a code up gets a relay port, packets go only between that
  player and that server (the server opens its side with the join's
  token), each port has a bandwidth cap, and a slot idle for 30 s is
  freed. The relay never holds a key to the game traffic. Relayed
  players show up with their own address (bans by address still work).

## Docker

`build-setup/docker/server/Dockerfile` builds a small image with only `khy_server`
and the few libraries it links (no GPU, no X). From the repo root:

```sh
docker compose -f build-setup/docker/server/docker-compose.yml up -d     # build and start
docker compose -f build-setup/docker/server/docker-compose.yml logs -f   # watch
docker attach khy-server                                     # console; Ctrl+P Ctrl+Q leaves it running
docker compose -f build-setup/docker/server/docker-compose.yml down      # stop cleanly
```

The compose file sets the name, password, player count, roles and MOTD as
variables, keeps everything in `build-setup/docker/server/data` (`server.json` there is
read too), and has a commented-out `directory` service for your own
server list, and a commented-out `relay` service. Open UDP and TCP 27960 on the
router or firewall for players from outside (27950 UDP and TCP for a directory,
27970-28034 UDP and TCP 27970 for a relay), or skip that with a join code (`KHY_SERVER_RELAY`).

Several servers on one machine: copy the service, change the name, the
host port and the data folder. A directory is the same image with
`KHY_SERVER_ROLES=directory`.

## Server kit

**One machine, everything** (row 83): a game server, a relay for join codes and your own server list, started
together:

```sh
cp build-setup/docker/server/kit.env.example build-setup/docker/server/.env   # set KHY_KIT_HOST: this machine as players reach it
docker compose -f build-setup/docker/server/docker-compose.kit.yml up -d      # builds the image, starts all three
docker compose -f build-setup/docker/server/docker-compose.kit.yml logs -f    # the server prints "join code ...@<KHY_KIT_HOST>"
```

The server registers with the directory next to it and gets its join code from the relay next to it. A directory
lists a server where its packets come from, so one on its own machine would be listed at a Docker address
nobody else can reach: the kit's directory has `directoryHost` (`KHY_SERVER_DIRECTORY_HOST`,
`--directory-host`) set to `KHY_KIT_HOST`, and lists servers from private and loopback addresses (its own
network) at that name. Servers from anywhere else are still listed only where they come from. The same goes
for the relay: the server asks it by its service name (`relay:27970`; the public name has no way back into the
compose network) and its codes end in `KHY_KIT_HOST` (`relayName`). A first `kit-folders` step makes
`./kit/server`, `./kit/directory` and `./kit/relay` owned by the image's user, so all three can save (Docker
would make them as root). `KHY_KIT_GAME` in `.env` is the game players join with (its `NetConfig::gameId`, e.g.
`surf_demo`): the server turns away clients of any other game. Open 27960 UDP+TCP, 27950 UDP+TCP and 27970-28034 UDP plus 27970 TCP.

**Many machines** (own hardware or any cloud VM with Docker and an ssh login): `tools/khy_fleet/khy_fleet.sh`
and a fleet file (`tools/khy_fleet/fleet.txt`, git ignores it; see `fleet.example.txt`). One line per machine:
its name, ssh target, what it runs (`kit`, `server`, `directory` or `relay`) and its public name, plus
`KEY=value` settings for the whole fleet (`KHY_FLEET_DIRECTORY`, `KHY_FLEET_RELAY`, `KHY_KIT_MAX_PLAYERS`, ...).

```sh
tools/khy_fleet/khy_fleet.sh build          # the image, once, here
tools/khy_fleet/khy_fleet.sh plan           # what each machine would get (compose file and .env), touching nothing
tools/khy_fleet/khy_fleet.sh roll           # one machine at a time: copy the image (docker save | ssh docker load), start it
tools/khy_fleet/khy_fleet.sh status         # what runs where
tools/khy_fleet/khy_fleet.sh down us1       # stop one cleanly
```

No registry or cloud account: the image travels over ssh, and each machine keeps its files in
`~/khy-fleet/<name>`. Rolling one machine at a time keeps the others serving.

## Status

| Part | Issue | Status |
|---|---|---|
| Design (this page) | #41 | done |
| `khy_server`: headless, config file + env + flags, password, access file, console, clean stop | #42 | built |
| Roles `physics` (scene collision, move checks), `leaderboard`, `directory` | #42 | built |
| Docker image + compose | #42 | built |
| Directory list in the game's Network panel | #42 | built |
| Server-side physics bodies | #42 | next |
| Headless Lua on the server (`scripts` role) | #43 | built |
| Relay + join codes (self-hostable, no port forwarding), encryption for every connection | #44 | built |
| Persistence: players, leaderboards in the store; rotating backups | #45 | built |
| Persistence: world state (server scripts save with `store.*`; automatic world saves next) | #45 | next |
| Roles served by another server: shared leaderboard | #46 | built |
| Matchmaking on the relay | F58 | built |
| Lockstep role | #28 | planned |
| Server kit: server + relay + directory in one compose file, `directoryHost`, fleet roll-out over ssh | 83 | built (untested on a fleet) |
| Server kit: server-browser screen for any game, editor "server + N players" button, P2P option | 83 | next |
