# Chaos Buddies: animation/

The player's body is the shared one: `khy_player`, built from `games/template/animation/` (PlayerBody, PlayerCrawl,
PlayerFingers, PlayerGestures). Every game and demo links it, so a fix to how the player moves (the stairs, the jumps,
mantling, hanging, the slide, the wind-up, the two-handed swing, the crate carry) reaches all of them at once. Make changes
there, not in a copy here.

- `rival.fsm.json`: the rival's state machine.

The game's own clips (UAL2.fbx, kept outside git in `assets/animations/`) are looked in first: `PlayerBody::setOwnAnimations`.
