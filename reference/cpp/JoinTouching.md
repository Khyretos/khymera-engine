# khy/JoinTouching.h

Where a structure's parts touch, which joints tie them (G326, Kees 2026-12-06 19:22, GDD section 10): a house stands because it is nailed, screwed and plastered. Given the parts' boxes and a map from a pair of materials to joint types ("wood|stone" -> mortar; "*" for any other pair), planJoints lists every joint to make: point joints (nail, screw, bracket, rebar: JointLibrary kind Point) a row along the touch, one each `spacing` m, surface joints (plaster, glue, mortar) one over the face. RigidBreakables::addJoint makes them (breakable.join_touching does both). Plain logic, no physics: the same parts and map always give the same list, in the same order.

- `struct JoinBox`: One part as breakable.structure was given it: its middle and size in the structure's space, its turned axes.
- `struct JoinRules`: What ties which materials.
- `struct JoinPlan`: One joint to make: parts a and b (0-based), its type, where it sits (the middle of the touch, the structure's space) and how many (a row of nails).
- `void joinBounds(const JoinBox& box, glm::vec3& lo, glm::vec3& hi)`: A part's box as an axis-aligned box in the structure's space (round its turned box): lo and hi corners.
- `const std::vector<std::string>* joinTypesFor(const JoinRules& rules, const std::string& a, const std::string& b)`: The types the map gives two materials ("a|b", "b|a", else "*"); null when none.
- `std::vector<JoinPlan> planJoints(const std::vector<JoinBox>& parts, const JoinRules& rules, const JointLibrary& types, std::vector<std::string>* unknown = nullptr)`: Every joint to make between touching parts, ordered by (a, b) and then the map's order of types. A type the library does not have is left out and named in `unknown` (once each).
