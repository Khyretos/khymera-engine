#pragma once

// A base plane under pieces placed on it (task 162b, docs/lessons/world/ground-sits-under-placed-pieces.md).
//
// Kit pieces (road and pavement tiles, floor tiles, a lot's paving) usually have their top or
// bottom face at the height they are placed at. A ground plane at that same height draws in the
// same depth and the two fight: striped triangles that crawl as the camera moves. Kees's rule:
// the ground always sits a little below the pieces. How little depends on how far away it is
// seen from, because depth is finer near the camera than far from it.

namespace khy {

// The smallest gap: enough near the player (up to about 60 m with the engine's 0.1 m near plane).
inline constexpr float kGroundGap = 0.02f;

// The gap that keeps a plane apart from a piece lying on it when seen from `viewDistance`
// metres, for a perspective camera whose near plane is `nearPlane` and a 32-bit float depth
// buffer (the engine's: 0 near, 1 far). One step of depth there is about
// viewDistance^2 / nearPlane * 2^-24 metres; the gap is eight such steps (rasterising and the
// pieces' own small slopes eat a few), and never less than kGroundGap.
float groundGap(float viewDistance, float nearPlane = 0.1f);

// Where a ground plane's top goes under pieces placed at `piecesY` (their lowest face).
inline float groundTop(float piecesY, float viewDistance = 0.0f, float nearPlane = 0.1f) {
    return piecesY - groundGap(viewDistance, nearPlane);
}

} // namespace khy
