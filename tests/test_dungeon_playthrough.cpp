// Task 173 follow-up: a themed dungeon can be finished. A walker (a disc of 0.4 m) starts at the spawn and has to
// reach the boss, walking round every collider the layout makes (walls, gates, pieces that collide), picking up the
// keys and bombs it passes and opening the gates they open. It knows nothing of the rule book's own trace.
#include "khy/DungeonTheme.h"
#include "khy/Gen.h"
#include "khy/Kit.h"
#include "khy/RigidWorld.h"
#include "khy/Text.h"
#include "khy/Index.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <deque>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace khy;

namespace {

void useShipped() {
    static const bool once = [] {
        gen::theme::setFolders({ std::filesystem::path(KHY_SOURCE_DIR) / "assets" / "themes" });
        kit::setFolders({ std::filesystem::path(KHY_SOURCE_DIR) / "assets" / "kits" });
        return true;
    }();
    (void)once;
}

struct Box {
    float cx, cz, hx, hz;
    std::string gate; // "" always shut; else the gate that opens it
    float cy = 1.5f, hy = 1.5f;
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
        for (const gen::Collider& c : l.colliders) boxes.push_back({ c.centre.x, c.centre.z, c.half.x, c.half.z, c.gate, c.centre.y, c.half.y });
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
            boxes.push_back({ p.pos.x + ox, p.pos.z + oz, hx, hz, "", p.pos.y + mid.y, size.y * 0.5f });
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
                if (dx * dx + dz * dz <= within * within && seen[khy::toIndex(i + j * nx)]) return true;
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

// The same walk with a real body: the level's walls and pieces are static Jolt boxes, a character controller
// (khy::RigidWorld) is steered along the route a search finds, and a gate's boxes leave the world when its key is picked up.
struct RealRun {
    const gen::Layout& l;
    Walker w;
    RigidWorld world;
    RigidWorld::CharacterId who = 0;
    std::map<std::string, std::vector<RigidWorld::BodyId>> gateBodies;
    double seconds = 0.0;
    std::string log;

    static RigidWorld::Settings settings() {
        RigidWorld::Settings s;
        s.threads = 0;
        return s;
    }

    explicit RealRun(const gen::Layout& layout) : l(layout), w(layout), world(settings()) {
        add({ 0, -0.5f, 0 }, { static_cast<float>(l.width) * l.cell, 0.5f, static_cast<float>(l.height) * l.cell }, nullptr);
        for (const Box& b : w.boxes) add({ b.cx, b.cy, b.cz }, { b.hx, b.hy, b.hz }, b.gate.empty() ? nullptr : &gateBodies[b.gate]);
        RigidWorld::CharacterDesc cd;
        cd.position = l.spawn + glm::vec3(0, 0.05f, 0);
        who = world.addCharacter(cd);
        for (int i = 0; i < 10; ++i) world.step(1.0f / 60.0f);
    }

    void add(glm::vec3 at, glm::vec3 half, std::vector<RigidWorld::BodyId>* into) {
        RigidWorld::BodyDesc d;
        d.motion = RigidWorld::Motion::Static;
        d.halfExtents = half;
        d.position = at;
        const RigidWorld::BodyId id = world.add(d);
        if (into) into->push_back(id);
    }

    glm::vec3 feet() const { return world.characterPosition(who); }
    float distTo(glm::vec3 p) const { return std::hypot(feet().x - p.x, feet().z - p.z); }

    // The cells from here to the free cell nearest `to` (a marker), over what is open now; empty when none is reachable.
    std::vector<glm::vec2> route(glm::vec3 to) const {
        const std::vector<uint8_t> shut = w.blocked();
        const int n = static_cast<int>(shut.size());
        int start = -1;
        const int ci = static_cast<int>(std::lround((feet().x - w.x0) / w.step)), cj = static_cast<int>(std::lround((feet().z - w.z0) / w.step));
        for (int r = 0; r <= 3 && start < 0; ++r)
            for (int j = cj - r; j <= cj + r && start < 0; ++j)
                for (int i = ci - r; i <= ci + r; ++i) {
                    if (i < 0 || j < 0 || i >= w.nx || j >= w.nz) continue;
                    if (!shut[khy::toIndex(i + j * w.nx)]) { start = i + j * w.nx; break; }
                }
        if (start < 0) return {};
        std::vector<int> from(static_cast<size_t>(n), -2);
        std::deque<int> q{ start };
        from[static_cast<size_t>(start)] = -1;
        int best = start;
        float bestD = 1e9f;
        while (!q.empty()) {
            const int cur = q.front();
            q.pop_front();
            const int i = cur % w.nx, j = cur / w.nx;
            const float dx = w.x0 + static_cast<float>(i) * w.step - to.x, dz = w.z0 + static_cast<float>(j) * w.step - to.z;
            if (dx * dx + dz * dz < bestD) { bestD = dx * dx + dz * dz; best = cur; }
            const int ns[4] = { i > 0 ? cur - 1 : -1, i + 1 < w.nx ? cur + 1 : -1, j > 0 ? cur - w.nx : -1, j + 1 < w.nz ? cur + w.nx : -1 };
            for (int m : ns)
                if (m >= 0 && !shut[static_cast<size_t>(m)] && from[static_cast<size_t>(m)] == -2) { from[static_cast<size_t>(m)] = cur; q.push_back(m); }
        }
        std::vector<glm::vec2> path;
        for (int c = best; c >= 0; c = from[static_cast<size_t>(c)]) path.push_back({ w.x0 + static_cast<float>(c % w.nx) * w.step, w.z0 + static_cast<float>(c / w.nx) * w.step });
        std::reverse(path.begin(), path.end());
        return path;
    }

    // Walks to within `within` of `to`; false when it gets stuck or runs out of time.
    bool walkTo(glm::vec3 to, float within) {
        for (int leg = 0; leg < 4 && distTo(to) > within; ++leg) {
            const std::vector<glm::vec2> path = route(to);
            if (path.empty()) return false;
            size_t next = 0;
            glm::vec3 last = feet();
            double since = 0.0;
            for (int frame = 0; frame < 60 * 120; ++frame) {
                if (distTo(to) <= within) break;
                const glm::vec3 p = feet();
                while (next + 1 < path.size() && std::hypot(path[next].x - p.x, path[next].y - p.z) < 0.45f) ++next;
                const glm::vec2 aim = path[std::min(next + 1, path.size() - 1)];
                glm::vec3 dir(aim.x - p.x, 0.0f, aim.y - p.z);
                const float len = glm::length(dir);
                RigidWorld::CharacterInput in;
                if (len > 0.05f) in.move = dir / len * 2.5f;
                world.setCharacterInput(who, in);
                world.step(1.0f / 60.0f);
                seconds += 1.0 / 60.0;
                since += 1.0 / 60.0;
                if (since >= 2.0) {
                    if (glm::distance(p, last) < 0.3f) break; // not moving: stuck against something; search again from here
                    last = p;
                    since = 0.0;
                }
            }
        }
        return distTo(to) <= within;
    }

    void open(const std::string& gate) {
        w.openGates.insert(gate);
        if (auto it = gateBodies.find(gate); it != gateBodies.end()) world.remove(it->second);
        log += "opened " + gate + "\n";
    }

    // Looks for what can be done from here (a key or bombs to pick up, a challenge to stand in), does the nearest, again,
    // until the goal is in reach; then walks to it. True when the character stands at the boss.
    bool play() {
        glm::vec3 goal = l.spawn;
        for (const gen::Marker& m : l.markers)
            if (m.kind == "boss" || m.kind == "treasure") goal = m.pos;
        for (int round = 0; round < 40; ++round) {
            const std::vector<uint8_t> seen = w.reach(feet());
            if (w.near(seen, goal, 2.0f)) {
                log += "goal in reach after " + std::to_string(round) + " rounds\n";
                const bool ok = walkTo(goal, 2.5f);
                log += ok ? "stands at the goal\n" : "could not walk to the goal, at " + khy::floatText(double(feet().x)) + "," + khy::floatText(double(feet().z)) + "\n";
                return ok;
            }
            struct Job { glm::vec3 at; std::string what; int level; };
            std::vector<Job> jobs;
            for (const gen::Marker& m : l.markers) {
                if (!w.near(seen, m.pos, 1.5f)) continue;
                if (m.kind == "key" && !w.keys.count(m.level)) jobs.push_back({ m.pos, "key", m.level });
                if (m.kind == "bombs" && !w.bombs) jobs.push_back({ m.pos, "bombs", 0 });
                if (m.kind == "slay-room" || m.kind == "puzzle-torch" || m.kind == "plate" || m.kind == "section") jobs.push_back({ m.pos, "bars:" + std::to_string(m.node), m.node });
            }
            // only jobs that change something
            bool did = false;
            std::sort(jobs.begin(), jobs.end(), [&](const Job& a, const Job& b) { return distTo(a.at) < distTo(b.at); });
            for (const Job& j : jobs) {
                const bool bars = j.what.rfind("bars:", 0) == 0;
                if (bars && (w.openGates.count(j.what) || !w.gateCells.count(j.what))) continue;
                if (!walkTo(j.at, 1.9f)) { log += "could not reach " + j.what + "\n"; continue; }
                if (j.what == "key") { w.keys.insert(j.level); log += "picked up key " + std::to_string(j.level) + "\n"; }
                else if (j.what == "bombs") { w.bombs = true; log += "picked up bombs\n"; }
                else open(j.what);
                for (const auto& [gate, cells] : w.gateCells) {
                    (void)cells;
                    if (w.openGates.count(gate)) continue;
                    if ((gate.rfind("door:", 0) == 0 && w.keys.count(std::stoi(gate.substr(5)))) || (gate == "cracked" && w.bombs)) open(gate);
                }
                did = true;
                break;
            }
            if (!did) { log += "nothing left to do, at " + khy::floatText(double(feet().x)) + "," + khy::floatText(double(feet().z)) + "\n"; return false; }
        }
        return false;
    }
};

// The rule book's rooms, played as a player would: a "bars:N" gate (a room's exit) opens only when the room is cleared, that is when the walker
// can reach every enemy of a slay room (at least its quota), every puzzle torch, the crate and the plate of a plate room. A chest, a reward or
// a prize has to be reachable once everything that can open has opened. Returns what is wrong, one line each (empty: all well).
std::string playRooms(const gen::Layout& l) {
    Walker w(l);
    std::string wrong;
    std::map<std::string, std::string> why; // per bars gate: what the room asked for and what the walker reached
    auto reachable = [&](const std::vector<uint8_t>& seen, const gen::Marker& m) { return w.near(seen, m.pos, 1.5f); };
    for (int round = 0; round < 60; ++round) {
        const std::vector<uint8_t> seen = w.reach(l.spawn);
        bool changed = false;
        for (const gen::Marker& m : l.markers) {
            if (m.kind == "key" && !w.keys.count(m.level) && reachable(seen, m)) { w.keys.insert(m.level); changed = true; }
            if (m.kind == "bombs" && !w.bombs && reachable(seen, m)) { w.bombs = true; changed = true; }
        }
        for (const auto& [gate, cells] : w.gateCells) {
            (void)cells;
            if (w.openGates.count(gate)) continue;
            bool opens = false;
            if (gate.rfind("door:", 0) == 0) opens = w.keys.count(std::stoi(gate.substr(5))) > 0;
            else if (gate == "cracked") opens = w.bombs;
            else if (gate.rfind("bars:", 0) == 0) {
                const int node = std::stoi(gate.substr(5));
                std::string enemyAt;
                int quota = 0, foes = 0, foesReached = 0, torches = 0, torchesReached = 0, plates = 0, platesReached = 0, crates = 0, cratesReached = 0;
                for (const gen::Marker& m : l.markers) {
                    if (m.node != node) continue;
                    const bool in = reachable(seen, m);
                    if (m.kind == "slay-room") quota = std::max(quota, m.level);
                    else if (m.kind == "enemy") { ++foes; foesReached += in; enemyAt += " (" + khy::floatText(double(m.pos.x)) + "," + khy::floatText(double(m.pos.z)) + ")"; }
                    else if (m.kind == "puzzle-torch") { ++torches; torchesReached += in; }
                    else if (m.kind == "plate") { ++plates; platesReached += in; }
                    else if (m.kind == "crate") { ++crates; cratesReached += in; }
                }
                // a room with no challenge of its own (a section's bars) opens when one of its section markers is reachable
                bool any = false;
                for (const gen::Marker& m : l.markers)
                    if (m.node == node && m.kind == "section" && reachable(seen, m)) any = true;
                const bool slain = quota > 0 && foesReached >= std::min(quota, std::max(foes, 1)) && foes >= quota;
                why[gate] = "quota " + std::to_string(quota) + ", enemies " + std::to_string(foesReached) + "/" + std::to_string(foes) + ", torches " + std::to_string(torchesReached) + "/" + std::to_string(torches) +
                            ", plates " + std::to_string(platesReached) + "/" + std::to_string(plates) + ", crates " + std::to_string(cratesReached) + "/" + std::to_string(crates) + ", section marker " + (any ? "reachable" : "not reachable") + ", enemies at" + enemyAt;
                opens = (quota > 0 && slain) || (torches > 0 && torchesReached == torches) || (plates > 0 && platesReached == plates && cratesReached == crates) || (quota == 0 && torches == 0 && plates == 0 && any);
            }
            if (opens) { w.openGates.insert(gate); changed = true; }
        }
        if (!changed) break;
    }
    const std::vector<uint8_t> seen = w.reach(l.spawn);
    // every room with a challenge was cleared: its bars opened
    for (const auto& [gate, cells] : w.gateCells) {
        (void)cells;
        if (gate.rfind("bars:", 0) == 0 && !w.openGates.count(gate)) wrong += gate + " never opened: the room's challenge cannot be done from where the walker can go (" + why[gate] + ")\n";
    }
    for (const gen::Marker& m : l.markers)
        if ((m.kind == "chest" || m.kind == "reward" || m.kind == "prize") && !reachable(seen, m))
            wrong += m.kind + " at " + khy::floatText(double(m.pos.x)) + "," + khy::floatText(double(m.pos.z)) + " cannot be reached\n";
    return wrong;
}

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

// The same dungeons, walked by a character controller through Jolt's boxes: this is where a wall that is a hair too
// close, a door that closes the way, or a floor with a hole shows up.
TEST(DungeonPlaythrough, ARealCharacterFinishesEveryThemedDungeon) {
    for (const char* theme : { "crypt", "mine", "overgrown", "crypt,mine,overgrown" }) {
        for (int seed = 1; seed <= 8; ++seed) {
            const gen::Result r = make(theme, seed);
            ASSERT_TRUE(r.ok) << theme << " " << seed << ": " << r.error;
            RealRun run(r.layout);
            EXPECT_TRUE(run.play()) << theme << " seed " << seed << " after " << static_cast<int>(run.seconds) << " s:\n" << run.log;
        }
    }
}

// The control: with the doors shut and no key taken, the same character stops at a door and never reaches the boss.
TEST(DungeonPlaythrough, ARealCharacterIsStoppedByAShutDoor) {
    int stopped = 0;
    for (int seed = 1; seed <= 4; ++seed) {
        const gen::Result r = make("crypt", seed);
        ASSERT_TRUE(r.ok) << r.error;
        RealRun run(r.layout);
        glm::vec3 goal = r.layout.spawn;
        for (const gen::Marker& m : r.layout.markers)
            if (m.kind == "boss" || m.kind == "treasure") goal = m.pos;
        run.walkTo(goal, 2.5f); // heads for the nearest reachable spot: the door
        if (run.distTo(goal) > 2.5f) ++stopped;
        EXPECT_GT(run.distTo(goal), 2.5f) << "seed " << seed << ": walked through a shut door";
    }
    EXPECT_EQ(stopped, 4);
}

TEST(DungeonPlaythrough, EveryRoomsChallengeCanBeDoneAndItsBarsOpen) {
    int bars = 0;
    std::map<std::string, int> challenges;
    for (const char* tier : { "easy", "medium", "hard" }) {
        for (int seed = 1; seed <= 6; ++seed) {
            const gen::Result r = make("crypt", seed, tier);
            ASSERT_TRUE(r.ok) << tier << " " << seed << ": " << r.error;
            const std::string wrong = playRooms(r.layout);
            EXPECT_TRUE(wrong.empty()) << tier << " seed " << seed << ":\n" << wrong;
            Walker w(r.layout);
            for (const auto& [gate, cells] : w.gateCells) { (void)cells; bars += gate.rfind("bars:", 0) == 0; }
            for (const gen::Marker& m : r.layout.markers) ++challenges[m.kind];
        }
    }
    EXPECT_GT(bars, 0) << "somewhere a room's bars really stood in the way";
    EXPECT_GT(challenges["slay-room"], 0);
    EXPECT_GT(challenges["puzzle-torch"], 0);
    EXPECT_GT(challenges["plate"], 0);
}
