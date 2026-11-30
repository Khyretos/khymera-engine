# Starter Game: animation/

The code that moves bodies: procedural animation, gaits, IK and the controllers that drive them. Read this folder to see
how the procedural animation ties into the game: `src/` decides *what* the character does, these files decide *how it moves*.

These files are also the shared player library `khy_player` (CMakeLists.txt here): every game and demo with the
mannequin player links it (Kreative Destruction, Chaos Buddies, the cookbook, the walk, destruction, dungeon, physics,
voxel, wfc and worlds demos), so one fix reaches them all. A game made with tools/new_game links it too instead of
copying it.

- `PlayerBody.cpp`: (no summary line yet)
- `PlayerBody.h`: (no summary line yet)
- `PlayerCrawl.cpp`: The starter player's crawl on hands and knees (task 122d). See PlayerCrawl.h.
- `PlayerCrawl.h`: Task 122d: the starter player crawls on its hands and knees where a
- `PlayerFingers.cpp`: (no summary line yet)
- `PlayerFingers.h`: Task 121c: PlayerBody's fingers on the edge it holds (PlayerFingers.cpp).
- `PlayerGestures.cpp`: The player's procedural actions (task 122): reach, pick up, squeeze,
- `PlayerGestures.h`: (no summary line yet)
