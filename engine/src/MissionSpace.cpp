// Credit: see khy/MissionSpace.h.
#include "khy/MissionSpace.h"

#include "khy/Random.h"

#include <nlohmann/json.hpp>

#include <utility>
#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>

namespace khy::dep::mission {

namespace {

const int kDx[4] = {1, 0, -1, 0};
const int kDy[4] = {0, 1, 0, -1};

bool isRoomKind(NodeKind k) {
    return k != NodeKind::Key && k != NodeKind::Item && k != NodeKind::Goal && k != NodeKind::Lock;
}

struct Builder {
    const Mission& m;
    Rng rng;
    float loops;
    int minLoops = 0;
    float crowd() const { return std::max(loops * 0.4f, minLoops > 0 ? 0.35f : 0.0f); }
    Space s;
    std::map<std::pair<int, int>, int> cell;
    std::map<std::string, int> room; // node id -> room
    std::map<std::pair<int, int>, int> held; // cells kept free for a room's children -> that room
    std::map<int, std::vector<std::pair<int, int>>> reserved; // room -> its kept cells
    std::map<int, int> kids; // room-kind node -> how many rooms are built from it

    Builder(const Mission& mission, uint64_t seed, float loopChance) : m(mission), rng(seed), loops(loopChance) {}

    bool used(int x, int y) const { return cell.count({x, y}) || held.count({x, y}); }

    int occupiedAround(int x, int y) const {
        int n = 0;
        for (int d = 0; d < 4; ++d) n += used(x + kDx[d], y + kDy[d]) ? 1 : 0;
        return n;
    }

    // The step (a node index, after walking back through locks) a step follows, by the deepest layer; -1 none.
    int mainPred(int node) const {
        const Graph& g = m.graph;
        int best = -1, bestLayer = -1;
        for (int e : g.in(node)) {
            const Edge& edge = g.edges()[static_cast<size_t>(e)];
            if (edge.kind == EdgeKind::Unlocks) continue;
            int p = edge.from;
            for (int guard = 0; guard < 16 && g.node(p).kind == NodeKind::Lock; ++guard) {
                int next = -1;
                for (int e2 : g.in(p)) {
                    const Edge& pe = g.edges()[static_cast<size_t>(e2)];
                    if (pe.kind != EdgeKind::Unlocks) { next = pe.from; break; }
                }
                if (next < 0) break;
                p = next;
            }
            const int layer = m.report.layer.empty() ? 0 : m.report.layer[static_cast<size_t>(p)];
            if (layer > bestLayer) { bestLayer = layer; best = p; }
        }
        return best;
    }

    // Counts how many rooms are built from each room-kind step, so a room can keep that many cells free.
    void countKids() {
        const Graph& g = m.graph;
        std::map<int, int> anchor;
        for (int n : m.report.order) {
            const NodeKind k = g.node(n).kind;
            if (k == NodeKind::Lock) continue;
            const int p = mainPred(n);
            const int a = p >= 0 && anchor.count(p) ? anchor[p] : -1;
            if (isRoomKind(k)) { anchor[n] = n; if (a >= 0) ++kids[a]; }
            else anchor[n] = a;
        }
    }

    int addRoom(int x, int y) {
        Room r;
        r.x = x;
        r.y = y;
        s.rooms.push_back(r);
        const int idx = static_cast<int>(s.rooms.size()) - 1;
        cell[{x, y}] = idx;
        return idx;
    }

    // The room a step follows, with the locks crossed to get from it. -1 when none (the entrance).
    int parentOf(int node, std::vector<std::string>& locks) {
        const Graph& g = m.graph;
        int best = -1, bestLayer = -1;
        std::vector<std::string> bestLocks;
        for (int e : g.in(node)) {
            const Edge& edge = g.edges()[static_cast<size_t>(e)];
            if (edge.kind == EdgeKind::Unlocks) continue;
            std::vector<std::string> crossed;
            int p = edge.from;
            // Walk back through locks to the step before them.
            for (int guard = 0; guard < 16 && g.node(p).kind == NodeKind::Lock; ++guard) {
                crossed.push_back(g.node(p).id);
                int next = -1;
                for (int e2 : g.in(p)) {
                    const Edge& pe = g.edges()[static_cast<size_t>(e2)];
                    if (pe.kind != EdgeKind::Unlocks) { next = pe.from; break; }
                }
                if (next < 0) break;
                p = next;
            }
            auto it = room.find(g.node(p).id);
            if (it == room.end()) continue;
            const int layer = m.report.layer.empty() ? 0 : m.report.layer[static_cast<size_t>(p)];
            if (layer > bestLayer) { bestLayer = layer; best = it->second; bestLocks = crossed; }
        }
        locks = std::move(bestLocks);
        return best;
    }

    // Keeps free as many cells next to a new room as rooms will be built from it, so a room is never boxed in
    // before its children are placed.
    void reserve(int r, int node) {
        auto it = kids.find(node);
        if (it == kids.end()) return;
        std::vector<std::pair<int, int>> options;
        for (int d = 0; d < 4; ++d) {
            const int x = s.rooms[static_cast<size_t>(r)].x + kDx[d], y = s.rooms[static_cast<size_t>(r)].y + kDy[d];
            if (!used(x, y)) options.push_back({x, y});
        }
        const int sign = static_cast<float>(rng.below(1000)) / 1000.0f < crowd() ? -1 : 1; // now and then: crowd, to leave a loop to close
        std::sort(options.begin(), options.end(), [&](const auto& a, const auto& b) {
            return sign * occupiedAround(a.first, a.second) * 100 - (std::abs(a.first) + std::abs(a.second)) <
                   sign * occupiedAround(b.first, b.second) * 100 - (std::abs(b.first) + std::abs(b.second));
        });
        for (int i = 0; i < it->second && i < static_cast<int>(options.size()); ++i) {
            reserved[r].push_back(options[static_cast<size_t>(i)]);
            held[options[static_cast<size_t>(i)]] = r;
        }
    }

    bool build() {
        const Graph& g = m.graph;
        countKids();
        for (int n : m.report.order) {
            const Node& node = g.node(n);
            if (node.kind == NodeKind::Lock) continue;
            std::vector<std::string> locks;
            const int parent = parentOf(n, locks);
            if (node.kind == NodeKind::Start || parent < 0) {
                if (s.rooms.empty()) {
                    const int r = addRoom(0, 0);
                    s.rooms[static_cast<size_t>(r)].nodes.push_back(node.id);
                    room[node.id] = r;
                    reserve(r, n);
                    continue;
                }
                if (parent < 0) { s.error = "step '" + node.id + "' follows no room"; return false; }
            }
            if (!isRoomKind(node.kind)) { // a key, an item or the goal shares the room of the step before
                s.rooms[static_cast<size_t>(parent)].nodes.push_back(node.id);
                room[node.id] = parent;
                if (node.kind == NodeKind::Goal) s.boss = parent;
                continue;
            }
            // A cell next to the parent: one it kept free for its children if any is left, else a free one. Mostly
            // the fewest rooms around it first and then the farthest from the entrance (growing outwards keeps the
            // chain from curling into a corner it cannot leave); now and then (`loops`) the one with the most rooms
            // around it, which is where a loop can be closed later.
            const Room& pr = s.rooms[static_cast<size_t>(parent)];
            const bool compact = static_cast<float>(rng.below(1000)) / 1000.0f < crowd();
            auto costOf = [&](int x, int y) {
                const int around = occupiedAround(x, y);
                return (compact ? -around * 100 : around * 100) - (std::abs(x) + std::abs(y));
            };
            std::vector<std::pair<int, int>> candidates = reserved[parent];
            if (candidates.empty())
                for (int d = 0; d < 4; ++d) if (!used(pr.x + kDx[d], pr.y + kDy[d])) candidates.push_back({pr.x + kDx[d], pr.y + kDy[d]});
            std::vector<std::pair<int, int>> free;
            int best = 1 << 30;
            for (const auto& c : candidates) {
                const int cost = costOf(c.first, c.second);
                if (cost < best) { best = cost; free.clear(); }
                if (cost == best) free.push_back(c);
            }
            if (free.empty()) { s.error = "no free cell next to the room of '" + node.id + "'"; return false; }
            const auto at = free[rng.below(static_cast<uint32_t>(free.size()))];
            auto& keep = reserved[parent];
            keep.erase(std::remove(keep.begin(), keep.end(), at), keep.end());
            held.erase(at);
            const std::vector<std::string> parentLocks = pr.locks;
            const int r = addRoom(at.first, at.second);
            Room& nr = s.rooms[static_cast<size_t>(r)];
            nr.nodes.push_back(node.id);
            nr.locks = parentLocks;
            for (const std::string& l : locks) nr.locks.push_back(l);
            Door d;
            d.a = parent;
            d.b = r;
            d.lock = locks.empty() ? std::string() : locks.front();
            s.doors.push_back(d);
            room[node.id] = r;
            reserve(r, n);
        }
        if (s.boss < 0) { s.error = "the mission has no goal"; return false; }
        // Sealed: the room that holds a key behind its test, and the boss.
        for (const auto& [from, to] : m.tight) { (void)to; auto it = room.find(from); if (it != room.end()) s.rooms[static_cast<size_t>(it->second)].sealed = true; }
        s.rooms[static_cast<size_t>(s.boss)].sealed = true;
        return true;
    }

    // A room whose step is a fight, a torch puzzle or a plate: the dungeon bars it shut until it is cleared, so a loop must never walk round it.
    bool isTest(size_t r) const {
        for (const std::string& id : s.rooms[r].nodes) {
            const NodeKind k = m.graph.node(m.graph.find(id)).kind;
            if (k == NodeKind::Slay || k == NodeKind::Puzzle || k == NodeKind::Button) return true;
        }
        return false;
    }

    // Rooms on the way between a and b along the doors made so far (the tree), ends excluded.
    std::vector<size_t> between(size_t a, size_t b) const {
        std::vector<int> from(s.rooms.size(), -2);
        from[a] = -1;
        std::vector<size_t> todo = {a};
        for (size_t i = 0; i < todo.size(); ++i)
            for (const Door& d : s.doors) {
                if (d.loop) continue;
                const size_t u = todo[i];
                if (d.a == static_cast<int>(u) && from[static_cast<size_t>(d.b)] == -2) { from[static_cast<size_t>(d.b)] = static_cast<int>(u); todo.push_back(static_cast<size_t>(d.b)); }
                if (d.b == static_cast<int>(u) && from[static_cast<size_t>(d.a)] == -2) { from[static_cast<size_t>(d.a)] = static_cast<int>(u); todo.push_back(static_cast<size_t>(d.a)); }
            }
        std::vector<size_t> out;
        for (int at = from[b]; at >= 0 && static_cast<size_t>(at) != a; at = from[static_cast<size_t>(at)]) out.push_back(static_cast<size_t>(at));
        return out;
    }

    void reconnectLoops() {
        const size_t n = s.rooms.size();
        for (size_t a = 0; a < n; ++a) {
            for (size_t b = a + 1; b < n; ++b) {
                const Room& ra = s.rooms[a];
                const Room& rb = s.rooms[b];
                if (std::abs(ra.x - rb.x) + std::abs(ra.y - rb.y) != 1) continue;
                if (ra.sealed || rb.sealed) continue;
                std::vector<std::string> la = ra.locks, lb = rb.locks;
                std::sort(la.begin(), la.end());
                std::sort(lb.begin(), lb.end());
                if (la != lb) continue; // a loop never skips a locked door
                bool joined = false;
                for (const Door& d : s.doors) joined = joined || (d.a == static_cast<int>(a) && d.b == static_cast<int>(b)) || (d.a == static_cast<int>(b) && d.b == static_cast<int>(a));
                if (joined) continue;
                if (isTest(a) || isTest(b)) continue;
                bool walksRound = false;
                for (const size_t via : between(a, b)) walksRound = walksRound || isTest(via);
                if (walksRound) continue; // a loop never skips a test either
                if (static_cast<float>(rng.below(1000)) / 1000.0f >= (minLoops > 0 ? std::max(loops, 0.9f) : loops)) continue;
                Door d;
                d.a = static_cast<int>(a);
                d.b = static_cast<int>(b);
                d.loop = true;
                s.doors.push_back(d);
            }
        }
    }

    // Task 172: some loop doors become one-way, from the deeper room back to the shallower one.
    void makeOneWays(float chance) {
        if (chance <= 0.0f) return;
        std::vector<int> depth(s.rooms.size(), -1);
        depth[0] = 0;
        std::vector<int> todo = {0};
        for (size_t i = 0; i < todo.size(); ++i)
            for (const Door& d : s.doors) {
                if (d.a == todo[i] && depth[static_cast<size_t>(d.b)] < 0) { depth[static_cast<size_t>(d.b)] = depth[static_cast<size_t>(d.a)] + 1; todo.push_back(d.b); }
                if (d.b == todo[i] && depth[static_cast<size_t>(d.a)] < 0) { depth[static_cast<size_t>(d.a)] = depth[static_cast<size_t>(d.b)] + 1; todo.push_back(d.a); }
            }
        for (Door& d : s.doors) {
            if (!d.loop || depth[static_cast<size_t>(d.a)] == depth[static_cast<size_t>(d.b)]) continue;
            if (static_cast<float>(rng.below(1000)) / 1000.0f >= chance) continue;
            if (depth[static_cast<size_t>(d.a)] < depth[static_cast<size_t>(d.b)]) std::swap(d.a, d.b);
            d.oneWay = true;
        }
    }

    // Rooms reached from the entrance with the keys met on the way; `banned` is a lock that may not be opened.
    std::set<int> reach(const std::string& banned) const {
        std::set<int> seen = {0};
        std::set<std::string> opened;
        std::vector<int> todo = {0};
        auto keysIn = [&](int r) {
            for (const std::string& id : s.rooms[static_cast<size_t>(r)].nodes) {
                const Node& node = m.graph.node(m.graph.find(id));
                if (node.kind != NodeKind::Key) continue;
                for (int e : m.graph.out(m.graph.find(id))) {
                    const Edge& edge = m.graph.edges()[static_cast<size_t>(e)];
                    if (edge.kind == EdgeKind::Unlocks) opened.insert(m.graph.node(edge.to).id);
                }
            }
        };
        bool grew = true;
        keysIn(0);
        while (grew) {
            grew = false;
            for (const Door& d : s.doors) {
                for (int dir = 0; dir < 2; ++dir) {
                    const int from = dir ? d.b : d.a, to = dir ? d.a : d.b;
                    if (!seen.count(from) || seen.count(to)) continue;
                    if (!d.lock.empty() && (d.lock == banned || !opened.count(d.lock))) continue;
                    seen.insert(to);
                    keysIn(to);
                    grew = true;
                }
            }
        }
        return seen;
    }

    // Task 172: the linearity, from the shortest way entrance to boss (breadth first over every door).
    void measure() {
        std::vector<int> dist(s.rooms.size(), -1);
        dist[0] = 0;
        std::vector<int> todo = {0};
        for (size_t i = 0; i < todo.size(); ++i)
            for (const Door& d : s.doors) {
                if (d.a == todo[i] && dist[static_cast<size_t>(d.b)] < 0) { dist[static_cast<size_t>(d.b)] = dist[static_cast<size_t>(d.a)] + 1; todo.push_back(d.b); }
                if (d.b == todo[i] && dist[static_cast<size_t>(d.a)] < 0) { dist[static_cast<size_t>(d.a)] = dist[static_cast<size_t>(d.b)] + 1; todo.push_back(d.a); }
            }
        s.shortestWay = s.boss >= 0 && dist[static_cast<size_t>(s.boss)] >= 0 ? dist[static_cast<size_t>(s.boss)] + 1 : 0;
        s.linearity = s.rooms.empty() ? 0.0f : static_cast<float>(s.shortestWay) / static_cast<float>(s.rooms.size());
    }

    void check() {
        auto add = [&](const char* rule, bool ok, const std::string& why) { s.findings.push_back({rule, ok, why}); };
        const std::set<int> all = reach("");
        add("reachable", all.size() == s.rooms.size(), all.size() == s.rooms.size() ? "every room can be reached with the keys picked up on the way" : std::to_string(s.rooms.size() - all.size()) + " room(s) cannot be reached");
        add("boss-reachable", all.count(s.boss) > 0, all.count(s.boss) ? "the boss room can be reached" : "the boss room cannot be reached");
        int degree = 0;
        bool loop = false;
        for (const Door& d : s.doors) if (d.a == s.boss || d.b == s.boss) { ++degree; loop = loop || d.loop; }
        add("boss-closed", degree == 1 && !loop, degree == 1 && !loop ? "the boss room has one door and no loop" : "the boss room has " + std::to_string(degree) + " doors");
        bool deadEnds = true;
        std::string which;
        for (const auto& [from, to] : m.tight) {
            (void)to;
            auto it = room.find(from);
            if (it == room.end()) continue;
            int deg = 0;
            for (const Door& d : s.doors) if (d.a == it->second || d.b == it->second) ++deg;
            if (deg != 1) { deadEnds = false; which = from; }
        }
        // Task 172: one-way doors never trap anyone: walking only the allowed ways (locks ignored) every room is still reached from the entrance
        // and the entrance from every room.
        {
            auto walk = [&](bool forward) {
                std::set<int> seen = {0};
                std::vector<int> todo = {0};
                for (size_t i = 0; i < todo.size(); ++i)
                    for (const Door& d : s.doors)
                        for (int dir = 0; dir < 2; ++dir) {
                            if (d.oneWay && dir == (forward ? 1 : 0)) continue;
                            const int from = dir ? d.b : d.a, to = dir ? d.a : d.b;
                            if (from == todo[i] && !seen.count(to)) { seen.insert(to); todo.push_back(to); }
                        }
                return seen.size();
            };
            const bool fine = walk(true) == s.rooms.size() && walk(false) == s.rooms.size();
            add("one-way-no-trap", fine, fine ? "with the one-way doors, every room is still reached and left" : "a one-way door traps someone");
        }
        if (minLoops > 0) {
            int made = 0;
            for (const Door& d : s.doors) made += d.loop ? 1 : 0;
            add("enough-loops", made >= minLoops, made >= minLoops ? std::to_string(made) + " loop(s), " + std::to_string(minLoops) + " asked for" : "only " + std::to_string(made) + " loop(s), " + std::to_string(minLoops) + " asked for");
        }
        add("key-dead-end", deadEnds, deadEnds ? "every key behind its test sits in a dead end" : "the room of '" + which + "' is not a dead end");
        bool before = true;
        std::string bad;
        for (const Door& d : s.doors) {
            if (d.lock.empty()) continue;
            // the key of this lock must lie in a room reached without opening it
            const int lock = m.graph.find(d.lock);
            bool keyOutside = false;
            const std::set<int> without = reach(d.lock);
            for (int e : m.graph.in(lock)) {
                const Edge& edge = m.graph.edges()[static_cast<size_t>(e)];
                if (edge.kind != EdgeKind::Unlocks) continue;
                auto it = room.find(m.graph.node(edge.from).id);
                if (it != room.end() && without.count(it->second)) keyOutside = true;
            }
            if (!keyOutside) { before = false; bad = d.lock; }
        }
        add("key-before-lock", before, before ? "every lock's key lies where it can be got without that lock" : "the key of '" + bad + "' is behind it");
        s.ok = std::all_of(s.findings.begin(), s.findings.end(), [](const SpaceFinding& f) { return f.ok; });
    }
};

} // namespace

int Space::roomOf(const std::string& nodeId) const {
    for (size_t i = 0; i < rooms.size(); ++i)
        if (std::find(rooms[i].nodes.begin(), rooms[i].nodes.end(), nodeId) != rooms[i].nodes.end()) return static_cast<int>(i);
    return -1;
}

std::string Space::ascii() const {
    if (rooms.empty()) return {};
    int x0 = rooms[0].x, x1 = x0, y0 = rooms[0].y, y1 = y0;
    for (const Room& r : rooms) { x0 = std::min(x0, r.x); x1 = std::max(x1, r.x); y0 = std::min(y0, r.y); y1 = std::max(y1, r.y); }
    const int w = (x1 - x0) * 4 + 3, h = (y1 - y0) * 2 + 1;
    std::vector<std::string> rows(static_cast<size_t>(h), std::string(static_cast<size_t>(w), ' '));
    auto put = [&](int x, int y, char c) { rows[static_cast<size_t>(y)][static_cast<size_t>(x)] = c; };
    for (size_t i = 0; i < rooms.size(); ++i) {
        const int cx = (rooms[i].x - x0) * 4, cy = (rooms[i].y - y0) * 2;
        const char c = static_cast<int>(i) == boss ? 'B' : (i == 0 ? 'E' : (rooms[i].sealed ? 'k' : 'o'));
        put(cx + 1, cy, c);
    }
    for (const Door& d : doors) {
        const Room& a = rooms[static_cast<size_t>(d.a)];
        const Room& b = rooms[static_cast<size_t>(d.b)];
        const int ax = (a.x - x0) * 4 + 1, ay = (a.y - y0) * 2, bx = (b.x - x0) * 4 + 1, by = (b.y - y0) * 2;
        const bool locked = !d.lock.empty();
        if (ay == by) put((ax + bx) / 2, ay, locked ? '=' : '-');
        else put(ax, (ay + by) / 2, locked ? '!' : '|');
    }
    std::string out;
    for (const std::string& r : rows) {
        size_t end = r.find_last_not_of(' ');
        out += (end == std::string::npos ? std::string() : r.substr(0, end + 1)) + "\n";
    }
    return out;
}

nlohmann::json Space::toJson() const {
    nlohmann::json j;
    j["ok"] = ok;
    j["boss"] = boss;
    j["attempts"] = attempts;
    j["linearity"] = linearity;
    j["shortestWay"] = shortestWay;
    nlohmann::json rs = nlohmann::json::array();
    for (const Room& r : rooms) rs.push_back({{"x", r.x}, {"y", r.y}, {"nodes", r.nodes}, {"locks", r.locks}, {"sealed", r.sealed}});
    j["rooms"] = rs;
    nlohmann::json ds = nlohmann::json::array();
    for (const Door& d : doors) ds.push_back({{"a", d.a}, {"b", d.b}, {"lock", d.lock}, {"loop", d.loop}, {"oneWay", d.oneWay}});
    j["doors"] = ds;
    nlohmann::json fs = nlohmann::json::array();
    for (const SpaceFinding& f : findings) fs.push_back({{"rule", f.rule}, {"ok", f.ok}, {"why", f.why}});
    j["findings"] = fs;
    return j;
}

Space mapMission(const Mission& mission, const SpaceOptions& options) {
    Space last;
    if (!mission.ok) {
        last.error = "the mission did not pass dep::check";
        return last;
    }
    // Loops asked for are a wish: some missions cannot give them (their rooms are sealed or behind different locks). When no seed
    // does, the space with the most loops that passes everything else is the answer, and its finding says how many there were.
    Space fallback;
    int fallbackLoops = -1;
    for (int attempt = 0; attempt < std::max(1, options.tries); ++attempt) {
        Builder b(mission, options.seed + static_cast<uint64_t>(attempt) * 0x9e3779b9ull, options.loops);
        b.s.attempts = attempt + 1;
        b.minLoops = options.minLoops;
        if (!b.build()) { last = b.s; continue; }
        b.reconnectLoops();
        b.makeOneWays(options.oneWays);
        b.measure();
        b.check();
        last = b.s;
        if (last.ok) return last;
        if (options.minLoops > 0) {
            const bool onlyLoops = std::all_of(last.findings.begin(), last.findings.end(), [](const SpaceFinding& f) { return f.ok || f.rule == "enough-loops"; });
            const int made = static_cast<int>(std::count_if(last.doors.begin(), last.doors.end(), [](const Door& d) { return d.loop; }));
            if (onlyLoops && made > fallbackLoops) {
                fallback = last;
                fallbackLoops = made;
            }
        }
    }
    if (fallbackLoops >= 0) {
        for (SpaceFinding& f : fallback.findings)
            if (f.rule == "enough-loops") {
                f.ok = true;
                f.why = "only " + std::to_string(fallbackLoops) + " loop(s) fit this mission, " + std::to_string(options.minLoops) + " asked for";
            }
        fallback.ok = true;
        return fallback;
    }
    if (last.error.empty()) {
        last.error = "no seed gave a space that passes every check";
        for (const SpaceFinding& f : last.findings) if (!f.ok) last.error += "; " + f.rule + ": " + f.why;
    }
    return last;
}

} // namespace khy::dep::mission
