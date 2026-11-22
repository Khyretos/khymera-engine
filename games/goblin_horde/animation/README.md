# Goblin Horde: animation/

The code that moves bodies: procedural animation, gaits, IK and the controllers that drive them. Read this folder to see
how the procedural animation ties into the game: `src/` decides *what* the character does, these files decide *how it moves*.

- `Flinch.h`: A hit flinch as a procedural layer: the upper body tips away from the
- `Puppets.cpp`: Puppets: an animated character in the world with what it holds and
