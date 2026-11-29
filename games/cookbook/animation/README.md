# The Cookbook Game: animation/

The code that moves bodies: procedural animation, gaits, IK and the controllers that drive them. Read this folder to see
how the procedural animation ties into the game: `src/` decides *what* the character does, these files decide *how it moves*.

- `CookbookPlayer.cpp`: The cookbook's player: the starter's character with every common game camera, switchable while you play
- `CookbookPlayer.h`: CookbookPlayer: the starter's character plus the cameras the cookbook pages quote (first, third, orbit, top-down...)
- `Mannequin.cpp`: The recipe mannequins: a blend space walker, IK arms, foot placement and a look-at head on the UAL mannequin
- `Mannequin.h`: Mannequin: the cookbook's animation recipes on the UAL mannequin (khy/Mannequin.h finds it)
- `Procedural.h`: Small procedural-motion helpers the cookbook uses (docs/cookbook/animation.md).
