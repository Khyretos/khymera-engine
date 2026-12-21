#include "khy/HudLayout.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>

namespace khy {

const char* HudLayout::shapeName(HudShape shape) { return shape == HudShape::Portrait ? "portrait" : "landscape"; }

HudPlacement HudLayout::placement(HudShape shape, const std::string& id) const {
    const auto& m = m_shapes[index(shape)];
    const auto it = m.find(id);
    return it == m.end() ? HudPlacement{} : it->second;
}

void HudLayout::set(HudShape shape, const std::string& id, HudPlacement placement) {
    if (!std::isfinite(placement.offset.x) || !std::isfinite(placement.offset.y)) placement.offset = glm::vec2(0.0f);
    placement.scale = std::isfinite(placement.scale) ? std::clamp(placement.scale, kMinScale, kMaxScale) : 1.0f;
    auto& m = m_shapes[index(shape)];
    const auto it = m.find(id);
    if (placement.isDefault()) {
        if (it == m.end()) return;
        m.erase(it);
    } else if (it != m.end() && it->second == placement) {
        return;
    } else {
        m[id] = placement;
    }
    ++m_revision;
}

void HudLayout::moveBy(HudShape shape, const std::string& id, const glm::vec2& delta) {
    HudPlacement p = placement(shape, id);
    p.offset += delta;
    set(shape, id, p);
}

void HudLayout::scaleBy(HudShape shape, const std::string& id, float factor) {
    HudPlacement p = placement(shape, id);
    p.scale *= factor;
    set(shape, id, p);
}

void HudLayout::setHidden(HudShape shape, const std::string& id, bool hidden) {
    HudPlacement p = placement(shape, id);
    p.hidden = hidden;
    set(shape, id, p);
}

void HudLayout::reset(HudShape shape) {
    auto& m = m_shapes[index(shape)];
    if (m.empty()) return;
    m.clear();
    ++m_revision;
}

void HudLayout::placedBox(const HudPlacement& placement, const glm::vec2& lo, const glm::vec2& hi, float shortSide, glm::vec2& outLo,
                          glm::vec2& outHi) {
    const glm::vec2 mid = (lo + hi) * 0.5f + placement.offset * shortSide;
    const glm::vec2 half = (hi - lo) * 0.5f * placement.scale;
    outLo = mid - half;
    outHi = mid + half;
}

glm::vec2 HudLayout::keepOnScreen(const glm::vec2& lo, const glm::vec2& hi, const glm::vec2& screen) {
    glm::vec2 move(0.0f);
    for (int a = 0; a < 2; ++a) {
        if (hi[a] - lo[a] >= screen[a]) move[a] = -lo[a]; // bigger than the screen: its start on the edge
        else if (lo[a] < 0.0f) move[a] = -lo[a];
        else if (hi[a] > screen[a]) move[a] = screen[a] - hi[a];
    }
    return move;
}

glm::vec2 HudLayout::keepClear(const glm::vec2& lo, const glm::vec2& hi, const glm::vec2& screen, const glm::vec2& viewBand) {
    const float top = std::clamp(std::min(viewBand.x, viewBand.y), 0.0f, 1.0f) * screen.y;
    const float bottom = std::clamp(std::max(viewBand.x, viewBand.y), 0.0f, 1.0f) * screen.y;
    if (hi.y <= top || lo.y >= bottom || bottom <= top) return glm::vec2(0.0f);
    const float h = hi.y - lo.y;
    const bool fitsTop = h <= top, fitsBottom = h <= screen.y - bottom;
    const float up = top - hi.y;         // to end on the band's top (negative)
    const float down = bottom - lo.y;    // to start on its bottom (positive)
    const bool nearerTop = -up <= down;
    if (fitsTop && (nearerTop || !fitsBottom)) return glm::vec2(0.0f, up);
    if (fitsBottom) return glm::vec2(0.0f, down);
    // Fits neither band: against the nearer edge of the screen.
    return glm::vec2(0.0f, nearerTop ? -lo.y : screen.y - hi.y);
}

glm::vec2 HudLayout::keepApart(const Box& box, const std::vector<Box>& others, const glm::vec2& screen, float gap) {
    const auto clear = [&](const glm::vec2& move) {
        const Box b{ box.lo + move, box.hi + move };
        if (b.lo.x < -0.5f || b.lo.y < -0.5f || b.hi.x > screen.x + 0.5f || b.hi.y > screen.y + 0.5f) return false;
        for (const Box& o : others)
            if (overlaps(b, Box{ o.lo - glm::vec2(gap), o.hi + glm::vec2(gap) })) return false;
        return true;
    };
    if (clear(glm::vec2(0.0f))) return glm::vec2(0.0f);
    // The four spots beside a box `o` for the box moved by `from` already.
    const auto beside = [&](const Box& o, const glm::vec2& from, std::vector<glm::vec2>& out) {
        out.push_back(glm::vec2(o.lo.x - gap - box.hi.x, from.y)); // left of it
        out.push_back(glm::vec2(o.hi.x + gap - box.lo.x, from.y)); // right of it
        out.push_back(glm::vec2(from.x, o.lo.y - gap - box.hi.y)); // above it
        out.push_back(glm::vec2(from.x, o.hi.y + gap - box.lo.y)); // below it
    };
    std::vector<glm::vec2> first;
    for (const Box& o : others)
        if (overlaps(Box{ box.lo, box.hi }, Box{ o.lo - glm::vec2(gap), o.hi + glm::vec2(gap) })) beside(o, glm::vec2(0.0f), first);
    glm::vec2 best(0.0f);
    float bestLength = -1.0f;
    const auto offer = [&](const glm::vec2& move) {
        const float length = glm::length(move);
        if ((bestLength < 0.0f || length < bestLength) && clear(move)) {
            best = move;
            bestLength = length;
        }
    };
    for (const glm::vec2& m : first) offer(m);
    // Pushed off one onto another: a second push, off the box it lands on.
    for (const glm::vec2& m : first) {
        const Box moved{ box.lo + m, box.hi + m };
        std::vector<glm::vec2> second;
        for (const Box& o : others)
            if (overlaps(moved, Box{ o.lo - glm::vec2(gap), o.hi + glm::vec2(gap) })) beside(o, m, second);
        for (const glm::vec2& n : second) offer(n);
    }
    return bestLength < 0.0f ? glm::vec2(0.0f) : best;
}

std::vector<glm::vec2> HudLayout::placeChips(const std::vector<Box>& boxes, const std::vector<glm::vec2>& sizes, const glm::vec2& screen,
                                             float gap) {
    std::vector<glm::vec2> out;
    std::vector<Box> placed;
    for (size_t i = 0; i < boxes.size(); ++i) {
        const Box& b = boxes[i];
        const glm::vec2 size = i < sizes.size() ? sizes[i] : glm::vec2(0.0f);
        const glm::vec2 spots[] = { { b.lo.x, b.lo.y - size.y - gap },         { b.lo.x, b.hi.y + gap },
                                    { b.hi.x - size.x, b.lo.y - size.y - gap }, { b.hi.x - size.x, b.hi.y + gap },
                                    { b.lo.x + gap, b.lo.y + gap } };
        const auto onScreen = [&](const glm::vec2& at) {
            return at.x >= -0.5f && at.y >= -0.5f && at.x + size.x <= screen.x + 0.5f && at.y + size.y <= screen.y + 0.5f;
        };
        const auto clear = [&](const glm::vec2& at) {
            const Box chip{ at - glm::vec2(gap), at + size + glm::vec2(gap) };
            for (const Box& c : placed)
                if (overlaps(chip, c)) return false;
            for (size_t j = 0; j < boxes.size(); ++j)
                if (j != i && overlaps(chip, boxes[j])) return false;
            return true;
        };
        glm::vec2 pick = spots[0];
        bool found = false, any = false;
        for (const glm::vec2& at : spots) {
            if (!onScreen(at)) continue;
            if (!any) { pick = at; any = true; }
            if (clear(at)) {
                pick = at;
                found = true;
                break;
            }
        }
        if (!found && !any) pick = glm::clamp(spots[0], glm::vec2(0.0f), glm::max(screen - size, glm::vec2(0.0f)));
        out.push_back(pick);
        placed.push_back(Box{ pick, pick + size });
    }
    return out;
}

nlohmann::json HudLayout::save() const {
    nlohmann::json j = nlohmann::json::object();
    for (HudShape shape : { HudShape::Landscape, HudShape::Portrait }) {
        const auto& m = m_shapes[index(shape)];
        if (m.empty()) continue;
        nlohmann::json s = nlohmann::json::object();
        for (const auto& [id, p] : m) s[id] = { { "x", p.offset.x }, { "y", p.offset.y }, { "scale", p.scale }, { "hidden", p.hidden } };
        j[shapeName(shape)] = std::move(s);
    }
    return j;
}

bool HudLayout::load(const nlohmann::json& j) {
    m_shapes[0].clear();
    m_shapes[1].clear();
    ++m_revision;
    if (!j.is_object()) return false;
    for (HudShape shape : { HudShape::Landscape, HudShape::Portrait }) {
        const auto s = j.find(shapeName(shape));
        if (s == j.end() || !s->is_object()) continue;
        for (const auto& [id, e] : s->items()) {
            if (id.empty() || !e.is_object()) continue;
            HudPlacement p;
            auto num = [&](const char* key, float& out) {
                if (const auto v = e.find(key); v != e.end() && v->is_number()) out = v->get<float>();
            };
            num("x", p.offset.x);
            num("y", p.offset.y);
            num("scale", p.scale);
            if (const auto h = e.find("hidden"); h != e.end() && h->is_boolean()) p.hidden = h->get<bool>();
            set(shape, id, p);
        }
    }
    return true;
}

} // namespace khy
