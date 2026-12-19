#pragma once
// Where a structure's parts touch, which joints tie them (G326, Kees 2026-12-06 19:22, GDD section 10): a house stands
// because it is nailed, screwed and plastered. Given the parts' boxes and a map from a pair of materials to joint
// types ("wood|stone" -> mortar; "*" for any other pair), planJoints lists every joint to make: point joints (nail,
// screw, bracket, rebar: JointLibrary kind Point) a row along the touch, one each `spacing` m, surface joints (plaster,
// glue, mortar) one over the face. RigidBreakables::addJoint makes them (breakable.join_touching does both).
// Plain logic, no physics: the same parts and map always give the same list, in the same order.
//
//   khy::JoinRules r;
//   r.map["wood|wood"] = { "nail" };
//   r.map["*"] = { "plaster" };
//   r.spacing["nail"] = 0.3;                      // a 1.2 m touch gets 4 nails
//   for (const khy::JoinPlan& j : khy::planJoints(boxes, r, library)) rigid.addJoint(id, {j.type, j.a, j.b, origin + j.point, j.count});
#include "khy/JointLibrary.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace khy {

// One part as breakable.structure was given it: its middle and size in the structure's space, its turned axes.
struct JoinBox {
    glm::vec3 centre{0.0f};
    glm::vec3 size{1.0f};
    glm::vec3 right{1.0f, 0.0f, 0.0f}; // its x axis (a turned part)
    glm::vec3 up{0.0f, 1.0f, 0.0f};    // its y axis
    std::string material;              // the name the structure's part gave ("" ties nothing)
};

// What ties which materials.
struct JoinRules {
    // "a|b" (either order) -> joint type names; "*" -> the types for any pair the map does not name.
    std::map<std::string, std::vector<std::string>> map;
    // Point types: m between joints along a touch (left out or 0: one joint per touch).
    std::map<std::string, float> spacing;
    float gap = 0.02f; // m two boxes may be apart and still touch
};

// One joint to make: parts a and b (0-based), its type, where it sits (the middle of the touch, the structure's
// space) and how many (a row of nails).
struct JoinPlan {
    uint32_t a = 0, b = 0; // a < b
    std::string type;
    glm::vec3 point{0.0f};
    float count = 1.0f;
};

// A part's box as an axis-aligned box in the structure's space (round its turned box): lo and hi corners.
void joinBounds(const JoinBox& box, glm::vec3& lo, glm::vec3& hi);
// The types the map gives two materials ("a|b", "b|a", else "*"); null when none.
const std::vector<std::string>* joinTypesFor(const JoinRules& rules, const std::string& a, const std::string& b);
// Every joint to make between touching parts, ordered by (a, b) and then the map's order of types. A type the library
// does not have is left out and named in `unknown` (once each).
std::vector<JoinPlan> planJoints(const std::vector<JoinBox>& parts, const JoinRules& rules, const JointLibrary& types,
                                 std::vector<std::string>* unknown = nullptr);

} // namespace khy
