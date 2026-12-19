#pragma once

// StreetPlan (G485, Kees 2026-12-08: "mass town generation ... part of our general town making system inside of the engine"):
// a street generator on top of the house kit (khy/HouseKit.h). It lays many houses along streets, a side at a time, each
// facing its street, and says whether every one of them is livable (the house kit's rule, from the street to every room,
// stair and fixture), with numbers: pieces, joints, plot area and the time it took. Pure CPU: no world, no window. A game
// turns each placement's house into pieces of its own at the placement's spot.
//
//   khy::streetplan::Town t = khy::streetplan::sampleTown();       // a TEST layout (one straight street): 12 row homes, 4 semi homes, 2 villas; NOT the approved town 1, which is layout v8
//   khy::streetplan::Summary s = khy::streetplan::build(t);   // generates every house; s.livable == s.houses when all are fine
//
// Coordinates: metres, x along the streets, z across them, y up (as the house kit's). Street k runs along x at z = k * pitch;
// the houses of its "north" side stand at z > the street (yaw 0: the house kit's front, z < 0, faces the street), those of its
// "south" side at z < the street (yaw pi, turned about the street's side).

#include "khy/HouseKit.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace khy::streetplan {

// One building to place: a row, a semi or a villa, with the seed its sizes come from.
struct Building {
    housekit::Type type = housekit::Type::Row;
    int units = 3;        // homes (a row's count; a semi is 2, a villa 1)
    uint32_t seed = 1;
    housekit::Roof roof = housekit::Roof::Loft;
};

// What the generator lays out.
struct Params {
    uint32_t seed = 1;                 // a building with seed 0 gets one made from this
    std::vector<Building> buildings;   // in this order along the streets, one side after the other
    float streetLength = 140.0f;       // m: a street's side takes lots until it is this long, then the next street begins
};

// A building at its place: which way it faces and the ground it owns.
struct Placement {
    Building building;
    glm::vec2 origin{ 0.0f }; // m: where the house kit's origin (its front wall's corner) stands in the town
    float yaw = 0.0f;         // 0 on a street's north side, pi on its south side
    int street = 0;           // which street
    bool south = false;       // which side of it
    housekit::Rect plot;      // its plot in town coordinates, the half street in front of it included
    housekit::Rect ground;    // the same without the half street: what the building owns (no two overlap)
    housekit::Rect groundLocal; // `ground` in the house kit's own space (before origin and yaw): the exact shape, whatever the yaw
    std::string streetId;     // a layout file's street name ("" for a generated lot)
};

// A street: a straight road along x.
struct Street {
    float z = 0.0f;            // m: the middle line
    float x0 = 0.0f, x1 = 0.0f; // m: its ends
    float width = 8.0f;        // m
    std::string id;            // a layout file's name for it ("" for a generated street)
    std::vector<glm::vec2> points; // a layout file's polyline (x, z); empty for a generated straight street (z, x0, x1)
};

// The laid out town.
struct Town {
    Params params;
    std::vector<Placement> lots;
    std::vector<Street> streets;
    housekit::Rect bounds;     // everything
    int homes = 0;             // homes in all the buildings
};

// What generating every house of a town says.
struct Summary {
    int houses = 0;            // buildings generated
    int homes = 0;
    int livable = 0;           // buildings whose livable check passed
    int overlaps = 0;          // pairs of buildings whose ground overlaps (0 when the layout is right)
    int pieces = 0;            // wall, floor and roof pieces of all
    int joints = 0;            // distinct joint kinds listed by all (the house kits' joint table entries)
    double groundM2 = 0.0;     // m^2 owned by the buildings
    double buildMs = 0.0;      // ms to generate every house (this machine)
    double slowestMs = 0.0;    // ms the slowest one took
    std::vector<std::string> notLivable; // "row seed 7: ..." for each building that failed
};

// A small TEST town on one straight street with the home mix of town 1 (4 rows of 3, 2 semis, 2 villas: 18 homes). It is NOT town 1:
// the approved layout v8 (ring road, park, lake, drempels) is a layout file a later step feeds into layout().
Params sampleParams(uint32_t seed = 1);
// Lays `params.buildings` out along streets.
Town layout(const Params& params);
// layout(sampleParams(seed)).
Town sampleTown(uint32_t seed = 1);
// A town of `count` buildings in the home mix of town 1 (2/3 rows, 1/6 semis, 1/6 villas): the mass test.
Params massParams(int count, uint32_t seed = 1);
// The house kit's House for a placement (its seed made from the town's when the building has none).
housekit::House houseFor(const Town& town, size_t lot);
// Lots and streets from a layout file's text (levels/town1.layout.json). Keys beyond these are the game's own and ignored.
//   {"streets":[{"id":"ring","width":8,"points":[[x,z],...]}],
//    "lots":[{"building":"row"|"semi"|"villa","units":3,"seed":7,"pos":[x,z],"yaw":degrees,"street":"ring"}]}
// pos is where the house kit's origin (its front wall's corner) stands; yaw turns the house about the vertical, 0 = its front faces -z,
// 180 = faces +z. False with `why` when the text is not that. Plots and grounds are made from the generated houses.
bool parseLayout(const std::string& text, Town* town, std::string* why);
// G485: a town as a layout file's text (the format parseLayout reads), so a generated town is saved, edited and loaded like a drawn one:
// every street as {id, width, points}, every lot as {building, units, seed (the one its house was made from), roof, pos, yaw, street}.
// parseLayout(toLayoutJson(t)) gives the same houses at the same places.
std::string toLayoutJson(const Town& town);
// G485 mass generation: `count` buildings in a mix (weights of row, semi and villa; rows of `rowUnits` homes) laid along streets of
// `streetLength` m, and the cross streets that close every block at the streets' two ends, so the town is a grid of blocks a car can
// drive round. Same seed, same town.
struct GenerateParams {
    uint32_t seed = 1;
    int count = 36;
    float rowWeight = 4.0f, semiWeight = 1.0f, villaWeight = 1.0f; // town 1's mix: 4 rows, 1 semi, 1 villa in every six
    int rowUnits = 3;
    float streetLength = 140.0f;
    housekit::Roof roof = housekit::Roof::Loft;
};
// G485: a whole town from GenerateParams: the mix spread evenly, layout() along the streets, and a cross street at each end.
Town generate(const GenerateParams& params);
// Generates every house, checks the layout and counts what it all needs.
Summary build(const Town& town);

// The editor's Town layout panel (G899: a level's houses edited as their plan, seed and place). `origin` is where the game
// puts the town's (0, 0) in the world (a layout file's "origin": [x, y, z], 0 when it has none).
// A lot's place in the world: its origin (the front wall's corner) at pos, turned by yaw (degrees) about +y as the file means it.
glm::mat4 lotFrame(const glm::vec3& origin, const glm::vec2& pos, float yawDegrees);
// Back from such a frame (a gizmo dragged it): pos to the centimetre, yaw in degrees 0..360 to a tenth.
void lotFromFrame(const glm::mat4& frame, const glm::vec3& origin, glm::vec2& pos, float& yawDegrees);
// A placement's ground as its four corners in the town (x, z), turned any way.
void groundCorners(const Placement& lot, glm::vec2 out[4]);

} // namespace khy::streetplan
