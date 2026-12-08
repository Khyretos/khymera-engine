#pragma once
// A ring that fills up: an action's charge, a cooldown, a loading wait (Kees 2026-12-07: "a continuous ring that fills
// up, not little circles"). One smooth band round a centre, filled clockwise from the top, with an optional marked
// stretch (a sweet spot) and soft edges a pixel wide so it looks the same at any size.
//
// In a page it is the <ring> tag (docs/manual/howto/make-a-charge-ring.md):
//
//   <ring id="charge" style="width: 72dp; height: 72dp;" thickness="7" mark="0.7 0.85"/>
//   ui.ring(doc, "charge", 0.4)                 -- Lua: 40 % filled
//
// This header is the drawing only (no UI library): the triangles for a look, so it is tested without a window.

#include "khy/ui/Element.h"

#include <glm/glm.hpp>

#include <string>

namespace khy::ui {

// How a charge ring looks: how full, the sweet-spot mark, thickness and colours (ringMesh draws it).
struct RingLook {
    float value = 0.0f;                  // how full, 0..1 (clamped)
    float markFrom = -1.0f, markTo = -1.0f; // the marked stretch, 0..1 each; none while markTo <= markFrom
    float thickness = 6.0f;              // the band's width in pixels
    glm::vec4 fill{ 1.0f, 0.78f, 0.25f, 1.0f };   // the filled part
    glm::vec4 track{ 0.0f, 0.0f, 0.0f, 0.35f };   // the empty part
    glm::vec4 mark{ 1.0f, 1.0f, 1.0f, 0.8f };     // the marked stretch where it is not filled yet
    glm::vec4 markFill{ 0.0f, 0.0f, 0.0f, 0.0f }; // the fill inside the marked stretch; clear = the same as fill
};

// The arc from `from` to `to` (0..1 of a turn, clockwise from the top; screen y down) of a band `thickness` wide whose
// outer edge is `radius` from `centre`, added to `mesh`. Its inner and outer edges fade out over `feather` pixels
// (soft, not jagged); the ends are cut straight along the radius. Nothing is added for an empty arc.
void ringArc(Mesh& mesh, const glm::vec2& centre, float radius, float thickness, float from, float to, const glm::vec4& colour,
             float feather = 1.0f);

// The whole ring for a look: the empty track, the marked stretch over it, the fill over both, each one smooth band.
// `radius` is the outer edge (the element's half size).
void ringMesh(Mesh& mesh, const RingLook& look, const glm::vec2& centre, float radius);

// How many straight pieces a whole turn of this radius is drawn with: about one per 3 pixels of the edge, 24 at least.
int ringSegments(float radius);

// "#rgb", "#rgba", "#rrggbb" or "#rrggbbaa" -> colour 0..1. False (and `out` untouched) for anything else.
bool parseRingColour(const std::string& text, glm::vec4& out);

} // namespace khy::ui
