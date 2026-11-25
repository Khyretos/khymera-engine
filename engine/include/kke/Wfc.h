#pragma once

// Wave Function Collapse (task 162, docs/WFC.md): fills a grid of cells with
// tiles so that every pair of neighbours is allowed by a set of rules. The
// engine's tool for building worlds from pieces: dungeons, town blocks,
// rooms, clutter.
//
// How it works (Gumin 2016, mxgmn/WaveFunctionCollapse; Boris the Brave's
// DeBroglie and "WFC tips and tricks", 2020; learned from, reimplemented
// here, nothing copied): every cell starts able to be every tile. Each step
// picks the undecided cell with the least choice left (lowest entropy, a
// little noise to break ties), picks one of its tiles by weight, and then
// propagates: a tile in a neighbour that no longer has any allowed partner
// here is removed, which can remove more, until nothing changes. A cell left
// with no tile is a contradiction; the solver then backtracks (undoes the
// last choice and forbids it) instead of starting over, and only restarts
// with a new seed when backtracking runs out of budget.
//
// Propagation keeps, per cell, tile and direction, how many tiles in that
// neighbour still support the tile (AC-4 counting, as Gumin's code does), so
// removing a tile costs only its own partners. Every removal is written to a
// trail, so undoing a choice restores exactly what it changed.
//
// Grids (kke::wfc::Topology): square (4 neighbours), hex (6, axial
// coordinates), cube (6, 3D voxels); each axis wraps round or not; a mask
// can leave cells out (an L-shaped room).
//
//   kke::wfc::Topology grid = kke::wfc::Topology::square(20, 12);
//   kke::wfc::Rules rules(3, grid.dirCount());   // tiles 0..2
//   rules.allowAll(0, 0); rules.allowAll(0, 1); ...  (or kke::wfc::TileSet, WfcModels.h)
//   kke::wfc::Solver s(grid, rules, { .seed = 7 });
//   s.fix(grid.index(0, 0), 2);                  // a fixed cell
//   if (s.run() == kke::wfc::Status::Done) use(s.result());
//
// Pure CPU, no GPU, no window. Long runs go on a worker thread
// (kke::wfc::Job, WfcJob.h) or are stepped a little each frame
// (Solver::runFor), so making a world never hitches a frame. The same seed
// always gives the same result, on every platform (kke::Rng, PCG32).

#include "kke/Random.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace kke::wfc {

// What shape of grid it is: square, hex or cube.
enum class Grid : uint8_t { Square, Hex, Cube };

// The shape of the grid: which cells exist and who is whose neighbour.
//
// Directions come in opposite pairs, so opposite(d) == d ^ 1:
//   square  0 +x  1 -x  2 +y  3 -y            (y is the row; in the world, z)
//   hex     0 +q  1 -q  2 +r  3 -r  4 (+q,-r) 5 (-q,+r)   axial, pointy or flat as drawn
//   cube    0 +x  1 -x  2 +y  3 -y  4 +z  5 -z           (y is up)
class Topology {
public:
    Topology() = default;
    // A flat grid of width x height; wrap either side to make it loop.
    static Topology square(int width, int height, bool wrapX = false, bool wrapY = false);
    // A hex grid; wrap either direction to make it loop.
    static Topology hex(int width, int height, bool wrapQ = false, bool wrapR = false);
    // A 3D grid; wrap any axis to make it loop.
    static Topology cube(int width, int height, int depth, bool wrapX = false, bool wrapY = false, bool wrapZ = false);

    // Which kind of grid this is.
    Grid grid() const { return m_grid; }
    // Cells across.
    int width() const { return m_w; }
    // Cells down.
    int height() const { return m_h; }
    // Cells deep (1 for a flat grid).
    int depth() const { return m_d; }
    // How many cells there are in all.
    int cellCount() const { return m_w * m_h * m_d; }
    // How many directions a cell has neighbours in.
    int dirCount() const { return m_grid == Grid::Square ? 4 : 6; }
    // The direction that points back the way `dir` points.
    static constexpr int opposite(int dir) { return dir ^ 1; }
    // Whether the grid loops round on that axis.
    bool wraps(int axis) const { return m_wrap[axis]; }

    // The cell's number from its x, y, z.
    int index(int x, int y, int z = 0) const { return x + m_w * (y + m_h * z); }
    // The x, y, z of a cell number.
    void coords(int cell, int& x, int& y, int& z) const;
    // The neighbour of `cell` in `dir`, or -1 past an edge that doesn't wrap
    // or on a cell the mask leaves out.
    int neighbor(int cell, int dir) const;
    // The step one direction takes, in grid coordinates.
    static void offset(Grid grid, int dir, int& dx, int& dy, int& dz);
    // Short names for the directions ("+x", "-r", ...), for files and Lua.
    static const char* dirName(Grid grid, int dir);
    static int dirFromName(Grid grid, const std::string& name); // -1 if unknown

    // Cells left out (mask[cell] == 0) are not part of the grid: they get no
    // tile and are nobody's neighbour. Empty mask = every cell.
    void setMask(std::vector<uint8_t> mask);
    // Whether `cell` is part of the grid (see setMask).
    bool active(int cell) const { return m_mask.empty() || m_mask[static_cast<size_t>(cell)] != 0; }
    // On the outer edge of the grid on any axis that doesn't wrap (the mask
    // doesn't count: a hole's edge is not the border).
    bool onBorder(int cell) const;

private:
    Grid m_grid = Grid::Square;
    int m_w = 0, m_h = 0, m_d = 1;
    bool m_wrap[3] = { false, false, false };
    std::vector<uint8_t> m_mask;
};

// Which tile may sit next to which, per direction, and how often each tile
// should be picked. allow(a, d, b) means: b may be the neighbour of a in
// direction d (and so a the neighbour of b in opposite(d)); the rules are
// always kept symmetric.
class Rules {
public:
    Rules() = default;
    Rules(int tileCount, int dirCount);

    // How many tiles there are.
    int tileCount() const { return m_tiles; }
    // How many directions the rules cover.
    int dirCount() const { return m_dirs; }

    // Says tile `a` may have tile `b` next to it in direction `dir`.
    void allow(int a, int dir, int b);
    // Says tile `a` may not have tile `b` next to it in direction `dir`.
    void disallow(int a, int dir, int b);
    // Whether tile `a` may have tile `b` next to it in direction `dir`.
    bool allowed(int a, int dir, int b) const;
    // Every tile may sit next to `a` in `dir` (and the reverse).
    void allowAll(int a, int dir);

    // Sets how often a tile is picked (higher is more common).
    void setWeight(int tile, double weight) { m_weight[static_cast<size_t>(tile)] = weight; }
    // How often a tile is picked.
    double weight(int tile) const { return m_weight[static_cast<size_t>(tile)]; }

    // Optional names, for messages, files and Lua ("" when unnamed).
    void setName(int tile, std::string name);
    // A tile's name ("" when unnamed or out of range).
    const std::string& name(int tile) const;
    int find(const std::string& name) const; // -1 if no tile has it

    // The tiles that may be the neighbour of `tile` in `dir`, in id order.
    // Built on the first call after a change.
    const std::vector<int>& compatible(int dir, int tile) const;

private:
    // Where the bit for (a, dir, b) is in m_bits.
    size_t bit(int a, int dir, int b) const {
        return (static_cast<size_t>(dir) * static_cast<size_t>(m_tiles) + static_cast<size_t>(a)) * static_cast<size_t>(m_tiles) + static_cast<size_t>(b);
    }
    // Sets or clears one rule bit (the neighbour lists are built again on next use).
    void set(size_t i, bool on);
    // Builds the neighbour lists compatible() returns.
    void build() const;
    int m_tiles = 0, m_dirs = 0;
    std::vector<uint64_t> m_bits; // [dir][a][b]
    std::vector<double> m_weight;
    std::vector<std::string> m_names;
    mutable std::vector<std::vector<int>> m_lists; // [dir * tiles + a]
    mutable bool m_dirty = true;
};

// How a solve is going: still running, done or failed.
enum class Status : uint8_t { Running, Done, Failed };

// Which undecided cell to fill next.
enum class Pick : uint8_t {
    Entropy,  // the least Shannon entropy over the tile weights (Gumin): fewest surprises, the default
    Fewest,   // the fewest tiles left (MRV), cheaper, a little more contradictions
    Scanline, // the first undecided cell in index order: rows grow from one corner
};

// The solver's options: seed, how it picks the next cell, whether it backtracks, and limits.
struct Options {
    uint64_t seed = 1;
    Pick pick = Pick::Entropy;
    bool backtrack = true;   // undo choices on a contradiction (else: restart at once)
    int maxBacktracks = 5000; // per try; then that try fails
    int maxTries = 4;        // whole restarts with a fresh seed (seed, then derived ones)
};

class Solver;

// A rule on the whole grid, beyond neighbour pairs (DeBroglie's
// constraints). Called after every propagation; it may ban tiles
// (Solver::ban) and returns false for a contradiction. Constraints must
// read their state from the solver (possible()), not keep their own, so
// backtracking undoes them for free.
class Constraint {
public:
    virtual ~Constraint() = default;
    // The constraint's name, for logs.
    virtual const char* name() const = 0;
    // Applies the constraint to the solver; false when it cannot be met.
    [[nodiscard]] virtual bool apply(Solver& solver) = 0;
};

// What a solve did: choices made, choices undone, tries and time.
struct Stats {
    int decisions = 0;   // choices made (the last try)
    int backtracks = 0;  // choices undone (the last try)
    int tries = 0;       // tries started (1 = no restart)
    int64_t bans = 0;    // tiles removed, all tries
    double ms = 0.0;     // time spent in step()/run(), all tries
};

// Solves a grid: fills cells one at a time, spreading what each choice rules out.
class Solver {
public:
    // Solves `topology` with `rules`; the setup below comes before the first step.
    Solver(const Topology& topology, const Rules& rules, Options options = {});
    ~Solver();
    Solver(const Solver&) = delete;
    Solver& operator=(const Solver&) = delete;

    // ---- before the first step: what the cells may be. Each is kept and
    // applied again on a restart. False when it already leaves a cell with
    // nothing (the problem can't be solved).
    bool ban(int cell, int tile);
    bool fix(int cell, int tile);                         // only this tile
    bool restrict(int cell, const std::vector<int>& tiles); // only these
    // Cells on the border (Topology::onBorder) may only be one of `tiles`.
    bool restrictBorder(const std::vector<int>& tiles);
    // `tiles` may not be used anywhere on the border.
    bool banBorder(const std::vector<int>& tiles);
    // A rule of the whole grid, checked as the solver propagates (kept on restarts).
    void addConstraint(std::shared_ptr<Constraint> constraint);

    // ---- solving
    // One choice and its propagation (a backtrack counts as a step).
    Status step();
    // Steps until done or failed (with restarts, Options::maxTries).
    Status run();
    // Steps for at most `ms` milliseconds (always at least one step), so a
    // game can fill a grid a bit every frame. Restarts like run().
    Status runFor(double ms);
    // Running, Done or Failed.
    Status status() const { return m_status; }
    // Starts over: the setup kept, a fresh try (the next derived seed).
    void restart();

    // ---- the state (also while running, for step mode and the editor view)
    const Topology& topology() const { return m_topo; }
    // The rules it solves with.
    const Rules& rules() const { return m_rules; }
    // Whether `tile` is still possible in `cell`.
    bool possible(int cell, int tile) const;
    // How many tiles are still possible in `cell`.
    int possibleCount(int cell) const { return m_count[static_cast<size_t>(cell)]; }
    // The one tile left in `cell`, or -1 while it has more (or none).
    int decided(int cell) const;
    // The cell's weighted Shannon entropy (0 once decided).
    double entropy(int cell) const;
    // A tile per cell, -1 where undecided or masked out.
    std::vector<int> result() const;
    // The order cells were last decided in (for watching a finished grid
    // fill: replay it). Cells that were already forced by the setup or
    // propagation come in the order they became single.
    const std::vector<int>& order() const { return m_order; }
    // Tries, steps, bans, backtracks and time so far.
    const Stats& stats() const { return m_stats; }
    // The options it was made with.
    const Options& options() const { return m_opt; }
    // Why the last try failed ("" while it hasn't).
    const std::string& failure() const { return m_failure; }

private:
    // A choice made: the cell, the tile, and where the trail stood before it (to undo it).
    struct Decision {
        size_t trailMark;
        int cell, tile;
    };
    // Applies the setup and removes tiles with no support at a neighbour; false when that already empties a cell.
    [[nodiscard]] bool begin();
    bool banNow(int cell, int tile); // removes, decrements supports, queues; false on an emptied cell
    // Puts a banned tile back (undoing a ban when backtracking).
    void unban(int cell, int tile);
    bool propagate();               // queue + constraints until stable
    // Undoes the last choice and forbids it, until propagation holds; false when out of choices or backtracks.
    bool backtrackOnce();
    // The undecided cell with the lowest entropy (or fewest tiles, or the first: Options::pick), noise breaking ties.
    int pickCell();
    // A tile of `cell`, picked at random by weight.
    int pickTile(int cell);
    // A fresh try: every cell has every tile, the random numbers start from `seed`.
    void resetState(uint64_t seed);
    // Adds `cell` to order() the first time it is decided.
    void noteDecided(int cell);
    // Restarts while tries are left, else Failed (keeping the first reason).
    Status tryFailed(const char* why);
    // Done: the order is tidied.
    Status finish();
    // The seed of try `attempt`: Options::seed first, then derived ones.
    uint64_t seedFor(int attempt) const;

    Topology m_topo;
    Rules m_rules;
    Options m_opt;
    int m_cells = 0, m_tiles = 0, m_dirs = 0, m_words = 0;
    std::vector<uint64_t> m_wave;     // [cell][word]
    std::vector<int32_t> m_support;   // [cell][tile][dir]
    std::vector<int32_t> m_count;     // tiles left per cell
    std::vector<double> m_sumW, m_sumWlogW, m_noise;
    std::vector<double> m_w, m_wlogw; // per tile
    std::vector<int32_t> m_neighbor;  // [cell][dir]
    std::vector<std::pair<int, int>> m_trail, m_queue;
    std::vector<Decision> m_decisions;
    std::vector<std::pair<int, int>> m_setup; // bans to apply on every try
    std::vector<std::shared_ptr<Constraint>> m_constraints;
    std::vector<int> m_order;
    std::vector<int32_t> m_orderAt; // position in m_order, -1 if not decided
    Rng m_rng;
    Stats m_stats;
    Status m_status = Status::Running;
    std::string m_failure;
    bool m_begun = false, m_broken = false;
    int m_try = 0;
};

// A whole problem as a value, to solve away from the frame:
//
//   kke::BackgroundJobs jobs(1);
//   auto ticket = jobs.submit([p = std::move(problem)] { return kke::wfc::solve(p); });
//   ... later frames: if (ticket->done()) build(ticket->take());
struct Problem {
    Topology topology;
    Rules rules;
    Options options;
    std::vector<std::pair<int, int>> fixed;  // (cell, tile)
    std::vector<std::pair<int, int>> banned; // (cell, tile)
    std::vector<int> border;                 // border cells may only be these (empty: any)
    std::vector<std::shared_ptr<Constraint>> constraints; // not shared between threads: one copy per job
};
// The result of a solve: status, the tile of each cell, the order cells were filled, and stats.
struct Outcome {
    Status status = Status::Failed;
    std::vector<int> tiles; // per cell, -1 masked out / undecided
    std::vector<int> order; // cells in the order they were decided
    Stats stats;
    std::string failure;
};
// Solves a problem and returns the outcome.
Outcome solve(const Problem& problem);

} // namespace kke::wfc
