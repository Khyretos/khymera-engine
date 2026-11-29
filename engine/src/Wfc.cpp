// Wave Function Collapse solver (khy/Wfc.h, docs/WFC.md, task 162).
// Learned from Gumin's WaveFunctionCollapse (2016, MIT) and Boris the
// Brave's DeBroglie (MIT) and "WFC tips and tricks" (2020); written anew.
#include "khy/Wfc.h"
#include "khy/Index.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>

namespace khy::wfc {

// ------------------------------------------------------------------ Topology

Topology Topology::square(int width, int height, bool wrapX, bool wrapY) {
    Topology t;
    t.m_grid = Grid::Square;
    t.m_w = std::max(width, 0);
    t.m_h = std::max(height, 0);
    t.m_d = 1;
    t.m_wrap[0] = wrapX;
    t.m_wrap[1] = wrapY;
    return t;
}

Topology Topology::hex(int width, int height, bool wrapQ, bool wrapR) {
    Topology t = square(width, height, wrapQ, wrapR);
    t.m_grid = Grid::Hex;
    return t;
}

Topology Topology::cube(int width, int height, int depth, bool wrapX, bool wrapY, bool wrapZ) {
    Topology t;
    t.m_grid = Grid::Cube;
    t.m_w = std::max(width, 0);
    t.m_h = std::max(height, 0);
    t.m_d = std::max(depth, 0);
    t.m_wrap[0] = wrapX;
    t.m_wrap[1] = wrapY;
    t.m_wrap[2] = wrapZ;
    return t;
}

void Topology::coords(int cell, int& x, int& y, int& z) const {
    x = cell % m_w;
    y = (cell / m_w) % m_h;
    z = cell / (m_w * m_h);
}

void Topology::offset(Grid grid, int dir, int& dx, int& dy, int& dz) {
    dx = dy = dz = 0;
    switch (dir) {
    case 0: dx = 1; break;
    case 1: dx = -1; break;
    case 2: dy = 1; break;
    case 3: dy = -1; break;
    case 4:
        if (grid == Grid::Hex) {
            dx = 1;
            dy = -1;
        } else {
            dz = 1;
        }
        break;
    case 5:
        if (grid == Grid::Hex) {
            dx = -1;
            dy = 1;
        } else {
            dz = -1;
        }
        break;
    default: break;
    }
}

const char* Topology::dirName(Grid grid, int dir) {
    static const char* const kSquare[] = { "+x", "-x", "+y", "-y" };
    static const char* const kHex[] = { "+q", "-q", "+r", "-r", "+q-r", "-q+r" };
    static const char* const kCube[] = { "+x", "-x", "+y", "-y", "+z", "-z" };
    if (dir < 0) return "?";
    if (grid == Grid::Square) return dir < 4 ? kSquare[dir] : "?";
    if (dir >= 6) return "?";
    return grid == Grid::Hex ? kHex[dir] : kCube[dir];
}

int Topology::dirFromName(Grid grid, const std::string& name) {
    const int n = grid == Grid::Square ? 4 : 6;
    for (int d = 0; d < n; ++d)
        if (name == dirName(grid, d)) return d;
    return -1;
}

void Topology::setMask(std::vector<uint8_t> mask) {
    if (!mask.empty() && mask.size() != static_cast<size_t>(cellCount())) mask.resize(static_cast<size_t>(cellCount()), 1);
    m_mask = std::move(mask);
}

int Topology::neighbor(int cell, int dir) const {
    int x = 0, y = 0, z = 0, dx = 0, dy = 0, dz = 0;
    coords(cell, x, y, z);
    offset(m_grid, dir, dx, dy, dz);
    const int size[3] = { m_w, m_h, m_d };
    int p[3] = { x + dx, y + dy, z + dz };
    for (int a = 0; a < 3; ++a) {
        if (p[a] >= 0 && p[a] < size[a]) continue;
        if (!m_wrap[a] || size[a] == 0) return -1;
        p[a] = (p[a] % size[a] + size[a]) % size[a];
    }
    const int n = index(p[0], p[1], p[2]);
    return active(n) && active(cell) ? n : -1;
}

bool Topology::onBorder(int cell) const {
    int p[3] = { 0, 0, 0 };
    coords(cell, p[0], p[1], p[2]);
    const int size[3] = { m_w, m_h, m_d };
    const int axes = m_grid == Grid::Cube ? 3 : 2;
    for (int a = 0; a < axes; ++a)
        if (!m_wrap[a] && (p[a] == 0 || p[a] == size[a] - 1)) return true;
    return false;
}

// ------------------------------------------------------------------ Rules

Rules::Rules(int tileCount, int dirCount) : m_tiles(std::max(tileCount, 0)), m_dirs(std::max(dirCount, 0)) {
    const size_t bits = static_cast<size_t>(m_dirs) * static_cast<size_t>(m_tiles) * static_cast<size_t>(m_tiles);
    m_bits.assign((bits + 63) / 64, 0);
    m_weight.assign(static_cast<size_t>(m_tiles), 1.0);
    m_names.assign(static_cast<size_t>(m_tiles), std::string());
}

void Rules::set(size_t i, bool on) {
    const uint64_t mask = uint64_t{ 1 } << (i & 63u);
    if (on)
        m_bits[i >> 6] |= mask;
    else
        m_bits[i >> 6] &= ~mask;
    m_dirty = true;
}

void Rules::allow(int a, int dir, int b) {
    if (a < 0 || b < 0 || a >= m_tiles || b >= m_tiles || dir < 0 || dir >= m_dirs) return;
    set(bit(a, dir, b), true);
    set(bit(b, Topology::opposite(dir), a), true);
}

void Rules::disallow(int a, int dir, int b) {
    if (a < 0 || b < 0 || a >= m_tiles || b >= m_tiles || dir < 0 || dir >= m_dirs) return;
    set(bit(a, dir, b), false);
    set(bit(b, Topology::opposite(dir), a), false);
}

bool Rules::allowed(int a, int dir, int b) const {
    if (a < 0 || b < 0 || a >= m_tiles || b >= m_tiles || dir < 0 || dir >= m_dirs) return false;
    const size_t i = bit(a, dir, b);
    return ((m_bits[i >> 6] >> (i & 63u)) & 1u) != 0;
}

void Rules::allowAll(int a, int dir) {
    for (int b = 0; b < m_tiles; ++b) allow(a, dir, b);
}

void Rules::setName(int tile, std::string name) {
    if (tile >= 0 && tile < m_tiles) m_names[static_cast<size_t>(tile)] = std::move(name);
}

const std::string& Rules::name(int tile) const {
    static const std::string kNone;
    return tile >= 0 && tile < m_tiles ? m_names[static_cast<size_t>(tile)] : kNone;
}

int Rules::find(const std::string& name) const {
    for (int t = 0; t < m_tiles; ++t)
        if (m_names[static_cast<size_t>(t)] == name) return t;
    return -1;
}

void Rules::build() const {
    m_lists.assign(static_cast<size_t>(m_dirs) * static_cast<size_t>(m_tiles), {});
    for (int d = 0; d < m_dirs; ++d)
        for (int a = 0; a < m_tiles; ++a) {
            auto& list = m_lists[static_cast<size_t>(d) * static_cast<size_t>(m_tiles) + static_cast<size_t>(a)];
            for (int b = 0; b < m_tiles; ++b)
                if (allowed(a, d, b)) list.push_back(b);
        }
    m_dirty = false;
}

const std::vector<int>& Rules::compatible(int dir, int tile) const {
    if (m_dirty) build();
    return m_lists[static_cast<size_t>(dir) * static_cast<size_t>(m_tiles) + static_cast<size_t>(tile)];
}

// ------------------------------------------------------------------ Solver

namespace {
using Clock = std::chrono::steady_clock;
double msSince(Clock::time_point t0) { return std::chrono::duration<double, std::milli>(Clock::now() - t0).count(); }
} // namespace

Solver::Solver(const Topology& topology, const Rules& rules, Options options)
    : m_topo(topology), m_rules(rules), m_opt(options), m_rng(options.seed) {
    m_cells = m_topo.cellCount();
    m_tiles = m_rules.tileCount();
    m_dirs = m_topo.dirCount();
    m_words = (m_tiles + 63) / 64;
    if (m_rules.dirCount() != m_dirs) {
        // Rules made for another grid: nothing can be placed.
        m_tiles = 0;
        m_words = 0;
    }
    m_w.resize(static_cast<size_t>(m_tiles));
    m_wlogw.resize(static_cast<size_t>(m_tiles));
    for (int t = 0; t < m_tiles; ++t) {
        const double w = std::max(0.0, m_rules.weight(t));
        m_w[static_cast<size_t>(t)] = w;
        m_wlogw[static_cast<size_t>(t)] = w > 0.0 ? w * std::log(w) : 0.0;
    }
    m_neighbor.resize(static_cast<size_t>(m_cells) * static_cast<size_t>(m_dirs));
    for (int c = 0; c < m_cells; ++c)
        for (int d = 0; d < m_dirs; ++d) m_neighbor[khy::toIndex(c * m_dirs + d)] = m_topo.neighbor(c, d);
    for (int t = 0; t < m_tiles; ++t) // build the lists once, here, not inside a step
        for (int d = 0; d < m_dirs; ++d) (void)m_rules.compatible(d, t);
    m_stats.tries = 1;
    resetState(options.seed);
    if (m_rules.dirCount() != m_dirs) {
        m_status = Status::Failed;
        m_failure = "the rules were made for another kind of grid";
    }
}

Solver::~Solver() = default;

uint64_t Solver::seedFor(int attempt) const {
    return attempt == 0 ? m_opt.seed : splitmix64(m_opt.seed + static_cast<uint64_t>(attempt));
}

void Solver::resetState(uint64_t seed) {
    m_rng = Rng(seed);
    const size_t cells = static_cast<size_t>(m_cells);
    const size_t tiles = static_cast<size_t>(m_tiles);
    m_wave.assign(cells * static_cast<size_t>(m_words), 0);
    m_support.assign(cells * tiles * static_cast<size_t>(m_dirs), 0);
    m_count.assign(cells, 0);
    m_sumW.assign(cells, 0.0);
    m_sumWlogW.assign(cells, 0.0);
    m_noise.assign(cells, 0.0);
    m_orderAt.assign(cells, -1);
    m_order.clear();
    double sw = 0.0, swl = 0.0;
    for (size_t t = 0; t < tiles; ++t) {
        sw += m_w[t];
        swl += m_wlogw[t];
    }
    for (int c = 0; c < m_cells; ++c) {
        const size_t cc = static_cast<size_t>(c);
        m_noise[cc] = static_cast<double>(m_rng.unit()) * 1e-6;
        if (!m_topo.active(c)) continue;
        for (int t = 0; t < m_tiles; ++t) m_wave[cc * static_cast<size_t>(m_words) + static_cast<size_t>(t >> 6)] |= uint64_t{ 1 } << (t & 63);
        m_count[cc] = m_tiles;
        m_sumW[cc] = sw;
        m_sumWlogW[cc] = swl;
        for (int t = 0; t < m_tiles; ++t)
            for (int d = 0; d < m_dirs; ++d)
                m_support[(cc * tiles + static_cast<size_t>(t)) * static_cast<size_t>(m_dirs) + static_cast<size_t>(d)] =
                    static_cast<int32_t>(m_rules.compatible(d, t).size());
        if (m_tiles == 1) noteDecided(c);
    }
    m_trail.clear();
    m_queue.clear();
    m_decisions.clear();
    m_status = Status::Running;
    m_failure.clear();
    m_begun = false;
    m_broken = false;
    m_stats.decisions = 0;
    m_stats.backtracks = 0;
}

bool Solver::possible(int cell, int tile) const {
    if (cell < 0 || cell >= m_cells || tile < 0 || tile >= m_tiles) return false;
    return ((m_wave[static_cast<size_t>(cell) * static_cast<size_t>(m_words) + static_cast<size_t>(tile >> 6)] >> (tile & 63)) & 1u) != 0;
}

int Solver::decided(int cell) const {
    if (cell < 0 || cell >= m_cells || m_count[static_cast<size_t>(cell)] != 1) return -1;
    const size_t base = static_cast<size_t>(cell) * static_cast<size_t>(m_words);
    for (int w = 0; w < m_words; ++w) {
        const uint64_t bits = m_wave[base + static_cast<size_t>(w)];
        if (bits != 0) return w * 64 + std::countr_zero(bits);
    }
    return -1;
}

double Solver::entropy(int cell) const {
    const size_t c = static_cast<size_t>(cell);
    const double sw = m_sumW[c];
    if (m_count[c] <= 1) return 0.0;
    if (!(sw > 0.0)) return std::log(static_cast<double>(m_count[c]));
    return std::log(sw) - m_sumWlogW[c] / sw;
}

std::vector<int> Solver::result() const {
    std::vector<int> out(static_cast<size_t>(m_cells), -1);
    for (int c = 0; c < m_cells; ++c) out[static_cast<size_t>(c)] = decided(c);
    return out;
}

void Solver::noteDecided(int cell) {
    const size_t c = static_cast<size_t>(cell);
    if (m_orderAt[c] >= 0) return;
    m_orderAt[c] = static_cast<int32_t>(m_order.size());
    m_order.push_back(cell);
}

bool Solver::banNow(int cell, int tile) {
    if (!possible(cell, tile)) return true;
    const size_t c = static_cast<size_t>(cell);
    m_wave[c * static_cast<size_t>(m_words) + static_cast<size_t>(tile >> 6)] &= ~(uint64_t{ 1 } << (tile & 63));
    --m_count[c];
    m_sumW[c] -= m_w[static_cast<size_t>(tile)];
    m_sumWlogW[c] -= m_wlogw[static_cast<size_t>(tile)];
    m_trail.emplace_back(cell, tile);
    ++m_stats.bans;
    const size_t tiles = static_cast<size_t>(m_tiles), dirs = static_cast<size_t>(m_dirs);
    for (int d = 0; d < m_dirs; ++d) {
        const int j = m_neighbor[c * dirs + static_cast<size_t>(d)];
        if (j < 0) continue;
        const size_t od = static_cast<size_t>(Topology::opposite(d));
        for (int t2 : m_rules.compatible(d, tile)) {
            int32_t& s = m_support[(static_cast<size_t>(j) * tiles + static_cast<size_t>(t2)) * dirs + od];
            if (--s == 0 && possible(j, t2)) m_queue.emplace_back(j, t2);
        }
    }
    if (m_count[c] == 1) noteDecided(cell);
    if (m_count[c] == 0) {
        m_broken = true;
        return false;
    }
    return true;
}

void Solver::unban(int cell, int tile) {
    const size_t c = static_cast<size_t>(cell);
    m_wave[c * static_cast<size_t>(m_words) + static_cast<size_t>(tile >> 6)] |= uint64_t{ 1 } << (tile & 63);
    ++m_count[c];
    m_sumW[c] += m_w[static_cast<size_t>(tile)];
    m_sumWlogW[c] += m_wlogw[static_cast<size_t>(tile)];
    const size_t tiles = static_cast<size_t>(m_tiles), dirs = static_cast<size_t>(m_dirs);
    for (int d = 0; d < m_dirs; ++d) {
        const int j = m_neighbor[c * dirs + static_cast<size_t>(d)];
        if (j < 0) continue;
        const size_t od = static_cast<size_t>(Topology::opposite(d));
        for (int t2 : m_rules.compatible(d, tile)) ++m_support[(static_cast<size_t>(j) * tiles + static_cast<size_t>(t2)) * dirs + od];
    }
    if (m_count[c] == 2 && m_orderAt[c] >= 0) {
        m_order[static_cast<size_t>(m_orderAt[c])] = -1; // a gap, closed when it finishes
        m_orderAt[c] = -1;
    }
}

bool Solver::ban(int cell, int tile) {
    if (cell < 0 || cell >= m_cells || tile < 0 || tile >= m_tiles || !m_topo.active(cell)) return true;
    if (!m_begun) m_setup.emplace_back(cell, tile);
    return banNow(cell, tile);
}

bool Solver::restrict(int cell, const std::vector<int>& tiles) {
    bool ok = true;
    for (int t = 0; t < m_tiles; ++t)
        if (std::find(tiles.begin(), tiles.end(), t) == tiles.end()) ok = ban(cell, t) && ok;
    return ok;
}

bool Solver::fix(int cell, int tile) { return restrict(cell, { tile }); }

bool Solver::restrictBorder(const std::vector<int>& tiles) {
    bool ok = true;
    for (int c = 0; c < m_cells; ++c)
        if (m_topo.active(c) && m_topo.onBorder(c)) ok = restrict(c, tiles) && ok;
    return ok;
}

bool Solver::banBorder(const std::vector<int>& tiles) {
    bool ok = true;
    for (int c = 0; c < m_cells; ++c)
        if (m_topo.active(c) && m_topo.onBorder(c))
            for (int t : tiles) ok = ban(c, t) && ok;
    return ok;
}

void Solver::addConstraint(std::shared_ptr<Constraint> constraint) {
    if (constraint) m_constraints.push_back(std::move(constraint));
}

bool Solver::propagate() {
    for (;;) {
        while (!m_queue.empty() && !m_broken) {
            const auto [c, t] = m_queue.back();
            m_queue.pop_back();
            banNow(c, t);
        }
        if (m_broken) return false;
        const size_t before = m_trail.size();
        for (const auto& k : m_constraints) {
            if (!k->apply(*this) || m_broken) {
                if (m_failure.empty()) m_failure = std::string("constraint ") + k->name();
                m_broken = true;
                return false;
            }
        }
        if (m_trail.size() == before && m_queue.empty()) return true;
    }
}

bool Solver::begin() {
    m_begun = true;
    if (m_broken) return false;
    const size_t tiles = static_cast<size_t>(m_tiles), dirs = static_cast<size_t>(m_dirs);
    for (int c = 0; c < m_cells; ++c) {
        if (!m_topo.active(c)) continue;
        for (int t = 0; t < m_tiles; ++t) {
            if (!possible(c, t)) continue;
            for (int d = 0; d < m_dirs; ++d) {
                if (m_neighbor[static_cast<size_t>(c) * dirs + static_cast<size_t>(d)] < 0) continue;
                if (m_support[(static_cast<size_t>(c) * tiles + static_cast<size_t>(t)) * dirs + static_cast<size_t>(d)] == 0) {
                    m_queue.emplace_back(c, t);
                    break;
                }
            }
        }
    }
    return propagate();
}

int Solver::pickCell() {
    int best = -1;
    double bestScore = 0.0;
    for (int c = 0; c < m_cells; ++c) {
        const int n = m_count[static_cast<size_t>(c)];
        if (n <= 1) continue;
        if (m_opt.pick == Pick::Scanline) return c;
        const double score = (m_opt.pick == Pick::Fewest ? static_cast<double>(n) : entropy(c)) + m_noise[static_cast<size_t>(c)];
        if (best < 0 || score < bestScore) {
            best = c;
            bestScore = score;
        }
    }
    return best;
}

int Solver::pickTile(int cell) {
    const double sw = m_sumW[static_cast<size_t>(cell)];
    int last = -1;
    if (sw > 0.0) {
        double r = static_cast<double>(m_rng.next64() >> 11) * (1.0 / 9007199254740992.0) * sw;
        for (int t = 0; t < m_tiles; ++t) {
            if (!possible(cell, t)) continue;
            const double w = m_w[static_cast<size_t>(t)];
            if (w <= 0.0) continue;
            last = t;
            if (r < w) return t;
            r -= w;
        }
        if (last >= 0) return last;
    }
    // Only weight-0 tiles left: any of them, evenly.
    uint32_t k = m_rng.below(static_cast<uint32_t>(m_count[static_cast<size_t>(cell)]));
    for (int t = 0; t < m_tiles; ++t)
        if (possible(cell, t) && k-- == 0) return t;
    return last;
}

bool Solver::backtrackOnce() {
    while (!m_decisions.empty()) {
        if (!m_opt.backtrack || m_stats.backtracks >= m_opt.maxBacktracks) return false;
        const Decision d = m_decisions.back();
        m_decisions.pop_back();
        while (m_trail.size() > d.trailMark) {
            const auto [c, t] = m_trail.back();
            m_trail.pop_back();
            unban(c, t);
        }
        m_queue.clear();
        m_broken = false;
        m_failure.clear();
        ++m_stats.backtracks;
        // That choice can't work here: forbid it, at the level before it.
        banNow(d.cell, d.tile);
        if (propagate()) return true;
    }
    return false;
}

Status Solver::finish() {
    m_order.erase(std::remove(m_order.begin(), m_order.end(), -1), m_order.end());
    for (size_t i = 0; i < m_order.size(); ++i) m_orderAt[static_cast<size_t>(m_order[i])] = static_cast<int32_t>(i);
    m_status = Status::Done;
    return m_status;
}

Status Solver::tryFailed(const char* why) {
    if (m_failure.empty()) m_failure = why;
    if (m_try + 1 < std::max(1, m_opt.maxTries)) {
        restart();
        return m_status;
    }
    m_status = Status::Failed;
    return m_status;
}

void Solver::restart() {
    ++m_try;
    m_stats.tries = m_try + 1;
    const auto setup = m_setup;
    resetState(seedFor(m_try));
    for (const auto& [c, t] : setup) banNow(c, t);
}

Status Solver::step() {
    if (m_status != Status::Running) return m_status;
    const auto t0 = Clock::now();
    if (!m_begun) {
        if (!begin()) {
            // The setup alone can't hold: no seed changes that.
            if (m_failure.empty()) m_failure = "the fixed cells and the rules can't all hold";
            m_status = Status::Failed;
            m_stats.ms += msSince(t0);
            return m_status;
        }
        m_stats.ms += msSince(t0);
        return m_status;
    }
    const int cell = pickCell();
    if (cell < 0) {
        finish();
        m_stats.ms += msSince(t0);
        return m_status;
    }
    const int tile = pickTile(cell);
    m_decisions.push_back({ m_trail.size(), cell, tile });
    ++m_stats.decisions;
    for (int t = 0; t < m_tiles && !m_broken; ++t)
        if (t != tile) banNow(cell, t);
    if (!propagate() && !backtrackOnce()) tryFailed(m_opt.backtrack ? "out of backtracks" : "a contradiction");
    m_stats.ms += msSince(t0);
    return m_status;
}

Status Solver::run() {
    while (step() == Status::Running) {
    }
    return m_status;
}

Status Solver::runFor(double ms) {
    const auto t0 = Clock::now();
    do {
        step();
    } while (m_status == Status::Running && msSince(t0) < ms);
    return m_status;
}

Outcome solve(const Problem& p) {
    Solver s(p.topology, p.rules, p.options);
    for (const auto& [c, t] : p.banned) s.ban(c, t);
    for (const auto& [c, t] : p.fixed) s.fix(c, t);
    if (!p.border.empty()) s.restrictBorder(p.border);
    for (const auto& k : p.constraints) s.addConstraint(k);
    Outcome out;
    out.status = s.run();
    out.tiles = s.result();
    out.order = s.order();
    out.stats = s.stats();
    out.failure = s.failure();
    return out;
}

} // namespace khy::wfc
