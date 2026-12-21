// Credit: see khy/DepLayout.h.

// Drawing, measuring and fixing a dependency graph for the editor (task 214). See khy/DepLayout.h.
#include "khy/DepLayout.h"

#include "khy/Gen.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <numeric>
#include <set>

namespace khy::dep {

namespace {

size_t sz(int i) { return static_cast<size_t>(i); }
bool hard(EdgeKind k) { return k != EdgeKind::LeadsTo; }
std::string quoted(const Node& n) { return "\"" + n.name() + "\""; }

} // namespace

const char* toString(Lanes lanes) {
    switch (lanes) {
    case Lanes::None: return "none";
    case Lanes::Room: return "room";
    case Lanes::Player: return "player";
    case Lanes::Act: return "act";
    }
    return "none";
}

std::string laneName(const Graph& graph, int node, Lanes lanes, const Report* report) {
    const Node& n = graph.node(node);
    switch (lanes) {
    case Lanes::None: return {};
    case Lanes::Room:
        if (!n.room.empty()) {
            const int r = graph.find(n.room);
            return r >= 0 ? graph.node(r).name() : n.room;
        }
        if (n.kind == NodeKind::Area) return n.name();
        return "(no room)";
    case Lanes::Player: return n.lane.empty() ? "(anyone)" : n.lane;
    case Lanes::Act:
        if (!n.act.empty()) return n.act;
        if (report && sz(node) < report->actOf.size() && report->actOf[sz(node)] >= 0) return "Act " + std::to_string(report->actOf[sz(node)] + 1);
        return "(no act)";
    }
    return {};
}

// ---------------------------------------------------------------- the layered drawing

namespace {

// The proper layered graph: every real node, plus a waypoint in each layer a long edge crosses.
struct Proper {
    int real = 0;
    std::vector<int> layer, lane;
    std::vector<float> height;               // rows a vertex takes (waypoints are thin)
    std::vector<std::vector<int>> up, down;  // neighbours one layer left and right
    std::vector<std::vector<int>> chain;     // per edge: its vertices from left to right
    std::vector<std::vector<int>> order;     // per layer: vertices top to bottom
};

int crossingsBetween(const Proper& p, const std::vector<int>& pos, int l) {
    // Every wire from layer l to l + 1, as (top position, bottom position); count inversions.
    std::vector<std::pair<int, int>> w;
    for (int v : p.order[sz(l)])
        for (int d : p.down[sz(v)]) w.emplace_back(pos[sz(v)], pos[sz(d)]);
    std::sort(w.begin(), w.end());
    int c = 0;
    for (size_t i = 0; i < w.size(); ++i)
        for (size_t j = i + 1; j < w.size(); ++j)
            if (w[j].first > w[i].first && w[j].second < w[i].second) ++c;
    return c;
}

int crossingsOf(const Proper& p) {
    std::vector<int> pos(p.layer.size(), 0);
    for (const auto& o : p.order)
        for (size_t i = 0; i < o.size(); ++i) pos[sz(o[i])] = static_cast<int>(i);
    int c = 0;
    for (int l = 0; l + 1 < static_cast<int>(p.order.size()); ++l) c += crossingsBetween(p, pos, l);
    return c;
}

void sortLayer(Proper& p, int l, const std::vector<int>& pos, bool fromUp) {
    std::vector<int>& o = p.order[sz(l)];
    std::vector<std::pair<std::pair<int, float>, int>> keyed;
    keyed.reserve(o.size());
    for (size_t i = 0; i < o.size(); ++i) {
        const int v = o[i];
        const std::vector<int>& nb = fromUp ? p.up[sz(v)] : p.down[sz(v)];
        float key = static_cast<float>(i);
        if (!nb.empty()) {
            float s = 0.0f;
            for (int u : nb) s += static_cast<float>(pos[sz(u)]);
            key = s / static_cast<float>(nb.size());
        }
        keyed.push_back({ { p.lane[sz(v)], key }, v });
    }
    std::stable_sort(keyed.begin(), keyed.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < o.size(); ++i) o[i] = keyed[i].second;
}

} // namespace

bool fits(const Graph& graph, const Drawing& drawing) {
    const size_t n = graph.size();
    if (drawing.layer.size() != n || drawing.row.size() != n) return false;
    if (!drawing.laneOf.empty() && drawing.laneOf.size() != n) return false;
    for (const Wire& w : drawing.wires)
        if (w.edge < 0 || static_cast<size_t>(w.edge) >= graph.edges().size()) return false;
    return true;
}

int countCrossings(const Graph& graph, const Drawing& d) {
    // Straight segments between neighbouring layers, compared by their rows.
    struct Seg { int l; float a, b; };
    std::vector<Seg> segs;
    for (const Wire& w : d.wires)
        for (size_t i = 0; i + 1 < w.points.size(); ++i) {
            glm::vec2 a = w.points[i], b = w.points[i + 1];
            if (a.x > b.x) std::swap(a, b);
            if (b.x - a.x < 0.5f) continue;
            segs.push_back({ static_cast<int>(std::lround(a.x)), a.y, b.y });
        }
    int c = 0;
    for (size_t i = 0; i < segs.size(); ++i)
        for (size_t j = i + 1; j < segs.size(); ++j)
            if (segs[i].l == segs[j].l && (segs[i].a - segs[j].a) * (segs[i].b - segs[j].b) < -1e-4f) ++c;
    (void)graph;
    return c;
}

namespace {
Drawing layOutOnce(const Graph& graph, const LayoutOptions& options, const Report* report) {
    Drawing d;
    const int n = static_cast<int>(graph.size());
    const auto& edges = graph.edges();
    d.layer.assign(sz(n), 0);
    d.row.assign(sz(n), 0.0f);
    d.laneOf.assign(sz(n), -1);
    d.wires.resize(edges.size());
    if (n == 0) return d;

    // 1. Break loops: a depth-first walk (from the start first, then from every node not yet
    //    seen, in file order) turns each edge into one still on the walk's stack round.
    std::vector<uint8_t> flip(edges.size(), 0), state(sz(n), 0); // 0 new, 1 on the stack, 2 done
    {
        std::vector<int> roots;
        if (graph.start() >= 0) roots.push_back(graph.start());
        for (int v = 0; v < n; ++v)
            if (graph.in(v).empty()) roots.push_back(v);
        for (int v = 0; v < n; ++v) roots.push_back(v);
        for (int r : roots) {
            if (state[sz(r)]) continue;
            std::vector<std::pair<int, size_t>> stack{ { r, 0 } };
            state[sz(r)] = 1;
            while (!stack.empty()) {
                auto& [v, i] = stack.back();
                const std::vector<int>& out = graph.out(v);
                if (i < out.size()) {
                    const int e = out[i++];
                    const int w = edges[sz(e)].to;
                    if (state[sz(w)] == 1) flip[sz(e)] = 1;
                    else if (state[sz(w)] == 0) {
                        state[sz(w)] = 1;
                        stack.push_back({ w, 0 });
                    }
                } else {
                    state[sz(v)] = 2;
                    stack.pop_back();
                }
            }
        }
    }
    for (size_t e = 0; e < edges.size(); ++e)
        if (flip[e]) d.reversed.push_back(static_cast<int>(e));
    auto tail = [&](size_t e) { return flip[e] ? edges[e].to : edges[e].from; };
    auto head = [&](size_t e) { return flip[e] ? edges[e].from : edges[e].to; };

    // 2. Layers: the longest path from a source (Kahn's order over the loop-free edges).
    std::vector<std::vector<int>> outs(sz(n)), ins(sz(n));
    for (size_t e = 0; e < edges.size(); ++e) {
        outs[sz(tail(e))].push_back(static_cast<int>(e));
        ins[sz(head(e))].push_back(static_cast<int>(e));
    }
    std::vector<int> topo, indeg(sz(n), 0);
    for (int v = 0; v < n; ++v) indeg[sz(v)] = static_cast<int>(ins[sz(v)].size());
    for (int v = 0; v < n; ++v)
        if (indeg[sz(v)] == 0) topo.push_back(v);
    for (size_t h = 0; h < topo.size(); ++h)
        for (int e : outs[sz(topo[h])])
            if (--indeg[sz(head(sz(e)))] == 0) topo.push_back(head(sz(e)));
    for (int v : topo)
        for (int e : outs[sz(v)]) d.layer[sz(head(sz(e)))] = std::max(d.layer[sz(head(sz(e)))], d.layer[sz(v)] + 1);
    // A source other than the start (a key lying about, a side quest's first step) sits just
    // before what it feeds, not in the start's column.
    for (auto it = topo.rbegin(); it != topo.rend(); ++it) {
        const int v = *it;
        if (!ins[sz(v)].empty() || v == graph.start() || outs[sz(v)].empty()) continue;
        int lo = std::numeric_limits<int>::max();
        for (int e : outs[sz(v)]) lo = std::min(lo, d.layer[sz(head(sz(e)))]);
        d.layer[sz(v)] = std::max(0, lo - 1);
    }
    for (int v = 0; v < n; ++v) d.layers = std::max(d.layers, d.layer[sz(v)] + 1);

    // 3. Lanes: named by first appearance in play order, so the start's lane is on top.
    std::map<std::string, int> laneIndex;
    if (options.lanes != Lanes::None) {
        std::vector<int> byLayer(sz(n));
        std::iota(byLayer.begin(), byLayer.end(), 0);
        std::stable_sort(byLayer.begin(), byLayer.end(), [&](int a, int b) { return d.layer[sz(a)] < d.layer[sz(b)]; });
        for (int v : byLayer) {
            const std::string name = laneName(graph, v, options.lanes, report);
            auto [it, fresh] = laneIndex.emplace(name, static_cast<int>(d.lanes.size()));
            if (fresh) d.lanes.push_back(name);
            d.laneOf[sz(v)] = it->second;
        }
        if (!options.laneOrder.empty()) { // the wanted order: named lanes first, the rest after in play order
            std::vector<std::string> ordered;
            for (const std::string& name : options.laneOrder)
                if (laneIndex.count(name) && std::find(ordered.begin(), ordered.end(), name) == ordered.end()) ordered.push_back(name);
            for (const std::string& name : d.lanes)
                if (std::find(ordered.begin(), ordered.end(), name) == ordered.end()) ordered.push_back(name);
            std::map<std::string, int> fresh2;
            for (size_t k = 0; k < ordered.size(); ++k) fresh2[ordered[k]] = static_cast<int>(k);
            for (int v = 0; v < n; ++v) d.laneOf[sz(v)] = fresh2[d.lanes[sz(d.laneOf[sz(v)])]];
            d.lanes = ordered;
        }
    }

    // 4. The proper graph: waypoints for long edges.
    Proper p;
    p.real = n;
    p.layer = d.layer;
    p.lane.assign(sz(n), 0);
    for (int v = 0; v < n; ++v) p.lane[sz(v)] = std::max(0, d.laneOf[sz(v)]);
    p.height.assign(sz(n), 1.0f);
    p.up.assign(sz(n), {});
    p.down.assign(sz(n), {});
    p.chain.resize(edges.size());
    for (size_t e = 0; e < edges.size(); ++e) {
        const int a = tail(e), b = head(e);
        std::vector<int>& ch = p.chain[e];
        ch.push_back(a);
        for (int l = d.layer[sz(a)] + 1; l < d.layer[sz(b)]; ++l) {
            const int w = static_cast<int>(p.layer.size());
            p.layer.push_back(l);
            p.lane.push_back(p.lane[sz(a)]);
            p.height.push_back(0.35f);
            p.up.emplace_back();
            p.down.emplace_back();
            ch.push_back(w);
        }
        ch.push_back(b);
        for (size_t i = 0; i + 1 < ch.size(); ++i) {
            p.down[sz(ch[i])].push_back(ch[i + 1]);
            p.up[sz(ch[i + 1])].push_back(ch[i]);
        }
    }

    // 5. The first order: a breadth-first walk from the roots, then barycentre sweeps.
    p.order.assign(sz(d.layers), {});
    {
        std::vector<uint8_t> seen(p.layer.size(), 0);
        std::vector<int> q;
        for (int v : topo)
            if (ins[sz(v)].empty()) { q.push_back(v); seen[sz(v)] = 1; }
        for (size_t h = 0; h < q.size(); ++h)
            for (int w : p.down[sz(q[h])])
                if (!seen[sz(w)]) { seen[sz(w)] = 1; q.push_back(w); }
        for (size_t v = 0; v < p.layer.size(); ++v)
            if (!seen[v]) q.push_back(static_cast<int>(v));
        for (int v : q) p.order[sz(p.layer[sz(v)])].push_back(v);
        for (auto& o : p.order)
            std::stable_sort(o.begin(), o.end(), [&](int a, int b) { return p.lane[sz(a)] < p.lane[sz(b)]; });
    }
    d.crossingsBefore = crossingsOf(p);
    std::vector<std::vector<int>> best = p.order;
    int bestCount = d.crossingsBefore;
    std::vector<int> pos(p.layer.size(), 0);
    auto positions = [&] {
        for (const auto& o : p.order)
            for (size_t i = 0; i < o.size(); ++i) pos[sz(o[i])] = static_cast<int>(i);
    };
    for (int s = 0; s < options.sweeps && bestCount > 0; ++s) {
        positions();
        for (int l = 1; l < d.layers; ++l) {
            sortLayer(p, l, pos, true);
            for (size_t i = 0; i < p.order[sz(l)].size(); ++i) pos[sz(p.order[sz(l)][i])] = static_cast<int>(i);
        }
        for (int l = d.layers - 2; l >= 0; --l) {
            sortLayer(p, l, pos, false);
            for (size_t i = 0; i < p.order[sz(l)].size(); ++i) pos[sz(p.order[sz(l)][i])] = static_cast<int>(i);
        }
        const int c = crossingsOf(p);
        if (c < bestCount) {
            bestCount = c;
            best = p.order;
        }
    }
    p.order = best;
    d.crossings = bestCount;

    // 6. Rows: each lane a band as tall as its fullest column, then each vertex pulled towards
    //    its neighbours' middle, never past the vertex above or below it in its band.
    const int laneCount = std::max<int>(1, static_cast<int>(d.lanes.size()));
    std::vector<float> bandHeight(sz(laneCount), 1.0f);
    for (const auto& o : p.order) {
        std::vector<float> h(sz(laneCount), 0.0f);
        for (int v : o) h[sz(p.lane[sz(v)])] += p.height[sz(v)] + 0.25f;
        for (int k = 0; k < laneCount; ++k) bandHeight[sz(k)] = std::max(bandHeight[sz(k)], h[sz(k)]);
    }
    std::vector<float> top(sz(laneCount), 0.0f);
    for (int k = 1; k < laneCount; ++k) top[sz(k)] = top[sz(k - 1)] + bandHeight[sz(k - 1)] + 0.5f;
    std::vector<float> y(p.layer.size(), 0.0f);
    for (const auto& o : p.order) {
        std::vector<float> at(top);
        for (int v : o) {
            y[sz(v)] = at[sz(p.lane[sz(v)])];
            at[sz(p.lane[sz(v)])] += p.height[sz(v)] + 0.25f;
        }
    }
    auto settle = [&](const std::vector<int>& o, const std::vector<float>& want) {
        // Forward: as wanted but below the one above; backward: above the one below and inside the band.
        std::vector<float> nyv(o.size());
        for (size_t i = 0; i < o.size(); ++i) {
            const int v = o[i];
            const int k = p.lane[sz(v)];
            float t = want[i];
            if (i > 0 && p.lane[sz(o[i - 1])] == k) t = std::max(t, nyv[i - 1] + p.height[sz(o[i - 1])] + 0.25f);
            nyv[i] = std::max(t, top[sz(k)]);
        }
        for (size_t i = o.size(); i-- > 0;) {
            const int v = o[i];
            const int k = p.lane[sz(v)];
            float t = std::min(nyv[i], top[sz(k)] + bandHeight[sz(k)] - p.height[sz(v)] - 0.25f);
            if (i + 1 < o.size() && p.lane[sz(o[i + 1])] == k) t = std::min(t, nyv[i + 1] - p.height[sz(v)] - 0.25f);
            nyv[i] = std::max(t, top[sz(k)]);
        }
        for (size_t i = 0; i < o.size(); ++i) y[sz(o[i])] = nyv[i];
    };
    for (int it = 0; it < 8; ++it) {
        const bool fromUp = it % 2 == 0;
        auto pass = [&](int l) {
            const auto& o = p.order[sz(l)];
            std::vector<float> want(o.size());
            for (size_t i = 0; i < o.size(); ++i) {
                const int v = o[i];
                const std::vector<int>& a = fromUp ? p.up[sz(v)] : p.down[sz(v)];
                const std::vector<int>& b = fromUp ? p.down[sz(v)] : p.up[sz(v)];
                const std::vector<int>& nb = a.empty() ? b : a;
                if (nb.empty()) { want[i] = y[sz(v)]; continue; }
                float s = 0.0f;
                for (int u : nb) s += y[sz(u)] + p.height[sz(u)] * 0.5f;
                want[i] = s / static_cast<float>(nb.size()) - p.height[sz(v)] * 0.5f;
            }
            settle(o, want);
        };
        if (fromUp)
            for (int l = 0; l < d.layers; ++l) pass(l);
        else
            for (int l = d.layers - 1; l >= 0; --l) pass(l);
    }

    // 7. Out: rows for nodes (their middle) and wires through the waypoints.
    for (int v = 0; v < n; ++v) d.row[sz(v)] = y[sz(v)] + 0.5f;
    for (int k = 0; k < static_cast<int>(d.lanes.size()); ++k) {
        d.laneTop.push_back(top[sz(k)] - 0.25f);
        d.laneBottom.push_back(top[sz(k)] + bandHeight[sz(k)]);
    }
    for (int k = 0; k < laneCount; ++k) d.rows = std::max(d.rows, top[sz(k)] + bandHeight[sz(k)]);
    for (size_t e = 0; e < edges.size(); ++e) {
        Wire& w = d.wires[e];
        w.edge = static_cast<int>(e);
        w.reversed = flip[e] != 0;
        for (int v : p.chain[e]) w.points.emplace_back(static_cast<float>(p.layer[sz(v)]), y[sz(v)] + p.height[sz(v)] * 0.5f);
        if (w.reversed) std::reverse(w.points.begin(), w.points.end());
    }
    return d;
}
} // namespace

// The layered drawing. With lanes, the order of the lanes is searched too (task 214b): swapping two neighbouring lanes and keeping the
// swap when the lines cross less, a few passes; the start's lane stays on top. A graph of up to 150 nodes only (it lays out once per try).
Drawing layOut(const Graph& graph, const LayoutOptions& options, const Report* report) {
    Drawing best = layOutOnce(graph, options, report);
    if (options.lanes == Lanes::None || best.lanes.size() < 3 || graph.size() > 150 || !options.laneOrder.empty()) return best;
    std::vector<std::string> order = best.lanes;
    for (int pass = 0; pass < 4; ++pass) {
        bool improved = false;
        for (size_t k = 1; k + 1 < order.size(); ++k) {
            std::vector<std::string> trial = order;
            std::swap(trial[k], trial[k + 1]);
            LayoutOptions o = options;
            o.laneOrder = trial;
            Drawing d = layOutOnce(graph, o, report);
            if (d.crossings < best.crossings) {
                best = std::move(d);
                order = best.lanes;
                improved = true;
            }
        }
        if (!improved) break;
    }
    return best;
}

// ---------------------------------------------------------------- the matrix

Matrix dsm(const Graph& graph, const Report& report) {
    Matrix m;
    const size_t n = graph.size();
    std::vector<uint8_t> in(n, 0);
    for (int v : report.order)
        if (sz(v) < n && !in[sz(v)]) { m.order.push_back(v); in[sz(v)] = 1; }
    // The nodes no order reaches go last, by their earliest layer in a drawing.
    const Drawing d = layOut(graph);
    std::vector<int> rest;
    for (size_t v = 0; v < n; ++v)
        if (!in[v]) rest.push_back(static_cast<int>(v));
    std::stable_sort(rest.begin(), rest.end(), [&](int a, int b) { return d.layer[sz(a)] < d.layer[sz(b)]; });
    m.order.insert(m.order.end(), rest.begin(), rest.end());
    std::vector<int> at(n, 0);
    for (size_t i = 0; i < m.order.size(); ++i) at[sz(m.order[i])] = static_cast<int>(i);
    m.cell.assign(n, std::vector<uint8_t>(n, 0));
    for (const Edge& e : graph.edges()) {
        const int r = at[sz(e.to)], c = at[sz(e.from)];
        m.cell[sz(r)][sz(c)] = static_cast<uint8_t>(1 + static_cast<int>(e.kind));
        if (c > r) ++m.above;
    }
    return m;
}

// ---------------------------------------------------------------- the time view

Timeline timeline(const Graph& graph, const Report& report, float unknown) {
    Timeline t;
    const size_t n = graph.size();
    t.bars.assign(n, {});
    std::vector<uint8_t> done(n, 0);
    for (int v : report.critical)
        if (sz(v) < n) t.bars[sz(v)].critical = true;
    for (int v : report.order) {
        if (sz(v) >= n || done[sz(v)]) continue;
        const Node& node = graph.node(v);
        float hardAt = 0.0f, walkAt = std::numeric_limits<float>::max();
        bool anyHard = false, anyMet = false, anyWalk = false;
        float anyBest = std::numeric_limits<float>::max();
        for (int e : graph.in(v)) {
            const Edge& ed = graph.edges()[sz(e)];
            if (!done[sz(ed.from)]) continue;
            const Bar& b = t.bars[sz(ed.from)];
            const float fin = b.start + b.length;
            if (hard(ed.kind)) {
                anyHard = true;
                hardAt = std::max(hardAt, fin);
                anyBest = std::min(anyBest, fin);
                anyMet = true;
            } else {
                anyWalk = true;
                walkAt = std::min(walkAt, fin);
            }
        }
        float start = 0.0f;
        if (anyHard) start = (node.any || node.kind == NodeKind::Or) && anyMet ? anyBest : hardAt;
        if (anyWalk) start = std::max(start, walkAt);
        Bar& b = t.bars[sz(v)];
        b.shown = true;
        b.start = start;
        b.guessed = node.minutes <= 0.0f && node.kind != NodeKind::Start;
        b.length = node.kind == NodeKind::Start ? 0.0f : (node.minutes > 0.0f ? node.minutes : unknown);
        done[sz(v)] = 1;
    }
    const int goal = graph.goal();
    if (goal >= 0 && t.bars[sz(goal)].shown) t.total = t.bars[sz(goal)].start + t.bars[sz(goal)].length;
    else
        for (const Bar& b : t.bars) t.total = std::max(t.total, b.start + b.length);
    return t;
}

// ---------------------------------------------------------------- editing

bool wouldMakeCycle(const Graph& graph, int from, int to, EdgeKind kind, std::vector<int>* loop) {
    if (from < 0 || to < 0 || sz(from) >= graph.size() || sz(to) >= graph.size()) return false;
    if (from == to) {
        if (loop) *loop = { from };
        return true;
    }
    if (!hard(kind)) return false;
    // Does `to` already come before `from` (any path from `to` to `from`, walking ways as drawn)?
    std::vector<int> prev(graph.size(), -2);
    std::vector<int> q{ to };
    prev[sz(to)] = -1;
    for (size_t h = 0; h < q.size(); ++h) {
        const int v = q[h];
        if (v == from) {
            if (loop) {
                loop->clear();
                for (int u = from; u >= 0; u = prev[sz(u)]) loop->push_back(u);
                std::reverse(loop->begin(), loop->end());
            }
            return true;
        }
        for (int e : graph.out(v)) {
            const Edge& ed = graph.edges()[sz(e)];
            if (prev[sz(ed.to)] != -2) continue;
            prev[sz(ed.to)] = v;
            q.push_back(ed.to);
        }
    }
    return false;
}

std::string freeId(const Graph& graph, const std::string& stem) {
    if (graph.find(stem) < 0) return stem;
    for (int i = 2;; ++i) {
        const std::string id = stem + std::to_string(i);
        if (graph.find(id) < 0) return id;
    }
}

namespace {

Graph rebuilt(const Graph& g, int skipNode, int skipEdge, int editEdge, EdgeKind editKind) {
    Graph out;
    out.name = g.name;
    out.goalId = g.goalId;
    out.players = g.players;
    for (int v = 0; v < static_cast<int>(g.size()); ++v)
        if (v != skipNode) out.addNode(g.node(v));
    for (int e = 0; e < static_cast<int>(g.edges().size()); ++e) {
        const Edge& ed = g.edges()[sz(e)];
        if (e == skipEdge || ed.from == skipNode || ed.to == skipNode) continue;
        Edge copy = ed;
        copy.from = out.find(g.node(ed.from).id);
        copy.to = out.find(g.node(ed.to).id);
        if (e == editEdge) copy.kind = editKind;
        out.addEdge(copy);
    }
    if (skipNode >= 0 && out.goalId == g.node(skipNode).id) out.goalId.clear();
    return out;
}

int edgeBetween(const Graph& g, int from, int to, EdgeKind kind) {
    for (int e : g.out(from)) {
        const Edge& ed = g.edges()[sz(e)];
        if (ed.to == to && ed.kind == kind) return e;
    }
    return -1;
}

} // namespace

Graph without(const Graph& graph, int node, int edge) { return rebuilt(graph, node, edge, -1, EdgeKind::Needs); }
Graph withEdgeKind(const Graph& graph, int edge, EdgeKind kind) { return rebuilt(graph, -1, -1, edge, kind); }

std::vector<Fix> fixesFor(const Graph& g, const Report& r) {
    std::vector<Fix> out;
    std::set<std::pair<int, int>> offered; // (kind, node): the same fix once, at its first problem
    auto offer = [&](Fix f) {
        if (!offered.emplace(static_cast<int>(f.kind), f.node * 4096 + f.other).second) return;
        out.push_back(std::move(f));
    };
    for (size_t pi = 0; pi < r.problems.size(); ++pi) {
        const Problem& p = r.problems[pi];
        const int pr = static_cast<int>(pi);
        const std::vector<int>& ns = p.nodes;
        if ((p.code == "used-up-twice" || p.code == "needed-after-use") && ns.size() >= 3) {
            const int item = ns[0], victim = ns[1], first = ns[2];
            const Node& it = g.node(item);
            offer({ FixKind::AddCopy, pr, item, -1, -1, "Add a spare " + it.name() + " (" + std::to_string(it.count + 1) + " in all)" });
            offer({ FixKind::Refill, pr, item, -1, -1, "Make " + quoted(it) + " come back after use" });
            const int e = edgeBetween(g, item, first, EdgeKind::Uses);
            if (e >= 0) offer({ FixKind::KeepIt, pr, item, first, e, quoted(g.node(first)) + " keeps " + quoted(it) + " (needs it, doesn't use it up)" });
            const bool both = sz(first) < r.required.size() && sz(victim) < r.required.size() && r.required[sz(first)] && r.required[sz(victim)];
            if (!both && !wouldMakeCycle(g, victim, first, EdgeKind::Needs))
                offer({ FixKind::DoFirst, pr, victim, first, -1, "Make " + quoted(g.node(first)) + " need " + quoted(g.node(victim)) + " first" });
        } else if (p.code == "key-behind-lock" && ns.size() >= 2) {
            const int lock = ns[0];
            for (size_t k = 1; k < ns.size() && k < 3; ++k)
                offer({ FixKind::MoveKey, pr, ns[k], lock, -1, "Move " + quoted(g.node(ns[k])) + " in front of " + quoted(g.node(lock)) });
            offer({ FixKind::AddKey, pr, -1, lock, -1, "Add a key for " + quoted(g.node(lock)) + " in front of it, instead" });
        } else if (p.code == "lock-no-key" && !ns.empty()) {
            offer({ FixKind::AddKey, pr, -1, ns[0], -1, "Add a key for " + quoted(g.node(ns[0])) });
        } else if (p.code == "cycle" && ns.size() >= 2) {
            // The loop's needs: each step as an edge to take away (up to three).
            int shown = 0;
            for (size_t i = 0; i < ns.size() && shown < 3; ++i) {
                const int a = ns[i], b = ns[(i + 1) % ns.size()];
                for (int e : g.out(a)) {
                    const Edge& ed = g.edges()[sz(e)];
                    if (ed.to != b || !hard(ed.kind)) continue;
                    offer({ FixKind::TakeAway, pr, b, a, e, "Take away: " + quoted(g.node(b)) + " needs " + quoted(g.node(a)) });
                    ++shown;
                    break;
                }
            }
        } else if (p.code == "coop-required") {
            for (int v : ns) offer({ FixKind::OnePlayer, pr, v, -1, -1, "Let one player do " + quoted(g.node(v)) });
        } else if (p.code == "no-use" && !ns.empty()) {
            offer({ FixKind::Optional, pr, ns[0], -1, -1, "Mark " + quoted(g.node(ns[0])) + " as a side quest" });
        } else if (p.code == "never-reached" && !ns.empty()) {
            offer({ FixKind::Remove, pr, ns[0], -1, -1, "Remove " + quoted(g.node(ns[0])) });
            offer({ FixKind::Optional, pr, ns[0], -1, -1, "Mark " + quoted(g.node(ns[0])) + " as a side quest" });
        }
    }
    return out;
}

bool apply(Graph& g, const Fix& f, std::string* error) {
    auto fail = [&](const char* why) {
        if (error) *error = why;
        return false;
    };
    const int n = static_cast<int>(g.size());
    auto okNode = [&](int v) { return v >= 0 && v < n; };
    switch (f.kind) {
    case FixKind::AddCopy:
        if (!okNode(f.node)) return fail("that node is gone");
        g.node(f.node).count = std::max(1, g.node(f.node).count) + 1;
        return true;
    case FixKind::Refill:
        if (!okNode(f.node)) return fail("that node is gone");
        g.node(f.node).refill = true;
        return true;
    case FixKind::Optional:
        if (!okNode(f.node)) return fail("that node is gone");
        g.node(f.node).optional = true;
        return true;
    case FixKind::OnePlayer:
        if (!okNode(f.node)) return fail("that node is gone");
        g.node(f.node).minPlayers = 1;
        return true;
    case FixKind::Remove:
        if (!okNode(f.node)) return fail("that node is gone");
        g = without(g, f.node, -1);
        return true;
    case FixKind::KeepIt:
        if (f.edge < 0 || sz(f.edge) >= g.edges().size()) return fail("that edge is gone");
        g = withEdgeKind(g, f.edge, EdgeKind::Needs);
        return true;
    case FixKind::TakeAway:
        if (f.edge < 0 || sz(f.edge) >= g.edges().size()) return fail("that edge is gone");
        g = without(g, -1, f.edge);
        return true;
    case FixKind::DoFirst: {
        if (!okNode(f.node) || !okNode(f.other)) return fail("that node is gone");
        std::string why;
        if (!g.addEdge(g.node(f.node).id, g.node(f.other).id, EdgeKind::Needs, &why)) return fail("the need could not be added");
        return true;
    }
    case FixKind::MoveKey: {
        // The key's own needs go; it needs what the lock needs instead (not the lock's keys).
        if (!okNode(f.node) || !okNode(f.other)) return fail("that node is gone");
        const std::string key = g.node(f.node).id, lock = g.node(f.other).id;
        std::vector<std::pair<std::string, EdgeKind>> before;
        for (int e : g.in(f.other)) {
            const Edge& ed = g.edges()[sz(e)];
            if (ed.kind == EdgeKind::Unlocks || ed.kind == EdgeKind::Uses) continue;
            before.emplace_back(g.node(ed.from).id, ed.kind);
        }
        Graph next = g;
        for (;;) {
            const int k = next.find(key);
            if (next.in(k).empty()) break;
            next = without(next, -1, next.in(k).front());
        }
        if (before.empty() && next.start() >= 0) before.emplace_back(next.node(next.start()).id, EdgeKind::LeadsTo);
        for (const auto& [id, kind] : before) next.addEdge(id, key, kind == EdgeKind::LeadsTo ? EdgeKind::LeadsTo : EdgeKind::Needs);
        (void)lock;
        g = std::move(next);
        return true;
    }
    case FixKind::AddKey: {
        if (!okNode(f.other)) return fail("that lock is gone");
        const Node& lockNode = g.node(f.other);
        Node key;
        key.id = freeId(g, lockNode.id + "_key");
        key.kind = NodeKind::Key;
        key.label = "Key for " + lockNode.name();
        key.room = lockNode.room;
        key.minutes = 0.2f;
        const std::string lock = lockNode.id;
        std::vector<std::string> before;
        for (int e : g.in(f.other)) {
            const Edge& ed = g.edges()[sz(e)];
            if (ed.kind != EdgeKind::Unlocks && ed.kind != EdgeKind::Uses) before.push_back(g.node(ed.from).id);
        }
        if (before.empty() && g.start() >= 0) before.push_back(g.node(g.start()).id);
        // The new key takes the place of the keys behind the lock (a lock needs every key into it).
        for (;;) {
            const int lk = g.find(lock);
            int drop = -1;
            for (int e : g.in(lk))
                if (g.edges()[sz(e)].kind == EdgeKind::Unlocks || g.edges()[sz(e)].kind == EdgeKind::Uses) drop = e;
            if (drop < 0) break;
            g = without(g, -1, drop);
        }
        if (g.addNode(key) < 0) return fail("could not add the key");
        for (const std::string& id : before) g.addEdge(id, key.id, EdgeKind::Needs);
        g.addEdge(key.id, lock, EdgeKind::Unlocks);
        return true;
    }
    }
    return fail("unknown fix");
}

// ---------------------------------------------------------------- from a generated dungeon

Graph fromLayout(const gen::Layout& l) {
    Graph g;
    if (l.nodes.empty()) return g;
    g.name = l.generator + " " + std::to_string(l.seed);
    const int rooms = static_cast<int>(l.nodes.size());
    auto roomId = [](int i) { return "room" + std::to_string(i); };
    int entrance = 0, boss = -1;
    for (int i = 0; i < rooms; ++i) {
        const gen::Node& rn = l.nodes[sz(i)];
        if (rn.kind == "entrance") entrance = i;
        if (rn.kind == "boss") boss = i;
    }
    if (boss < 0) {
        boss = 0;
        for (int i = 0; i < rooms; ++i)
            if (l.nodes[sz(i)].depth > l.nodes[sz(boss)].depth) boss = i;
    }
    // Key levels from the grid itself: the fewest locked-door levels a walk from the start must
    // pass to reach each cell (the highest door digit on the best path; a minimax search by level).
    const int W = l.width, H = l.height;
    std::vector<int> cellLevel(sz(std::max(0, W * H)), 99);
    glm::ivec2 from = l.startCell;
    if (from.x < 0 || from.y < 0 || from.x >= W || from.y >= H) from = l.nodes[sz(entrance)].cell + l.nodes[sz(entrance)].size / 2;
    if (W > 0 && H > 0 && from.x >= 0 && from.y >= 0 && from.x < W && from.y < H) {
        std::vector<std::vector<int>> bucket(10);
        cellLevel[sz(from.y * W + from.x)] = 0;
        bucket[0].push_back(from.y * W + from.x);
        for (int lv = 0; lv < 10; ++lv)
            for (size_t h = 0; h < bucket[sz(lv)].size(); ++h) {
                const int c = bucket[sz(lv)][h];
                if (cellLevel[sz(c)] != lv) continue;
                const int x = c % W, y = c / W;
                const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
                for (int k = 0; k < 4; ++k) {
                    const int nx = x + dx[k], ny = y + dy[k];
                    const char ch = l.at(nx, ny);
                    if (ch == '#') continue;
                    const int nl = std::max(lv, ch >= '1' && ch <= '9' ? ch - '0' : 0);
                    const int ni = ny * W + nx;
                    if (nl < cellLevel[sz(ni)]) {
                        cellLevel[sz(ni)] = nl;
                        bucket[sz(nl)].push_back(ni);
                    }
                }
            }
    }
    auto levelAt = [&](int x, int y) { return x >= 0 && y >= 0 && x < W && y < H ? cellLevel[sz(y * W + x)] : 99; };
    std::vector<int> roomLevel(sz(rooms), 0);
    for (int i = 0; i < rooms; ++i) {
        const gen::Node& rn = l.nodes[sz(i)];
        int best = 99;
        for (int y = rn.cell.y; y < rn.cell.y + rn.size.y; ++y)
            for (int x = rn.cell.x; x < rn.cell.x + rn.size.x; ++x) best = std::min(best, levelAt(x, y));
        roomLevel[sz(i)] = best == 99 ? rn.keyLevel : best;
    }
    auto cellOf = [&](const glm::vec3& pos) {
        glm::ivec2 best(-1);
        float bestD = std::numeric_limits<float>::max();
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const glm::vec3 c = l.cellPos(x, y);
                const float dd = (c.x - pos.x) * (c.x - pos.x) + (c.z - pos.z) * (c.z - pos.z);
                if (dd < bestD) { bestD = dd; best = { x, y }; }
            }
        return best;
    };

    Node start;
    start.id = "start";
    start.kind = NodeKind::Start;
    start.label = "Way in";
    start.room = roomId(entrance);
    g.addNode(start);
    for (int i = 0; i < rooms; ++i) {
        const gen::Node& rn = l.nodes[sz(i)];
        Node a;
        a.id = roomId(i);
        a.kind = NodeKind::Area;
        a.label = (rn.kind == "entrance" ? std::string("Entrance") : rn.kind == "boss" ? std::string("Boss room") : "Room " + std::to_string(i));
        a.minutes = 0.5f + rn.intensity;
        a.optional = rn.kind != "entrance" && rn.kind != "boss"; // a room is worth a look, never a must by itself
        g.addNode(a);
    }
    g.addEdge("start", roomId(entrance), EdgeKind::LeadsTo);

    // Locks: a link that goes up a key level passes the doors of each level between.
    std::set<int> levels;
    for (const gen::Marker& m : l.markers)
        if ((m.kind == "locked-door" || m.kind == "key") && m.level > 0) levels.insert(m.level);
    std::map<int, std::vector<std::string>> locksOf;
    // Task 214b: the doors that really stand in the layout (the locked-door markers), each placed on the link whose corridor it lies in:
    // from the door's cell, walk out both ways through the corridor until a room is reached. Only doors that stand between two rooms
    // this way are used; a link with none has no door node (before, every link between two key levels got a door node per level,
    // which made doors that no corridor has and "Door ... doesn't help finish" warnings).
    std::map<std::pair<int, int>, std::vector<int>> doorsOn;
    {
        auto isDoorCell = [&](int x, int y) {
            const char ch = l.at(x, y);
            return ch >= '1' && ch <= '9';
        };
        for (const gen::Marker& m : l.markers) {
            if (m.kind != "locked-door" || m.level <= 0) continue;
            const glm::ivec2 dc = cellOf(m.pos);
            if (dc.x < 0 || dc.y < 0 || !isDoorCell(dc.x, dc.y)) continue;
            std::set<int> ends; // the room each side leads to
            bool fine = true;
            const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
            std::set<int> seen;
            seen.insert(dc.y * W + dc.x);
            std::vector<int> sideRooms;
            for (int k = 0; k < 4; ++k) {
                const int sx = dc.x + dx[k], sy = dc.y + dy[k];
                if (sx < 0 || sy < 0 || sx >= W || sy >= H || l.at(sx, sy) == '#' || seen.count(sy * W + sx)) continue;
                std::set<int> roomsHere;
                std::vector<glm::ivec2> stack{ { sx, sy } };
                seen.insert(sy * W + sx);
                int guard = 0;
                while (!stack.empty() && ++guard < 4000) {
                    const glm::ivec2 c = stack.back();
                    stack.pop_back();
                    if (const int at = l.nodeAt(c.x, c.y); at >= 0) {
                        roomsHere.insert(at);
                        continue; // a room: stop there
                    }
                    for (int j = 0; j < 4; ++j) {
                        const int nx = c.x + dx[j], ny = c.y + dy[j];
                        if (nx < 0 || ny < 0 || nx >= W || ny >= H || l.at(nx, ny) == '#' || seen.count(ny * W + nx)) continue;
                        seen.insert(ny * W + nx);
                        stack.push_back({ nx, ny });
                    }
                }
                if (roomsHere.size() != 1) fine = false; // a junction: not one room on this side
                else sideRooms.push_back(*roomsHere.begin());
            }
            if (!fine || sideRooms.size() != 2 || sideRooms[0] == sideRooms[1]) continue;
            const std::pair<int, int> key{ std::min(sideRooms[0], sideRooms[1]), std::max(sideRooms[0], sideRooms[1]) };
            doorsOn[key].push_back(m.level);
        }
        for (auto& [key, lv] : doorsOn) std::sort(lv.begin(), lv.end());
    }
    bool placedAll = !doorsOn.empty();
    for (const int lv : levels) {
        bool any = false;
        for (const auto& [key, lvs] : doorsOn) any = any || std::find(lvs.begin(), lvs.end(), lv) != lvs.end();
        placedAll = placedAll && any;
    }
    for (size_t li = 0; li < l.links.size(); ++li) {
        const gen::Link& k = l.links[li];
        if (k.a < 0 || k.b < 0 || k.a >= rooms || k.b >= rooms) continue;
        int a = k.a, b = k.b;
        int la = roomLevel[sz(a)], lb = roomLevel[sz(b)];
        const auto real = doorsOn.find({ std::min(a, b), std::max(a, b) });
        // The layout's real doors are trusted only when every key level has at least one placed door; else the old guess by room levels.
        const bool known = placedAll;
        std::vector<int> doorLevels;
        if (known) {
            if (real != doorsOn.end()) doorLevels = real->second;
            if (!doorLevels.empty() && la > lb) { // the door chain runs from the end nearer the start
                std::swap(a, b);
                std::swap(la, lb);
            }
        } else if (std::max(la, lb) > 0 && la != lb && !levels.empty()) {
            if (la > lb) {
                std::swap(a, b);
                std::swap(la, lb);
            }
            for (int lv = la + 1; lv <= lb; ++lv)
                if (levels.count(lv)) doorLevels.push_back(lv);
        }
        if (!doorLevels.empty()) {
            std::string prev = roomId(a);
            for (const int lv : doorLevels) {
                Node lock;
                lock.id = freeId(g, "door" + std::to_string(lv) + "_" + std::to_string(a) + "_" + std::to_string(b));
                lock.kind = NodeKind::Lock;
                lock.label = "Door " + std::to_string(lv) + " (" + std::to_string(a) + " to " + std::to_string(b) + ")";
                lock.room = roomId(a);
                lock.minutes = 0.2f;
                g.addNode(lock);
                g.addEdge(prev, lock.id, EdgeKind::LeadsTo);
                locksOf[lv].push_back(lock.id);
                prev = lock.id;
            }
            Edge walk;
            walk.from = g.find(prev);
            walk.to = g.find(roomId(b));
            walk.kind = EdgeKind::LeadsTo;
            walk.oneWay = k.oneWay;
            g.addEdge(walk);
        } else {
            Edge walk;
            walk.from = g.find(roomId(a));
            walk.to = g.find(roomId(b));
            walk.kind = EdgeKind::LeadsTo;
            walk.oneWay = k.oneWay;
            g.addEdge(walk);
        }
    }
    // Keys: in the room they lie in, or the nearest room the key's level can reach (keys often lie in a corridor).
    auto roomOf = [&](const gen::Marker& m, int maxLevel) {
        if (m.node >= 0 && m.node < rooms) return m.node;
        const glm::ivec2 c = cellOf(m.pos);
        if (const int at = l.nodeAt(c.x, c.y); at >= 0) return at;
        int best = -1;
        float bestD = std::numeric_limits<float>::max();
        for (int i = 0; i < rooms; ++i) {
            const gen::Node& rn = l.nodes[sz(i)];
            if (maxLevel >= 0 && roomLevel[sz(i)] > maxLevel) continue;
            const glm::vec3 cHere = l.cellPos(rn.cell.x + rn.size.x / 2, rn.cell.y + rn.size.y / 2);
            const float dd = (cHere.x - m.pos.x) * (cHere.x - m.pos.x) + (cHere.z - m.pos.z) * (cHere.z - m.pos.z);
            if (dd < bestD) { bestD = dd; best = i; }
        }
        return best < 0 ? entrance : best;
    };
    std::map<int, int> keysAt;
    for (const gen::Marker& m : l.markers) {
        if (m.kind != "key" || m.level <= 0) continue;
        const int lv = m.level;
        if (keysAt[lv]++ > 0) {
            g.node(g.find("key" + std::to_string(lv))).count++;
            continue;
        }
        const glm::ivec2 kc = cellOf(m.pos);
        const int room = roomOf(m, levelAt(kc.x, kc.y) >= 99 ? lv - 1 : levelAt(kc.x, kc.y));
        Node key;
        key.id = "key" + std::to_string(lv);
        key.kind = NodeKind::Key;
        key.label = "Key " + std::to_string(lv);
        key.room = roomId(room);
        key.minutes = 0.2f;
        g.addNode(key);
        g.addEdge(roomId(room), key.id, EdgeKind::Needs);
        for (const std::string& lock : locksOf[lv]) g.addEdge(key.id, lock, EdgeKind::Unlocks);
    }
    int chests = 0;
    for (const gen::Marker& m : l.markers) {
        if (m.kind != "chest") continue;
        const int room = roomOf(m, -1);
        Node c;
        c.id = "chest" + std::to_string(++chests);
        c.kind = NodeKind::Item;
        c.label = "Chest " + std::to_string(chests);
        c.room = roomId(room);
        c.optional = true;
        c.minutes = 0.2f;
        g.addNode(c);
        g.addEdge(roomId(room), c.id, EdgeKind::Needs);
    }
    Node goal;
    goal.id = "boss";
    goal.kind = NodeKind::Goal;
    goal.label = "Beat the boss";
    goal.room = roomId(boss);
    goal.minutes = 3.0f;
    g.addNode(goal);
    g.addEdge(roomId(boss), "boss", EdgeKind::Needs);
    g.goalId = "boss";
    return g;
}

} // namespace khy::dep
