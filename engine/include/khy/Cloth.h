#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace khy {

// Cloth: capes, flags, curtains, blankets, sheets, nets. Simulated by
// Jolt Physics' soft bodies (MIT, the same solver as the rigid bodies,
// so cloth collides with everything in a khy::RigidWorld), plus the
// engine's own clipping protection on top. docs/CLOTH.md.
//
// Why Jolt and not FEMFX: FEMFX solves volumes made of tetrahedra
// (jelly, rubber, breakable hero objects). A sheet of cloth is a surface
// with no volume; as tets it would need paper-thin elements, which are
// both slow and unstable. Jolt's soft bodies are position-based (XPBD)
// cloth with stretch, shear and bend constraints, long-range tethers,
// skinned back-stops and vertex-vs-shape collision with CCD.
//
// Clipping protection (ClothProtection), on Full by default:
//  - Every vertex is a ball of `thickness` (Jolt's vertex radius): cloth
//    rests on things instead of in them.
//  - Tethers (long-range attachments) to the pinned vertices: cloth can't
//    stretch past its length, so it can't be yanked through a collider.
//  - Self and cloth-vs-cloth collision (Jolt has none): every vertex is
//    kept `thickness` away from the triangles, and every edge from the
//    edges, of every Full-protected cloth, with friction between them. A
//    vertex or edge that went through between two steps is put back on
//    the side it came from (continuous, so fast folds don't pass through
//    either), repeating until nothing is left crossed (a throw landing on
//    a sheet on a blanket), and once more after each step, so what's
//    drawn has every crossing undone. A blanket folds on itself, never
//    through itself. Limit: a very hard hit on a stack of thin layers can
//    leave a few crossings for a moment (the pass sorts them out over the
//    next steps); docs/CLOTH.md has the measurements.
//  - Skinned cloth (a cape on a character) gets back-stops: a vertex can't
//    go behind the body surface under its skinned position.
//  - Characters (RigidWorld::addCharacter) carry a collider only cloth
//    sees: walking into a curtain pushes it aside.
// Basic keeps the first two (cheap), Off is raw Jolt: the developer's
// choice when the cost matters more than the look.

// How well cloth is kept from going through things: off, basic or full.
enum class ClothProtection : uint8_t { Off, Basic, Full };

// How a fabric behaves and looks. Density is real (kg/m^2). Stretch,
// shear and bend are softness: 0 = as stiff as the solver can make it,
// 1 = each solver sub-step fixes about two thirds of the error, 100 =
// about 2% (very floppy). Softness is scaled by each vertex's mass and
// the sub-step, so a fabric feels the same at any mesh resolution.
// clothFabric("silk") etc. give tuned presets; tweak a copy.
struct Fabric {
    std::string name = "cotton";
    // --- behaviour
    float density = 0.15f;          // kg/m^2: silk ~0.06, cotton ~0.15, denim ~0.45, wool ~0.35
    float stretch = 0.0f;           // softness along the threads
    float shear = 0.2f;             // softness of the diagonals: how it skews
    float bend = 25.0f;             // softness of folding: silk drapes (high), denim and leather are stiff (low)
    float damping = 0.1f;           // Jolt linear damping: how quickly motion settles
    float airDrag = 1.0f;           // multiplier on air resistance (0 = none): light fabrics float down, flags fly
    float friction = 0.5f;
    float thickness = 0.008f;       // m: the collision radius of every vertex
    float maxStretch = 1.05f;       // tethers: never longer than this x the rest distance to a pin
    int iterations = 6;             // solver sub-steps per physics step
    // --- look (drawn by DynamicMeshRenderer::drawCloth)
    glm::vec3 color{0.85f, 0.85f, 0.82f}; // sRGB
    float roughness = 0.8f;
    glm::vec3 sheenColor{1.0f};     // sRGB: the soft rim light fibres give (velvet, wool)
    float sheen = 0.3f;             // 0..1
    int weave = 0;                  // pattern: 0 plain, 1 twill (denim), 2 satin (silk), 3 knit (wool), 4 net, 5 none (leather, rubber)
    float weaveScale = 60.0f;       // pattern repeats per metre (clothGrid UVs are metres)
    float fuzz = 0.0f;              // 0..1: fibres standing off the surface (wool, fleece)
    float specular = 0.5f;          // 0..1: satin/silk gloss along the threads
};

// Presets: "silk", "satin", "cotton", "linen", "denim", "wool", "fleece",
// "leather", "canvas", "net", "rubber". Unknown names give cotton.
Fabric clothFabric(const std::string& name);
// The preset names clothFabric() knows, in the order above.
std::vector<std::string> clothFabricNames();

// A cloth's shape in its rest pose, world space. Faces are what's drawn
// and what collides; without faces (a net), `lines` are the threads.
struct ClothMesh {
    std::vector<glm::vec3> positions;
    std::vector<glm::vec2> uvs;          // optional, per vertex
    std::vector<uint32_t> indices;       // triangles
    std::vector<uint32_t> lines;         // pairs: extra threads (nets, ropes)
    // Pairs: vertices sewn together (khy/Garment.h). Each is a thread whose
    // length starts as far apart as they are and is drawn in by
    // RigidWorld::setClothSewing() (0 = closed): a garment's panels are
    // pulled together round the body the way a sewing machine does it.
    std::vector<uint32_t> seams;
    int columns = 0, rows = 0;           // set by clothGrid (0 for other meshes)
    // Optional: how to draw it when that differs from the simulated mesh.
    // A sewn garment (weldGarment) is simulated as one piece, but each
    // panel keeps its own texture coordinates up to the seam: drawn with one
    // uv per welded vertex, the texture smeared into a flat band along every
    // seam. Each drawn vertex sits on simulated vertex drawFrom[i] (its
    // position and normal) with uv drawUvs[i]; drawIndices are the triangles.
    std::vector<uint32_t> drawFrom;
    std::vector<glm::vec2> drawUvs;
    std::vector<uint32_t> drawIndices;
};

// A rectangle of `columns` x `rows` vertices, `width` x `height` metres,
// centred on `center`, spanning `right` and `down` (unit vectors):
// down = (0,-1,0) hangs it like a curtain, down = (0,0,1) lays it flat.
ClothMesh clothGrid(const glm::vec3& center, float width, float height, int columns, int rows,
                    const glm::vec3& right = glm::vec3(1, 0, 0), const glm::vec3& down = glm::vec3(0, -1, 0));
// A net: the same grid, but only threads (every `step`-th row and column
// of vertices), knots where they cross. Drawn as threads.
ClothMesh clothNet(const glm::vec3& center, float width, float height, int columns, int rows,
                   const glm::vec3& right = glm::vec3(1, 0, 0), const glm::vec3& down = glm::vec3(0, -1, 0));
// A closed bag the shape of a box (a pillow, a cushion, a bean bag): six
// sides of nearly square triangles about `spacing` apart, sewn at the
// edges, wound outwards. Give it ClothDesc::fill to have something in it.
ClothMesh clothPillow(const glm::vec3& center, const glm::vec3& halfExtents, float spacing = 0.04f);
// Grid vertex index helpers (for pinning).
inline uint32_t clothGridIndex(const ClothMesh& m, int column, int row) { return static_cast<uint32_t>(row * m.columns + column); }

// What a piece of cloth is: its mesh, fabric, protection and pinned points.
struct ClothDesc {
    // What tools call it ("blanket", "Player cape"): the editor's Cloth
    // panel lists it by this, and its saved changes (khy/ClothEdits.h,
    // editor_cloth.json) find it by this. Empty: shown as "cloth <id>",
    // and edits can't be saved for it.
    std::string name;
    ClothMesh mesh;
    Fabric fabric;
    ClothProtection protection = ClothProtection::Full;
    // Pinned vertices don't move (a curtain rod, a flag pole). They follow
    // joint `pinJoint` of setClothJoints() if joints are given.
    std::vector<uint32_t> pinned;
    // Skinning (capes, skirts): per vertex, up to 4 joints and weights
    // into `bindPose` (the joints' world matrices at the rest pose). A
    // vertex with maxDistance 0 is glued to its skinned position; with
    // maxDistance > 0 it may swing that far. Back-stops keep skinned
    // vertices out of the body (protection Full or Basic).
    struct SkinVertex { glm::uvec4 joints{0}; glm::vec4 weights{0}; float maxDistance = -1.0f; }; // < 0 = not skinned
    std::vector<SkinVertex> skin;
    std::vector<glm::mat4> bindPose;
    float backStop = 0.02f;          // m behind the skinned surface a vertex may go before it's pushed out
    uint32_t pinJoint = 0;
    float gravity = 1.0f;            // multiple of world gravity
    float wind = 1.0f;               // how much of RigidWorld::setWind reaches it (0 = indoors, sheltered)
    // How heavy the cloth is to things that hit it, kg (0 = its own weight).
    // A net or a trampoline held by its frame stops a ball through tension
    // across the whole sheet, which the solver's per-vertex contacts can't
    // see: give it the mass it should feel like (a tennis net: ~5 kg).
    float contactMass = 0.0f;
    // A closed mesh (clothPillow) filled: how hard what's inside pushes out,
    // Pa above the air outside, at the shape it was made in. Squeezed it
    // pushes back harder (as a gas would, Jolt's pressure); a cotton-filled
    // pillow is a few hundred Pa, a balloon thousands. 0: empty, a bag.
    float fill = 0.0f;
};

// Counts of the cloth: points, triangles and contacts.
struct ClothStats {
    uint32_t vertices = 0, triangles = 0;
    bool sleeping = false;
    uint32_t selfContacts = 0;       // vertex-triangle pairs the protection pass pushed apart last step
    uint32_t crossingsUndone = 0;    // vertices that had crossed a triangle and were put back
    uint32_t untangled = 0;          // vertices found poked through on their own and put back to their neighbours' side
    uint32_t solidCorners = 0;       // triangles lifted off a solid's corner or edge poking through them
    uint32_t failSafe = 0;           // vertices the fail-safe put back where they were, last step (crossings the passes couldn't undo)
};

// Where one physics update's cloth and hair time went (RigidWorld::
// lastClothParts, PF3), in ms summed over the update's sub-steps. The
// benchmark report shows each as a part ("Cloth: narrow"), and a
// profiler capture has a zone of the same name (Cloth.narrow) for each
// but `solve`, which is what is left of Jolt's update.
struct ClothStepParts {
    double solve = 0.0;    // the rest of Jolt's update: its soft-body solve, and the world's rigid bodies with it (0 with no cloth awake)
    double air = 0.0;      // wind and air drag on every awake cloth
    double hair = 0.0;     // hair as a whole (volume, cohesion, its head)
    double setup = 0.0;    // the protection pass: cloths read from Jolt, swept motion
    double broad = 0.0;    // patches, swept boxes, the triangle hash
    double search = 0.0;   // vertex-triangle and edge-edge pairs (CPU or GPU)
    double narrow = 0.0;   // the pairs tested and pushed apart, pass after pass
    double untangle = 0.0; // cloth found already through cloth, put back
    double after = 0.0;    // clamps, settling, sleep, cloths written back to Jolt
    double corners = 0.0;  // triangles lifted off solids' corners (after the update)
    uint32_t substeps = 0, searches = 0, vtPairs = 0, eePairs = 0, narrowPasses = 0;
    uint32_t gpuSearches = 0;    // of `searches`, those the GPU answered (khy/ClothGpu.h)
    uint32_t leftOver = 0;       // pairs the first narrow passes left for the end, one thread (task 134c; KHY_CLOTH_TILES)
    double slowestSearch = 0.0;  // ms: the update's slowest single search
};

// Smooth per-vertex normals of a triangle list (for drawing).
void clothNormals(const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices, std::vector<glm::vec3>& normals);

// Drawn finer than simulated: every triangle split into level x level
// (level 1: as it is), curved through its corners and their normals
// (curved PN triangles, Vlachos et al. 2001). A cloth bending over a
// table's edge is drawn as a round fold instead of a crease between two big
// triangles, for no simulation cost. Flat cloth stays flat; a convex fold
// bulges outwards, away from what it lies over. Edges are shared exactly,
// so there are no cracks. `uvs` may be empty.
struct ClothDrawMesh {
    std::vector<glm::vec3> positions, normals;
    std::vector<glm::vec2> uvs;
    std::vector<uint32_t> indices;
};
// Smooths the shading of cloth.
void clothSmooth(const std::vector<glm::vec3>& positions, const std::vector<glm::vec3>& normals, const std::vector<glm::vec2>& uvs,
                 const std::vector<uint32_t>& indices, int level, ClothDrawMesh& out);

// Drawn with its thickness (task 134b). The solver keeps layers a share of
// their thickness apart (the narrow phase's rest band: 0.8 of the thicker
// one), so a sheet drawn as a surface with no thickness shows that as
// daylight between layers (a bed's blanket, sheet and throw), and a table's
// edge just under it can show through. Drawn instead as a thin slab, its
// front kClothShellShare x thickness out along the normals and its back as
// far in, with the open border closed by a strip: two layers' slabs never
// meet (each point moves at most its own share, and the shares of two
// layers add up to at most the gap the solver keeps), and the gap left is
// only the leftover. Changes nothing simulated.
//
// clothBorder: the edges used by one triangle only, in the triangle's own
// direction (pairs of vertices); vertices at exactly the same place count as
// one (clothSmooth's output). The same for every frame of one mesh: keep it. clothShell: `m` (positions, normals, uvs,
// indices) made a slab in place: vertices doubled (the back's after the
// front's, normals turned over), the back's triangles turned round, the
// border closed. Normals must be unit length.
constexpr float kClothShellShare = 0.4f;
// Finds the border of cloth.
void clothBorder(const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices, std::vector<uint32_t>& border);
// Builds a shell around cloth, for thickness.
void clothShell(ClothDrawMesh& m, float offset, const std::vector<uint32_t>& border);

} // namespace khy
