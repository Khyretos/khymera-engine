// Credit: see kke/Wfc.h.
// A Wave Function Collapse problem as data, built for the solver
// (kke/WfcRecipe.h, docs/WFC.md, task 162).
#include "kke/WfcRecipe.h"
#include "kke/Index.h"

#include <algorithm>
#include <cstdio>

namespace kke::wfc {

namespace {

// Every copy a name stands for: "corner@1" is one copy, "corner" all of them.
std::vector<int> copiesOf(const TileSet& set, const std::string& name, bool firstOnly) {
    if (name.find('@') != std::string::npos) {
        const int v = set.findVariant(name);
        return v >= 0 ? std::vector<int>{ v } : std::vector<int>{};
    }
    const int t = set.findTile(name);
    if (t < 0) return {};
    if (firstOnly) return { set.variantOf(t, 0, false) };
    return set.variantsOf(t);
}

bool copiesOfAll(const TileSet& set, const std::vector<std::string>& names, std::vector<int>& out, std::string& error) {
    for (const std::string& n : names) {
        const auto c = copiesOf(set, n, false);
        if (c.empty()) {
            error = "no tile called '" + n + "'";
            return false;
        }
        out.insert(out.end(), c.begin(), c.end());
    }
    return true;
}

bool cellOf(const Topology& g, const Recipe::Fixed& f, int& cell, std::string& error) {
    if (f.x < 0 || f.y < 0 || f.z < 0 || f.x >= g.width() || f.y >= g.height() || f.z >= g.depth()) {
        error = "cell (" + std::to_string(f.x) + ", " + std::to_string(f.y) + ", " + std::to_string(f.z) + ") is outside the grid";
        return false;
    }
    cell = g.index(f.x, f.y, f.z);
    return true;
}

// Where a copy-0 direction points on a turned and mirrored copy. The ring of
// horizontal directions starts at +x (turnDir(0, k) is the k-th), and a
// mirror keeps +x and swaps the rest round it (ring place k becomes -k).
int copyDir(const TileSet& set, const Variant& v, int dir) {
    int d = dir;
    if (v.flip)
        for (int k = 0; k < 6; ++k)
            if (set.turnDir(0, k) == dir) {
                d = set.turnDir(0, -k);
                break;
            }
    return set.turnDir(d, v.turn);
}

} // namespace

bool build(const Recipe& r, Built& out, std::string& error) {
    out = Built{};
    out.problem.options = r.options;
    if (r.overlap()) {
        const int sw = static_cast<int>(r.sample[0].size()), sh = static_cast<int>(r.sample.size());
        std::vector<uint32_t> px;
        for (const std::string& row : r.sample) {
            if (static_cast<int>(row.size()) != sw) {
                error = "the sample's rows are not all as long";
                return false;
            }
            for (char c : row) px.push_back(static_cast<unsigned char>(c));
        }
        if (sw == 0 || r.width < r.n || r.height < r.n) {
            error = "the output must be at least n x n and the sample not empty";
            return false;
        }
        out.overlap = std::make_unique<OverlapModel>(sw, sh, px, OverlapOptions{ r.n, r.periodicInput, r.symmetry });
        if (out.overlap->patternCount() == 0) {
            error = "the sample has no patterns (smaller than n?)";
            return false;
        }
        out.outW = r.width;
        out.outH = r.height;
        out.problem.topology = out.overlap->topology(r.width, r.height, r.wrap[0]);
        out.problem.rules = out.overlap->rules();
        for (const Recipe::Paint& p : r.paint) {
            int cell = 0, ox = 0, oy = 0;
            if (!out.overlap->cellFor(r.width, r.height, r.wrap[0], p.x, p.y, cell, ox, oy)) {
                error = "paint at (" + std::to_string(p.x) + ", " + std::to_string(p.y) + ") is outside the output";
                return false;
            }
            const uint32_t want = static_cast<unsigned char>(p.glyph);
            bool any = false;
            for (int k = 0; k < out.overlap->patternCount(); ++k) {
                if (out.overlap->colourAt(k, ox, oy) == want)
                    any = true;
                else
                    out.problem.banned.emplace_back(cell, k);
            }
            if (!any) {
                error = std::string("the sample has no '") + p.glyph + "'";
                return false;
            }
        }
        return true;
    }

    if (r.width <= 0 || r.height <= 0 || r.depth <= 0) {
        error = "the grid needs a size above 0";
        return false;
    }
    if (r.tiles.empty()) {
        error = "no tiles";
        return false;
    }
    switch (r.grid) {
    case Grid::Square: out.problem.topology = Topology::square(r.width, r.height, r.wrap[0], r.wrap[1]); break;
    case Grid::Hex: out.problem.topology = Topology::hex(r.width, r.height, r.wrap[0], r.wrap[1]); break;
    case Grid::Cube: out.problem.topology = Topology::cube(r.width, r.height, r.depth, r.wrap[0], r.wrap[1], r.wrap[2]); break;
    }
    const Topology& g = out.problem.topology;
    out.tiles = std::make_unique<TileSet>(r.grid);
    TileSet& set = *out.tiles;
    for (const Recipe::Tile& t : r.tiles) {
        if (t.def.name.empty() || t.def.name.find('@') != std::string::npos) {
            error = "a tile needs a name without '@'";
            return false;
        }
        if (set.findTile(t.def.name) >= 0) {
            error = "two tiles are called '" + t.def.name + "'";
            return false;
        }
        set.add(t.def);
    }
    for (const Recipe::Rule& rule : r.rules) {
        if (rule.dir < 0 || rule.dir >= g.dirCount()) {
            error = "a rule has a direction this grid doesn't have";
            return false;
        }
        const bool turned = rule.kind == Recipe::Rule::Turned;
        const auto as = copiesOf(set, rule.a, turned), bs = copiesOf(set, rule.b, turned);
        if (as.empty() || bs.empty()) {
            error = "a rule names an unknown tile ('" + (as.empty() ? rule.a : rule.b) + "')";
            return false;
        }
        for (int a : as)
            for (int b : bs) {
                if (rule.kind == Recipe::Rule::Allow) set.allow(a, rule.dir, b);
                if (rule.kind == Recipe::Rule::Ban) set.ban(a, rule.dir, b);
                if (turned) set.allowTurned(a, rule.dir, b);
            }
    }
    out.problem.rules = set.build();
    const int copies = static_cast<int>(set.variants().size());
    for (int v = 0; v < copies; ++v) {
        const Recipe::Tile& t = r.tiles[static_cast<size_t>(set.variants()[static_cast<size_t>(v)].tile)];
        out.glyphs.push_back(t.glyph.empty() ? t.def.name.substr(0, 1) : t.glyph);
    }
    for (const Recipe::Fixed& f : r.fixed) {
        int cell = 0;
        if (!cellOf(g, f, cell, error)) return false;
        const auto keep = copiesOf(set, f.tile, false);
        if (keep.empty()) {
            error = "a fixed cell names an unknown tile ('" + f.tile + "')";
            return false;
        }
        for (int v = 0; v < copies; ++v)
            if (std::find(keep.begin(), keep.end(), v) == keep.end()) out.problem.banned.emplace_back(cell, v);
    }
    if (!r.border.empty() && !copiesOfAll(set, r.border, out.problem.border, error)) return false;
    if (!r.notBorder.empty()) {
        std::vector<int> no;
        if (!copiesOfAll(set, r.notBorder, no, error)) return false;
        for (int c = 0; c < g.cellCount(); ++c)
            if (g.active(c) && g.onBorder(c))
                for (int v : no) out.problem.banned.emplace_back(c, v);
    }
    if (r.path) {
        std::vector<int> pathTiles;
        if (!copiesOfAll(set, r.path->tiles, pathTiles, error)) return false;
        std::vector<int> ends;
        for (const Recipe::Fixed& e : r.path->ends) {
            int cell = 0;
            if (!cellOf(g, e, cell, error)) return false;
            ends.push_back(cell);
        }
        std::vector<uint32_t> exits;
        if (!r.path->exits.empty()) {
            exits.assign(static_cast<size_t>(copies), ~0u);
            for (const auto& [piece, dirs] : r.path->exits) {
                const int t = set.findTile(piece);
                if (t < 0) {
                    error = "path exits name an unknown tile ('" + piece + "')";
                    return false;
                }
                for (int v : set.variantsOf(t)) {
                    uint32_t mask = 0;
                    for (int d : dirs) mask |= 1u << copyDir(set, set.variants()[static_cast<size_t>(v)], d);
                    exits[static_cast<size_t>(v)] = mask;
                }
            }
        }
        out.problem.constraints.push_back(std::make_shared<PathConstraint>(pathTiles, ends, exits));
    }
    for (const Recipe::Count& c : r.counts) {
        std::vector<int> ts;
        if (!copiesOfAll(set, c.tiles, ts, error)) return false;
        out.problem.constraints.push_back(std::make_shared<CountConstraint>(ts, c.min, c.max));
    }
    return true;
}

Outcome solve(const Built& built) { return solve(built.problem); }

namespace {
std::string quoted(const std::string& s) {
    std::string out = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}
std::string list(const std::vector<std::string>& v) {
    std::string out = "{";
    for (size_t i = 0; i < v.size(); ++i) out += (i ? ", " : " ") + quoted(v[i]);
    return out + (v.empty() ? "}" : " }");
}
std::string fixedCell(const Recipe::Fixed& f, bool withTile) {
    std::string out = "{ x = " + std::to_string(f.x + 1) + ", y = " + std::to_string(f.y + 1);
    if (f.z != 0) out += ", z = " + std::to_string(f.z + 1);
    if (withTile) out += ", tile = " + quoted(f.tile);
    return out + " }";
}
std::string number(double v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.6g", v);
    return buf;
}
} // namespace

std::string toLua(const Recipe& r) {
    const char* grids[] = { "square", "hex", "cube" };
    const Grid g = r.grid;
    std::string s = "wfc.solve{\n";
    if (!r.name.empty()) s += "  name = " + quoted(r.name) + ",\n";
    s += "  size = { " + std::to_string(r.width) + ", " + std::to_string(r.height) + (r.grid == Grid::Cube ? ", " + std::to_string(r.depth) : std::string()) + " },\n";
    s += "  seed = " + std::to_string(r.options.seed) + ",\n";
    if (r.wrap[0] || r.wrap[1] || r.wrap[2])
        s += std::string("  wrap = { x = ") + (r.wrap[0] ? "true" : "false") + ", y = " + (r.wrap[1] ? "true" : "false") + ", z = " + (r.wrap[2] ? "true" : "false") + " },\n";
    if (!r.options.backtrack) s += "  backtrack = false,\n";
    if (r.options.maxTries != Options{}.maxTries) s += "  tries = " + std::to_string(r.options.maxTries) + ",\n";
    if (r.options.maxBacktracks != Options{}.maxBacktracks) s += "  maxBacktracks = " + std::to_string(r.options.maxBacktracks) + ",\n";
    if (r.options.pick == Pick::Fewest) s += "  pick = \"fewest\",\n";
    if (r.options.pick == Pick::Scanline) s += "  pick = \"scanline\",\n";
    if (r.overlap()) {
        s += "  sample = {\n";
        for (const std::string& row : r.sample) s += "    " + quoted(row) + ",\n";
        s += "  },\n  n = " + std::to_string(r.n) + ", symmetry = " + std::to_string(r.symmetry) + (r.periodicInput ? "" : ", periodic = false") + ",\n";
        if (!r.paint.empty()) {
            int w = 0, h = 0;
            for (const auto& p : r.paint) {
                w = std::max(w, p.x + 1);
                h = std::max(h, p.y + 1);
            }
            std::vector<std::string> rows(static_cast<size_t>(h), std::string(static_cast<size_t>(w), '?'));
            for (const auto& p : r.paint) rows[static_cast<size_t>(p.y)][static_cast<size_t>(p.x)] = p.glyph;
            s += "  map = " + list(rows) + ",\n";
        }
        return s + "}\n";
    }
    if (g != Grid::Square) s += std::string("  grid = \"") + grids[static_cast<int>(g)] + "\",\n";
    s += "  tiles = {\n";
    for (const auto& t : r.tiles) {
        s += "    { name = " + quoted(t.def.name);
        if (!t.glyph.empty()) s += ", glyph = " + quoted(t.glyph);
        if (t.def.weight != 1.0) s += ", weight = " + number(t.def.weight);
        if (t.def.symmetry != Symmetry::X) s += std::string(", symmetry = \"") + symmetryName(t.def.symmetry) + "\"";
        if (t.def.sides.size() == 1) s += ", sides = " + quoted(t.def.sides[0]);
        else if (!t.def.sides.empty()) s += ", sides = " + list(t.def.sides);
        s += " },\n";
    }
    s += "  },\n";
    const char* kinds[] = { "allow", "ban", "turned" };
    for (int k = 0; k < 3; ++k) {
        std::string rows;
        for (const auto& rule : r.rules)
            if (static_cast<int>(rule.kind) == k) rows += "    { " + quoted(rule.a) + ", \"" + Topology::dirName(g, rule.dir) + "\", " + quoted(rule.b) + " },\n";
        if (!rows.empty()) s += std::string("  ") + kinds[k] + " = {\n" + rows + "  },\n";
    }
    if (!r.fixed.empty()) {
        s += "  fixed = {\n";
        for (const auto& f : r.fixed) s += "    " + fixedCell(f, true) + ",\n";
        s += "  },\n";
    }
    if (!r.border.empty()) s += "  border = " + list(r.border) + ",\n";
    if (!r.notBorder.empty()) s += "  notBorder = " + list(r.notBorder) + ",\n";
    if (r.path) {
        s += "  path = { tiles = " + list(r.path->tiles);
        if (!r.path->ends.empty()) {
            s += ", ends = {";
            for (size_t i = 0; i < r.path->ends.size(); ++i) s += (i ? ", " : " ") + fixedCell(r.path->ends[i], false);
            s += " }";
        }
        if (!r.path->exits.empty()) {
            s += ", exits = {";
            for (size_t i = 0; i < r.path->exits.size(); ++i) {
                std::vector<std::string> dirs;
                for (int d : r.path->exits[i].second) dirs.emplace_back(Topology::dirName(g, d));
                s += (i ? ", " : " ") + r.path->exits[i].first + " = " + list(dirs);
            }
            s += " }";
        }
        s += " },\n";
    }
    if (!r.counts.empty()) {
        s += "  counts = {\n";
        for (const auto& c : r.counts) {
            s += "    { tiles = " + list(c.tiles);
            if (c.min >= 0) s += ", min = " + std::to_string(c.min);
            if (c.max >= 0) s += ", max = " + std::to_string(c.max);
            s += " },\n";
        }
        s += "  },\n";
    }
    return s + "}\n";
}

std::vector<std::string> charMap(const Built& built, const std::vector<int>& tiles) {
    std::vector<std::string> rows;
    if (built.overlap) {
        const auto px = built.overlap->decode(tiles, built.outW, built.outH, built.problem.topology.wraps(0), static_cast<uint32_t>('?'));
        for (int y = 0; y < built.outH; ++y) {
            std::string row;
            for (int x = 0; x < built.outW; ++x) row += static_cast<char>(px[kke::toIndex(x + y * built.outW)] & 0xffu);
            rows.push_back(std::move(row));
        }
        return rows;
    }
    const Topology& g = built.problem.topology;
    for (int y = 0; y < g.height(); ++y) {
        std::string row;
        for (int x = 0; x < g.width(); ++x) {
            const size_t c = static_cast<size_t>(g.index(x, y, 0));
            const int t = c < tiles.size() ? tiles[c] : -1;
            if (!g.active(static_cast<int>(c)))
                row += ' ';
            else if (t < 0 || static_cast<size_t>(t) >= built.glyphs.size() || built.glyphs[static_cast<size_t>(t)].empty())
                row += '?';
            else
                row += built.glyphs[static_cast<size_t>(t)][0];
        }
        rows.push_back(std::move(row));
    }
    return rows;
}

} // namespace kke::wfc
