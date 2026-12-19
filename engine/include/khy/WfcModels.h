#pragma once

// The two ways to make Wave Function Collapse rules (khy/Wfc.h, docs/WFC.md),
// and the constraints beyond neighbour pairs.
//
//  TileSet       the simple tiled model: pieces with named sides, a weight
//                and a symmetry; turned and mirrored copies are made for
//                you, and two sides fit when they match. For building from
//                kit pieces (Synty walls, floors, corridors, roofs).
//  OverlapModel  the overlapping model: learns every N x N patch of a small
//                sample picture or character map and makes outputs that
//                look like it (Gumin 2016). For layouts and textures from an
//                example drawn by hand.
//  CountConstraint, PathConstraint  "at most 2 chests", "every floor cell
//                connected, from the entrance to the exit" (DeBroglie).
//
// All learned from mxgmn/WaveFunctionCollapse and BorisTheBrave/DeBroglie
// (both MIT) and written anew; the side-matching idea (a side fits the
// other's side read backwards) is the usual one for kit pieces.

#include "khy/Wfc.h"

#include <cstdint>
#include <string>
#include <vector>

namespace khy::wfc {

// Which turned and mirrored copies of a piece are different pieces.
// Gumin's letters: X = X, I and \ = Half, L and T = Rotate, F = RotateFlip.
enum class Symmetry : uint8_t {
    X,          // looks the same every way round: one copy
    Half,       // the same turned half way round (a straight corridor): 2 copies (3 on hex)
    Rotate,     // every turn differs (a corner, a T): 4 copies (6 on hex)
    RotateFlip, // every turn and its mirror image differ: 8 copies (12 on hex)
};
Symmetry symmetryFromName(const std::string& name, bool* ok = nullptr); // "X", "I", "L", "T", "F", "\\", "half", ...
const char* symmetryName(Symmetry s); // "X", "half", "rotate" or "rotateflip"

// A tile: its name, weight and symmetry.
struct TileDef {
    std::string name;
    double weight = 1.0; // shared by the copies: a Rotate piece with weight 4 gives four copies of 1
    Symmetry symmetry = Symmetry::X;
    // The labels of its sides, going round: square +x, +y, -x, -y; hex the
    // six neighbours round from +q; cube +x, +z, -x, -z, then top (+y) and
    // bottom (-y). One label = every side (and top and bottom) the same.
    // Empty = no side rules: say what fits with TileSet::allow.
    // Two sides fit when one reads like the other backwards ("ab" fits
    // "ba"; one letter fits itself); a top fits the bottom above it when
    // they are the same.
    std::vector<std::string> sides;
};

// One placed copy of a piece: which piece, turned `turn` steps (90 degrees
// on square and cube, 60 on hex; counter-clockwise from +x towards +y/+z),
// mirrored first when `flip`.
struct Variant {
    int tile = 0;
    int turn = 0;
    bool flip = false;
};

// A set of tiles and how their sides fit.
class TileSet {
public:
    explicit TileSet(Grid grid); // empty, for square, hex or cube cells
    // The grid type.
    Grid grid() const { return m_grid; }
    // How many directions the grid has.
    int dirCount() const { return m_grid == Grid::Square ? 4 : 6; }

    // Adds a piece and its copies; returns the piece's index.
    int add(TileDef def);
    int tileCount() const { return static_cast<int>(m_defs.size()); }                    // pieces added (not copies)
    const TileDef& tile(int index) const { return m_defs[static_cast<size_t>(index)]; } // a piece by its index
    int findTile(const std::string& name) const; // -1 if unknown

    // The copies: the solver's tiles are these.
    const std::vector<Variant>& variants() const { return m_variants; }
    int variantOf(int tile, int turn = 0, bool flip = false) const; // -1 when the symmetry has no such copy
    // "name", "name@1", "name@2f" (turn, f = mirrored), and back (-1 if unknown).
    std::string variantName(int variant) const;
    int findVariant(const std::string& name) const; // variantName's index (-1 if unknown)
    // Every copy of a piece.
    std::vector<int> variantsOf(int tile) const;

    // Rules beyond the sides, by copy: b may sit in `dir` from a.
    void allow(int variantA, int dir, int variantB);
    void ban(int variantA, int dir, int variantB); // b may NOT sit in `dir` from a, whatever the sides say
    // The same relation for every turn of both (Gumin's neighbour lists):
    // allowTurned(a, +x, b) also allows a@1 next to b@1 in +y, and so on.
    void allowTurned(int variantA, int dir, int variantB);

    // The neighbour rules for the solver: one solver tile per copy, named
    // variantName(). Weights: the piece's weight shared by its copies.
    Rules build() const;
    // A side label after a copy's turn and mirror, in solver direction `dir`.
    std::string sideOf(int variant, int dir) const;
    // A direction turned `turn` steps round (top and bottom stay).
    int turnDir(int dir, int turn) const;

private:
    int ringSize() const { return m_grid == Grid::Hex ? 6 : 4; } // the directions round a cell (no top and bottom)
    int ringIndex(int dir) const; // -1 for top/bottom
    Grid m_grid;
    std::vector<TileDef> m_defs;
    std::vector<Variant> m_variants;
    // An allow() or ban() rule.
    struct Extra {
        int a, dir, b;
        bool allow;
    };
    std::vector<Extra> m_extra;
};

// The overlapping model on a square grid. The sample is a picture of
// "colours" (any 32-bit values: pixels, or the characters of a map).
struct OverlapOptions {
    int n = 3;                // pattern size (2 or 3 usually; 4 for big samples)
    bool periodicInput = true; // the sample wraps round (its patterns cross the edges)
    int symmetry = 8;         // 1 = only as drawn, 2 = and mirrored, ... 8 = every turn and mirror
};

// A model that learns rules from a sample picture, using overlapping patterns.
class OverlapModel {
public:
    OverlapModel(int width, int height, const std::vector<uint32_t>& sample, OverlapOptions options = {});

    // How many patterns it found.
    int patternCount() const { return static_cast<int>(m_counts.size()); }
    // The rules it learned.
    const Rules& rules() const { return m_rules; }
    // The colours of the sample.
    const std::vector<uint32_t>& colours() const { return m_colours; }
    // The pattern size.
    int n() const { return m_n; }
    // The solver's grid for an output of out x outH colours: one cell per
    // colour when it wraps, else (out - n + 1) per axis (the last cells' patterns
    // fill the edge).
    Topology topology(int outW, int outH, bool wrap = false) const;
    // The output colours (undecided cells give `undecided`).
    std::vector<uint32_t> decode(const Solver& solver, int outW, int outH, bool wrap = false, uint32_t undecided = 0) const;
    // The same from a tile per cell (Solver::result(), Outcome::tiles).
    std::vector<uint32_t> decode(const std::vector<int>& tiles, int outW, int outH, bool wrap = false, uint32_t undecided = 0) const;
    // The solver cell that output colour (x, y) comes from, and where in its pattern.
    bool cellFor(int outW, int outH, bool wrap, int x, int y, int& cell, int& ox, int& oy) const;
    // Makes output colour (x, y) be `colour` (a door at the edge, the
    // ground row). False if the sample has no pattern that allows it.
    bool fixColour(Solver& solver, int outW, int outH, bool wrap, int x, int y, uint32_t colour) const;
    // Pattern p's colour at (x, y) in it.
    uint32_t colourAt(int pattern, int x, int y) const;

private:
    int m_n = 3;
    std::vector<uint32_t> m_colours;
    std::vector<std::vector<uint16_t>> m_patterns; // colour indices, n * n, row by row
    std::vector<int> m_counts;
    Rules m_rules;
};

// At least `min` and at most `max` cells hold one of `tiles` (-1 = no bound).
class CountConstraint final : public Constraint {
public:
    CountConstraint(std::vector<int> tiles, int min, int max);
    const char* name() const override { return "count"; } // for logs
    bool apply(Solver& solver) override; // bans the tiles where the count is full; forces them where it can only just be reached

private:
    std::vector<uint8_t> m_in;
    std::vector<int> m_tiles;
    int m_min, m_max;
};

// Every cell holding one of `tiles` (a floor, a corridor, a road) is
// connected to the others through such cells, and `ends` (entrance,
// exit, the stairs) are on it. `exits` (optional, per solver tile) says
// which directions a tile connects through (bit d = direction d); without
// it a path tile connects every way. Cells that the path must cross (the
// only way between two parts) are forced onto it early, so the solver
// rarely has to backtrack for it (DeBroglie's articulation points).
class PathConstraint final : public Constraint {
public:
    PathConstraint(std::vector<int> tiles, std::vector<int> ends = {}, std::vector<uint32_t> exits = {});
    const char* name() const override { return "path"; } // for logs
    bool apply(Solver& solver) override; // false when the path tiles can no longer join up

private:
    [[nodiscard]] bool connects(const Solver& s, int cell, int dir) const; // a path could run from `cell` to its neighbour in `dir`
    std::vector<int> m_tiles;
    std::vector<uint8_t> m_in;
    std::vector<int> m_ends;
    std::vector<uint32_t> m_exits;
    // scratch, kept to avoid allocating every call
    std::vector<uint8_t> m_could, m_must;
    std::vector<int32_t> m_disc, m_low, m_parent, m_stack, m_next;
    std::vector<uint8_t> m_hasMust;
};

} // namespace khy::wfc
