// Tile sets, the overlapping model and the grid-wide constraints for Wave
// Function Collapse (kke/WfcModels.h, docs/WFC.md, task 162).
#include "kke/WfcModels.h"

#include <algorithm>
#include <map>

namespace kke::wfc {

// ------------------------------------------------------------------ symmetry

Symmetry symmetryFromName(const std::string& name, bool* ok) {
    if (ok) *ok = true;
    if (name == "X" || name == "x" || name == "none" || name == "same") return Symmetry::X;
    if (name == "I" || name == "\\" || name == "half" || name == "Half") return Symmetry::Half;
    if (name == "L" || name == "T" || name == "rotate" || name == "Rotate") return Symmetry::Rotate;
    if (name == "F" || name == "all" || name == "rotateflip" || name == "RotateFlip") return Symmetry::RotateFlip;
    if (ok) *ok = false;
    return Symmetry::X;
}

const char* symmetryName(Symmetry s) {
    switch (s) {
    case Symmetry::X: return "X";
    case Symmetry::Half: return "half";
    case Symmetry::Rotate: return "rotate";
    case Symmetry::RotateFlip: return "rotateflip";
    }
    return "X";
}

// ------------------------------------------------------------------ TileSet

namespace {
// The horizontal directions in order going round (solver direction ids).
constexpr int kSquareRing[4] = { 0, 2, 1, 3 };       // +x +y -x -y
constexpr int kHexRing[6] = { 0, 4, 3, 1, 5, 2 };    // +q, (+q,-r), -r, -q, (-q,+r), +r
constexpr int kCubeRing[4] = { 0, 4, 1, 5 };         // +x +z -x -z
int period(Symmetry s, int ring) {
    switch (s) {
    case Symmetry::X: return 1;
    case Symmetry::Half: return ring / 2;
    default: return ring;
    }
}
} // namespace

TileSet::TileSet(Grid grid) : m_grid(grid) {}

int TileSet::ringIndex(int dir) const {
    const int* ring = m_grid == Grid::Hex ? kHexRing : (m_grid == Grid::Cube ? kCubeRing : kSquareRing);
    for (int i = 0; i < ringSize(); ++i)
        if (ring[i] == dir) return i;
    return -1;
}

int TileSet::turnDir(int dir, int turn) const {
    const int r = ringIndex(dir);
    if (r < 0) return dir;
    const int n = ringSize();
    const int* ring = m_grid == Grid::Hex ? kHexRing : (m_grid == Grid::Cube ? kCubeRing : kSquareRing);
    return ring[((r + turn) % n + n) % n];
}

int TileSet::add(TileDef def) {
    const int index = static_cast<int>(m_defs.size());
    const int n = ringSize();
    const int turns = period(def.symmetry, n);
    const bool flips = def.symmetry == Symmetry::RotateFlip;
    for (int f = 0; f < (flips ? 2 : 1); ++f)
        for (int t = 0; t < turns; ++t) m_variants.push_back({ index, t, f == 1 });
    m_defs.push_back(std::move(def));
    return index;
}

int TileSet::findTile(const std::string& name) const {
    for (size_t i = 0; i < m_defs.size(); ++i)
        if (m_defs[i].name == name) return static_cast<int>(i);
    return -1;
}

int TileSet::variantOf(int tile, int turn, bool flip) const {
    if (tile < 0 || tile >= tileCount()) return -1;
    const Symmetry s = m_defs[static_cast<size_t>(tile)].symmetry;
    const int p = period(s, ringSize());
    turn = ((turn % p) + p) % p;
    if (s != Symmetry::RotateFlip) flip = false;
    for (size_t v = 0; v < m_variants.size(); ++v) {
        const Variant& x = m_variants[v];
        if (x.tile == tile && x.turn == turn && x.flip == flip) return static_cast<int>(v);
    }
    return -1;
}

std::vector<int> TileSet::variantsOf(int tile) const {
    std::vector<int> out;
    for (size_t v = 0; v < m_variants.size(); ++v)
        if (m_variants[v].tile == tile) out.push_back(static_cast<int>(v));
    return out;
}

std::string TileSet::variantName(int variant) const {
    if (variant < 0 || variant >= static_cast<int>(m_variants.size())) return std::string();
    const Variant& v = m_variants[static_cast<size_t>(variant)];
    std::string name = m_defs[static_cast<size_t>(v.tile)].name;
    if (v.turn == 0 && !v.flip) return name;
    name += '@';
    name += std::to_string(v.turn);
    if (v.flip) name += 'f';
    return name;
}

int TileSet::findVariant(const std::string& name) const {
    const size_t at = name.find('@');
    const int tile = findTile(name.substr(0, at));
    if (tile < 0) return -1;
    if (at == std::string::npos) return variantOf(tile, 0, false);
    int turn = 0;
    bool flip = false;
    for (size_t i = at + 1; i < name.size(); ++i) {
        const char c = name[i];
        if (c >= '0' && c <= '9')
            turn = turn * 10 + (c - '0');
        else if (c == 'f')
            flip = true;
        else
            return -1;
    }
    return variantOf(tile, turn, flip);
}

std::string TileSet::sideOf(int variant, int dir) const {
    const Variant& v = m_variants[static_cast<size_t>(variant)];
    const std::vector<std::string>& sides = m_defs[static_cast<size_t>(v.tile)].sides;
    if (sides.empty()) return std::string();
    if (sides.size() == 1) return sides[0];
    const int n = ringSize();
    const int r = ringIndex(dir);
    if (r < 0) { // cube top (+y) / bottom (-y)
        const size_t idx = static_cast<size_t>(n) + (dir == 2 ? 0u : 1u);
        return idx < sides.size() ? sides[idx] : std::string();
    }
    int src = ((r - v.turn) % n + n) % n; // where the side was before the turn
    if (v.flip) src = (n - src) % n;      // and before the mirror
    std::string label = static_cast<size_t>(src) < sides.size() ? sides[static_cast<size_t>(src)] : std::string();
    if (v.flip) std::reverse(label.begin(), label.end());
    return label;
}

void TileSet::allow(int a, int dir, int b) { m_extra.push_back({ a, dir, b, true }); }
void TileSet::ban(int a, int dir, int b) { m_extra.push_back({ a, dir, b, false }); }

void TileSet::allowTurned(int a, int dir, int b) {
    if (a < 0 || b < 0 || a >= static_cast<int>(m_variants.size()) || b >= static_cast<int>(m_variants.size())) return;
    const Variant va = m_variants[static_cast<size_t>(a)], vb = m_variants[static_cast<size_t>(b)];
    for (int k = 0; k < ringSize(); ++k) {
        const int a2 = variantOf(va.tile, va.turn + k, va.flip), b2 = variantOf(vb.tile, vb.turn + k, vb.flip);
        if (a2 >= 0 && b2 >= 0) allow(a2, turnDir(dir, k), b2);
    }
}

Rules TileSet::build() const {
    const int count = static_cast<int>(m_variants.size());
    const int dirs = dirCount();
    Rules rules(count, dirs);
    for (int v = 0; v < count; ++v) {
        const Variant& x = m_variants[static_cast<size_t>(v)];
        const TileDef& def = m_defs[static_cast<size_t>(x.tile)];
        const int copies = static_cast<int>(variantsOf(x.tile).size());
        rules.setWeight(v, def.weight / static_cast<double>(std::max(1, copies)));
        rules.setName(v, variantName(v));
    }
    // Sides: precompute every copy's labels once.
    std::vector<std::string> side(static_cast<size_t>(count) * static_cast<size_t>(dirs));
    for (int v = 0; v < count; ++v)
        for (int d = 0; d < dirs; ++d) side[static_cast<size_t>(v * dirs + d)] = sideOf(v, d);
    for (int a = 0; a < count; ++a) {
        if (m_defs[static_cast<size_t>(m_variants[static_cast<size_t>(a)].tile)].sides.empty()) continue;
        for (int d = 0; d < dirs; d += 2) { // each pair once; allow() adds the other way
            const std::string& sa = side[static_cast<size_t>(a * dirs + d)];
            for (int b = 0; b < count; ++b) {
                if (m_defs[static_cast<size_t>(m_variants[static_cast<size_t>(b)].tile)].sides.empty()) continue;
                const std::string& sb = side[static_cast<size_t>(b * dirs + Topology::opposite(d))];
                const bool vertical = ringIndex(d) < 0;
                const bool fits = vertical ? sa == sb : (sa.size() == sb.size() && std::equal(sa.begin(), sa.end(), sb.rbegin()));
                if (fits) rules.allow(a, d, b);
            }
        }
    }
    for (const Extra& e : m_extra) {
        if (e.allow)
            rules.allow(e.a, e.dir, e.b);
        else
            rules.disallow(e.a, e.dir, e.b);
    }
    return rules;
}

// ------------------------------------------------------------------ OverlapModel

OverlapModel::OverlapModel(int width, int height, const std::vector<uint32_t>& sample, OverlapOptions options)
    : m_n(std::clamp(options.n, 1, 8)) {
    const int w = std::max(width, 0), h = std::max(height, 0);
    const int n = m_n;
    if (w == 0 || h == 0 || sample.size() < static_cast<size_t>(w) * static_cast<size_t>(h)) {
        m_rules = Rules(0, 4);
        return;
    }
    // Colours to small indices, in first-seen order (so ids are repeatable).
    std::vector<uint16_t> idx(static_cast<size_t>(w) * static_cast<size_t>(h));
    std::map<uint32_t, uint16_t> palette;
    for (size_t i = 0; i < idx.size(); ++i) {
        auto [it, added] = palette.emplace(sample[i], static_cast<uint16_t>(m_colours.size()));
        if (added) m_colours.push_back(sample[i]);
        idx[i] = it->second;
    }
    const size_t nn = static_cast<size_t>(n) * static_cast<size_t>(n);
    auto rotate = [n, nn](const std::vector<uint16_t>& p) {
        std::vector<uint16_t> r(nn);
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) r[static_cast<size_t>(x + y * n)] = p[static_cast<size_t>(n - 1 - y + x * n)];
        return r;
    };
    auto reflect = [n, nn](const std::vector<uint16_t>& p) {
        std::vector<uint16_t> r(nn);
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) r[static_cast<size_t>(x + y * n)] = p[static_cast<size_t>(n - 1 - x + y * n)];
        return r;
    };
    std::map<std::vector<uint16_t>, int> seen;
    const int ymax = options.periodicInput ? h : h - n + 1, xmax = options.periodicInput ? w : w - n + 1;
    const int syms = std::clamp(options.symmetry, 1, 8);
    for (int y = 0; y < ymax; ++y)
        for (int x = 0; x < xmax; ++x) {
            std::vector<uint16_t> ps[8];
            ps[0].resize(nn);
            for (int dy = 0; dy < n; ++dy)
                for (int dx = 0; dx < n; ++dx)
                    ps[0][static_cast<size_t>(dx + dy * n)] = idx[static_cast<size_t>((x + dx) % w + ((y + dy) % h) * w)];
            ps[1] = reflect(ps[0]);
            ps[2] = rotate(ps[0]);
            ps[3] = reflect(ps[2]);
            ps[4] = rotate(ps[2]);
            ps[5] = reflect(ps[4]);
            ps[6] = rotate(ps[4]);
            ps[7] = reflect(ps[6]);
            for (int k = 0; k < syms; ++k) {
                auto [it, added] = seen.emplace(ps[k], static_cast<int>(m_patterns.size()));
                if (added) {
                    m_patterns.push_back(ps[k]);
                    m_counts.push_back(1);
                } else {
                    ++m_counts[static_cast<size_t>(it->second)];
                }
            }
        }
    const int count = patternCount();
    m_rules = Rules(count, 4);
    for (int p = 0; p < count; ++p) m_rules.setWeight(p, static_cast<double>(m_counts[static_cast<size_t>(p)]));
    auto agrees = [n](const std::vector<uint16_t>& a, const std::vector<uint16_t>& b, int dx, int dy) {
        for (int y = std::max(0, dy); y < std::min(n, n + dy); ++y)
            for (int x = std::max(0, dx); x < std::min(n, n + dx); ++x)
                if (a[static_cast<size_t>(x + n * y)] != b[static_cast<size_t>(x - dx + n * (y - dy))]) return false;
        return true;
    };
    for (int d = 0; d < 4; d += 2) {
        int dx = 0, dy = 0, dz = 0;
        Topology::offset(Grid::Square, d, dx, dy, dz);
        for (int a = 0; a < count; ++a)
            for (int b = 0; b < count; ++b)
                if (agrees(m_patterns[static_cast<size_t>(a)], m_patterns[static_cast<size_t>(b)], dx, dy)) m_rules.allow(a, d, b);
    }
}

Topology OverlapModel::topology(int outW, int outH, bool wrap) const {
    if (wrap) return Topology::square(outW, outH, true, true);
    return Topology::square(std::max(1, outW - m_n + 1), std::max(1, outH - m_n + 1));
}

bool OverlapModel::cellFor(int outW, int outH, bool wrap, int x, int y, int& cell, int& ox, int& oy) const {
    if (x < 0 || y < 0 || x >= outW || y >= outH) return false;
    if (wrap) {
        cell = x + y * outW;
        ox = oy = 0;
        return true;
    }
    const int gw = std::max(1, outW - m_n + 1), gh = std::max(1, outH - m_n + 1);
    const int cx = std::min(x, gw - 1), cy = std::min(y, gh - 1);
    ox = x - cx;
    oy = y - cy;
    if (ox >= m_n || oy >= m_n) return false;
    cell = cx + cy * gw;
    return true;
}

uint32_t OverlapModel::colourAt(int pattern, int x, int y) const {
    return m_colours[m_patterns[static_cast<size_t>(pattern)][static_cast<size_t>(x + y * m_n)]];
}

std::vector<uint32_t> OverlapModel::decode(const Solver& solver, int outW, int outH, bool wrap, uint32_t undecided) const {
    return decode(solver.result(), outW, outH, wrap, undecided);
}

std::vector<uint32_t> OverlapModel::decode(const std::vector<int>& tiles, int outW, int outH, bool wrap, uint32_t undecided) const {
    std::vector<uint32_t> out(static_cast<size_t>(std::max(0, outW)) * static_cast<size_t>(std::max(0, outH)), undecided);
    for (int y = 0; y < outH; ++y)
        for (int x = 0; x < outW; ++x) {
            int cell = 0, ox = 0, oy = 0;
            if (!cellFor(outW, outH, wrap, x, y, cell, ox, oy) || static_cast<size_t>(cell) >= tiles.size()) continue;
            const int p = tiles[static_cast<size_t>(cell)];
            if (p >= 0 && p < patternCount()) out[static_cast<size_t>(x + y * outW)] = colourAt(p, ox, oy);
        }
    return out;
}

bool OverlapModel::fixColour(Solver& solver, int outW, int outH, bool wrap, int x, int y, uint32_t colour) const {
    int cell = 0, ox = 0, oy = 0;
    if (!cellFor(outW, outH, wrap, x, y, cell, ox, oy)) return false;
    bool any = false;
    for (int p = 0; p < patternCount(); ++p)
        if (colourAt(p, ox, oy) == colour) any = true;
    if (!any) return false;
    bool ok = true;
    for (int p = 0; p < patternCount(); ++p)
        if (colourAt(p, ox, oy) != colour) ok = solver.ban(cell, p) && ok;
    return ok;
}

// ------------------------------------------------------------------ CountConstraint

CountConstraint::CountConstraint(std::vector<int> tiles, int min, int max) : m_tiles(std::move(tiles)), m_min(min), m_max(max) {}

bool CountConstraint::apply(Solver& s) {
    const int tiles = s.rules().tileCount();
    if (m_in.size() != static_cast<size_t>(tiles)) {
        m_in.assign(static_cast<size_t>(tiles), 0);
        for (int t : m_tiles)
            if (t >= 0 && t < tiles) m_in[static_cast<size_t>(t)] = 1;
    }
    const int cells = s.topology().cellCount();
    int must = 0, could = 0;
    std::vector<int> maybe; // could hold one, could hold another
    for (int c = 0; c < cells; ++c) {
        const int left = s.possibleCount(c);
        if (left == 0) continue;
        int in = 0;
        for (int t : m_tiles)
            if (s.possible(c, t)) ++in;
        if (in == 0) continue;
        ++could;
        if (in == left)
            ++must;
        else
            maybe.push_back(c);
    }
    if (m_max >= 0 && must > m_max) return false;
    if (m_min >= 0 && could < m_min) return false;
    if (m_max >= 0 && must == m_max)
        for (int c : maybe)
            for (int t : m_tiles)
                if (!s.ban(c, t)) return false;
    if (m_min >= 0 && could == m_min)
        for (int c : maybe)
            for (int t = 0; t < tiles; ++t)
                if (!m_in[static_cast<size_t>(t)] && !s.ban(c, t)) return false;
    return true;
}

// ------------------------------------------------------------------ PathConstraint

PathConstraint::PathConstraint(std::vector<int> tiles, std::vector<int> ends, std::vector<uint32_t> exits)
    : m_tiles(std::move(tiles)), m_ends(std::move(ends)), m_exits(std::move(exits)) {}

bool PathConstraint::connects(const Solver& s, int cell, int dir) const {
    const int j = s.topology().neighbor(cell, dir);
    if (j < 0 || !m_could[static_cast<size_t>(j)]) return false;
    if (m_exits.empty()) return true;
    const int od = Topology::opposite(dir);
    bool out = false, in = false;
    for (int t : m_tiles) {
        const uint32_t e = static_cast<size_t>(t) < m_exits.size() ? m_exits[static_cast<size_t>(t)] : ~0u;
        if (!out && s.possible(cell, t) && ((e >> dir) & 1u)) out = true;
        if (!in && s.possible(j, t) && ((e >> od) & 1u)) in = true;
        if (out && in) return true;
    }
    return false;
}

bool PathConstraint::apply(Solver& s) {
    const int tiles = s.rules().tileCount();
    if (m_in.size() != static_cast<size_t>(tiles)) {
        m_in.assign(static_cast<size_t>(tiles), 0);
        for (int t : m_tiles)
            if (t >= 0 && t < tiles) m_in[static_cast<size_t>(t)] = 1;
    }
    const int cells = s.topology().cellCount(), dirs = s.topology().dirCount();
    const size_t n = static_cast<size_t>(cells);
    m_could.assign(n, 0);
    m_must.assign(n, 0);
    for (int c = 0; c < cells; ++c) {
        const int left = s.possibleCount(c);
        if (left == 0) continue;
        int in = 0;
        for (int t : m_tiles)
            if (s.possible(c, t)) ++in;
        m_could[static_cast<size_t>(c)] = in > 0;
        m_must[static_cast<size_t>(c)] = in == left;
    }
    for (int e : m_ends) {
        if (e < 0 || e >= cells) continue;
        if (!m_could[static_cast<size_t>(e)]) return false;
        if (!m_must[static_cast<size_t>(e)]) {
            for (int t = 0; t < tiles; ++t)
                if (!m_in[static_cast<size_t>(t)] && !s.ban(e, t)) return false;
            m_must[static_cast<size_t>(e)] = 1;
        }
    }
    int root = -1;
    for (int c = 0; c < cells && root < 0; ++c)
        if (m_must[static_cast<size_t>(c)]) root = c;
    if (root < 0) return true;

    // Tarjan's articulation points, without recursion, over the cells that could be path.
    m_disc.assign(n, -1);
    m_low.assign(n, 0);
    m_parent.assign(n, -1);
    m_next.assign(n, 0);
    m_hasMust.assign(n, 0);
    m_stack.clear();
    std::vector<int> force;
    int time = 0;
    m_disc[static_cast<size_t>(root)] = m_low[static_cast<size_t>(root)] = time++;
    m_hasMust[static_cast<size_t>(root)] = 1;
    m_stack.push_back(root);
    while (!m_stack.empty()) {
        const int v = m_stack.back();
        const size_t vv = static_cast<size_t>(v);
        if (m_next[vv] < dirs) {
            const int d = m_next[vv]++;
            if (!connects(s, v, d)) continue;
            const int u = s.topology().neighbor(v, d);
            const size_t uu = static_cast<size_t>(u);
            if (m_disc[uu] < 0) {
                m_parent[uu] = v;
                m_disc[uu] = m_low[uu] = time++;
                m_hasMust[uu] = m_must[uu];
                m_stack.push_back(u);
            } else if (u != m_parent[vv]) {
                m_low[vv] = std::min(m_low[vv], m_disc[uu]);
            }
            continue;
        }
        m_stack.pop_back();
        const int p = m_parent[vv];
        if (p < 0) continue;
        const size_t pp = static_cast<size_t>(p);
        m_low[pp] = std::min(m_low[pp], m_low[vv]);
        if (m_hasMust[vv]) {
            if (p != root && m_low[vv] >= m_disc[pp] && !m_must[pp]) force.push_back(p);
            m_hasMust[pp] = 1;
        }
    }
    for (int c = 0; c < cells; ++c)
        if (m_must[static_cast<size_t>(c)] && m_disc[static_cast<size_t>(c)] < 0) return false; // cut off
    for (int c : force)
        for (int t = 0; t < tiles; ++t)
            if (!m_in[static_cast<size_t>(t)] && !s.ban(c, t)) return false;
    return true;
}

} // namespace kke::wfc
