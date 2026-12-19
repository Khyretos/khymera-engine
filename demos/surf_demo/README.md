# Surf demo

Surf with friends on breaking waves (S-1207, G369-G373; docs/SURF.md).

## Run it

```sh
cd build/bin
./khy demo surf
KHY_NET=host ./khy demo surf               # host a session; friends join with the next line
KHY_NET=join:ADDRESS ./khy demo surf       # join the host at ADDRESS
```

Built when `KHY_ENABLE_JOLT` and `ENGINE_ENABLE_LUA` are on (both are by default). It needs no art packs.

## What is in it

- **Waves from the shared clock.** The spot (`surf/beach.surf.json`) is the open sea's swell plus breaking
  waves that come in sets, stand up and peel along their crest. Every player computes them from the
  session's shared clock (`net.time`), so nothing about the waves is sent.
- **Barrel, foam and spray.** The breaking part is a ribbon drawn by the sea's own water shader: the face
  stands up into a wall, the lip is thrown over it, whitewater foam where it has broken, spray off the lip
  and where it lands.
- **Surfers.** Walk the beach, walk into the water and you lie on your board. Paddle with move forward, turn
  with move sideways; once the wave has you, **Space / A** pops up; lean with move sideways to carve along the
  shoulder. Get caught by the lip or nose-dive down a face too steep and you wipe out, held under for a
  while, the board on its leash. **Left Ctrl / B** bails on purpose. The board's feel is
  `surf/shortboard.board.json`.
- **Online.** `KHY_NET=host` on one machine, `KHY_NET=join:ADDRESS` on the others (or the developer tools' Network
  panel, F1). Each surfer's state
  goes out with `net.setState`; nearby voice chat comes from where each surfer is (push to talk, B by
  default; the voice HUD shows who talks and from where). **V / Y** watches the next surfer, then back to you.
- **Bots.** The game setting *Bots* (editor Inspector, `tuning.json`) puts up to 15 surfers in the lineup that
  paddle for every wave and ride it: a busy beach, and the frame-budget bench.

Edit the spot and the board live in the editor: **View > Surf spot** (the Surfboard section is the board).
The beach is Lua: `scripts/surf_beach.lua`.
