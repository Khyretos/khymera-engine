# Networking

Multiplayer v1 (issue #2): host a game or join one, on a LAN or on one PC.
You see the other players walk, jump, vault and climb, you push the same
crates, and you see their shots. v2 (issue #28, first part): breakables
break into the same pieces for everyone, what the host's scripts spawn
appears for everyone, and the host refuses moves through walls and
flights. The plan behind it, and what comes after
it, is in docs/ACTION_PLAN.md "Networking (2.1)".

## Try it

Two `khy_demo` windows on one PC:

```sh
KHY_NET=host KHY_NET_NAME=Kees ./games/khy_demo
KHY_NET=join:127.0.0.1 KHY_NET_NAME=Guest ./games/khy_demo   # a second terminal
```

Or press F1 in `khy_demo` and use the **Network** panel: Host, Join by
address, or Search LAN (every game on the network and on this PC, with its
player count; click Join). The panel shows each player's round trip, loss
and your bandwidth, and has sliders to simulate a bad connection.

Climb Race has it in its start menu: **Online: Host** on one machine,
**Online: Join** on the other, pick the game and press Join, with up to
four players on each screen (games/climb_race/README.md "Online"). Or press
**Join Kees** on the other machine's title menu: friends hosting show up
there by themselves, on a LAN or a VPN ("Finding games" below).

| Variable | Meaning |
|---|---|
| `KHY_NET` | `host`, `host:PORT`, `join:ADDRESS`, `join:ADDRESS:PORT`, `join:CODE[@RELAY]`, `list` (the first server the directory lists that can be joined) or `list:NAME` |
| `KHY_NET_RELAY` | `host[:port]` of a relay: hosting gets a join code, and codes typed without `@relay` are asked there (docs/SERVER_HOSTING.md "Join codes") |
| `KHY_NET_NAME` | your name in the game and in the LAN list |
| `KHY_NET_LAG` | extra one-way delay in ms on everything this game sends |
| `KHY_NET_JITTER` | ± random ms per packet (reorders unreliable packets) |
| `KHY_NET_LOSS` | percent of unreliable packets dropped |
| `KHY_NET_REPLAY` | `1`: host with input replay (competitive; see "Input replay") |
| `KHY_NET_BROWSERS` | `0`: hosting doesn't listen for browser players (WebSocket on TCP, "Browser players") |
| `KHY_NET_DELTAS` | `1`: host sends the bodies as deltas against each client's ack ("Lanes (Kontact, G807)") |
| `KHY_NET_EVENT_HZ` | event batches a second, 1..120 (30) |
| `KHY_NET_HITS` | `1`: host sends each hit on a replicated body (contacts at >= 1 m/s) in the event batches; both sides log "[lanes]" every 5 s |
| `KHY_NET_DENT_EVERY` | `N`: with `KHY_NET_HITS`, every Nth hit also dents the body (5 cm), on the host and on every client |
| `KHY_NET_SAME_SHAPES` | `1`: hosting turns away a joiner whose shipped collision shapes differ from this game's ("Same shapes everywhere (Kontact, G813)"); without it both sides only log it |
| `KHY_NET_LANES` | `1`: the "[lanes]" line every 5 s whatever the lanes. It gives bodies on the delta lane, "bodies all" (deltas + bodies inside snapshots, the figure to compare `KHY_NET_DELTAS=1` against `0`), snapshots whole, events, and "all up"/"all down" (payload bytes, without ENet/UDP headers; a 1 s panel figure). A second "[lanes] ...: wire" line takes the same 5 s apart: packets/s x 25 B encryption (SecureTransport) + messages, and of those the lanes above and "other" (inputs, input and body acks, player states, game events, voice) |

A host takes UDP port 27960, or the next free one up to 27975, so several
hosts can run on one PC and the LAN search still finds all of them. Over
the internet without a shared network, use a join code: with a relay set,
the host's panel shows a code like `K7M-Q2P@relay.example.org` and
friends type it in the Address box instead of an address; nobody
forwards a port (docs/SERVER_HOSTING.md "Join codes").

## Browser players

A game exported to the web (docs/WEB.md) plays online with everyone else:
a browser has no UDP, so it joins over WebSocket, and every host and
`khy_server` listens for WebSocket on the same port number over TCP
beside ENet. PC, phone, Mac and browser players are in one match; the
game sees one list of players and nothing else changes (cross-play).

- **Hosting** (NetModule, `khy_server`): ENet on UDP 27960 and WebSocket
  on TCP 27960, through `khy::net::MultiTransport`. `browserPlayers =
  false` or `KHY_NET_BROWSERS=0` turns the WebSocket side off; a server
  takes `--no-browsers`, `"browsers": false` or `KHY_SERVER_BROWSERS=0`.
  If the TCP port is taken, hosting still works for ENet players and the
  log says why browsers can't join.
- **Joining from a browser**: type the host's address as on a PC (the
  web build always joins over WebSocket), or a URL: `ws://host:27960/`,
  or `wss://play.example.org/kk` for a server behind a web proxy. A page
  served over https may only open `wss://`, so a bare address there
  becomes `wss://` (SERVER_HOSTING.md "Browser players").
- **Joining from a PC with a URL**: `ws://...` addresses work on the
  desktop too (handy to test a host's browser port); `wss://` needs the
  browser build, which has TLS.
- **Server lists in a browser**: the Network panel's **Internet servers**
  asks the directory over WebSocket (every directory also listens on TCP
  with its UDP port number, 27950), lists every server, and greys out the
  ones that don't take browser players ("(no browser players)"). Join
  then opens `ws://address:port/` (`wss://` on an https page). A page
  served over https needs `wss://` to the directory too: put it behind
  the same kind of TLS proxy as a server (SERVER_HOSTING.md "Browser
  players") and type its `wss://` URL. On a PC, a `ws://` directory URL
  also takes this path (handy to test it).
- **Join codes in a browser**: typing a code opens
  `ws://relay:27970/join/<code>/<game>` (`wss://` on an https page). A
  browser can't punch through routers or speak ENet, so the relay joins
  for it: it looks the code up from a socket of its own, goes through one
  of its slots as a player whose router blocks punches would, connects
  to the server over ENet and passes every message on, channel for
  channel. The encryption runs end to end between the browser and the
  server, so the relay still only passes bytes it can't read; the server
  sees and logs the browser's own address. Every relay takes browsers on
  TCP with its UDP port number (`--no-browsers` turns it off); an https
  page needs the relay behind a TLS proxy, like a server.
- **Voice chat in a browser**: VoiceModule takes the browser's microphone
  (`khy::WebMicInput`: getUserMedia, then an AudioWorklet writes it, mono
  at 48 kHz, into a ring in the game's memory; the browser asks the player
  first). Opus, noise suppression and echo cancellation are the same code
  as on a PC, compiled to WebAssembly (the browser's own echo and noise
  filters are asked off). Voice goes over the WebSocket like everything
  else. A microphone needs a page served over https or from localhost.
- **What a browser can't do**: host, or search the LAN (a page can't send
  UDP broadcasts; nothing to add there).
- **The wire**: one binary WebSocket message per game message, its first
  byte the channel. WebSocket is TCP, so the unreliable channel arrives
  too, in order; when a slow link backs a socket up past 64 KB,
  unreliable messages are dropped instead of queued, as UDP would lose
  them, so snapshots never wait behind old ones. A player who stops
  reading is hung up on once 4 MB waits for them, only their newest ping
  is answered, and at most 256 KB is read from one player per update, so
  one connection can't fill the server's memory. Pings every second
  measure the round trip (on a host and server; a browser hides its
  pings, so a browser player's panel shows no round trip); 10 s of
  silence ends the connection. The
  encryption layer (SecureTransport, "Encryption") runs on top as it
  does on ENet.
- **Chrome's local network check**: a page from the internet that opens
  a connection to a LAN address (`192.168.x.x`) or this PC makes Chrome
  ask the player to allow local network access. A page served from the
  same machine or network (`web/serve.py`) doesn't ask.

Tested in `tests/test_websocket.cpp`: the RFC 6455 handshake key, frame
and SHA-1 vectors, broken frames refused, real sockets on 127.0.0.1 (both
channels, round trip, hanging up, a full host, nobody listening), ENet and
WebSocket players on one host, and a PC player and a browser player in one
NetServer game seeing each other move. `tools/web_net_probe` runs the
engine's client code compiled to WebAssembly in Chromium against a
desktop `khy_server` (WEB.md "Online play").

## Finding games

Nobody types an address, opens a firewall or starts the game with an
argument to play with a friend on the same network. Every game with a
`NetModule` lists the friends hosting it on its title menu, as
**Join Kees (2/8)** under Play: one press joins, and a lobby game opens
its lobby with the host's picks in it. The lobbies' **Online: Join** list
is the same search.

That works on a home LAN and over a VPN alike (WireGuard, Tailscale,
ZeroTier, Hamachi, Radmin, OpenVPN):

- **LAN**: the search broadcasts a question to ports 27960-27975, on the
  general broadcast address and on each network's own one (Windows sends
  the general one out of one network only), and asks localhost for games
  on this PC. Hosts answer with their name, player count and game.
- **VPN tunnels** carry no broadcast. `khy/net/LocalNetworks.h` lists
  this computer's networks; on each one without broadcast (WireGuard,
  Tailscale and other tun devices) the search asks every address of the
  subnet on ports 27960-27963, a few hundred 8-byte datagrams spread over
  a few frames. A /31, /32 or a subnet bigger than /23 is asked as the /24
  around this computer's address (10.8.0.0/24 for 10.8.0.2).
- **Firewalls**: Windows puts a WireGuard tunnel on the Public profile, so
  a host's firewall can drop those questions. So a host also announces
  itself to every tunnel address every 4 seconds, and a searching game's
  socket waits on ports 27960-27975, where the announcements land. When
  the friend joins, the connection uses that same port. Each side has
  then sent to the other first, and a stateful firewall (Windows, Linux,
  macOS) lets the other's packets back in. This is how UDP hole punching
  gets through a NAT. No firewall rule is needed, nor an ICMP (ping) rule:
  the game never pings.

A game that stops answering drops out of the list 10 seconds later.
Typing an address ("Address or code" under Online: Join, or
`KHY_NET=join:ADDRESS`) still works for networks the search can't reach:
two different home networks, or a subnet bigger than a /23 where the host
is outside this computer's /24.

## Encryption

Every connection is encrypted, on a LAN too, with nothing to set up
(`khy/net/SecureTransport.h`, issue #44). The client and the server each
make a throwaway X25519 key; the server adds its long-term key and proves
it holds it; both derive one key per direction with BLAKE2b; every packet
is then sealed with XChaCha20-Poly1305 (Monocypher, already used for
`khy_seal`) and a counter as the nonce. So:

- nobody on the path (café Wi-Fi, a relay, an ISP) can read the password,
  chat, voice or moves, nor change or replay a packet: a packet that
  fails its check is dropped, and a peer sending more than 20 of those
  is dropped too;
- a joiner who knows the server's key (a join code: the relay hands it
  over) refuses any other, so nobody in the middle can pose as the
  server; typing a plain address has no key to compare with (encrypted
  all the same, like a first visit over https without a certificate);
- keys are forward secret: a server key stolen later doesn't open old
  recordings.

It costs 25 bytes per packet and a few microseconds of CPU. `khy_server`
keeps its key in `saveDir/server.key` (owner-only) and prints its
fingerprint at start; a game hosting makes a new key each time. The
handshake has its own version, so a game from before encryption can't
join a new one (and is told nothing it could use).

A game killed without leaving keeps its session open on the host until
ENet times it out (10-15 s). Joining again at once from the same computer
can get that session's encrypted data before the host's hello: the
joiner sets it aside and waits on; if the hello never comes, the error
says so and to join again in about 15 s (G857).

## How it works

```
 game (ShowcaseModule)      NetModule                 NetServer / NetClient      ITransport
 ---------------------      ---------                 ---------------------      ----------
 setLocalPlayer(state) ---> host: + bodies  -------->  snapshots, events    --->  ENet (UDP)
 remotePlayers()       <--- capsules, bodies <-------  interpolation        <---  Loopback (tests)
 sendEvent / onEvent                                   movement checks            ConditionedTransport
```

- **Transport** (`khy/net/Transport.h`): an interface with a reliable
  ordered channel and an unreliable sequenced one. `EnetTransport` is the
  real one (ENet, MIT); `LoopbackTransport` runs any number of peers in
  one process on a simulated network with a manual clock (the tests);
  `ConditionedTransport` adds lag, jitter, loss and duplicates to any of
  them (the panel sliders).
- **Serialization** (`khy/net/BitStream.h`, `Protocol.h`): Glenn Fiedler's
  pattern, one templated `serialize` function per message that both
  writes and reads, so the two can't drift apart. Values are bit-packed to
  their range and resolution: a position is 3 x ~23 bits at 1 mm, a
  rotation is "smallest three" in 35 bits. Every decoder rejects short,
  long and out-of-range packets; a fuzz test throws random bytes at all of
  them.
- **Sessions** (`khy/net/NetSession.h`): one server (the host's game, or a
  process of its own), any number of clients.
  - *Players*: each client moves its own player at once (no input delay)
    and sends its state 30 times a second. The server checks each move
    against speed limits (`MovementLimits`) and sends a `Correction` when
    one breaks them, then shares all players in its snapshots.
  - *Bodies*: the server's physics is the truth. Each snapshot is one UDP
    packet (1100 bytes); which bodies go in is decided per client by a
    priority accumulator: moving bodies gain priority faster than
    sleeping ones, and every body is sent eventually. Players work the
    same way once they fill more than 60% of the packet (up to 254 on a
    server): the ones in your group first, then the nearest, and every
    player is sent often. A player left out of one snapshot is listed
    as still there in a few bits, so nobody blinks out.
  - *Interpolation*: everything that isn't yours is drawn 100 ms in the
    past, between two received states, so it moves smoothly through
    jitter and a lost packet or two. A `ClockOffset` maps the sender's
    clock onto ours.
  - *Events*: reliable, game-defined messages (a shot, a push). The server
    receives a client's event and decides whether to apply and relay it.
  - *Calls*: a script's `net.call` is an event (`script_net::kScriptCall`)
    with a request id; the server's `net.handle` runs it and answers that
    player alone (`kScriptReply`) with the result or why not. A handler
    runs all or nothing (a store transaction, with its sends and spawns
    held back until it succeeds), the idea of SpacetimeDB's reducers
    (`khy/ScriptCalls.h`, docs/SCRIPTING.md "Calls"). A server without
    scripts answers "nothing answers" at once rather than passing the
    call on.
  - *Synced tables*: the server's scripts keep tables of keyed rows
    (`net.table`); a player's `net.watch` subscribes to one, whole or
    filtered on fields (court == 3), with `kTableSubscribe`. The server
    sends the matching rows, "ready", then per tick only the inserts,
    updates and deletes (`kTableRows`, packed into as few reliable
    events as fit). Reconnecting or a new host re-subscribes and shows
    only the differences. SpacetimeDB's tables and subscriptions,
    without SQL (`khy/net/SyncedTables.h`, `khy/ScriptTables.h`,
    docs/SCRIPTING.md "Synced tables").
  - *Groups*: one server holding many rooms, like the ten courts of a
    sport center. Every player and body is in a group (0 by default);
    a client is sent the players and bodies of its group and of the
    groups it shows, so a spectator in the lobby (group 9) can watch
    court 3 without the other nine courts' traffic. A non-solid player
    has no capsule in the server's physics, so spectators walk through
    the ball and never move it (`NetServer::setGroup`, `showGroups`,
    `setBodyGroup`, `setSolid`; in Lua `net.setGroup` and friends,
    docs/SCRIPTING.md "Groups"). Hiding and priority are about what is
    sent, not about cheating: fog of war (`sendPlayer`) still decides
    on top.
  - *Spawned objects*: things the host makes while playing (a server
    script's crate or breakable) are `Spawn` messages: an id, a kind and
    the builder's own description (up to 256 bytes). Each client builds
    its copy; late joiners get the ones still there (a thrown ball is
    "transient" and isn't thrown again for them). Bodies then travel in
    snapshots like the level's; `Despawn` removes them.
  - *Breaks*: `Break` messages carry which borders of a breakable broke on
    the host (below).
  - *Robustness*: protocol version (now 9) and game id checked at join,
    then the server's password if it has one (compared in constant time;
    `KHY_NET_PASSWORD`, or the panel's Password field) and its access list
    (`NetServer::admit`: bans, allow list), a full server says so, silent peers time out, clients sending bad
    packets, server-only messages or too many events are dropped.
- **Dedicated servers**: `NetConfig::dedicated` gives all slots to
  clients (no host player). `khy_server`, its roles, the directory and
  Docker are in docs/SERVER_HOSTING.md. A server's text for players
  (MOTD, `say`) is the event `kEventServerMessage`; NetModule logs it and
  shows it in the panel.
- **NetModule** (`khy/modules/NetModule.h`): the engine module that ties
  it to a game. The game registers its replicated Jolt bodies in the same
  order on every machine (`replicateBody`), gives its player's state each
  frame, and draws `remotePlayers()`. Other players get a kinematic
  capsule in the local Jolt world, so they block you and, on the host,
  push crates.

### Why the client simulates the crates too

The first version made a client's crates kinematic copies of the host's.
They looked right but could not be pushed: your character is blocked by
the local copy before your capsule on the host ever touches the real one.
Now a client simulates its crates like the host does, so walking into one
pushes it at once, and each frame steers every crate toward the host's
state (carried forward by its velocity to about "now"):

- velocity blend toward the host's velocity plus a position-error term
  (6/s, blended at 12/s), so contacts stay stable;
- a crate the host has asleep and that is (nearly) still here slides the
  last centimetres into place, because ground friction would otherwise
  eat the small correcting velocity and leave it a few centimetres off;
  not while you're walking into it, which is you starting a push;
- more than 2 m off (a reset, a missed tumble) it jumps.

Measured with two `khy_demo` instances: a guest pushes a crate 1.8 m, and
host and guest agree on where it stops to within 1 cm; with 80 ms lag each
way, 20 ms jitter and 5% loss both ends still agree within 1 cm. Under lag
a push feels heavier (the host's copy pulls back until it catches up).

### Breakables

FEMFX isn't deterministic across machines, so simulating each copy and
hoping isn't enough: one player's shot would crack the glass on one
screen and leave it whole on another. What *is* the same everywhere is
how a breakable is cut: its pieces are baked from a fracture seed
(`khy::bakeFracture`), and it breaks Khymera's own way, border by border
(`khy::BreakGraph`, PhysicsModule "Breakable"). So:

- The host's breakables break from their stresses as always. Each frame
  NetModule asks each replicated one how many borders are broken
  (a cheap count) and, when that changes, sends the new borders as
  `(piece, piece)` pairs with the breakable's seed.
- A client's copies are *followers*: they never break on their own, only
  along the borders the host sends. Same pieces, same borders, same
  result: the pieces the client sees are the host's. Where the debris
  then flies is each machine's own (cosmetic, like before).
- A client whose copy was baked with another seed (another object in that
  slot, a changed world seed) logs an error and leaves it alone instead
  of breaking it wrongly.
- Late joiners get every border broken so far, and breaks for a breakable
  they don't have yet wait until it's there.
- A joiner that builds its level again (`clearBreakables()`, then
  `replicateBreakable` once more: the dungeon builds the host's layout when its
  own differs) gets every break heard so far again. Breaks that came while its
  own level stood there (another fracture seed) are kept for that, not dropped
  (task 181b).
- A host that builds its level again (a new match: `clearBreakables()` on the
  host) sends `kEventLevelBreaksReset`; joiners then forget the breaks heard so
  far, so their own rebuild starts whole like the host's.
- Leaving a game makes them break on their own again.

Games call `replicateBreakable(handle)` for the level's breakables, in the
same order on every machine (khy_demo does it for the breaking yard);
script breakables are handled for you.

Breakables without FEMFX (`khy::RigidBreakables`, pre-cut pieces on Jolt,
docs/BREAKABLES.md) work the same way: `replicateBreakable(id, breaks)`
with the game's RigidBreakables, which is a `net::BreakableLink` like
PhysicsModule. Its borders are the bonds between pieces. Instead of a
seed, the check value is a hash of the cut (its pieces and bonds). A
follower takes no damage from hits, blasts or strikes; a strike still
pushes it. Lua's `breakable.box` in a game without FEMFX is spawned for
every player and bound for you, like the FEMFX one. Measured with two
`khy_demo` (no FEMFX) on one PC: the host's `sv_` script shoots a glass
pane and a stone wall. The host's pane breaks into 37 pieces and the
wall into 16; the guest's breaks into the same 37 and 16. Measured with two `khy_demo`
windows: the host's script drops a ball on a glass pane, the host's pane
breaks along 80 borders into 35 pieces, the guest's along the same 80 into
the same 35; the yard's stone wall, 6 borders and 2 pieces on both.

A break reaches a client about half a round trip after it happened (plus
the reliable channel's resend if a packet was lost), so on a client a
pane cracks a moment after the ball hits it.

### Movement checks

The server always checked moves against speed limits. With the level in
its own physics world, the host now also refuses (and sends the player
back to where it last was legitimately) a move that

- **goes through a wall**: the path from the last accepted position to
  the new one, 0.5 m above the feet, crosses static level geometry. The
  straight line or "up, over, down" must be clear, so stairs, vaults and
  ledge climbs pass; crates and other players don't count;
- **flies**: with nothing to stand on (0.6 m below) or hold (a wall or
  ledge beside you, for climbs, hangs and wall runs), it has either risen
  more than 3 m, or it has been in the air over 1.5 s without falling as
  (a third of) gravity would make it. Standing on a crate counts; your
  own stand-in capsule doesn't.

`khy/net/WorldMoveCheck.h` has the rules and `MoveCheckSettings` the
numbers (`NetModule::moveCheckSettings`; a glider or jetpack game turns
the fall rule off with `minFallGravity = 0`). The Network panel shows the
refusals and has a switch; the log gets one line per player per 5 s.
Any game can add its own rule through `NetServer::checkMove`.

### Input replay

Two models for players, chosen by the host:

- **Owner-predicted** (the default; co-op, sandbox, most games): your game
  moves your player and sends where it is; the host checks each move
  (above). Nothing to set up, nothing ever snaps back for an honest
  player, and it catches the blatant cheats. The speed limits hold over
  time too: a player saves up at most a second of travel
  (`MovementLimits::budgetSeconds`), whatever number of states it sends.
  Small cheats (running, but under the limit) get through.
- **Input replay** (competitive; tick **Input replay** next to Host, or
  `KHY_NET_REPLAY=1`): your game sends *inputs* (move direction, sprint,
  walk, crouch, jump, where you look) 60 times a second and the host runs
  everyone's movement itself. Where a player is, is whatever the host's
  own `khy::Locomotion` made of their inputs: speed hacks, fly hacks,
  teleports and walking through walls have nothing to send. This is the
  model of competitive shooters (Valve's Source, Overwatch, Rocket League).

Nobody wants to wait for the host before their player moves, so with
input replay your game still moves your player the moment you press
(prediction). It keeps each input and the state after it; when the host's
answer for an input disagrees (by more than 5 cm, or in another movement
state: a vault the host didn't do), it goes back to that input, takes
the host's position and plays every input since again (rewind and
replay). With an honest client and the same level both sides agree and
nothing moves; when they don't, the jump is hidden by fading a drawing
offset (`playerDrawOffset()`).

What makes it work (`khy/net/InputReplay.h`, `LocomotionReplay.h`):

- *Exactly the same numbers on both sides.* Inputs are quantized before
  the client steps them, to what the wire carries (`quantize()`), and
  both sides step fixed 1/60 s ticks whatever the frame rate.
- *Rewindable movement.* `RigidWorld::characterState()` saves a
  character completely (Jolt's own state of the `CharacterVirtual`:
  position, velocity, contacts, ground; its input, height and clock) and
  `setCharacterState()` puts it back; a `Locomotion` is plain data, so a
  copy is its whole state (`restore()`). A replayed character is stepped
  on its own (`stepCharacter()`, `setCharacterManual()`), one input at a
  time, so it can be replayed without stepping the whole world.
- *The host waits rather than guesses* (`InputQueue`). Each host tick a
  player may play one input. If theirs hasn't come (a slow frame, a
  jittery link) they stand still a moment on the host and the ticks are
  made up when the inputs arrive together, so the host runs exactly the
  inputs the client predicted with: a bad connection costs latency, not
  corrections. More than one input per tick on average can't be had:
  a client sending faster only fills the queue, whose oldest inputs are
  skipped (a jump in them still happens).
- *Loss.* Every input packet carries the newest 16 unacknowledged inputs,
  so a lost packet's inputs arrive with the next. The host answers with
  `InputAck` (the last input it played and the state after it) with
  each snapshot.

In a game: `NetModule::setPlayer(&locomotion, character)` once, then each
frame `if (!net.stepPlayer(input, dt)) locomotion.update(...)` instead of
updating it yourself: offline, hosting or with owner prediction it
returns false and nothing changes. The host creates a character and a
`Locomotion` for each joining client (at `replaySpawn(id)`) and runs
them. The showcase does all of this (`ShowcaseModule::stepNetPlayer`).

For now, with input replay: players don't block each other (the host's
characters don't collide with one another, so a client's prediction
doesn't bump into stand-ins either); a teleport or respawn is the host's
to make (one made by the client alone is put back); crates and other
bodies near you are the host's, so pushing one is predicted only as far
as your copy of it goes. Everything else (events, voice, spawns, breaks)
works as with owner prediction.

## Several players on one screen

Split screen online, like Halo: two (or more) people on one couch join
someone else's game from one machine, and the host can have friends on
its couch too. Up to 8 players share one connection (slot 0 is the
game's own player, slots 1 to 7 are guests); each is a player of its own
for everyone else, with its own id, name, state and movement checks.

```cpp
net.addLocalPlayer(1, "Sam");            // before or after host() / join()
// each frame, like setLocalPlayer(state) for the first one:
net.setLocalPlayer(1, samState);
net.localPlayerId(1);                    // its id in the game (0 until the host gave one)
net.isLocalPlayer(id);                   // one of this screen's? (don't draw it as a remote)
net.removeLocalPlayer(1);                // Sam puts the controller down
```

- On the wire (protocol 6, and 7 for 32 extra bytes): a client's `Guest` message asks for a player
  in a slot, the host's `GuestAck` gives its id or says why not (the game
  is full, a ban, input replay). `PlayerState` and `Correction` carry the
  slot. A host's own guests need no messages (`NetServer::addLocalGuest`).
- Guests count toward `maxPlayers`, so a full game turns the next guest
  or joiner away; the host's LAN and directory entries count them too.
- Nobody is sent their own screen's players in snapshots; the fog of war
  shows a player to a screen when any of its players can see it.
- Guests share their connection's events (the event's `fromPlayer` is
  the connection's first player) and voice (one microphone per machine).
- A guest leaving costs only it; the connection going takes its guests
  with it; kicking a guest tells its owner and keeps the connection.
- `NetPlayerState::extra` (up to 32 bytes, the game's own) travels with
  every state: Climb Race puts where the hands and feet are in it.
- Not with input replay yet: there each connection plays one player, and
  a guest is refused with the reason.

## Names and looks that change

A player's name and "character" (what others draw them as: a colour, a
car, an outfit) are sent when they join, and again whenever they change:
set `NetModule::playerName` / `playerCharacter`, or call
`addLocalPlayer(slot, name, character)` again with the new ones, at any
time. So a player who joins a lobby and then picks another colour shows
up in it on every screen.

- On the wire (protocol 10): a client's `Profile` message (slot, name,
  character); the host keeps it and tells everyone with a `PlayerInfo`
  for a player they already know. The host's own changes go out the same
  way (`NetServer::setLocalProfile`). A later joiner gets the newest.
- The player keeps their id: `NetClient::onPlayerChanged(id)` fires (and
  `NetServer::onProfile(id)` on the host), not `onPlayer`, which stays
  "joined or left".
- `Profile` counts toward the events-per-second limit; a new name passes
  the server's `admit` check like a joining one.
- Every online demo puts its lobby look in the character
  (`khy::Lobby::lookText`, "look:2.4|#5aa6ff": the choice numbers, then
  the game's own words after the bar), so LobbyModule shows everyone
  online with what they picked (docs/LOBBY.md "Online").

## In Climb Race

A whole game on top of the above (games/climb_race/Net.cpp, NetRace.h),
and a template for a menu-driven one:

- The start menu (docs/LOBBY.md) gets three rows with `lobby().addOption`:
  Online (Off / Join / Host), Game (what `NetModule::searchLan()` found:
  `lanGames()` gives address, port, host name, players and whether it's
  this game) and Join. Host calls `host()`, Join calls `join(address, port)`.
- Every lobby seat is a player: the first is NetModule's own, the others
  `addLocalPlayer(slot, name, character)`, with the lobby look and the
  exact colour as the character ("look:2.4|#5aa6ff", "|cpu,#..." for a
  CPU). The host's CPU climbers are host guests too, so they're players
  everyone sees. In the menu the other screens' players stand at the back
  of the line-up in their colours, on every screen.
- The host decides the race with game events (base 0x4300): Setup (the
  mountain, and which player climbs which face), Ready and Go (the
  countdown waits for every machine), Finish and Loose (a hold came off),
  Hit (Rockfall: a rock hit someone; it flashes on every screen).
- Each climber's pose is its NetPlayerState: feet, facing, state (on foot,
  climbing, mantling) and, in `extra`, the hands and feet relative to it
  (1 mm), the hips, and each hand's rock normal and grip: 29 bytes.
- `standIns = false`: the game draws the other players itself (a climber
  on the right face), so NetModule makes no capsules for them.
  `checkMoves = false`: a mantle over an edge looks like going through the
  rock to the wall check; the speed limits still apply.

The Flying demo (demos/flying_demo/src/Net.cpp) does the same with planes,
and raises the server's speed limits to a stunt plane's before hosting:
`NetModule::movementLimits` (a `net::MovementLimits`: horizontal, rise
and fall speed, slack, teleport cooldown, saved-up travel time) is what the host's server
checks every move against; set it before `host()`.

Tennis (games/tennis/src/Net.cpp, NetTennis.h, events from 0x5400) shows a
ball game: nothing about the ball streams. The hitter's machine sends the
hit (where, velocity, spin) and every machine flies the same maths from
the numbers as they come off the wire; the host is the umpire (Serve and
Point events, each point numbered so a late hit is dropped) and sends
its ball a few times a second only to put drift right. Its sport center
runs up to ten matches at once for everyone: each event names its match,
the host's CPU players for all of them go in one event ten times a
second, and a client at a court's gate asks the host, which keeps the
queues (a Gate request, a Board reply).

When a host quits, it tells every player ("the host ended the game")
before it closes, so they log it as news, not the warning a lost
connection gets.

## In the dungeon (co-op)

The dungeon demo (demos/dungeon_demo/README.md "Online", task 181) is the
host-authoritative co-op pattern on top of NetModule:

- Remote players are the game's own player (`starter::PlayerModule` with a
  `drive` hook that walks it to the network's state), so `standIns` is off.
  A jump of more than 3 m goes out with `kPlayerTeleported`; the host's
  movement check would refuse every later move otherwise.
- World state lives in Lua: joiners ask (`net.send("dg.ask")`), the host
  checks reach and answers everyone (`dg.ev`, numbered); a joiner first gets
  the host's options and everything so far (`dg.world`) and rebuilds when its
  options differ. Both screens log the same checksum of the world.
- The level's crates are `replicateBreakable` (through Lua:
  `online.replicateCrates`), so a joiner's crates are followers.
- Nobody stands in anybody (task 181b): every player's body asks for
  `CharacterDesc::solidToCharacters` (Jolt's character-vs-character
  collision), and a joiner sends no state until its script says it stands in
  the host's world (`online.stepAside`, after `dg.world`), stepping aside from
  whoever stands there first. Sent earlier, the host saw it at its own level's
  start: inside the host's rock with another layout, and the host's movement
  check bounced it between two places.
- An enemy is one of the host's local players (`addLocalPlayer`, a "bot
  slot"). Hits are decided by the host's CombatWorld; a joiner's swing is
  tested against where the enemy stood when the joiner saw it (a 1 s
  history of its positions on the host, matched to the position the joiner
  sends with the swing).

## From Lua: your player's state

A Lua game sends its player the way a C++ game calls `setLocalPlayer`: `net.setState{pos, velocity, yaw,
state, flags, speed, progress, aux}` (fields left out keep their value; `teleported = true` for a real jump),
and reads the others with `net.states()`, slid between ticks. Nearby voice chat comes from that `pos`. The
surf demo (demos/surf_demo, docs/SURF.md) uses it for each surfer: their board's place and heading, and
paddling / riding / wiped out in `state`.

## In khy_demo

- Players: the local character model, with its own animator per remote
  player, driven by their state (locomotion state, speed, traversal
  progress, crouch, fall height). Without the animation library installed
  they're boxes.
- Crates and the moving platform are the host's. R on a client asks the
  host to reset them.
- Spawned things: a guest's spawn menu asks the host, which makes the
  thing and shares it with `spawn` / `bindSpawnedBody`, so everyone sees
  it. What a guest lifts, the host carries in front of them; throws fly
  for everyone. `KHY_DEMO_ONLINE=1` on a host and a guest tests it.
- Shots: everyone sees every FEMFX ball. The breaking yard's glass,
  plank and stone wall break on the host and in the same pieces for
  everyone (Breakables above).
- Scripts: what `sv_*.lua` spawns shows up for everyone (docs/SCRIPTING.md
  "Multiplayer").
- Internet servers: the Network panel (F1) lists the public servers a
  directory knows for this game (docs/SERVER_HOSTING.md "Servers helping
  each other"): `KHY_DIRECTORIES=host:port` fills it at start, Refresh
  asks again, Join connects (with the Password field's password). Players
  get the same list without the developer panel on the title's **Play
  online** page (docs/GAME_SHELL.md). `KHY_NET=list` joins the first
  listed server that can be joined, `KHY_NET=list:NAME` the one called
  NAME (tests and proofs without a click; a replay joins the same address).
  One set of rules for all three (`khy/net/ServerBrowser.h`, tests
  `ServerBrowser.*`). The list is asked for and read in `frameStart`, so
  it also arrives while the title has the game frozen.

## Tests

`tests/test_net.cpp` (all in CI):

- BitStream: round trips at the edges of every range, quaternions,
  strings, reading past the end.
- Protocol: every message round trips; truncated, padded, wrong-type and
  random packets are rejected (fuzzing).
- Loopback network: connect, both channels, disconnect; loss, delay and
  reordering only where UDP would (reliable stays complete and in order).
- Sessions on the loopback network: join and see each other and the
  host, bodies by priority within one packet, events and relays, a wrong
  version, a wrong game and a full server turned away, impossible moves
  corrected while a real teleport is allowed, a peer sending garbage
  kicked, leaving seen by everyone, other players still smooth at 80 ms
  ±25 ms lag with 10% loss.
- Real UDP: two ENet hosts on one PC, LAN discovery finds the host, a
  client joins and both see each other.

v2 adds (in the same file): `Spawn`, `Despawn` and `Break` round trips
and fuzzing, script spawn descriptions (damaged or out-of-range ones
refused), spawns reaching clients and only the persistent ones reaching
late joiners, breaks sent once and replayed to late joiners (2500 borders
split over several messages), a client sending server-only messages
kicked, and the game's move check refusing and correcting.

Several players on one screen adds: a client with two guests and a host
with one, where everyone sees everyone else (the extra bytes too), nobody
gets their own screen's players, a guest leaving and a connection going;
guests filling a server so a late joiner is turned away, a kicked guest's
owner told and still connected; guests refused under input replay; a
guest's impossible move corrected by its slot, not the first player's.
The fuzz test covers `Guest`, `GuestAck`, `Profile` and states with extra
bytes. A look picked after joining (the host's, a client's, a guest's)
reaches everyone with the same ids, isn't taken for a join, and reaches
a later joiner.
The host ending the game tells its players so (`endedByServer()`), which
is not a lost connection.

Groups add: a snapshot's "still there" list round trips; 100 players on
one server all keep moving for everyone, fresh and never shown as
hidden, though a snapshot holds only some of them; two courts don't see
each other's players or ball, a spectator in the lobby sees the court it
watches and is a ghost, moving a player shows it on its new court and
leaving forgets its group.

`tests/test_break_graph.cpp`: a follower given the host's borders ends up
with the host's pieces; borders that don't exist can't be broken.

`tests/test_move_check.cpp`: walking, jumping and a 30 m fall pass; through
a wall is refused; a vault, a ledge climb and five seconds hanging pass;
rising or hovering in the open is flying; a crate holds you up, your own
capsule doesn't; the honest fall after a refusal passes.

`tests/test_rigid_world.cpp`: bodies switch between dynamic and kinematic
(kinematic ones hold still and push, dynamic again they fall).

`tests/test_input_replay.cpp` (input replay): the host plays each input
once and in order, waits for a late one and makes the ticks up, skips a
lost one after a few ticks, and a client with a fast clock or one that
goes quiet and bursts gets no extra distance; a press in a skipped input
still happens; a fair client is never corrected, a push only the server
knows about is rewound and replayed to the server's exact position, as
is another movement state in the same place; inputs round trip bit for
bit as the client stepped them; a Jolt character and its Locomotion put
back mid-run move exactly the same again through a vault; and over a
simulated network with lag, jitter and loss a Locomotion player vaults
the same on both sides, a client with a wall missing from its level is
stopped by the host's, and a cheat's fast clock buys nothing.

## Storm test (row 80)

How many players can a machine carry, and does a server stay in its tick
budget while somebody throws junk at it? `tools/khy_storm` answers with
three programs in one, run on separate machines or terminals:

```bash
# the machine under test: 4 game servers on UDP 27960-27963, 250 players each
./tools/khy_storm serve --servers 4 --players 250 --seconds 600 --report serve.jsonl --label 1k
# another machine: 1000 bots, 100 joining per second, spread over the 4 ports
./tools/khy_storm bots --to game.example.org --servers 4 --count 1000 --join-rate 100 --threads 8 --seconds 600 --report bots.jsonl --label 1k
# a third (optional): bad traffic at the same time
./tools/khy_storm bad --to game.example.org --servers 4 --flood 50 --junk 500 --badmsg 20 --slow 50 --spam 8 --seconds 600 --report bad.jsonl
```

- **serve** hosts DedicatedServers (what `khy_server` runs) on consecutive
  ports, each on its own thread, and every `--window` seconds (5) prints
  each one's milliseconds per tick: average, p50, p99, longest, and how
  many ticks went over the budget (1000 / `--tick`, 16.7 ms at 60 Hz),
  with its players, bad packets, corrections and packets the
  per-connection limits dropped. `--interest METRES` and `--deltas 1`
  turn on row 81's savers (each player is sent only who is near; players
  as changes since the client's ack), the same as `interestRadius` and
  `playerDeltas` in server.json: run a rung once without and once with
  them for the before/after.
- **bots** are headless players, encrypted like real ones
  (SecureTransport over ENet, one socket each). Each walks out from a
  home point and back at its own pace, stands or emotes now and then,
  jumps every few seconds, and reports an animation state (idle, walk,
  run, jump, emote) with `--extra` bytes per state standing in for
  animation layers. Every motion follows from the bot's seed, so a run
  repeats exactly, and stays inside the server's movement limits: a
  correction in the server's report means a real problem. Reported:
  players in, joining, refused, dropped, bytes per player per second up
  and down, round trip, loss, and how many others a bot is shown.
- **bad** sends: `--flood` connections a second that finish ENet's
  handshake and then say nothing (the server drops each at its hello
  timeout, 5 s); `--junk` raw datagrams a second that aren't ENet at all,
  their first byte walking through every value; `--badmsg` connections
  that finish the encryption handshake and then send garbage messages
  (the game's parser sees them; the server kicks each after
  `maxBadPackets`, and it comes straight back); `--slow` real players
  that read their socket only every `--slow-every` seconds (3); `--spam`
  connections that say a proper hello and then send valid packets at
  `--spam-rate` a second (3000, five times the 600 a player may): the
  server drops what is over the allowance unread (its `floodDropped` in
  the serve report) and drops each spammer after 5 s of it ("flooding"),
  and it comes straight back. Only `--spam` moves the server's
  `floodDropped`: a `--flood` connection never sends a packet (the bad
  report's own `floodDropped` counts those that ended, the hello timeout)
  and a `--badmsg` one is kicked for garbage long before its allowance.

Every option can also be set as `KHY_STORM_<OPTION>` (`--join-rate` is
`KHY_STORM_JOIN_RATE`); a flag wins. `--report` appends one JSON object
a line, with `kind` `server`, `bots` or `bad` and the `--label`. Reports
carry no addresses, so they can be posted as they are.

Limits to know: a server takes at most 254 players (player ids are one
byte), so 1,000 players are 4 servers, 10,000 are 40; one server for
everyone waits for the grid (row 81). Each bot needs a socket and a file
descriptor: the tool raises its soft limit to the hard one and prints
it; raise the hard one (`ulimit -Hn`) for big rungs. Bots on one machine
share its CPU: past a few thousand, spread them over machines (each with
its own `--seed`) and add the reports up.

The ladder (1k, 5k, 10k, 50k players) runs one rung at a time on a PC;
the numbers go into a table here once measured.
Tests: `tests/test_storm.cpp` (bots repeat exactly, never pass run pace
or leave their area, play every state; the tick meter; junk covers
every first byte; JSON lines; twelve bots on a real DedicatedServer over
the loopback network are never corrected and all see each other).

## Rollback

Fighting games (GGPO, Skullgirls, Street Fighter 6) do not wait for the other
player. Every machine runs the whole game; where the other player's input has not
arrived yet it **guesses** (they will keep doing what they did) and carries on at
once. When the real input arrives and the guess was wrong, the machine loads the
state from before the mistake and re-runs the frames with the right input, faster
than anyone can see. With a good line nobody waits; with a bad one you see a character
snap, not a frozen game. `khy/Rollback.h` (ENG-F55) is that, with no engine
dependencies.

It needs one thing of the game: **determinism**. The same inputs from the same
state must give the same next state on every machine (a fixed time step, no
wall-clock reads, no unordered-container order, the same random numbers; floats
are fine on one CPU architecture and compiler). `rollbackSyncTest` checks it for
you, from a single machine, before you ever go online.

```cpp
khy::RollbackConfig cfg;  cfg.players = 2;  cfg.inputSize = 2;  cfg.inputDelay = 2;  cfg.maxPrediction = 8;
khy::RollbackSession session(cfg);
session.setLocalPlayer(myIndex);

khy::RollbackGame game;                       // what the game can do with its state
game.save    = [&] { return world.toBytes(); };
game.load    = [&](const khy::Bytes& b) { world.fromBytes(b); };
game.advance = [&](const std::vector<khy::Bytes>& inputs) { world.step(inputs); };   // one fixed frame

khy::RollbackDriver driver(session, game);

// every tick of a fixed 60 Hz loop:
auto status = driver.tick(readMyInput());     // guesses, advances, rolls back and re-runs when a guess was wrong
if (status == khy::RollbackSession::Status::PredictionLimit) { /* too far ahead of them: this tick waits */ }
send(session.makePacket());                   // to every other player, unreliably (UDP)
for (auto& p : received) session.receive(p);  // what arrived
for (auto& e : session.takeEvents()) { /* Desync, Rollback, Disconnected */ }
```

For a game that does not want the driver, `session.advance(requests)` returns the
list of things to do, in order: `Save(frame)`, `Load(frame)`, `Advance(frame, inputs,
predicted)` (the GGPO / GGRS style), and the game stores the snapshots itself in a ring
of `session.snapshotSlots()`.

- **Input delay** (`inputDelay`, frames) is the usual trade: a button is seen
  that many frames later, and the others' inputs have that long to arrive before
  they are needed. Two or three frames is invisible; more means fewer rollbacks.
- **Prediction limit** (`maxPrediction`): the simulation never runs further ahead of
  the last input everyone has than this; then `tick` returns `PredictionLimit` and
  the game waits. A rollback is never deeper than it.
- **Packets** are small (about 40 bytes plus 2 bytes per unconfirmed frame), carry every
  input the others have not acknowledged yet (so a lost packet costs nothing, and a
  late or doubled one is harmless), and are checked on the way in: a wrong header,
  size, sender or an absurd frame is refused and changes nothing. Send one every tick.
- **Desync detection**: every `checksumInterval` frames the machines compare checksums
  of a state both consider final; a difference raises a `Desync` event with the frame
  and both checksums.
- **Time sync**: `session.recommendedWait()` (0..8) says how many ticks the machine
  that is running ahead should skip so the other can catch up.
- **Disconnects**: `disconnectPlayer(player, fromFrame)` plays zeros for them from a
  frame every machine agrees on (the game sends that agreement itself).
- 1 to 8 players; `session.stats()` counts rollbacks, frames re-run, the deepest
  rollback, guesses and how many were wrong, stalls and packets.

Tested (`tests/test_rollback.cpp`) with a deterministic toy game over a simulated
line with lag, jitter, 25% loss, doubled packets and reordering: in every case both
machines end with exactly the state of a sequential run, no false desync is
reported, a machine whose game disagrees is caught within the checksum interval,
and garbage and damaged packets (thousands, at random) never crash it.

### Over a connection: RollbackLink, spectators

`khy/net/RollbackLink.h` puts the session on any `ITransport`, so a rollback game
plays over the internet with nothing else to write:

```cpp
khy::net::RollbackLinkConfig c;
c.rollback = cfg;                  // players, input size, delay: the host's are used by everyone
c.game = "local.my_fighter";       // only the same game and version may join
khy::net::RollbackLink link(transport, game, c);
link.host(27980, "Kees");          // seat 0; or link.join("192.168.1.20", 27980, "Mayi"[, spectate])
// every frame: link.update();  every fixed tick: link.tick(myInputBytes);
```

- **Seats**: the host is seat 0 and the match starts when every seat is taken (the
  host sends a `Start` with the seed and the names). A guest of another game or
  another version is refused with the reason.
- **A star, not a mesh**: the host passes each guest's packets on to the other
  guests, so one forwarded port or one join code is enough for up to 8 players.
  The rollback packets go unreliable; the lobby and spectator messages reliable.
  A packet whose sender isn't the peer's seat is dropped.
- **Spectators** (`join(..., spectate = true)`, or anyone who joins a full or running
  match, up to `maxSpectators`) get every input once all players' input for a
  frame is known, from frame 0: they run the same game on them, never guess, never
  roll back, keep `spectatorDelay` frames in hand against bursts, and a late one runs
  through what it missed at up to `spectatorCatchUp` frames a tick.
- **Leaving**: when a guest drops, the host picks the frame from which its input is
  zeros and tells everyone (`Left`), so every machine, spectators too, stays the same.
  A guest who loses the host gets `HostLost`.
- **Frame pacing**: when this machine runs ahead (`recommendedWait`), `tick` gives up
  a tick (`Skipped`) at most once every `skipCooldown` ticks.
- **A recording**: `inputLog()` is every frame's inputs from frame 0 on every machine:
  it replays to the same state (a replay of an online match, ENG-F54). The session's own
  replay records the match too (`config.tape`, docs/DETERMINISM.md "Online games").
- `hold()` keeps sending without a new frame (an end screen, a pause both agreed on).

`khy/net/RollbackOnline.h` does it on a real socket: ENet, every packet encrypted
(`SecureTransport`), simulated lag if asked, and the relay for join codes and
matchmaking: `host(name)`, `join("K7M-Q2P@relay" or an address)`, `findMatch(name,
rating)`. games/rollback_fight is a whole game on it.

Tested in `tests/test_rollback_link.cpp` on the loopback network with 40 ms, jitter
and 10% loss (two players, four players through the host, early and late spectators,
a player leaving, the host leaving, refusals, garbage from a stranger, frame pacing),
and `tests/test_matchmaking.cpp` over this machine's UDP with a real relay: by
address, by join code with a spectator, and by Find a match.

Not done: a deterministic physics (Jolt is not guaranteed bit-for-bit across
machines; a fighting game's own fixed-point logic is), and moving the host (when it
leaves, the match ends).

## Lanes (Kontact, G807)

The Kontact report (2026-12-14) asks for network, physics and gameplay as lanes that are not tightly coupled: every machine plays on
its own copy, and the lanes merge into it when their data arrives. Most of that is how the sessions already work; this is where each
lane lives and what the report adds.

| Lane | Today | Rate | Added by the report |
|---|---|---|---|
| Players | `PlayerState` (or `Input` under input replay), unreliable, newest wins; each client moves its own player at once, others are drawn ~100 ms back | `stateHz` 30 | nothing |
| Bodies | `Snapshot`, unreliable: every chosen body whole (~20 bytes: 16-bit id, 67-bit position, 35-bit rotation, 42-bit velocity) | `snapshotHz` 30 | NET-1 body deltas (`khy/net/BodyDeltas.h`): only what changed since the client's ack, no velocity, ids by gaps; 48 moving bodies ~375 bytes against ~960 whole. Needs an ack from the client (its newest read tick), which `PlayerState`/`Input` do not carry yet |
| Events | `GameEvent`, reliable, one message per event as it happens | as they come | batched: hits, dents and breaks of one net tick in one packet (NET-3..6), so a heap of hits is one send, not dozens |
| World changes | `Break` (reliable, borders of a breakable), `Spawn` / `Despawn` | as they come | dents (NET-6): where and how deep, applied in any order to the same result |
| Voice | `Voice`, unreliable, its own sequence numbers | 50 a second | nothing |

The local copy is the client's own physics world: it keeps simulating every body (see "Why the client simulates the crates too")
and the bodies lane pulls it toward the host's state when a packet arrives; a lost packet means the copy runs on its own a little
longer, never a stall. The lanes "merge, diverge and converge" through the server: it is the only place they meet (a hit event is
checked against the host's bodies, then its result goes out on the world-changes lane to everyone).

Status: the body delta codec and its loopback test (48 bodies, 450 bytes, 1 mm, 10% loss) are in, and so is the event batch
(`khy/net/EventBatch.h`: a net tick's hits, dents in the body's own space and breaks in one message, 30 or 60 a second; dents give
the same map in any order). Both ride in the sessions since protocol 11: `NetConfig::bodyDeltas` sends the bodies as a
`BodyDeltas` message per snapshot (the client answers each with a `BodyAck`; velocity is taken from two states on the client), and
`NetServer::batchHit` / `batchDent` / `batchBreak` go out as one reliable `EventBatch` per net tick (`NetConfig::eventHz`, 30 by
default); clients get them in `NetClient::onEventBatch`. `bodyDeltaBytes()` and `eventBatchBytes()` on both sides count the bytes.
Next: a 2-PC run in a game with bytes per second and matching hits and dents.

## Limb hits (Kontact, G811)

A blow on a character lands on its real skin (`khy/BonePieces.h`: one closed piece per bone, see docs/KONTACT.md "Hits").
Online the client that swung sees it land first, on the pose it was drawing, which is a little in the past. So the client
claims the hit and the host judges it (`khy/LimbHits.h`, `khy/net/LimbHitMsg.h`):

1. The client finds the hit on the pieces it draws (`findLimbHit`) and sends a `LimbHitClaim`: the target, the piece, the
   point in the piece's rest (bind) space, the net tick it was drawing (with sixteenths, for a client that draws between
   snapshots) and where it saw the point. 24 bytes.
2. The host keeps every character's bone poses of the last 32 ticks (`LimbPoseHistory`, recorded every net tick after the
   animation), poses the target as it was at the claimed tick and judges the claim (`judgeLimbHit`). It refuses a piece the
   target does not have, a tick it no longer keeps, a point more than 1 cm off that piece's skin, a point more than 25 cm from
   where the client says it saw it, and, when the host knows the blow (`LimbBlow`: the fist's or blade's path), a point
   more than 5 cm from it. Each number is in `LimbHitRules`.
3. A hit the host takes goes to everyone as a `NetLimbHit`: target, piece, rest point, who struck. 10 bytes. Every machine
   puts the wound mark at that rest point on that piece, so it sits on the same spot of the skin whatever pose it is drawn in.

In a fight on the host itself, `CombatWorld` does the same on its own: give a fighter its skin (`Combatant::setSkin`) and
`HitEvent::onSkin`, `piece` and `rest` say where a blow met it; `HitboxHistory::rewind` takes the skin back with the hurt
boxes (docs/HITBOXES.md "Online play").

Measured (test `LimbHits.HostAndClientAgreeOnThePieceAndThePointWithin5mm`, cloud machine, an arm of two bones that walks,
turns and bends, claims at fractional ticks): 244 of 244 claims judged, all on the same piece; the host's pose puts the
claimed point at most 1.61 mm from where the client saw it, and the wound mark lands at most 0.79 mm from the client's
point. The client and the host blend between ticks the same way (`khy::blendPoseMatrix`: the turn by slerp, place and size
straight).

Try it online: the dungeon's sparring partner with `KHY_OPTION_SPAR=1 KHY_OPTION_SPAR_SKIN=1` and `KHY_NET=host` on one
PC, `KHY_OPTION_SPAR_SKIN=1 KHY_OPTION_SPAR_BOT=1 KHY_NET=join:ADDRESS` on the other (demos/dungeon_demo/README.md
"Online": the joined screen claims what its blade meets, the host logs each claim's seenOff). From Lua:
`combat.body(id, instance, {skin = true})`, `combat.skinTouch`, `combat.skinRecord`, `combat.skinJudge`,
`combat.skinPoint` and `net.drawTime`.

[theory] A game whose pose is not the same on both sides (procedural leaning, foot placement, look-at, hair that pushes the
head) will be further apart than this; `LimbHitVerdict::seenOff` is the number to log in a 2-PC run before trusting the
1 cm and 25 cm defaults. Next: a 2-PC run in a fight game that logs `seenOff`, and a wound-mark film.

## Same shapes everywhere (Kontact, G813)

Shapes that a game fits to its models at start (`shapes.fit`, khy/ShapeFit.h) can come out a hair apart on two
machines (another compiler, another CPU), and online that means a crate rests or a wheel meets a kerb a little
differently on each screen. So a packaged game ships the shapes of the PC that packs it, and host and joiner compare
one number for them at join, the way breakables compare their seed.

- Ship: `tools/packaging/ship_shapes.py --game <game folder> [--models <art folder>]` copies the fits from this PC's
  fit cache (`shape-fits.bin` next to the model cache) into `<game>/shapes/shape-fits.bin` and prints
  `shapes <number>: N fit(s)`. Play the game once on that PC first so every model it fits is in the cache.
- Start: the engine reads that file before the first fit (`FitCache::readShipped`; log `shapes: ... shipped (shapes
  <number>)`). Every shipped model is found, not fitted, on every machine, the phone too, and the user's own cache
  file is left as it is.
- Join: the Hello and the Welcome carry the number (`HelloMsg::shapes`, `WelcomeMsg::shapes`, protocol 14;
  `NetConfig::shapes` is set from `khy::shapefit::shippedShapesNumber()`). When both sides ship shapes and the
  numbers differ, the host logs "joins with other collision shapes" and counts it (`NetServer::shapesDiffered`),
  the joiner logs "the host's collision shapes differ" and `NetClient::shapesDiffer()` is true. With
  `KHY_NET_SAME_SHAPES=1` (`NetConfig::sameShapes`) the host turns such a joiner away and says why. A game without
  shipped shapes (number 0) is never compared.

The number (`khy::shapefit::shapesNumber`) is FNV-1a over every fit by key: positions and sizes counted in 0.1 mm,
turns in 1/10000 (q and -q the same), so the order of the file and float noise do not change it, and a part moved
1 mm does. Coverage and other figures are left out: only what collides counts. Test:
`ShapeFit.ShippedFitsAreFoundAndTheirNumberChangesOnlyWhenAShapeMoves`,
`NetSession.AJoinerWithOtherShapesIsToldAndTurnedAwayOnlyWhenTheServerAsks`; ship_shapes.py prints the same number
as the engine for the same file [proven on the cloud machine].

Not yet: `tools/export` does not call ship_shapes.py by itself, and shapes made at import (the cooked exact shapes) are
not in the number; both are next steps once a 2-PC run shows a difference.

## Animation sync (row 82)

Other players' characters are posed on every machine from the same clips: what travels is what their
animator shows, never bones (`khy/net/AnimSync.h`). Per layer: which state (an index into names both ends
agree on), where it started on the session's shared clock, how fast it plays and the layer's weight; then the
mixers' parameters (speed, direction). Two layers and two parameters are 13 bytes, at most 38. It rides in
`NetPlayerState::anim` (protocol 12) next to the position.

```cpp
khy::net::AnimSync sync({ "Idle", "Walk", "Run", "Climb", "Vault" }, { "speed" }); // the same on every machine
// The player's own machine, each state it sends:
state.anim = sync.write(sync.capture(myAnimator, client.serverTime(now)));
// Every other machine, each frame, before the animator's update:
khy::net::AnimSyncState shown;
if (sync.read(remote.state.anim, drawClock, shown)) sync.apply(theirAnimator, shown, drawClock, dt);
theirAnimator.update(dt);
```

`drawClock` is the shared clock at which remote players are drawn (`serverTime` less
`NetConfig::interpolationDelay`). A state's place follows from its start on the clock, so a lost packet changes
nothing and lag only delays a change: at 100 ms lag and 5% loss the remote copy plays the same clip at the same
place within one frame (test `AnimSync.TwoMachinesShowTheSameClipWithinAFrameAt100msLagAnd5PercentLoss`). A
change seen a packet late is caught up over a tenth of a second instead of jumping.

The shared player body (`games/template/animation/PlayerBody.h`) uses it for remote players: `captureAnim(net.sharedTime())`
into `NetPlayerState::anim`, and on every other machine `showRemoteAnim(state.anim, net.remoteDrawTime())` each frame
before `update()`. The base layer's walk, run, crouch, jump and fall (`PlayerBody::syncNames()`) then play at the sender's
place and speed wherever the copy plays the same state; the copy still picks its states from the Locomotion state it is
shown, and the arms, vaults, climbs, hangs and IK stay local. Climb Race sends and applies it (row 82 step 2). A
player from an older build sends no `anim` and is animated as before.

## Many players on one server (row 81)

Three settings on the server (`NetConfig`) for big games. They act on the server only; clients need nothing:

| Setting | What it does |
|---|---|
| `interestRadius` (metres, 0 = off) | Each client is sent only the players and bodies within this distance of one of its screen's players (`khy/net/InterestGrid.h`: a grid of cells on the ground, rebuilt each snapshot round, so a query costs about the neighbours). A player already sent stays until it is `interestKeep` (1.25) times as far, so the edge doesn't flicker. A screen with no position yet is sent everyone; fog of war and groups still apply on top. A body that leaves the area stays where it was last sent. |
| `playerDeltas` | The players go as deltas against the snapshot the client acked (`khy/net/PlayerDeltas.h`, `Snapshot::playerDeltas`, answered by `PlayerAck`; protocol 13): a still player costs its id and 2 bits, a running one its position change (8 or 14 bits an axis), velocity change, yaw change and only the other fields that changed. The snapshot's player budget counts those bits, so far more players fit one packet. The server quantizes each player once a snapshot round for every client and counts each player's bits once per client (row 81 round 2: with 250 players the savers' own cost went from about 5 ms a tick to about 1.5 ms in a cloud bench; the bytes sent are the same). |
| `flood` (`FloodLimits`) | What one connection may send: 600 packets and 128 KB a second, with up to a second of it saved up. More is dropped before it is read (`NetServer::floodDropped()` counts them), and a connection that floods for 5 s on end is dropped ("flooding"). A legal screen of 8 players stays well under it. On by default. |

Tests: `tests/test_net_scale.cpp` (the grid against a loop over everyone; a flood kept to its allowance and kicked, the real
client untouched; 40 players through 10% loss exact to the snapshot's steps in under half the bytes; a session where the edge
holds). The storm ladder (row 80, `tools/khy_storm`) measures the same over real sockets. Ids stay one byte (254 players a
server): more players means more servers.

## Not yet

- Lockstep for RTS (docs/ACTION_PLAN.md; rollback is done, see "Rollback"); with
  input replay: player-vs-player collision, host-side respawns, and
  lag-compensated hit checks (rewinding the other players to what the
  shooter saw).
- Remembering a server's key per address (so a plain-address join can
  warn when it changes); a relay per region picked by ping.
- Breaking on a client before the host says so (predicted breaks): today
  a client's pane cracks half a round trip after the hit.
- FEMFX objects that aren't breakables (a thrown ball, soft bodies) aren't
  in snapshots: each machine simulates its own copy.

## Voice

Voice chat is built in (`khy::VoiceModule`, `KHY_ENABLE_VOICE`, on by
default), with nothing to sign up for:

- **Codec**: Opus (BSD), 48 kHz mono, 20 ms frames at 24 kbit/s by default,
  with in-band forward error correction: a single lost packet is rebuilt
  from the next one. `Voice` messages go on the unreliable channel.
- **Talking**: push-to-talk (the `voice.talk` action, **B** by default,
  rebindable like any action; khy_demo moves it to **P** and **LB**, since
  B is one of its Lua toys), voice activated (a gate that follows the
  room's noise floor, with a short hangover so word ends aren't cut), or
  open mic. "Hear myself" in the Voice panel tests the microphone.
- **Who hears it** is decided by the server (`net::VoiceRules`, set on
  `NetModule::voiceRules` by a host): **Nearby** (proximity: within
  `proximityRange`, 40 m by default, and heard from where the speaker
  stands), **Team** (a `team(playerId)` function; unset = everyone), or
  **Everyone** (heard like a radio, not from a place). The server stamps
  who spoke (a client can't pretend to be someone else), caps each
  speaker at 60 packets a second, and never gives out anyone's address:
  all voice goes through it. `khy_server`'s console has `mute` / `unmute`.
- **Hearing**: each speaker has a jitter buffer (60 ms cushion, reorders,
  drops what arrives after its turn, conceals up to 100 ms of loss) and a
  live `AudioStream` voice in the mixer (category Voice), so voices are
  placed, occluded and reverberated like any other sound. Mute or set
  the volume of anyone locally; `speaking(id)` lets a game draw a
  speaker icon.
- **Proximity chat you can see** (`khy::VoiceHudModule`, add it after
  the VoiceModule): the direction a voice comes from matters most, so it
  is heard *and* shown.
  - Heard: a Nearby voice plays from the speaker's mouth (their network
    position + `Settings::mouthHeight`, or the game's `speakerPosition`
    hook), panned, delayed between the ears in Binaural mode, muffled
    when behind you or a wall, and fading out to `hearingRange`. Hosting,
    the server's `proximityRange` follows `hearingRange`, so nobody out of
    range is even sent the voice. The pause menu's "Headphones: sharper
    direction" switches the mixer to Binaural (a delay and head shadow
    per ear instead of a plain pan).
  - Shown: a ring over each talker's head that pulses with their voice,
    with their name; someone out of view gets an arrow at the edge of the
    screen pointing their way (top = ahead, bottom = behind).
  - The list: players near you who talked lately, nearest first, one
    numbered slot each with a direction arrow, distance and level. A slot
    keeps its number while they talk and nothing moves while the menu is
    open. The pause menu (khy::DemoPanelModule) gets a "Voices nearby"
    section with **one mute per slot** ("1  Mute Sam  (8 m left)"), how to
    talk (hold a button, or when I speak), and markers on/off. Muting is
    local; a muted player's slot stays, greyed, so you can unmute them.
  - The data behind it is `VoiceModule::talkers()` (who, speaking, muted,
    distance, azimuth, elevation, level), for a game that draws its own.
  - Used by games/party and games/tennis (the sport center), both at a
    30 m hearing range.
- **Off**: `setEnabled(false)` turns voice chat off for this player:
  nothing is sent and nobody is heard until it's turned back on (Party's
  Voice row in the menu and its pause panel).
- **Cleaning the microphone** (`khy::voice::VoiceCleaner`), before
  coding, on by default, switches in the Voice panel:
  - *Echo cancellation* (SpeexDSP's MDF filter, BSD): without headphones
    the microphone hears the speakers, and the others would hear
    themselves back. The mixer hands voice chat everything it plays
    (`AudioMixer::setOutputTap`); an adaptive filter learns the path from
    speaker to microphone (up to 200 ms of delay and room echo) and
    subtracts it, then a residual echo suppressor takes out what's left.
    The panel shows how many dB it took out. Needs the audio output at
    48 kHz (the default).
  - *Noise suppression* (RNNoise 0.2, BSD): a neural network trained on
    speech takes out fans, keyboards, traffic and hiss, which also keeps
    the voice gate from opening on noise. Its trained model is a separate
    download at build time (pinned by hash) with two sizes; the build
    option `KHY_RNNOISE_MODEL` picks one:

    | | RNNoise 0.1.1 (before) | 0.2 `little` (default) | 0.2 `regular` |
    |---|---|---|---|
    | A fan's hum, in the test | 51 to 57 dB quieter | 71 to 84 dB | 67 to 87 dB |
    | CPU for one 20 ms microphone frame (`khy_bench` `voice_clean_noise_20ms`, cloud VM) | 0.22 ms | 0.29 ms | 0.69 ms |
    | Added to the program | 0.1 MB | 2.9 MB | 5.6 MB |

    All far under the 20 ms a frame lasts, and there is one microphone per
    player. `little` is the default because on steady noise it does what
    `regular` does at less than half the cost; how each sounds on a real
    voice is for ears to judge (`-DKHY_RNNOISE_MODEL=regular` to compare).
    On x86 the fast code paths (SSE4.1, AVX2) are picked when the game
    starts, so one build runs on an old CPU too.
  - In the tests: the echo canceller: a speaker echo 25 ms late
    with a reflection 21 dB quieter after 4 s of learning.
- `KHY_VOICE=off` keeps the microphone closed; `KHY_VOICE_NOISE=off` /
  `KHY_VOICE_ECHO=off` switch the cleaning off; `KHY_VOICE_TONE=440`
  sends a test tone instead of the microphone (not cleaned), to check a
  connection with nobody talking. It is paced like a microphone: a slow
  frame sends at most 0.1 s of tone, never one burst (PF2e).
- **What it costs, and when** (PF2d): cleaning and coding is about 0.3 ms
  of a cloud CPU core for every 20 ms of microphone. It only runs while
  someone can hear it: online with another player, "Hear myself" on, or
  online alone while you talk (so your "talking" marker still lights).
  Offline (most of the time in a single-player game) or with voice chat
  off, the microphone's sound is dropped and only the panel's level meter
  runs. While it runs, it runs on its own thread ("voice", profiler zone
  `Voice.cleanAndCode`) as the microphone delivers; the game thread
  swaps in what it decided (talk mode, push-to-talk held, the switches)
  and takes out the coded packets once a frame, then sends them
  (NetModule stays on the game thread). The frames are the same frames
  in the same order through the same filters, one thread at a time, so
  the voice is the same. After a quiet spell the first pass drops what
  the microphone and the speakers gave meanwhile (it would only be old
  sound); the filters keep what they learned. `KHY_VOICE_THREAD=0` cleans
  in update() instead (web builds always do); `KHY_VOICE_GATE=0` cleans
  even when nobody can hear. Both together are the old way, for A/B
  timing. Cloud tennis_singles (lavapipe, a NULL microphone): Voice on the
  game thread 5.50 -> 0.08 ms a frame. End to end:
  `tools/benchmarks/voice_loopback.sh BIN_DIR` (two khy_demo over localhost,
  the host sending a tone; passes when the client plays it).

Checked end to end: two khy_demo instances, the host sending a tone, the
client (at 7 fps under a software GPU) played 1188 frames with nothing
skipped. Tests: test_voice.cpp (jitter buffer, voice gate, streamed mixer
voices, routing, flood cap, Opus round trip with a lost frame, noise
suppression, echo cancellation, the mixer's output tap). With a real
microphone and speakers it waits for a person: HW-018 in
docs/HARDWARE_TESTS.md.
