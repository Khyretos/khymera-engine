# khy/Ground.h

A base plane under pieces placed on it (task 162b, docs/lessons/world/ground-sits-under-placed-pieces.md).

- `float groundGap(float viewDistance, float nearPlane = 0.1f)`: The gap that keeps a plane apart from a piece lying on it when seen from `viewDistance` metres, for a perspective camera whose near plane is `nearPlane` and a 32-bit float depth buffer (the engine's: 0 near, 1 far). One step of depth there is about viewDistance^2 / nearPlane * 2^-24 metres; the gap is eight such steps (rasterising and the pieces' own small slopes eat a few), and never less than kGroundGap.
- `inline float groundTop(float piecesY, float viewDistance = 0.0f, float nearPlane = 0.1f)`: Where a ground plane's top goes under pieces placed at `piecesY` (their lowest face).
