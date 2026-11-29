#pragma once
// Where a hand holds a model it was never told about: a gun's grip and
// muzzle, a breaker's handles and chisel tip, measured from the mesh's own
// points. Art packs ship guns and tools as plain meshes (Synty's
// SM_Wep_Pistol_Heavy_01, SM_Tool_Concrete_Breaker_Jackhammer_01) with
// no sockets, so a game that wants to hold one has to find these places
// itself. Pure CPU, unit-tested in tests/test_handheld_fit.cpp.
//
// The model is Y up, as khy::loadModel gives it. A gun lies along its
// longest level axis; its barrel end is the end whose slices are lowest
// (a barrel is thin, a stock or the back of a pistol with its grip is
// tall), its pistol grip the rearmost part hanging down well below the
// receiver. A breaker stands up: its chisel is the bottom, its handles
// the ends of its widest slice near the top.
//
//   khy::GunFit fit = khy::fitGun(points);
//   glm::vec3 muzzle = glm::vec3(gunToWorld * glm::vec4(fit.muzzle, 1.0f));
#include <glm/glm.hpp>

#include <vector>

namespace khy {

// Where a gun's grip and muzzle are, found from its points.
struct GunFit {
    bool ok = false;
    glm::vec3 forward{0.0f, 0.0f, 1.0f}; // along the barrel, toward the muzzle (model space, level)
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    glm::vec3 right{1.0f, 0.0f, 0.0f};   // forward x up: the side shells come out of
    glm::vec3 muzzle{0.0f};              // the barrel's tip, on its axis
    glm::vec3 grip{0.0f};                // the middle of the pistol grip, where the right palm goes
    glm::vec3 foregrip{0.0f};            // under the handguard, where the left palm goes (a pistol: the grip again)
    glm::vec3 ejection{0.0f};            // the right side over the grip, where a spent case comes out
    glm::vec3 boreAxis{0.0f};            // a point on the bore's axis over the grip (muzzle - forward * k)
    float length = 0.0f;                 // m, muzzle to the back
    float height = 0.0f;                 // m, the grip's bottom to the top
    bool longGun = false;                // a rifle (two hands apart), not a pistol
};
// Finds the grip and muzzle of a gun from its points.
GunFit fitGun(const std::vector<glm::vec3>& points);

// Where a breaker's tip and handle are.
struct BreakerFit {
    bool ok = false;
    glm::vec3 tip{0.0f};                 // the chisel's point, at the bottom
    float tipRadius = 0.0f;              // m: how far the chisel's foot (its lowest 3 cm) reaches round the tip, level
    // The two grips of the T-bar at the top: the middle of each grip, on
    // its axis (measured on the grip's own vertices, task 132e), where the
    // middle of a palm goes with the handle through the palm's centre.
    glm::vec3 handleLeft{0.0f}, handleRight{0.0f};
    glm::vec3 handleAxis{1.0f, 0.0f, 0.0f};        // left to right along the bar
    glm::vec3 gripLeftDir{-1.0f, 0.0f, 0.0f};      // each grip's axis, pointing out to its end
    glm::vec3 gripRightDir{1.0f, 0.0f, 0.0f};      // (tilted when the grips are raked or swept)
    float gripRadius = 0.018f;                     // m: the grips' radius (what a palm lies on)
    float gripHalfLength = 0.05f;                  // m of grip either side of the palm's middle
    float height = 0.0f;                 // m, tip to top
    // Where the bit's own mesh goes in the body's space (draw it with this
    // translation). Zero when it already sits under the body. A pack can
    // ship the chisel with its own pivot at the socket (POLYGON_Construction's
    // SM_Tool_Concrete_Breaker_Jackhammer_01_Bit: -0.39..0.09 m round its own
    // origin, the body -0.65..0.12 m): it then hangs from the middle of the
    // body's underside.
    glm::vec3 bitOffset{0.0f};
};
// `bit` may be empty (the chisel is part of the body's mesh); otherwise
// its points: either already under the body (the parts share one origin),
// or round a pivot of its own (see bitOffset). tip, height and the rest
// count the bit where bitOffset puts it.
BreakerFit fitBreaker(const std::vector<glm::vec3>& body, const std::vector<glm::vec3>& bit = {});

// The box round `points` (lo, hi), for anything held in a palm: a grenade,
// a charge, a detonator. False if there are none.
bool pointBounds(const std::vector<glm::vec3>& points, glm::vec3& lo, glm::vec3& hi);

// A low-poly mesh has vertices only at its corners: a stock 25 cm long is
// two ends and nothing between, so slices along it look empty. Appends to
// `out` the vertices of the triangles `indices` (a triangle list into
// `vertices`) and points along their edges every `spacing` m, for the fits above.
void edgePoints(const std::vector<glm::vec3>& vertices, const std::vector<uint32_t>& indices, float spacing, std::vector<glm::vec3>& out);

} // namespace khy
