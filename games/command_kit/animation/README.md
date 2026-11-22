# Command Kit: animation/

The code that moves bodies: procedural animation, gaits, IK and the controllers that drive them. Read this folder to see
how the procedural animation ties into the game: `src/` decides *what* the character does, these files decide *how it moves*.

- `Humanoid.cpp`: people: the UAL mannequin, its clips and how a soldier or pet is posed and moved
- `Humanoid.h`: Humanoid: one person on the field (model, clip, facing, walk speed)
