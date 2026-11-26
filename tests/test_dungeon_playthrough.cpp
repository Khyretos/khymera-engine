// Task 173 follow-up: a themed dungeon can be finished. A walker (a disc of 0.4 m) starts at the spawn and has to
// reach the boss, walking round every collider the layout makes (walls, gates, pieces that collide), picking up the
// keys and bombs it passes and opening the gates they open. It knows nothing of the rule book's own trace.
#include "kke/DungeonTheme.h"
#include "kke/Gen.h"
#include "kke/Kit.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <deque>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace kke;

namespace {

void useShipped() {
    static const bool once = [] {
        gen::theme::setFolders({ std::filesystem::path(KKE_SOURCE_DIR) / "assets" / "themes" });
        kit::setFolders({ std::filesystem::path(KKE_SOURCE_DIR) / "assets" / "kits" });
        return true;
    }();
    (void)once;
}

struct Box {
    float cx, cz, hx, hz;
    std::string gate; // "" always shut; else the gate that opens it
};

struct Walker {
    const gen::Layout& l;
    float step = 0.5f, radius = 0.4f;
    int nx = 0, nz = 0;
    float x0 = 0, z0 = 0;
    std::vector<Box> boxes;
    std::vector<uint8_t> base; // blocked by something that never opens
    std::map<std::string, std::vector<int>> gateCells;
    std::set<std::string> openGates;
    std::set<int> keys;
    bool bombs = false;

    explicit Walker(const gen::Layout& layout) : l(layout) {
        const float w = static_cast<float>(l.width) * l.cell, h = static_cast<float>(l.height) * l.cell;
        x0 = -w * 0.5f;
        z0 = -h * 0.5f;
        nx = static_cast<int>(w / step) + 1;
        nz = static_cast<int>(h / step) + 1;
        base.assign(static_cast<size_t>(nx) * static_cast<size_t>(nz), 0);
        for (const gen::Collider& c : l.colliders) boxes.push_back({ c.centre.x, c.centre.z, c.half.x, c.half.z, c.gate });
        for (const gen::Placement& p : l.placements) {
            if (!p.collide) continue;
            const kit::Kit* k = kit::find(p.pack);
            const kit::Piece* piece = k ? k->find(p.asset) : nullptr;
            if (!piece || !piece->bounds.known || piece->role == kit::Role::Floor) continue; // a floor is ground, not an obstacle
            if (piece->bounds.size().y * p.scale.y < 0.5f) continue; // a rug or a puddle is stepped over
            const glm::vec3 size = piece->bounds.size() * p.scale, mid = (piece->bounds.min + piece->bounds.max) * 0.5f * p.scale;
            const float a = p.yaw * 3.14159265f / 180.0f;
            const float ox = mid.x * std::cos(a) + mid.z * std::sin(a), oz = -mid.x * std::sin(a) + mid.z * std::cos(a);
            const bool quarter = std::abs(std::fmod(std::abs(p.yaw), 180.0f) - 90.0f) < 1.0f;
            const bool straight = std::fmod(std::abs(p.yaw), 180.0f) < 1.0f || quarter;
            const float hx = (straight ? (quarter ? size.z : size.x) : std::max(size.x, size.z)) * 0.5f;
            const float hz = (straight ? (quarter ? size.x : size.z) : std::max(size.x, size.z)) * 0.5f;
            boxes.push_back({ p.pos.x + ox, p.pos.z + oz, hx, hz, "" });
        }
        for (const Box& b : boxes) {
            std::vector<int>* gate = b.gate.empty() ? nullptr : &gateCells[b.gate];
            const int ia = std::max(0, static_cast<int>(std::floor((b.cx - b.hx - radius - x0) / step))), ib = std::min(nx - 1, static_cast<int>(std::ceil((b.cx + b.hx + radius - x0) / step)));
            const int ja = std::max(0, static_cast<int>(std::floor((b.cz - b.hz - radius - z0) / step))), jb = std::min(nz - 1, static_cast<int>(std::ceil((b.cz + b.hz + radius - z0) / step)));
            for (int j = ja; j <= jb; ++j)
                for (int i = ia; i <= ib; ++i) {
                    const float px = x0 + static_cast<float>(i) * step, pz = z0 + static_cast<float>(j) * step;
                    if (std::abs(px - b.cx) >= b.hx + radius || std::abs(pz - b.cz) >= b.hz + radius) continue;
                    const int idx = i + j * nx;
                    if (gate) gate->push_back(idx);
                    else base[static_cast<size_t>(idx)] = 1;
                }
        }
    }

    std::vector<uint8_t> blocked() const {
        std::vector<uint8_t> out = base;
        for (const auto& [gate, cells] : gateCells)
            if (!openGates.count(gate))
                for (int idx : cells) out[static_cast<size_t>(idx)] = 1;
        return out;
    }

    int indexOf(glm::vec3 p) const { return static_cast<int>(std::lround((p.x - x0) / step)) + static_cast<int>(std::lround((p.z - z0) / step)) * nx; }

    // Every point reachable from `from` with the gates as they are now.
    std::vector<uint8_t> reach(glm::vec3 from) const {
        const std::vector<uint8_t> shut = blocked();
        std::vector<uint8_t> seen(shut.size(), 0);
        std::deque<int> q;
        const int start = indexOf(from);
        if (start < 0 || start >= static_cast<int>(shut.size()) || shut[static_cast<size_t>(start)]) return seen;
        seen[static_cast<size_t>(start)] = 1;
        q.push_back(start);
        while (!q.empty()) {
            const int cur = q.front();
            q.pop_front();
            const int i = cur % nx, j = cur / nx;
            const int ns[4] = { i > 0 ? cur - 1 : -1, i + 1 < nx ? cur + 1 : -1, j > 0 ? cur - nx : -1, j + 1 < nz ? cur + nx : -1 };
            for (int n : ns)
                if (n >= 0 && !shut[static_cast<size_t>(n)] && !seen[static_cast<size_t>(n)]) {
                    seen[static_cast<size_t>(n)] = 1;
                    q.push_back(n);
                }
        }
        return seen;
    }

    bool near(const std::vector<uint8_t>& seen, glm::vec3 p, float within) const {
        const int r = static_cast<int>(std::ceil(within / step));
        const int ci = static_cast<int>(std::lround((p.x - x0) / step)), cj = static_cast<int>(std::lround((p.z - z0) / step));
        for (int j = cj - r; j <= cj + r; ++j)
            for (int i = ci - r; i <= ci + r; ++i) {
                if (i < 0 || j < 0 || i >= nx || j >= nz) continue;
                const float dx = static_cast<float>(i - ci) * step, dz = static_cast<float>(j - cj) * step;
                if (dx * dx + dz * dz <= within * within && seen[static_cast<size_t>(i + j * nx)]) return true;
            }
        return false;
    }

    // Plays: reach what can be reached, pick up what lies there, open the gates it opens, again. True when the goal
    // (the boss, or the treasure) is within 2.5 m of somewhere the walker reached. `log` says what happened.
    bool finish(std::string* log, bool useItems = true) {
        glm::vec3 goal = l.spawn;
        for (const gen::Marker& m : l.markers)
            if (m.kind == "boss" || m.kind == "treasure") goal = m.pos;
        for (int round = 0; round < 40; ++round) {
            const std::vector<uint8_t> seen = reach(l.spawn);
            if (near(seen, goal, 2.5f)) {
                if (log) *log += "reached the goal after " + std::to_string(round) + " rounds with keys " + std::to_string(keys.size()) + (bombs ? " and bombs" : "") + "\n";
                return true;
            }
            bool changed = false;
            if (useItems) {
                for (const gen::Marker& m : l.markers) {
                    if (m.kind == "key" && !keys.count(m.level) && near(seen, m.pos, 1.5f)) { keys.insert(m.level); changed = true; if (log) *log += "key " + std::to_string(m.level) + "\n"; }
                    if (m.kind == "bombs" && !bombs && near(seen, m.pos, 1.5f)) { bombs = true; changed = true; if (log) *log += "bombs\n"; }
                }
                for (const auto& [gate, cells] : gateCells) {
                    (void)cells;
                    if (openGates.count(gate)) continue;
                    bool opens = false;
                    if (gate.rfind("door:", 0) == 0) opens = keys.count(std::stoi(gate.substr(5))) > 0;
                    else if (gate == "cracked") opens = bombs;
                    else if (gate.rfind("bars:", 0) == 0) {
                        // A section's bars (slay the room, light the torches, step on the plate) open once its challenge is done:
                        // the walker has to be able to stand where the challenge is.
                        const int node = std::stoi(gate.substr(5));
                        for (const gen::Marker& m : l.markers)
                            if (m.node == node && (m.kind == "slay-room" || m.kind == "puzzle-torch" || m.kind == "plate" || m.kind == "section") && near(seen, m.pos, 1.5f)) opens = true;
                    }
                    // the rest ("outside:<item>") needs something from outside the dungeon: the walker has none
                    if (opens) { openGates.insert(gate); changed = true; if (log) *log += "opened " + gate + "\n"; }
                }
            }
            if (!changed) {
                if (log) *log += "stuck after " + std::to_string(round) + " rounds\n";
                return false;
            }
        }
        return false;
    }
};

gen::Result make(const std::string& dressing, int seed, const std::string& tier = "") {
    useShipped();
    std::map<std::string, std::string> given = { { "seed", std::to_string(seed) }, { "mission", "grammar" }, { "rooms", "9" }, { "dressing", dressing } };
    if (!tier.empty()) given["tier"] = tier;
    return gen::run(*gen::registry().find("dungeon"), given);
}

} // namespace

TEST(DungeonPlaythrough, ABareWalkerStartsOnFreeGround) {
    const gen::Result r = make("crypt", 1);
    ASSERT_TRUE(r.ok) << r.error;
    Walker w(r.layout);
    const std::vector<uint8_t> seen = w.reach(r.layout.spawn);
    EXPECT_TRUE(std::any_of(seen.begin(), seen.end(), [](uint8_t v) { return v != 0; })) << "the spawn is not blocked by a wall or a piece";
}

TEST(DungeonPlaythrough, EveryThemedDungeonCanBeFinished) {
    int needKeys = 0;
    for (const char* theme : { "crypt", "mine", "overgrown", "crypt,mine,overgrown" }) {
        for (int seed = 1; seed <= 8; ++seed) {
            const gen::Result r = make(theme, seed);
            ASSERT_TRUE(r.ok) << theme << " " << seed << ": " << r.error;
            Walker w(r.layout);
            std::string log;
            const bool done = w.finish(&log);
            EXPECT_TRUE(done) << theme << " seed " << seed << ":\n" << log;
            Walker bare(r.layout);
            if (!bare.finish(nullptr, false)) ++needKeys;
        }
    }
    EXPECT_GT(needKeys, 0) << "somewhere the walker needed a key: the gates really shut it out";
}

TEST(DungeonPlaythrough, HarderTiersCanBeFinishedToo) {
    for (const char* tier : { "medium", "hard" }) {
        for (int seed = 1; seed <= 4; ++seed) {
            const gen::Result r = make("crypt,mine,overgrown", seed, tier);
            ASSERT_TRUE(r.ok) << tier << " " << seed << ": " << r.error;
            Walker w(r.layout);
            std::string log;
            EXPECT_TRUE(w.finish(&log)) << tier << " seed " << seed << ":\n" << log;
        }
    }
}
