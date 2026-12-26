# khy/ui/Ring.h

A ring that fills up: an action's charge, a cooldown, a loading wait (Kees 2026-12-07: "a continuous ring that fills up, not little circles"). One smooth band round a centre, filled clockwise from the top, with an optional marked stretch (a sweet spot) and soft edges a pixel wide so it looks the same at any size.

- `struct RingLook`: How a charge ring looks: how full, the sweet-spot mark, thickness and colours (ringMesh draws it).
- `void ringArc(Mesh& mesh, const glm::vec2& centre, float radius, float thickness, float from, float to, const glm::vec4& colour, float feather = 1.0f)`: The arc from `from` to `to` (0..1 of a turn, clockwise from the top; screen y down) of a band `thickness` wide whose outer edge is `radius` from `centre`, added to `mesh`. Its inner and outer edges fade out over `feather` pixels (soft, not jagged); the ends are cut straight along the radius. Nothing is added for an empty arc.
- `void ringMesh(Mesh& mesh, const RingLook& look, const glm::vec2& centre, float radius)`: The whole ring for a look: the empty track, the marked stretch over it, the fill over both, each one smooth band. `radius` is the outer edge (the element's half size).
- `int ringSegments(float radius)`: How many straight pieces a whole turn of this radius is drawn with: about one per 3 pixels of the edge, 24 at least.
- `bool parseRingColour(const std::string& text, glm::vec4& out)`: "#rgb", "#rgba", "#rrggbb" or "#rrggbbaa" -> colour 0..1. False (and `out` untouched) for anything else.
