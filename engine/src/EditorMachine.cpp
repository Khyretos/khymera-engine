// Credit: hierarchical states, parallel (orthogonal) regions and history are D. Harel 1987, "Statecharts: a
// visual formalism for complex systems" (Science of Computer Programming 8(3), doi:10.1016/0167-6423(87)90035-9);
// the behaviour tree conditions and blackboard are M. Colledanchise and P. Ogren 2018, "Behavior Trees in Robotics
// and AI: An Introduction" (arXiv:1709.00084). Idea only, nothing copied.
#include "khy/EditorMachine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <utility>

namespace khy::editor {
namespace {

using fsm::Kind;
using fsm::StateId;

struct Builder {
    const fsm::Definition& def;
    const std::function<float(const std::string&)>& textWidth;
    float line;
    std::vector<StateBox>& boxes;
    std::vector<glm::vec2> rel; // per state: top left inside its parent's box

    float width(const std::string& s) const { return textWidth ? textWidth(s) : float(s.size()) * line * 0.5f; }

    glm::vec2 measure(StateId s) {
        const fsm::State& st = def.state(s);
        StateBox& b = boxes[size_t(s)];
        b.state = s;
        if (st.children.empty() && s != fsm::kRoot) { // a leaf: its name, and a line for its clip and time
            float w = width(st.name) + line * 2.6f;
            if (!st.anim.empty()) w = std::max(w, width(st.anim) + line * 2.0f);
            // G158: a line each for its animation layer (with room for the live weight bar) and its behaviour tree.
            float h = line * 2.6f;
            if (st.layer.index >= 0) {
                h += line * 1.2f;
                w = std::max(w, width("layer 00  " + (st.layer.mask.empty() ? std::string() : st.layer.mask.front())) * 0.8f + line * 2.0f);
            }
            if (!st.behaviour.empty()) {
                h += line * 0.9f;
                w = std::max(w, width(st.behaviour + "  running") * 0.8f + line * 2.0f);
            }
            b.size = glm::vec2(std::max(w, line * 6.5f), h);
            b.header = 0.0f;
            return b.size;
        }
        std::vector<glm::vec2> sizes;
        sizes.reserve(st.children.size());
        for (StateId c : st.children) sizes.push_back(measure(c));
        const size_t n = sizes.size();
        const bool parallel = st.kind == Kind::Parallel;
        size_t cols = n;
        if (!parallel && n > 3) cols = std::min(n, size_t(std::ceil(std::sqrt(double(n) * 2.0)))); // wider than tall: the panel is wide
        cols = std::max<size_t>(cols, 1);
        const size_t rows = n == 0 ? 0 : (n + cols - 1) / cols;
        std::vector<float> colW(cols, 0.0f), rowH(rows, 0.0f);
        for (size_t i = 0; i < n; ++i) {
            colW[i % cols] = std::max(colW[i % cols], sizes[i].x);
            rowH[i / cols] = std::max(rowH[i / cols], sizes[i].y);
        }
        // Room between boxes for the arrows and their labels; regions sit closer (a dashed line between).
        // Room between boxes for the arrows and the longest label between these children.
        float longest = 0.0f;
        for (const fsm::Transition& t : def.transitions()) {
            if (t.from == t.to || t.to == fsm::kNoState || t.from == fsm::kRoot) continue;
            const bool fromHere = def.state(t.from).parent == s, toHere = def.state(t.to).parent == s;
            if (fromHere || toHere) longest = std::max(longest, width(transitionLabel(def, t)));
        }
        const float gapX = parallel ? line * 1.4f : std::clamp(longest + line * 2.0f, line * 4.0f, line * 18.0f);
        const float gapY = line * 2.6f;
        const float pad = line * 0.9f;
        const bool root = s == fsm::kRoot;
        b.header = root ? 0.0f : line * 1.5f;
        float top = root ? line * 2.0f : b.header + line * 1.4f; // room for "from anywhere" stubs over the first row
        if (!root) top += (st.layer.index >= 0 ? line * 1.2f : 0.0f) + (!st.behaviour.empty() ? line * 0.9f : 0.0f); // G158 badges
        float contentW = 0.0f, contentH = 0.0f;
        for (size_t c = 0; c < cols; ++c) contentW += colW[c] + (c ? gapX : 0.0f);
        for (size_t r = 0; r < rows; ++r) contentH += rowH[r] + (r ? gapY : 0.0f);
        const float titleW = root ? 0.0f : width(st.name) + line * 4.5f;
        b.size = glm::vec2(std::max({ contentW + pad * 2.0f, titleW, line * 7.0f }), top + contentH + pad + (n == 0 ? line : 0.0f));
        // Children centred in their cells, the grid centred in the box.
        const float startX = (b.size.x - contentW) * 0.5f;
        float y = top;
        for (size_t r = 0; r < rows; ++r) {
            float x = startX;
            for (size_t c = 0; c < cols; ++c) {
                const size_t i = r * cols + c;
                if (i < n) rel[size_t(st.children[i])] = glm::vec2(x + (colW[c] - sizes[i].x) * 0.5f, y + (rowH[r] - sizes[i].y) * 0.5f);
                x += colW[c] + gapX;
            }
            y += rowH[r] + gapY;
        }
        return b.size;
    }

    void place(StateId s, glm::vec2 at) {
        boxes[size_t(s)].pos = at;
        for (StateId c : def.state(s).children) place(c, at + rel[size_t(c)]);
    }
};

float segmentDistance(glm::vec2 p, glm::vec2 a, glm::vec2 b) {
    const glm::vec2 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    const float t = len2 > 0.0f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - (a + ab * t));
}

std::string number(double v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%g", v);
    return buf;
}

} // namespace

MachineLayout layoutMachine(const fsm::Definition& def, const std::function<float(const std::string&)>& textWidth, float line) {
    MachineLayout out;
    out.line = line;
    if (def.stateCount() == 0) return out;
    out.boxes.resize(def.stateCount());
    Builder b{ def, textWidth, line, out.boxes, std::vector<glm::vec2>(def.stateCount(), glm::vec2(0.0f)) };
    out.size = b.measure(fsm::kRoot);
    b.place(fsm::kRoot, glm::vec2(0.0f));
    return out;
}

StateId stateAt(const MachineLayout& layout, const fsm::Definition& def, glm::vec2 p) {
    const StateBox* root = layout.box(fsm::kRoot);
    if (!root || !root->contains(p)) return fsm::kNoState;
    StateId at = fsm::kRoot;
    for (bool deeper = true; deeper;) {
        deeper = false;
        for (StateId c : def.state(at).children)
            if (const StateBox* b = layout.box(c); b && b->contains(p)) {
                at = c;
                deeper = true;
                break;
            }
    }
    return at;
}

glm::vec2 boxExit(const StateBox& box, glm::vec2 inside, glm::vec2 outside) {
    const glm::vec2 d = outside - inside;
    const glm::vec2 lo = box.pos, hi = box.pos + box.size;
    float t = 1.0f;
    if (d.x > 0.0f) t = std::min(t, (hi.x - inside.x) / d.x);
    if (d.x < 0.0f) t = std::min(t, (lo.x - inside.x) / d.x);
    if (d.y > 0.0f) t = std::min(t, (hi.y - inside.y) / d.y);
    if (d.y < 0.0f) t = std::min(t, (lo.y - inside.y) / d.y);
    return inside + d * std::clamp(t, 0.0f, 1.0f);
}

std::vector<MachineArrow> machineArrows(const fsm::Definition& def, const MachineLayout& layout) {
    std::vector<MachineArrow> out;
    const float line = layout.line;
    const auto& ts = def.transitions();
    // Arrows between the same two states share the space side by side.
    std::map<std::pair<StateId, StateId>, std::vector<int>> pairs;
    std::map<StateId, int> anywhere, selfs, pops;
    for (size_t i = 0; i < ts.size(); ++i) {
        const fsm::Transition& t = ts[i];
        if (t.op == fsm::Op::Pop || t.to == fsm::kNoState || t.from == fsm::kRoot || t.from == t.to) continue;
        pairs[{ std::min(t.from, t.to), std::max(t.from, t.to) }].push_back(int(i));
    }
    for (size_t i = 0; i < ts.size(); ++i) {
        const fsm::Transition& t = ts[i];
        const StateBox* A = layout.box(t.from);
        const StateBox* B = layout.box(t.to);
        MachineArrow a;
        a.transition = int(i);
        if (t.op == fsm::Op::Pop || t.to == fsm::kNoState) {
            if (!A) continue;
            const int k = pops[t.from]++;
            a.shape = MachineArrow::Shape::Pop;
            a.a = glm::vec2(A->pos.x + A->size.x, A->pos.y + A->size.y * 0.5f + float(k) * line * 1.1f);
            a.b = a.a + glm::vec2(line * 1.8f, 0.0f);
            a.label = a.b + glm::vec2(line * 0.3f, -line * 0.5f);
        } else if (t.from == fsm::kRoot) {
            if (!B) continue;
            const int k = anywhere[t.to]++;
            a.shape = MachineArrow::Shape::Anywhere;
            a.b = glm::vec2(B->pos.x + B->size.x * 0.5f + float(k) * line * 1.2f, B->pos.y);
            a.a = a.b - glm::vec2(0.0f, line * 1.2f);
            a.label = a.a + glm::vec2(line * 0.35f, -line * 0.15f);
        } else if (t.from == t.to) {
            if (!A) continue;
            const int k = selfs[t.from]++;
            a.shape = MachineArrow::Shape::Self;
            const float shift = float(k) * line * 0.9f;
            a.a = glm::vec2(A->pos.x + A->size.x * 0.75f - shift, A->pos.y);
            a.b = glm::vec2(A->pos.x + A->size.x, A->pos.y + std::min(A->size.y * 0.4f, line * 1.4f) + shift);
            a.label = glm::vec2(A->pos.x + A->size.x + line * 0.3f, A->pos.y - line * 0.9f - shift);
        } else {
            if (!A || !B) continue;
            const auto& group = pairs[{ std::min(t.from, t.to), std::max(t.from, t.to) }];
            const int n = int(group.size());
            const int k = int(std::find(group.begin(), group.end(), int(i)) - group.begin());
            // Side by side across the line from the lower id's state to the higher's.
            const StateBox* lo = t.from < t.to ? A : B;
            const StateBox* hi = t.from < t.to ? B : A;
            glm::vec2 dir = hi->centre() - lo->centre();
            const float len = glm::length(dir);
            dir = len > 1e-4f ? dir / len : glm::vec2(1.0f, 0.0f);
            const glm::vec2 side(-dir.y, dir.x);
            const glm::vec2 off = side * ((float(k) - float(n - 1) * 0.5f) * line * 1.3f);
            glm::vec2 ca = A->centre() + off, cb = B->centre() + off;
            if (def.isAncestor(t.from, t.to)) { // into a child, from its parent's band
                a.a = glm::vec2(std::clamp(cb.x, A->pos.x + line, A->pos.x + A->size.x - line), A->pos.y + A->header);
                a.b = boxExit(*B, cb, a.a);
            } else if (def.isAncestor(t.to, t.from)) { // out to the parent: up to its band
                a.b = glm::vec2(std::clamp(ca.x, B->pos.x + line, B->pos.x + B->size.x - line), B->pos.y + B->header);
                a.a = boxExit(*A, ca, a.b);
            } else {
                // A straight line that would cross another box bends around it (over, or under for the way back).
                bool crosses = false;
                for (size_t box = 1; box < layout.boxes.size() && !crosses; ++box) {
                    const StateId o = StateId(box);
                    if (def.isAncestor(o, t.from) || def.isAncestor(o, t.to) || def.isAncestor(t.from, o) || def.isAncestor(t.to, o)) continue;
                    for (int q = 1; q < 16 && !crosses; ++q) crosses = layout.boxes[box].contains(ca + (cb - ca) * (float(q) / 16.0f));
                }
                if (crosses) {
                    const glm::vec2 d = cb - ca;
                    glm::vec2 around(-d.y, d.x);
                    around = glm::length(around) > 1e-4f ? glm::normalize(around) : glm::vec2(0.0f, -1.0f);
                    if (around.y > 0.0f) around = -around; // over the boxes when going right
                    if (t.from > t.to) around = -around; // the way back goes under
                    a.bend = around * (glm::length(d) * 0.3f + line * 1.5f);
                    const glm::vec2 ctrl = (ca + cb) * 0.5f + a.bend;
                    a.a = boxExit(*A, ca, ctrl);
                    a.b = boxExit(*B, cb, ctrl);
                    a.label = a.a * 0.25f + ctrl * 0.5f + a.b * 0.25f;
                    out.push_back(a);
                    continue;
                }
                a.a = boxExit(*A, ca, cb);
                a.b = boxExit(*B, cb, ca);
            }
            a.label = (a.a + a.b) * 0.5f;
        }
        out.push_back(a);
    }
    return out;
}

void selfLoopControls(const MachineArrow& a, glm::vec2& c1, glm::vec2& c2) {
    const float l = std::max(glm::length(a.b - a.a) * 1.2f, 8.0f);
    c1 = a.a + glm::vec2(0.0f, -l);
    c2 = a.b + glm::vec2(l, 0.0f);
}

glm::vec2 bendControl(const MachineArrow& a) {
    // The quadratic's control point: its middle (the label) is a quarter of each end and half of it.
    return (a.label - 0.25f * a.a - 0.25f * a.b) * 2.0f;
}

float arrowDistance(const MachineArrow& arrow, glm::vec2 p) {
    if (arrow.shape == MachineArrow::Shape::Line && glm::length(arrow.bend) > 0.0f) {
        const glm::vec2 c = bendControl(arrow);
        float best = std::numeric_limits<float>::max();
        glm::vec2 prev = arrow.a;
        for (int i = 1; i <= 16; ++i) {
            const float t = float(i) / 16.0f, u = 1.0f - t;
            const glm::vec2 q = u * u * arrow.a + 2.0f * u * t * c + t * t * arrow.b;
            best = std::min(best, segmentDistance(p, prev, q));
            prev = q;
        }
        return best;
    }
    if (arrow.shape != MachineArrow::Shape::Self) return segmentDistance(p, arrow.a, arrow.b);
    glm::vec2 c1, c2;
    selfLoopControls(arrow, c1, c2);
    float best = std::numeric_limits<float>::max();
    glm::vec2 prev = arrow.a;
    for (int i = 1; i <= 16; ++i) {
        const float t = float(i) / 16.0f, u = 1.0f - t;
        const glm::vec2 q = u * u * u * arrow.a + 3.0f * u * u * t * c1 + 3.0f * u * t * t * c2 + t * t * t * arrow.b;
        best = std::min(best, segmentDistance(p, prev, q));
        prev = q;
    }
    return best;
}

std::string transitionLabel(const fsm::Definition& def, const fsm::Transition& t) {
    // "see", "see if armed", "when hp < 30", "when playerNear and armed", "after 1.5 s".
    std::vector<std::string> guard;
    const fsm::Guard& g = t.guard;
    if (!g.key.empty()) {
        if (g.hasOp)
            guard.push_back(g.key + " " + ai::btOpName(g.op) + " " + ai::Blackboard::text(g.value));
        else
            guard.push_back(g.expected ? g.key : "not " + g.key);
    }
    if (!g.condition.empty()) guard.push_back(g.condition.rfind("lua#", 0) == 0 ? std::string("(a function)") : g.condition);
    if (g.fn) guard.push_back("(C++)");
    std::string out;
    const bool event = t.event >= 0 && size_t(t.event) < def.eventCount();
    if (event) out = def.eventName(t.event);
    for (size_t i = 0; i < guard.size(); ++i) out += (i == 0 ? (event ? " if " : "when ") : " and ") + guard[i];
    if (g.after > 0.0f) out += (out.empty() ? "after " : ", after ") + number(double(g.after)) + " s";
    return out.empty() ? std::string("at once") : out;
}

int transitionKind(const fsm::Transition& t) {
    if (t.event >= 0) return 0;
    if (!t.guard.key.empty() || !t.guard.condition.empty() || t.guard.fn) return 1;
    return t.guard.after > 0.0f ? 2 : 1;
}

std::vector<int> transitionsTaken(const fsm::Definition& def, const std::vector<uint8_t>& before, const std::vector<uint8_t>& after) {
    auto on = [](const std::vector<uint8_t>& v, StateId s) { return s == fsm::kRoot || (s >= 0 && size_t(s) < v.size() && v[size_t(s)] != 0); };
    std::vector<int> out;
    const auto& ts = def.transitions();
    for (size_t i = 0; i < ts.size(); ++i) {
        const fsm::Transition& t = ts[i];
        if (!on(before, t.from)) continue;
        if (t.op == fsm::Op::Pop || t.to == fsm::kNoState) {
            if (t.from != fsm::kRoot && !on(after, t.from)) out.push_back(int(i));
            continue;
        }
        if (on(after, t.to) && !on(before, t.to)) out.push_back(int(i));
    }
    return out;
}

} // namespace khy::editor
