#pragma once
// StressSolver: how weight flows through a bonded structure to its anchors,
// and which bonds carry more than they can (structural collapse).
#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <array>
#include <vector>

namespace khy {

// What a bond can carry before it gives, in pascals (N per m^2 of the area
// it joins). Real stone takes ~20 MPa pressed but ~1 MPa pulled, which is
// why stone buildings fail by bending and pulling, not by being crushed.
struct StressLimits {
    float compression = 20.0e6f; // pressed together
    float tension = 1.0e6f;      // pulled apart (and the stretched side of a bend)
    float shear = 2.0e6f;        // slid along each other (and twisted)
};

// The idea is NVIDIA Blast's stress solver (BSD-3, ExtStressSolver),
// written anew: every node is a rigid piece with a mass, every bond joins
// two nodes at a point, and anchors (the ground, a wall, an "unyielding"
// piece) never move. One second of gravity is applied to every node, and
// the solver finds the force and torque each bond needs to keep every
// supported node still. That force is what the bond carries: weight
// pressing down a column, a cantilever's root bending, a slab's shear at
// its supports. Nodes with no path to an anchor just fall (their bonds
// carry nothing), which is how a game knows a part has lost its support.
//
// The forces solve J M^-1 J^T f = -J v (J: each bond's relative motion
// at its point, M: the nodes' masses and inertias), weighted by how stiff
// each joint is (a big face carries more than a sliver). By default it is
// solved in the nodes' space instead (nodeSpace): every free node gets a
// small move and turn u, every bond pushes back like a spring, P J u, and
// K u = J^T P J u = the nodes' weight is solved by conjugate gradients with
// each node's 6x6 block as the preconditioner. That is the displacement
// (direct stiffness) method of structural analysis. Credit: Przemieniecki,
// "Theory of Matrix Structural Analysis" (1968); the forces are the same
// ones, but u is unique, so each solve can start from the last one's.
// Give solve() a budget per frame and keep calling until converged.
//
//   khy::StressSolver s;
//   s.nodes = { { {0, 0.5f, 0}, 100.0f, 0.5f, true }, { {0, 1.5f, 0}, 100.0f, 0.5f, false } };
//   s.bonds = { { 0, 1, {0, 1, 0}, {0, 1, 0}, 0.25f } };
//   s.prepare();
//   if (s.solve(64).converged) for (uint32_t b : s.overloaded(8)) { /* break bond b */ }
class StressSolver {
public:
    struct Node {
        glm::vec3 position{0.0f}; // centre of mass
        float mass = 0.0f;        // kg (0 = weightless, but still holds bonds together)
        float size = 0.1f;        // m, a cube this wide (its inertia)
        bool anchor = false;      // fixed: never moves, takes any load
    };
    // A bond between two parts: where and how strong.
    struct Bond {
        uint32_t a = 0, b = 0;
        glm::vec3 centre{0.0f};       // where they're joined
        glm::vec3 normal{0.0f, 1.0f, 0.0f}; // unit, from a towards b
        float area = 0.0f;            // m^2 joined
        // x how stiff it is for its area: stiffer joints take more of the load. Slices of one steel member are joined
        // stiffer (RigidBreakables), so a sliced column carries what it did whole, not its brick infill.
        float stiffness = 1.0f;
        StressLimits limits;
        // Solved: the force and torque a exerts on b (N, N m; b exerts the
        // opposite on a), about the bond centre (and the next solve's start
        // with warmStart).
        glm::vec3 force{0.0f}, torque{0.0f};
        bool broken = false;          // carries nothing (skipped)
    };
    // The result of a solve: the iterations and what is left over.
    struct Result {
        int iterations = 0;
        float residual = 0.0f;        // largest motion left at a bond, as a share of g
        bool converged = false;
    };
    // What a bond carries, from its force and torque.
    struct Load {
        float compression = 0.0f;     // Pa: pressing, plus the pressed side of a bend
        float tension = 0.0f;         // Pa: pulling, plus the stretched side of a bend
        float shear = 0.0f;           // Pa: sliding plus twisting
        float ratio = 0.0f;           // the worst of them over its limit; > 1 = it gives
    };

    std::vector<Node> nodes;
    std::vector<Bond> bonds;
    glm::vec3 gravity{0.0f, -9.81f, 0.0f};
    // G697: a steady push from outside on each node (N, in the nodes' space; by node, empty or shorter = none): weight
    // resting on a piece, a vehicle leaning on it. Carried like the node's own weight. After changing them on a solver
    // that was prepared, call loadsChanged().
    std::vector<glm::vec3> loads;
    // Start a new solve from the bonds' last forces. Off by default: a
    // redundant structure can carry its weight many ways, and forces left
    // from before a change (a slab that has since fallen off) keep loads
    // in it that balance among themselves but no longer belong there,
    // enough to snap a bare column. From nothing it finds the one where
    // stiff joints carry most.
    bool warmStart = false;
    // Solve for the nodes' give instead of the bonds' forces (default): the same answer (the forces are the
    // stiffness-weighted least ones that hold every node up, f = P J u), but the unknowns are a node's move and turn,
    // which a redundant structure has only one way to take. So each solve starts from the last one's moves, always
    // (warmStart is for the bond form only), and a solve after a few bonds broke or a piece fell off takes a few
    // iterations instead of a fresh solve's hundreds. There are fewer nodes than bonds, too. False: the bond form.
    bool nodeSpace = true;
    // Node form: the house is also cut into about this many regions, and each step of the solve first moves every
    // region as one rigid block (a coarse solve of their 6 moves each), then each piece on its own. A whole wall
    // leaning or a floor sagging is then one step, not the hundred it takes piece by piece. The answer is the same
    // (the moves are unique); only the steps to reach it drop (one house: 180 -> 104 steps from nothing, 147 -> 74
    // after a blast hole, best at about 12). Off (0) by default: a house falling under blasts breaks again before most
    // solves finish, so solves that finish sooner land weight breaks sooner and the collapse plays out differently
    // (G616 bench: 3 bonds break under weight instead of 2). Turn it on where weight should answer faster. G616.
    int coarseRegions = 0;

    // After nodes or bonds changed (added, moved, broken, re-massed):
    // works out each bond's blocks. Keeps the bonds' force and torque.
    void prepare();
    // Up to maxIterations of conjugate gradients from the bonds' current
    // forces; converged once no supported node moves faster than
    // tolerance x g at any bond. Called again without a prepare() in
    // between (a budget per frame), it carries on where it stopped.
    Result solve(int maxIterations, float tolerance = 2e-3f);
    // Forgets every force (a fresh solve from nothing).
    void resetForces();
    // The loads changed: the next solve() starts again from the moves (or forces) it has got to, with the new loads.
    void loadsChanged();

    // The load on a bond.
    Load load(uint32_t bond) const;
    // Unbroken bonds whose load ratio is over 1, worst first, at most
    // `max` of them and only those within `within` of the worst (0.9: the
    // bonds that give first; the next solve finds who takes their load).
    std::vector<uint32_t> overloaded(size_t max, float within = 0.9f) const;
    // Which nodes can reach an anchor through unbroken bonds.
    std::vector<uint8_t> supported() const;

private:
    struct Prepared {
        glm::mat3 linearInverse{1.0f}; // inverse of the bond's linear block (preconditioner)
        float angularInverse = 0.0f;   // same for its angular block (a multiple of the identity)
        glm::vec3 ra{0.0f}, rb{0.0f};  // bond centre from each node
        // How stiff the joint is (its area): the preconditioner is scaled
        // by it, and conjugate gradients only add multiples of what that
        // gives, so of the many ways a redundant structure could carry its
        // weight it finds one where stiff joints carry more (as real ones
        // do), not one that hangs as much on a sliver as on a whole face.
        float wl = 1.0f;
        bool active = false;
    };
    // y = J M^-1 J^T x over the active bonds (x, y: 2 vec3 per bond);
    // returns x . y, summed in the same order as a separate dot would.
    double apply(const std::vector<glm::vec3>& x, std::vector<glm::vec3>& y);
    // The node form (nodeSpace): y = K x with K = J^T P J over the free, supported nodes (x, y: move and turn,
    // 2 vec3 per node); returns x . y.
    double applyNodes(const std::vector<glm::vec3>& x, std::vector<glm::vec3>& y);
    // The node-form solve (the displacement method): a preconditioned iterative solve for the pieces' moves, stopping
    // at maxIterations or when the worst bond's residual is under tolerance as a share of g.
    Result solveNodes(int maxIterations, float tolerance);
    // Builds what solveNodes needs from the prepared bonds (the free and supported nodes and the bonds' stiffness).
    void prepareNodes();
    // The regions for coarseRegions and their rigid-block stiffness, factored (Cholesky).
    void prepareCoarse();
    // loads[i], or none.
    glm::vec3 loadOf(size_t i) const { return i < loads.size() ? loads[i] : glm::vec3(0.0f); }
    std::vector<Prepared> m_prep;
    std::vector<uint8_t> m_free;                     // node form: a node that moves (not an anchor, reaches one)
    std::vector<std::array<double, 36>> m_blockInv;  // node form: each free node's 6x6 block of K, inverted (preconditioner)
    std::vector<float> m_scale;                      // node form: each bond's stiffness share, wl / the mean
    std::vector<glm::vec3> m_u, m_nr, m_nz, m_np, m_nap, m_nf; // node form: CG vectors, 2 per node (m_u kept between solves)
    std::vector<glm::vec3> m_nv; // node form: the residual's motion at each node, M^-1 r (scratch)
    // Node form: a bond that moves a free node, packed for the solve's passes (G616): its stiffness blocks already
    // scaled (m_scale), its levers, and which of its ends move.
    struct NodeBond {
        glm::mat3 linear{1.0f};
        glm::vec3 ra{0.0f}, rb{0.0f};
        uint32_t a = 0, b = 0;
        float angular = 0.0f, area = 0.0f;
        uint32_t bond = 0;
        bool fa = false, fb = false;
    };
    std::vector<NodeBond> m_nb;
    // Node form: the bond stiffness m_scale is measured against (the mean of the first prepare after a reset). The
    // forces don't change with it, but the moves do: kept, the last solve's moves are still the answer after a few
    // bonds broke (taken afresh from the bonds left, every move was off by the change in the mean). G616.
    float m_meanArea = 0.0f;
    std::vector<int32_t> m_region;        // node form: each free node's region (coarseRegions), -1 for the rest
    std::vector<glm::vec3> m_regionAt;    // each region's centre
    std::vector<double> m_coarse, m_rc;   // the regions' stiffness (6 per region) as its Cholesky factor; a scratch vector
    size_t m_regions = 0;                 // 0: no coarse step
    double m_nrz = 0.0;
    bool m_nresume = false;
    std::vector<float> m_invMass, m_invInertia;
    std::vector<float> m_lever; // per bond: how far a turning is from the edge of the joint (the residual's scale)
    std::vector<glm::vec3> m_dv, m_dw;               // node velocity changes (apply's scratch)
    std::vector<glm::vec3> m_x, m_r, m_z, m_p, m_ap, m_rhs; // CG vectors, 2 per bond
    double m_rz = 0.0;
    bool m_resume = false; // m_x, m_r, m_p, m_rz hold an unfinished solve of these bonds
};

} // namespace khy
