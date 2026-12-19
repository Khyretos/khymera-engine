#pragma once
// A car body on a cage that bends like sheet metal (task 200, step 2; step 1 is khy/VehicleFlex.h). Kees 2026-11-15:
// "crashes do not dent like metal". Step 1 pressed each dent into the drawn body by itself; here the body rides on a
// coarse cage of tetrahedra filling it (khy::voxelizeToTets, 0.3 m cells), and a hit pushes the cage: the push spreads
// through the cage as it does through a car's shell (a door gives with its neighbours, the roof stays), the cage
// yields past a small strain and keeps what it was bent to, and the drawn body follows the cage (each corner glued
// to its tet, khy::TetEmbedding; normals turned by the tet's own turn).
//
//   khy::VehicleCage cage = khy::buildVehicleCage(bodyModel, scale);   // corners inside and on the floor are held
//   auto solver = khy::makeCageSolver(cage, options, "");              // FEMFX when the build has it, else springs
//   khy::CageSkin skin = khy::skinOnCage(cage, dentedBody, scale);
//   solver->push(khy::cagePushes(cage, now, hitPoint, pushDirection, depth, radius));
//   while (solver->step(dt, now)) khy::moveSkin(cage, skin, now, dentedBody);   // a second or so after each hit
//
// The cage lives in the body's own space with the chassis held still (its inside and floor corners): the car's own
// speeding up and slowing down does not shake it, only hits bend it, and it stops being stepped once it stands.
// Two solvers: AMD FEMFX's plastic finite elements (the build's soft-body library, src/backends/femfx/) and a cheap
// one of its own (edge springs that stay stretched past a yield strain, position-based, every device).
// docs/VEHICLES.md "A cage that bends, doors and bumpers that come off".
// Learned from, written anew (nothing copied):
// - Mueller, Heidelberger, Hennix, Ratcliff 2007, "Position Based Dynamics" (Journal of Visual Communication and Image
//   Representation 18(2)): the springs, distance constraints put right in Gauss-Seidel passes.
// - O'Brien, Bargteil, Hodgins 2002, "Graphical modeling and animation of ductile fracture" (SIGGRAPH): plastic flow.

#include "khy/ModelAsset.h"
#include "khy/TetMeshAsset.h"
#include "khy/VoxelTets.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace khy {

struct DentedBody;

// How a vehicle's cage is made and how it bends.
struct VehicleCageOptions {
    float cell = 0.3f;        // m: the cage's cells (they grow until no more than maxCells are solid)
    size_t maxCells = 260;    // a car of 4.4 x 1.8 x 1.3 m at 0.3 m is about 330 cells: they grow a little
    float maxDepth = 0.25f;   // m a cage corner may move from where it was made (metal that gives no further)
    // The springs (makeSpringCage): each pass puts this share of an edge's stretch right (0..1); past `yield` strain an
    // edge keeps `creep` of what is over it (1 = metal stays where it was bent to); velocity loses `damping` per second.
    float stiffness = 0.5f;
    float yield = 0.02f;
    float creep = 1.0f;
    float damping = 8.0f;
    int passes = 6;
    float stepHz = 90.0f;
    // FEMFX (makeFemfxCage): the cage stands for a hollow shell of thin sheet, far softer as a solid than steel's
    // 2e11 Pa. Pa, Pa, 0..1, kg/m^3 (a 1 300 kg car fills ~9 m^3). KHY_VEHICLE_CAGE_E and KHY_VEHICLE_CAGE_YIELD
    // override the first two (tuning runs).
    float femfxStiffness = 2.0e6f;
    float femfxYield = 4.0e4f;
    float femfxCreep = 0.8f;
    float density = 150.0f;
};

// A body's cage: tetrahedra filling it, body space in metres, and which corners are held to the chassis.
struct VehicleCage {
    TetMeshData tets;
    std::vector<uint8_t> held; // per corner: 1 = held (inside the volume, or on its floor), 0 = free to bend
    float cell = 0.0f;         // m: the smallest side of its cells
    size_t freeCorners() const; // the corners that bend
    bool empty() const { return tets.tets.empty(); } // nothing to bend (no body)
};

// The cage of `body` (its unskinned meshes, model space) at `scale` (the model drawn this many times its size, so the
// cage is in metres). Corners on no outer face of the volume are held, and so are those on its floor (the lowest cell
// layer): the chassis. Empty when the body has no triangles.
VehicleCage buildVehicleCage(const ModelData& body, float scale, const VehicleCageOptions& options = {});

// One free corner pushed by a hit (body space, metres).
struct CagePush {
    uint32_t corner = 0;
    glm::vec3 push{0.0f};
};
// What a hit `depth` m deep at `point` along `direction` over `radius` gives the cage's free corners where they are
// `now` (the cage's corners now; empty = as made): the full depth over the inner 40% of the radius, easing to nothing at
// it (khy::metalDentShape). Held corners get nothing.
std::vector<CagePush> cagePushes(const VehicleCage& cage, const std::vector<glm::vec3>& now, const glm::vec3& point, const glm::vec3& direction,
                                 float depth, float radius);

// Runs a cage: pushes go in, it bends and settles, the corners come out.
class CageSolver {
public:
    virtual ~CageSolver() = default;
    virtual const char* name() const = 0;                          // "femfx" or "springs"
    virtual void push(const std::vector<CagePush>& pushes) = 0;    // a hit's pushes (cagePushes)
    // Runs `dt` seconds; `now` gets every corner (body space, m). True while it still moves (false once it stands: a
    // caller need not draw the body again).
    virtual bool step(float dt, std::vector<glm::vec3>& now) = 0;
    virtual void reset() = 0;                                      // back as made (a repair)
};
// The springs: every tet edge a spring that stays stretched or squashed past its yield (position-based, Gauss-Seidel
// passes). Every build, every device.
std::unique_ptr<CageSolver> makeSpringCage(const VehicleCage& cage, const VehicleCageOptions& options = {});
// AMD FEMFX's plastic finite elements (a scene of its own, no gravity, held corners pinned). Null with `why` on a build
// without FEMFX or when FEMFX would not make it. src/backends/femfx/FemfxVehicleCage.cpp.
std::unique_ptr<CageSolver> makeFemfxCage(const VehicleCage& cage, const VehicleCageOptions& options, std::string* why = nullptr);
// "femfx", "springs", or "" (FEMFX when this build has it, else the springs). A FEMFX cage that cannot be made falls
// back to the springs (`why` says why). Null only for an empty cage.
std::unique_ptr<CageSolver> makeCageSolver(const VehicleCage& cage, const VehicleCageOptions& options, const std::string& kind,
                                           std::string* why = nullptr);

// A body (khy::DentedBody's triangle soup) glued to its cage.
struct CageSkin {
    TetEmbedding embed;               // per soup corner, every part's in order
    std::vector<size_t> partStart;    // where each part's corners begin in `embed`
    std::vector<glm::mat3> restInverse; // per tet: the inverse of its edges as made (for the normals' turn)
    float scale = 1.0f;               // model units to metres
    size_t corners() const { return embed.tet.size(); } // soup corners glued
};
// Glues `body`'s rest soup (model space; the cage is in metres, `scale` times it) to the cage. Again after the soup
// was cut finer (khy::refineNear).
CageSkin skinOnCage(const VehicleCage& cage, const DentedBody& body, float scale);
// The body's corners and normals where the cage `now` puts them (body.positions and body.normals, model space).
// Skinned parts are left as they are.
void moveSkin(const VehicleCage& cage, const CageSkin& skin, const std::vector<glm::vec3>& now, DentedBody& body);

} // namespace khy
