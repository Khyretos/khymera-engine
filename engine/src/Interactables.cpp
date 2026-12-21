// Things the player can use, and which one they would use now (task 208,
// khy/Interactables.h, docs/INTERACTION.md).
#include "khy/Interactables.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace khy {

int Interactable::enabledActions() const {
    int n = 0;
    for (const InteractAction& a : actions) n += a.enabled ? 1 : 0;
    return n;
}

std::vector<InteractAction> actionsForTags(const std::vector<std::string>& tags) {
    // Tag -> (event id, verb). Order: what a player most often wants first
    // (a chair is sat on more than carried).
    static const struct {
        const char* tag;
        const char* id;
        const char* verb;
    } kVerbs[] = {
        { "sittable", "sit", "Sit" },      { "drivable", "drive", "Drive" }, { "talkable", "talk", "Talk to" },
        { "openable", "open", "Open" },    { "lightable", "light", "Light" }, { "readable", "read", "Read" },
        { "usable", "use", "Use" },        { "interactable", "use", "Use" }, { "climbable", "climb", "Climb" },
        { "pickup", "pickup", "Pick up" }, { "inventory", "pickup", "Pick up" }, { "garbage", "pickup", "Pick up" },
    };
    std::vector<InteractAction> out;
    for (const auto& v : kVerbs) {
        if (std::find(tags.begin(), tags.end(), v.tag) == tags.end()) continue;
        if (std::any_of(out.begin(), out.end(), [&](const InteractAction& a) { return a.id == v.id; })) continue;
        InteractAction a;
        a.id = v.id;
        a.label = v.verb;
        out.push_back(std::move(a));
    }
    return out;
}

std::string actionText(const InteractAction& action, const std::string& name) {
    if (name.empty()) return action.label;
    // A bare verb ("Pick up", "Sit", "Talk to"): add what it is used on.
    static const char* kBare[] = { "Pick up", "Sit", "Drive", "Talk to", "Open", "Light", "Read", "Use", "Climb", "Fly", "Ring", "Take" };
    for (const char* v : kBare)
        if (action.label == v) return action.label + (action.label == "Sit" ? " on the " : " the ") + name;
    return action.label;
}

// ---------------------------------------------------------------- the list

int Interactables::add(Interactable thing) {
    thing.id = m_next++;
    m_things.push_back(std::move(thing));
    return m_things.back().id;
}

bool Interactables::remove(int id) {
    const auto it = std::find_if(m_things.begin(), m_things.end(), [id](const Interactable& t) { return t.id == id; });
    if (it == m_things.end()) return false;
    m_things.erase(it);
    if (m_focus == id) { m_focus = 0; m_selected = 0; }
    return true;
}

std::vector<uint64_t> Interactables::releaseAll(const std::string& owner) {
    std::vector<uint64_t> handles;
    for (const Interactable& t : m_things)
        if (t.owner == owner && t.user) handles.push_back(t.user);
    if (const Interactable* f = findAny(m_focus); f && f->owner == owner) { m_focus = 0; m_selected = 0; }
    std::erase_if(m_things, [&](const Interactable& t) { return t.owner == owner; });
    for (size_t i = m_offers.size(); i-- > 0;)
        if (m_offers[i].owner == owner) {
            m_offers.erase(m_offers.begin() + std::ptrdiff_t(i));
            m_offerFresh.erase(m_offerFresh.begin() + std::ptrdiff_t(i));
            m_offerKeys.erase(m_offerKeys.begin() + std::ptrdiff_t(i));
        }
    return handles;
}

void Interactables::clear() {
    m_things.clear();
    m_offers.clear();
    m_offerFresh.clear();
    m_offerKeys.clear();
    m_focus = 0;
    m_selected = 0;
}

Interactable* Interactables::find(int id) { return findAny(id); }
const Interactable* Interactables::find(int id) const { return findAny(id); }

Interactable* Interactables::findAny(int id) {
    if (id == 0) return nullptr;
    for (Interactable& t : m_things)
        if (t.id == id) return &t;
    for (Interactable& t : m_offers)
        if (t.id == id) return &t;
    return nullptr;
}

const Interactable* Interactables::findAny(int id) const { return const_cast<Interactables*>(this)->findAny(id); }

size_t Interactables::count(const std::string& owner) const {
    return size_t(std::count_if(m_things.begin(), m_things.end(), [&](const Interactable& t) { return t.owner == owner; }));
}

int Interactables::offer(const std::string& key, Interactable thing) {
    const std::string full = thing.owner + "\x1f" + key;
    for (size_t i = 0; i < m_offers.size(); ++i)
        if (m_offerKeys[i] == full) {
            thing.id = m_offers[i].id; // the same thing as last frame: it keeps its focus and its choice
            m_offers[i] = std::move(thing);
            m_offerFresh[i] = 1;
            return m_offers[i].id;
        }
    thing.id = m_next++;
    m_offers.push_back(std::move(thing));
    m_offerFresh.push_back(1);
    m_offerKeys.push_back(full);
    return m_offers.back().id;
}

void Interactables::age() {
    for (size_t i = m_offers.size(); i-- > 0;) {
        if (m_offerFresh[i]-- > 0) continue; // offered since the last age(): kept one more frame
        if (m_offers[i].id == m_focus) { m_focus = 0; m_selected = 0; }
        m_offers.erase(m_offers.begin() + std::ptrdiff_t(i));
        m_offerFresh.erase(m_offerFresh.begin() + std::ptrdiff_t(i));
        m_offerKeys.erase(m_offerKeys.begin() + std::ptrdiff_t(i));
    }
}

float Interactables::score(const Interactable& t, const Player& p) const {
    if (!t.enabled || t.enabledActions() == 0) return -1.0f;
    // The feet in the box's own space: the distance out of the box sideways,
    // and the height against its bottom and top (world y, the box is upright
    // or near it for everything a player walks up to).
    const glm::mat4 inv = glm::inverse(t.world);
    const glm::vec3 local = glm::vec3(inv * glm::vec4(p.feet, 1.0f)) - t.center;
    // Scale back to metres: a model drawn at scale 2 has a box twice as big.
    const glm::vec3 axisLen(glm::length(glm::vec3(t.world[0])), glm::length(glm::vec3(t.world[1])), glm::length(glm::vec3(t.world[2])));
    const glm::vec3 out = glm::max(glm::abs(local) - t.half, glm::vec3(0.0f)) * axisLen;
    const glm::vec3 c = t.worldCenter();
    const float halfH = std::abs(t.half.y) * axisLen.y;
    // Sideways only (x and z of the box); the height is its own test.
    const float d = std::sqrt(out.x * out.x + out.z * out.z);
    if (t.inReach) return d + 1e-4f; // the game's own test said so
    if (d > t.reach) return -1.0f;
    const float bottom = c.y - halfH, top = c.y + halfH;
    if (bottom - p.feet.y > t.above || p.feet.y - top > t.below) return -1.0f;
    glm::vec3 to = c - p.feet;
    to.y = 0.0f;
    const float dist = glm::length(to);
    glm::vec3 f(p.facing.x, 0.0f, p.facing.z);
    float facing = 1.0f;
    if (glm::length(f) > 1e-4f && dist > 1e-4f) facing = glm::dot(to / dist, glm::normalize(f));
    if (d > m_tuning.close && facing < m_tuning.minFacing) return -1.0f;
    float looked = 0.0f; // 0 straight where the camera looks .. 2 behind it
    if (m_tuning.lookWeight > 0.0f) {
        const glm::vec3 l(p.look.x, 0.0f, p.look.z);
        if (glm::length(l) > 1e-4f && dist > 1e-4f) looked = 1.0f - glm::dot(to / dist, glm::normalize(l));
    }
    return std::max(0.0f, d + m_tuning.facingWeight * (1.0f - facing) + m_tuning.lookWeight * looked) + 1e-4f;
}

int Interactables::updateFocus(const Player& p) {
    int best = 0;
    float bestScore = 1e9f;
    int bestPriority = -1 << 30;
    float current = -1.0f;
    auto consider = [&](const Interactable& t) {
        const float s = score(t, p);
        if (s < 0.0f) return;
        if (t.id == m_focus) current = s;
        if (t.priority > bestPriority || (t.priority == bestPriority && s < bestScore)) {
            best = t.id;
            bestScore = s;
            bestPriority = t.priority;
        }
    };
    for (const Interactable& t : m_things) consider(t);
    for (const Interactable& t : m_offers) consider(t);
    // The one in focus stays while another is only a little better.
    if (current >= 0.0f && best != m_focus) {
        const Interactable* f = findAny(m_focus);
        if (f && f->priority == bestPriority && current <= bestScore + m_tuning.keep) best = m_focus;
    }
    if (best != m_focus) {
        m_focus = best;
        m_selected = 0;
    }
    // The choice on an enabled action (the list may have changed).
    if (const Interactable* f = focused()) {
        const int n = int(f->actions.size());
        if (m_selected >= n) m_selected = 0;
        for (int k = 0; k < n && !f->actions[size_t(m_selected)].enabled; ++k) m_selected = (m_selected + 1) % n;
    }
    return m_focus;
}

const Interactable* Interactables::focused() const { return findAny(m_focus); }

const InteractAction* Interactables::chosen() const {
    const Interactable* f = focused();
    if (!f || m_selected < 0 || size_t(m_selected) >= f->actions.size()) return nullptr;
    const InteractAction& a = f->actions[size_t(m_selected)];
    return a.enabled ? &a : nullptr;
}

void Interactables::scroll(int step) {
    const Interactable* f = focused();
    if (!f || f->enabledActions() < 2 || step == 0) return;
    const int n = int(f->actions.size());
    const int dir = step > 0 ? 1 : -1;
    for (int s = 0; s < std::abs(step); ++s) {
        int k = m_selected;
        for (int tries = 0; tries < n; ++tries) {
            k = ((k + dir) % n + n) % n;
            if (f->actions[size_t(k)].enabled) break;
        }
        m_selected = k;
    }
}

// ---------------------------------------------------------------- the outline

std::vector<glm::vec2> outlineHull(const glm::mat4& viewProj, const glm::vec2& viewport, const glm::mat4& world, const glm::vec3& center,
                                   const glm::vec3& half, float pad) {
    std::vector<glm::vec2> pts;
    pts.reserve(8);
    const glm::mat4 m = viewProj * world;
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 corner = center + glm::vec3((i & 1) ? half.x : -half.x, (i & 2) ? half.y : -half.y, (i & 4) ? half.z : -half.z);
        const glm::vec4 clip = m * glm::vec4(corner, 1.0f);
        if (clip.w <= 1e-3f) return {};
        const glm::vec2 ndc = glm::vec2(clip) / clip.w;
        pts.emplace_back((ndc.x * 0.5f + 0.5f) * viewport.x, (ndc.y * 0.5f + 0.5f) * viewport.y);
    }
    // Andrew's monotone chain (the textbook convex hull), counter-clockwise on screen.
    std::sort(pts.begin(), pts.end(), [](const glm::vec2& a, const glm::vec2& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    auto cross = [](const glm::vec2& o, const glm::vec2& a, const glm::vec2& b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
    std::vector<glm::vec2> hull(16);
    size_t k = 0;
    for (const glm::vec2& p : pts) {
        while (k >= 2 && cross(hull[k - 2], hull[k - 1], p) <= 0.0f) --k;
        hull[k++] = p;
    }
    for (size_t i = pts.size() - 1, lower = k + 1; i-- > 0;) {
        while (k >= lower && cross(hull[k - 2], hull[k - 1], pts[i]) <= 0.0f) --k;
        hull[k++] = pts[i];
    }
    hull.resize(k > 1 ? k - 1 : k);
    if (pad != 0.0f && hull.size() >= 3) {
        glm::vec2 mid(0.0f);
        for (const glm::vec2& p : hull) mid += p;
        mid /= float(hull.size());
        for (glm::vec2& p : hull) {
            const glm::vec2 d = p - mid;
            const float l = glm::length(d);
            if (l > 1e-3f) p += d / l * pad;
        }
    }
    return hull;
}

} // namespace khy
