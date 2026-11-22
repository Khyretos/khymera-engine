# Tennis: animation/

The code that moves bodies: procedural animation, gaits, IK and the controllers that drive them. Read this folder to see
how the procedural animation ties into the game: `src/` decides *what* the character does, these files decide *how it moves*.

- `Body.cpp`: The people (Body.h): the UAL mannequin with its walk, jog and sprint
- `Body.h`: (no summary line yet)
- `Swing.cpp`: The strokes (Swing.h): each one's shape and clock, which one fits a
- `Swing.h`: The strokes (pure maths, unit-tested in tests/test_tennis.cpp): every
