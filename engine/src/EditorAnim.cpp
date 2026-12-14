#include "khy/EditorAnim.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <utility>

namespace khy::editor {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

void addRows(AnimPlayer& player, AnimState& s, int layer, int depth, int parent, float shows, float mix, std::vector<AnimRow>& out) {
    AnimRow r;
    r.state = s.id();
    r.layer = layer;
    r.depth = depth;
    r.parent = parent;
    r.kind = s.kind();
    const std::string clip = s.clip() >= 0 && size_t(s.clip()) < player.set().clipCount() ? player.set().clipName(s.clip()) : std::string();
    r.clip = clip;
    const size_t bar = clip.rfind('|');
    const std::string shortName = bar == std::string::npos ? clip : clip.substr(bar + 1); // "Walk_Loop" from "Armature|Walk_Loop"
    r.label = !s.key().empty() && s.key() != clip ? s.key() : !shortName.empty() ? shortName : std::string("state ") + std::to_string(s.id());
    r.weight = depth == 0 ? s.weight() : 1.0f;
    r.target = depth == 0 ? s.targetWeight() : 1.0f;
    r.fading = depth == 0 && s.isFading();
    r.mix = mix;
    r.shows = shows * (depth == 0 ? s.weight() : mix);
    AnimLayer* l = s.layer();
    r.current = depth == 0 && l && l->current() == &s;
    r.playing = s.isPlaying();
    r.loop = s.loop;
    r.copy = s.isCopy();
    r.finished = s.isFinished();
    r.time = s.time();
    r.normalized = s.normalizedTime();
    r.length = s.length();
    r.speed = s.speed;
    for (const AnimEvent& e : s.eventList()) {
        r.events.push_back(e.at);
        r.eventNames.push_back(e.name);
    }
    r.endTime = s.endTime;
    r.children = s.childCount();
    if (s.isMixer()) {
        r.parameter = s.boundParameter();
        if (!s.boundParameterY().empty()) r.parameter += ", " + s.boundParameterY();
    }
    const float here = r.shows;
    const std::vector<float>& th = s.thresholds();
    const std::vector<glm::vec2>& pts = s.points();
    out.push_back(std::move(r));
    for (int i = 0; i < s.childCount(); ++i) {
        AnimState* c = s.child(i);
        if (!c) continue;
        const size_t before = out.size();
        addRows(player, *c, layer, depth + 1, s.id(), here, s.childWeight(i), out);
        if (before < out.size()) {
            if (s.kind() == AnimState::Kind::LinearMixer && size_t(i) < th.size()) out[before].threshold = th[size_t(i)];
            if (s.kind() == AnimState::Kind::Mixer2D && size_t(i) < pts.size()) out[before].at = pts[size_t(i)];
        }
    }
}

} // namespace

std::vector<AnimLayerRow> animLayers(AnimPlayer& player) {
    std::vector<AnimLayerRow> out;
    for (int i = 0; i < player.layerCount(); ++i) {
        AnimLayer& l = player.layer(i);
        AnimLayerRow r;
        r.index = i;
        r.weight = l.weight();
        r.additive = l.additive;
        r.masked = std::any_of(l.mask.begin(), l.mask.end(), [](float m) { return m < 1.0f; });
        r.speed = l.speed;
        r.current = l.current() ? l.current()->id() : -1;
        r.states = l.states().size();
        out.push_back(r);
    }
    return out;
}

std::vector<AnimRow> animRows(AnimPlayer& player) {
    std::vector<AnimRow> out;
    for (int i = 0; i < player.layerCount(); ++i) {
        AnimLayer& l = player.layer(i);
        for (AnimState* s : l.states())
            if (s) addRows(player, *s, i, 0, -1, l.weight(), 1.0f, out);
    }
    // States the game made that no layer has played yet (layer -1): what it is ready to play.
    const size_t count = player.stateCount();
    size_t seen = 0;
    for (int id = 0; seen < count && id < (1 << 20); ++id) {
        AnimState* s = player.get(id);
        if (!s) continue;
        ++seen;
        if (!s->layer() && !s->parent()) addRows(player, *s, -1, 0, -1, 0.0f, 1.0f, out);
    }
    return out;
}

const char* animKindName(AnimState::Kind kind) {
    switch (kind) {
    case AnimState::Kind::Clip: return "Clip";
    case AnimState::Kind::LinearMixer: return "1D mixer";
    case AnimState::Kind::Mixer2D: return "2D mixer";
    case AnimState::Kind::ManualMixer: return "Manual mixer";
    case AnimState::Kind::Custom: return "Custom";
    }
    return "?";
}

AxisRange mixerAxis(const std::vector<float>& thresholds, float parameter) {
    float lo = parameter, hi = parameter;
    for (float t : thresholds) {
        lo = std::min(lo, t);
        hi = std::max(hi, t);
    }
    if (hi - lo < 1e-4f) {
        lo -= 0.5f;
        hi += 0.5f;
    }
    const float pad = (hi - lo) * 0.06f;
    return AxisRange{ lo - pad, hi + pad };
}

glm::vec2 PlaneRange::at(glm::vec2 v) const {
    const glm::vec2 span = hi - lo;
    return glm::vec2(span.x > 0.0f ? (v.x - lo.x) / span.x : 0.5f, span.y > 0.0f ? (v.y - lo.y) / span.y : 0.5f);
}

glm::vec2 PlaneRange::value(glm::vec2 t) const { return lo + t * (hi - lo); }

PlaneRange mixerPlane(const std::vector<glm::vec2>& points, glm::vec2 parameter, bool polar) {
    glm::vec2 lo = parameter, hi = parameter;
    for (glm::vec2 p : points) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    if (polar) { // around the middle: forward, back, left and right read the same each way
        const float r = std::max({ std::abs(lo.x), std::abs(lo.y), std::abs(hi.x), std::abs(hi.y), 1e-3f });
        lo = glm::vec2(-r);
        hi = glm::vec2(r);
    } else { // a square: the plot isn't stretched
        const glm::vec2 mid = (lo + hi) * 0.5f;
        const float half = std::max({ (hi.x - lo.x) * 0.5f, (hi.y - lo.y) * 0.5f, 0.5f });
        lo = mid - glm::vec2(half);
        hi = mid + glm::vec2(half);
    }
    const glm::vec2 pad = (hi - lo) * 0.08f;
    return PlaneRange{ lo - pad, hi + pad };
}

std::vector<int> findClips(const AnimationSet& set, const std::string& query) {
    std::vector<std::string> words;
    {
        std::string w;
        for (char c : lower(query) + " ") {
            if (std::isspace(static_cast<unsigned char>(c))) {
                if (!w.empty()) words.push_back(std::move(w));
                w.clear();
            } else {
                w += c;
            }
        }
    }
    std::vector<int> out;
    for (size_t i = 0; i < set.clipCount(); ++i) {
        // The name as the lists show it: after the rig's "Armature|" (G839, Windows dfa439c21: "a" kept Idle_Loop and
        // ClimbUp_1m, every clip's full name starting "Armature|").
        const std::string& full = set.clipName(int(i));
        const size_t bar = full.find_last_of('|');
        const std::string name = lower(bar == std::string::npos ? full : full.substr(bar + 1));
        if (std::all_of(words.begin(), words.end(), [&](const std::string& w) { return name.find(w) != std::string::npos; })) out.push_back(int(i));
    }
    std::stable_sort(out.begin(), out.end(), [&](int a, int b) { return lower(set.clipName(a)) < lower(set.clipName(b)); });
    return out;
}

void AnimEventLog::feed(const std::vector<AnimPlayer::Fired>& fired, double dt) {
    m_now += std::max(0.0, dt);
    for (const AnimPlayer::Fired& f : fired) {
        m_entries.push_back(Entry{ m_now, f.state, f.key, f.name, f.end });
        while (m_entries.size() > m_capacity) m_entries.pop_front();
    }
}

} // namespace khy::editor
