# Rollback Fight

A one-on-one fight on a side-on stage: walk, jump, crouch, punch, kick,
sweep, flying kick and block, best of three rounds of 60 seconds. It is
the engine's rollback netcode demo (ENG-F55): two machines over the
internet play it with no input delay you can feel, and anyone can watch.
The fighters are boxes on purpose: everything they do is plain integers
in [Sim.cpp](src/Sim.cpp), so the same inputs give the same bytes on every
machine, and that is all rollback needs.

Start here for a fighting game, or any game where two players must see
the same thing at once over a real connection: a racing duel, a sports
game, a versus puzzle game.

## Run it

```bash
cmake --build build --target rollback_fight
cd build/bin
./games/rollback_fight                     # the title: Play lists the modes
```

| Mode | What it is |
|---|---|
| Against the bot | you on the left, the sparring bot on the right |
| Two players | both on one machine (keyboard halves or two controllers) |
| Rollback test | against the bot through a simulated 100 ms connection in this one process: the fight stays sharp, and the line under the health bars counts the rollbacks |
| Host online | waits on UDP port 27980 (or the next free one); with a relay set, a join code too |
| Find a match | the relay's matchmaker pairs you with someone of about your rating; one of you hosts, the other joins its code |
| Join online | type an address (`192.168.1.20`, `host:port`) or a join code (`K7M-Q2P`, or `K7M-Q2P@relay`); Play or Watch |

Controls: player 1 `A` `D` move, `W` jump, `S` crouch, `J` punch, `K`
kick, `L` block; player 2 the arrow keys and the number pad's 1, 2, 3.
Controllers: the d-pad or left stick, X punch, A kick, Y jump, RB block.
A punch goes high (crouch under it), a sweep (crouch + kick) must be
blocked crouching, a flying kick (jump + kick) standing.

| Variable | Effect |
|---|---|
| `KKE_RBF=bot\|local\|lag\|host\|match\|join:ADDRESS\|watch:ADDRESS` | start in that mode (with `KKE_MAIN_MENU=0`) |
| `KKE_RBF_RELAY` (or `KKE_NET_RELAY`) | the relay for join codes and matchmaking (`host[:port]`) |
| `KKE_NET_NAME` | your name |
| `KKE_RBF_RATING` | your rating for matchmaking (1000) |
| `KKE_RBF_DELAY` | frames of input delay (2): more delay, fewer rollbacks |
| `KKE_RBF_LAG` | the rollback test's simulated one-way delay in ms (100) |
| `KKE_RBF=joinbox` (+ `KKE_RBF_ADDRESS=<text>`) | opens the join box with nothing started, filled with the address: the screenshot of the box |
| `KKE_RBF=local` + `KKE_MAIN_MENU=0` | straight into a local fight: the "Round 1" then "Fight!" banners show in the first seconds |
| `KKE_NET_LAG`, `KKE_NET_JITTER`, `KKE_NET_LOSS` | online: delay, jitter (ms) and loss (%) added to everything this machine sends |
| `KKE_RBF_BOT=1` | your seat plays itself (tests, demos); `KKE_RBF_BOT_SALT` changes its style |
| `KKE_RBF_QUIT=<frames>` | once that frame is final, log `rollback_fight: frame N checksum ...` and quit 2 s later |

## Check that two machines saw the same fight

```bash
export KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1 KKE_RBF_BOT=1 KKE_RBF_QUIT=1800 KKE_NET_LAG=40 KKE_NET_LOSS=5
KKE_RBF=host ./games/rollback_fight &
KKE_RBF=join:127.0.0.1 KKE_RBF_BOT_SALT=9 ./games/rollback_fight &
KKE_RBF=watch:127.0.0.1 ./games/rollback_fight
```

All three print the same checksum for frame 1800; the players also print
how many rollbacks they made, the deepest one and the round trip.

## How it works

- [Sim.cpp](src/Sim.cpp): the fight. One byte of input per player per frame
  (the buttons held), integer millimetres, attacks with startup, active
  and recovery frames, hitstun, blockstun, chip damage, combo scaling,
  rounds. `save()` writes it field by field (no padding bytes in a
  checksum), about 100 bytes.
- [RollbackFightModule.cpp](src/RollbackFightModule.cpp): each fixed tick
  (60 Hz) it reads the controls into a byte and hands it to
  `kke::net::RollbackLink::tick` (kke/net/RollbackLink.h), which saves,
  guesses the other player's byte, runs the frame, and when the real byte
  arrives and differs, loads the saved frame and runs forward again.
  `kke::net::RollbackOnline` puts that on ENet, encrypted, and does the
  join codes and matchmaking through the relay (`kke_server --roles relay`,
  docs/SERVER_HOSTING.md "Matchmaking").
- [Draw.cpp](src/Draw.cpp): poses eleven boxes per fighter from the state
  (an attack's arm or leg follows its frames), a spark where a hit lands,
  and the camera. Nothing drawn feeds back into the fight, so what is
  drawn may be a guess for a frame or two; the fight never is wrong for
  long.
- [Hud.cpp](src/Hud.cpp): health, rounds, the clock, and the connection
  line: round trip, rollbacks, the deepest one, ticks waited, spectators,
  the join code.

docs/NETWORKING.md "Rollback" explains the netcode.
