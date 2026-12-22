// Credit: see khy/MotionMatching.h.
// Credit: see khy/Inertialization.h.
#include "khy/AnimPlayer.h"
#include "khy/DataFile.h"
#include "khy/AnimEdits.h"

#include "khy/Concat.h"
#include "khy/ProceduralAnim.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>

namespace khy {

namespace {

// A state fading out with less weight than this is restarted in place by
// FromStart instead of being copied (Animancer's WeightlessThreshold).
constexpr float kCopyThreshold = 0.1f;
// Copies of one state alive at once; the faintest is reused past this.
constexpr int kMaxCopies = 3;

bool isNormalized(FadeMode m) {
    return m == FadeMode::NormalizedSpeed || m == FadeMode::NormalizedDuration || m == FadeMode::NormalizedFromStart;
}
bool isFromStart(FadeMode m) { return m == FadeMode::FromStart || m == FadeMode::NormalizedFromStart; }
bool isDuration(FadeMode m) { return m == FadeMode::FixedDuration || m == FadeMode::NormalizedDuration; }

// Adds `p` at weight `w` to a running weighted blend of poses.
void accumulate(Pose& acc, float& total, const Pose& p, float w) {
    if (w <= 0.0f) return;
    if (total <= 0.0f) acc = p;
    else blendPoses(acc, p, w / (total + w), acc);
    total += w;
}

} // namespace

float fadeCurve(FadeCurve curve, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    switch (curve) {
    case FadeCurve::Smooth: return t * t * (3.0f - 2.0f * t);
    case FadeCurve::EaseIn: return t * t;
    case FadeCurve::EaseOut: return 1.0f - (1.0f - t) * (1.0f - t);
    case FadeCurve::Linear: break;
    }
    return t;
}

void AnimFade::start(float target, float seconds, FadeCurve c) {
    target = std::clamp(target, 0.0f, 1.0f);
    if (!(seconds > 0.0f) || target == weight) {
        set(target);
        return;
    }
    from = weight;
    to = target;
    elapsed = 0.0f;
    length = seconds;
    curve = c;
}

void AnimFade::advance(float dt) {
    if (!active()) return;
    elapsed += std::max(0.0f, dt);
    if (elapsed >= length) {
        set(to);
        return;
    }
    weight = from + (to - from) * fadeCurve(curve, elapsed / length);
}

// ---------------------------------------------------------------- AnimState

// A mixer keeps its normalized time (its phase), not seconds: its length
// changes whenever its weights do, and seconds / a new length would jump
// the phase (the children's feet racing to catch up when the speed changed).
float AnimState::time() const { return isMixer() ? m_phase * length() : m_time; }

float AnimState::normalizedTime() const {
    if (isMixer()) return m_phase;
    const float len = length();
    return len > 0.0f ? m_time / len : 0.0f;
}

void AnimState::setNormalizedTime(float t) {
    if (isMixer()) m_phase = t;
    else m_time = t * length();
}

void AnimState::setTime(float seconds) {
    if (isMixer()) {
        const float len = length();
        m_phase = len > 0.0f ? seconds / len : 0.0f;
    } else {
        m_time = seconds;
    }
    m_moved = false;
}

void AnimState::moveTime(float seconds) {
    if (!m_moved) m_movedFrom = normalizedTime();
    setTime(seconds);
    m_moved = true;
}

float AnimState::length() const {
    switch (m_kind) {
    case Kind::Clip:
    case Kind::Custom: return m_length;
    default: break;
    }
    float sum = 0.0f, total = 0.0f;
    for (size_t i = 0; i < m_children.size(); ++i) {
        const float w = i < m_mix.size() ? m_mix[i] : 0.0f;
        if (w <= 0.0f || !m_sync[i]) continue;
        sum += w * m_children[i]->length();
        total += w;
    }
    return total > 0.0f ? sum / total : 1.0f;
}

bool AnimState::isFinished() const { return !loop && speed >= 0.0f && normalizedTime() >= endTime; }

void AnimState::addEvent(float at, const std::string& name) { addAnimEvent(m_events, std::clamp(at, 0.0f, 1.0f), name); }
void AnimState::clearEvents() { m_events.clear(); }

AnimState* AnimState::child(int i) const { return i >= 0 && i < childCount() ? m_children[static_cast<size_t>(i)] : nullptr; }
float AnimState::childWeight(int i) const { return i >= 0 && i < static_cast<int>(m_mix.size()) ? m_mix[static_cast<size_t>(i)] : 0.0f; }

void AnimState::bindParameter(const std::string& name, const std::string& nameY) {
    m_bind = name;
    m_bindY = nameY;
}

void AnimState::setChildWeight(int i, float w) {
    if (m_kind != Kind::ManualMixer || i < 0 || i >= static_cast<int>(m_manual.size())) return;
    m_manual[static_cast<size_t>(i)] = std::max(0.0f, w);
}

void AnimState::setSynchronize(int i, bool sync) {
    if (i >= 0 && i < static_cast<int>(m_sync.size())) m_sync[static_cast<size_t>(i)] = sync ? 1 : 0;
}

// ---------------------------------------------------------------- AnimLayer

void AnimLayer::stop(float fade) {
    for (AnimState* s : m_states) s->fadeTo(0.0f, fade > 0.0f ? fade * s->weight() : 0.0f);
    m_current = nullptr;
}

// ---------------------------------------------------------------- AnimPlayer

AnimPlayer::AnimPlayer(const AnimationSet& set) : m_set(&set), m_pose(set.restPose()) {}
AnimPlayer::~AnimPlayer() = default;

AnimState* AnimPlayer::make(AnimState::Kind kind, const std::string& key) {
    int id;
    if (!m_free.empty()) {
        id = m_free.back();
        m_free.pop_back();
    } else {
        id = static_cast<int>(m_states.size());
        m_states.emplace_back();
    }
    m_states[static_cast<size_t>(id)].reset(new AnimState());
    AnimState* s = m_states[static_cast<size_t>(id)].get();
    s->m_id = id;
    s->m_kind = kind;
    s->m_key = key;
    if (!key.empty()) m_keys[key] = id;
    return s;
}

int AnimPlayer::findClip(const std::string& name) const {
    const int n = static_cast<int>(m_set->clipCount());
    auto lower = [](std::string v) {
        for (char& c : v) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return v;
    };
    auto bare = [](const std::string& v) {
        const size_t bar = v.find_last_of('|');
        return bar == std::string::npos ? v : v.substr(bar + 1);
    };
    for (int i = 0; i < n; ++i)
        if (m_set->clipName(i) == name) return i;
    for (int i = 0; i < n; ++i)
        if (bare(m_set->clipName(i)) == name) return i;
    const std::string want = lower(name);
    for (int i = 0; i < n; ++i)
        if (lower(bare(m_set->clipName(i))) == want) return i;
    return m_set->find(name);
}

AnimState* AnimPlayer::get(int id) const {
    return id >= 0 && id < static_cast<int>(m_states.size()) ? m_states[static_cast<size_t>(id)].get() : nullptr;
}

AnimState* AnimPlayer::find(const std::string& key) const {
    const auto it = m_keys.find(key);
    return it == m_keys.end() ? nullptr : get(it->second);
}

size_t AnimPlayer::stateCount() const {
    size_t n = 0;
    for (const auto& s : m_states) n += s ? 1 : 0;
    return n;
}

AnimLayer& AnimPlayer::layer(int index) {
    index = std::max(0, index);
    while (static_cast<int>(m_layers.size()) <= index) {
        auto l = std::make_unique<AnimLayer>();
        l->m_index = static_cast<int>(m_layers.size());
        l->m_fade.set(1.0f);
        m_layers.push_back(std::move(l));
    }
    return *m_layers[static_cast<size_t>(index)];
}

void AnimPlayer::attach(AnimState& s, int index) {
    AnimLayer& l = layer(index);
    if (s.m_layer == &l) return;
    detach(s);
    s.m_layer = &l;
    l.m_states.push_back(&s);
}

void AnimPlayer::detach(AnimState& s) {
    if (s.m_layer) {
        auto& v = s.m_layer->m_states;
        v.erase(std::remove(v.begin(), v.end(), &s), v.end());
        if (s.m_layer->m_current == &s) s.m_layer->m_current = nullptr;
        s.m_layer = nullptr;
    }
    if (AnimState* p = s.m_parent) {
        for (size_t i = 0; i < p->m_children.size(); ++i) {
            if (p->m_children[i] != &s) continue;
            const auto at = static_cast<std::ptrdiff_t>(i);
            p->m_children.erase(p->m_children.begin() + at);
            p->m_sync.erase(p->m_sync.begin() + at);
            if (i < p->m_thresholds.size()) p->m_thresholds.erase(p->m_thresholds.begin() + at);
            if (i < p->m_points.size()) p->m_points.erase(p->m_points.begin() + at);
            if (i < p->m_manual.size()) p->m_manual.erase(p->m_manual.begin() + at);
            if (i < p->m_mix.size()) p->m_mix.erase(p->m_mix.begin() + at);
            break;
        }
        s.m_parent = nullptr;
    }
}

AnimState* AnimPlayer::clipState(int clip, const std::string& key) {
    if (clip < 0 || clip >= static_cast<int>(m_set->clipCount())) return nullptr;
    const std::string k = key.empty() ? m_set->clipName(clip) : key;
    if (AnimState* s = find(k)) return s;
    AnimState* s = make(AnimState::Kind::Clip, k);
    s->m_clip = clip;
    s->m_length = m_set->duration(clip);
    return s;
}

AnimState* AnimPlayer::play(int clip, const AnimPlay& how) {
    AnimState* s = clipState(clip);
    return s ? play(*s, how) : nullptr;
}

AnimState* AnimPlayer::play(const std::string& clipOrKey, const AnimPlay& how) {
    // A transition first: its state has the same name, and playing that
    // state directly would skip the transition's layer, fade and rules.
    if (transition(clipOrKey)) return playTransition(clipOrKey);
    if (AnimState* s = find(clipOrKey)) return play(*s, how);
    return play(findClip(clipOrKey), how);
}

float AnimPlayer::fadeFor(const AnimState& to, const AnimPlay& how) const {
    float fade = std::max(0.0f, how.fade);
    if (isNormalized(how.mode)) {
        const float sp = std::abs(how.speed.value_or(to.speed));
        fade *= sp > 0.0f ? to.length() / sp : to.length();
    }
    return fade;
}

AnimState* AnimPlayer::copyOf(const AnimState& s) {
    AnimState* c = make(s.m_kind, std::string());
    const int id = c->m_id;
    *c = s; // same time, weight, mixer setup; then make it its own
    c->m_id = id;
    c->m_key.clear();
    c->m_layer = nullptr;
    c->m_parent = nullptr;
    c->m_copyOf = s.m_copyOf >= 0 ? s.m_copyOf : s.m_id;
    c->m_events.clear(); // a copy is fading out: it reports nothing
    c->onEvent = nullptr;
    c->onEnd = nullptr;
    c->m_children.clear();
    for (AnimState* child : s.m_children) {
        AnimState* cc = copyOf(*child);
        cc->m_parent = c;
        c->m_children.push_back(cc);
    }
    return c;
}

AnimState* AnimPlayer::play(AnimState& state, const AnimPlay& how) {
    if (state.m_parent) return nullptr; // a mixer's child plays as part of its mixer
    attach(state, how.layer);
    AnimLayer& l = *state.m_layer;
    if (l.weight() <= 0.0f && !(l.m_fade.active() && l.m_fade.to > 0.0f)) l.setWeight(1.0f);
    if (how.speed) state.speed = *how.speed;
    if (how.loop) state.loop = *how.loop;

    const bool inertialize = how.inertialize.value_or(inertialization.byDefault);
    const float fade = inertialize ? 0.0f : fadeFor(state, how);
    const bool restart = isFromStart(how.mode) || how.startTime.has_value();
    // An inertialized switch: the weights jump, the offset covers it.
    if (inertialize && (l.m_current != &state || restart || state.weight() < 1.0f)) {
        if (!m_inertiaUsed && m_updates > 0) m_inertia.seed(m_pose); // the pose shown last: the first switch is covered too
        m_inertia.transition();
        m_inertiaUsed = true;
    }
    if (restart) {
        if (state.weight() > kCopyThreshold && fade > 0.0f) {
            // The old run keeps fading out as a copy while this one starts.
            const int original = state.m_id;
            std::vector<AnimState*> copies;
            for (AnimState* s : l.m_states)
                if (s->m_copyOf == original) copies.push_back(s);
            if (static_cast<int>(copies.size()) >= kMaxCopies) {
                AnimState* faintest = *std::min_element(copies.begin(), copies.end(),
                                                        [](const AnimState* a, const AnimState* b) { return a->weight() < b->weight(); });
                destroy(*faintest);
            }
            AnimState* c = copyOf(state);
            attach(*c, l.m_index);
            state.m_fade.set(0.0f);
        }
        const float start = how.startTime.value_or(state.speed < 0.0f ? 1.0f : 0.0f);
        state.setTime(start * state.length());
        state.m_started = true;
    } else if (!state.m_playing) {
        state.m_started = true;
    }
    state.m_playing = true;

    // This state fades in, everything else on the layer out.
    for (AnimState* s : l.m_states) {
        const float target = s == &state ? 1.0f : 0.0f;
        const float seconds = isDuration(how.mode) ? fade : fade * std::abs(target - s->weight());
        s->m_fade.start(target, seconds, how.curve);
    }
    l.m_current = &state;
    return &state;
}

void AnimPlayer::stop() {
    for (auto& l : m_layers) {
        for (AnimState* s : l->m_states) {
            s->m_fade.set(0.0f);
            if (!s->isCopy()) {
                s->m_playing = false;
                s->setTime(0.0f);
            } else {
                m_doomed.push_back(s->m_id);
            }
        }
        l->m_current = nullptr;
    }
    for (int id : m_doomed)
        if (AnimState* s = get(id)) destroy(*s);
    m_doomed.clear();
    m_pose = m_set->restPose();
}

void AnimPlayer::stop(int index, float fade) {
    if (index < 0 || index >= layerCount()) return;
    m_layers[static_cast<size_t>(index)]->stop(fade);
}

AnimState* AnimPlayer::linearMixer(const std::string& key, const std::vector<LinearChild>& children) {
    std::vector<int> clips;
    for (const LinearChild& c : children) {
        const int clip = findClip(c.clip);
        if (clip < 0) return nullptr;
        clips.push_back(clip);
    }
    if (AnimState* old = find(key)) destroy(*old);
    AnimState* m = make(AnimState::Kind::LinearMixer, key);
    for (size_t i = 0; i < children.size(); ++i) addClip(*m, clips[i], children[i].threshold);
    return m;
}

AnimState* AnimPlayer::mixer2D(const std::string& key, const std::vector<Child2D>& children, bool polar) {
    std::vector<int> clips;
    for (const Child2D& c : children) {
        const int clip = findClip(c.clip);
        if (clip < 0) return nullptr;
        clips.push_back(clip);
    }
    if (AnimState* old = find(key)) destroy(*old);
    AnimState* m = make(AnimState::Kind::Mixer2D, key);
    m->polar = polar;
    for (size_t i = 0; i < children.size(); ++i) addClip(*m, clips[i], 0.0f, children[i].at);
    return m;
}

AnimState* AnimPlayer::manualMixer(const std::string& key, const std::vector<std::string>& clipNames) {
    std::vector<int> clips;
    for (const std::string& n : clipNames) {
        const int clip = findClip(n);
        if (clip < 0) return nullptr;
        clips.push_back(clip);
    }
    if (AnimState* old = find(key)) destroy(*old);
    AnimState* m = make(AnimState::Kind::ManualMixer, key);
    for (size_t i = 0; i < clips.size(); ++i) addClip(*m, clips[i], i == 0 ? 1.0f : 0.0f);
    return m;
}

AnimState* AnimPlayer::mixer(AnimState::Kind kind, const std::string& key) {
    if (kind != AnimState::Kind::LinearMixer && kind != AnimState::Kind::Mixer2D && kind != AnimState::Kind::ManualMixer) return nullptr;
    if (AnimState* old = find(key)) destroy(*old);
    return make(kind, key);
}

void AnimPlayer::refreshClipLengths() {
    for (const std::unique_ptr<AnimState>& s : m_states)
        if (s && s->m_kind == AnimState::Kind::Clip && s->m_clip >= 0 && s->m_clip < static_cast<int>(m_set->clipCount())) s->m_length = m_set->duration(s->m_clip);
}

int AnimPlayer::addClip(AnimState& mixer, int clip, float thresholdOrWeight, glm::vec2 at) {
    if (!mixer.isMixer() || clip < 0 || clip >= static_cast<int>(m_set->clipCount())) return -1;
    AnimState* c = make(AnimState::Kind::Clip, std::string());
    c->m_clip = clip;
    c->m_length = m_set->duration(clip);
    return addChild(mixer, *c, thresholdOrWeight, at);
}

int AnimPlayer::addChild(AnimState& mixer, AnimState& child, float thresholdOrWeight, glm::vec2 at) {
    if (!mixer.isMixer() || &mixer == &child) return -1;
    for (const AnimState* p = &mixer; p; p = p->m_parent)
        if (p == &child) return -1; // would make a loop
    detach(child);
    child.m_parent = &mixer;
    child.m_playing = true; // children always play; their weight says how much they show
    size_t at_index = mixer.m_children.size();
    if (mixer.m_kind == AnimState::Kind::LinearMixer) {
        at_index = static_cast<size_t>(std::upper_bound(mixer.m_thresholds.begin(), mixer.m_thresholds.end(), thresholdOrWeight) -
                                       mixer.m_thresholds.begin());
        mixer.m_thresholds.insert(mixer.m_thresholds.begin() + static_cast<std::ptrdiff_t>(at_index), thresholdOrWeight);
    } else if (mixer.m_kind == AnimState::Kind::Mixer2D) {
        mixer.m_points.push_back(at);
    } else {
        mixer.m_manual.push_back(std::max(0.0f, thresholdOrWeight));
    }
    const auto pos = static_cast<std::ptrdiff_t>(at_index);
    mixer.m_children.insert(mixer.m_children.begin() + pos, &child);
    mixer.m_sync.insert(mixer.m_sync.begin() + pos, uint8_t(1));
    mixer.m_mix.insert(mixer.m_mix.begin() + pos, 0.0f);
    computeMix(mixer);
    return static_cast<int>(at_index);
}

AnimState* AnimPlayer::customState(const std::string& key, AnimState::PoseSource source, float length, AnimState::TravelSource travel) {
    if (AnimState* old = find(key)) destroy(*old);
    AnimState* s = make(AnimState::Kind::Custom, key);
    s->m_source = std::move(source);
    s->m_travelSource = std::move(travel);
    s->m_length = length > 0.0f ? length : 1.0f;
    return s;
}

void AnimPlayer::destroy(AnimState& state) {
    const int id = state.m_id;
    while (!state.m_children.empty()) destroy(*state.m_children.back());
    detach(state);
    if (!state.m_key.empty()) {
        const auto it = m_keys.find(state.m_key);
        if (it != m_keys.end() && it->second == id) m_keys.erase(it);
    }
    m_states[static_cast<size_t>(id)].reset();
    m_free.push_back(id);
}

// ---- parameters and transitions

void AnimPlayer::setParameter(const std::string& name, float value) {
    m_params[name] = value;
    m_smooth.erase(name);
}

float AnimPlayer::parameter(const std::string& name) const {
    const auto it = m_params.find(name);
    return it == m_params.end() ? 0.0f : it->second;
}

void AnimPlayer::smoothParameter(const std::string& name, float value, float rate) {
    m_params.try_emplace(name, value); // a new parameter starts where it's going
    m_smooth[name] = Smooth{value, std::max(0.0f, rate)};
}

void AnimPlayer::addTransition(const AnimTransition& t) {
    const std::string& name = t.name.empty() ? t.clip : t.name;
    for (AnimTransition& old : m_transitions)
        if ((old.name.empty() ? old.clip : old.name) == name) {
            old = t;
            return;
        }
    m_transitions.push_back(t);
}

const AnimTransition* AnimPlayer::transition(const std::string& name) const {
    for (const AnimTransition& t : m_transitions)
        if ((t.name.empty() ? t.clip : t.name) == name) return &t;
    return nullptr;
}

void AnimPlayer::addFadeRule(const AnimFadeRule& rule) { m_rules.push_back(rule); }

AnimState* AnimPlayer::playTransition(const std::string& name) {
    const AnimTransition* t = transition(name);
    if (!t) return nullptr;
    const int clip = findClip(t->clip);
    if (clip < 0) return nullptr;
    const std::string key = t->name.empty() ? t->clip : t->name;
    AnimState* s = clipState(clip, key);
    if (!s) return nullptr;
    s->m_events = t->events;
    std::sort(s->m_events.begin(), s->m_events.end(), [](const AnimEvent& a, const AnimEvent& b) { return a.at < b.at; });
    s->endTime = t->endTime;
    AnimPlay how = t->play;
    // The most specific rule wins: the exact pair, then "*" -> to, then from -> "*";
    // among equals, the last one added.
    const AnimState* cur = layer(how.layer).current();
    const std::string from = cur ? cur->key() : std::string();
    int best = -1;
    const AnimFadeRule* rule = nullptr;
    for (const AnimFadeRule& r : m_rules) {
        const bool fromOk = r.from == "*" || r.from == from;
        const bool toOk = r.to == "*" || r.to == key;
        if (!fromOk || !toOk) continue;
        const int score = (r.from == from ? 1 : 0) + (r.to == key ? 2 : 0);
        if (score >= best) {
            best = score;
            rule = &r;
        }
    }
    if (rule) {
        how.fade = rule->fade;
        if (rule->mode) how.mode = *rule->mode;
    }
    return play(*s, how);
}

namespace {

bool parseMode(const std::string& s, FadeMode& out) {
    static const std::pair<const char*, FadeMode> names[] = {
        {"fixedSpeed", FadeMode::FixedSpeed},           {"fixedDuration", FadeMode::FixedDuration},
        {"fromStart", FadeMode::FromStart},             {"normalizedSpeed", FadeMode::NormalizedSpeed},
        {"normalizedDuration", FadeMode::NormalizedDuration}, {"normalizedFromStart", FadeMode::NormalizedFromStart},
    };
    for (const auto& [n, m] : names)
        if (s == n) {
            out = m;
            return true;
        }
    return false;
}

bool parseCurve(const std::string& s, FadeCurve& out) {
    static const std::pair<const char*, FadeCurve> names[] = {
        {"linear", FadeCurve::Linear}, {"smooth", FadeCurve::Smooth}, {"easeIn", FadeCurve::EaseIn}, {"easeOut", FadeCurve::EaseOut}};
    for (const auto& [n, c] : names)
        if (s == n) {
            out = c;
            return true;
        }
    return false;
}

bool fail(std::string* error, const std::string& why) {
    if (error) *error = why;
    return false;
}

} // namespace

bool AnimPlayer::loadTransitions(const std::string& text, std::string* error) {
    using nlohmann::json;
    const json doc = khy::datafile::parseJsonSafe(text);
    if (doc.is_discarded() || !doc.is_object()) return fail(error, "not a JSON object");
    std::vector<AnimTransition> transitions;
    std::vector<AnimFadeRule> rules;
    for (const auto& [field, value] : doc.items()) {
        if (field == "transitions") {
            if (!value.is_array()) return fail(error, "\"transitions\" must be a list");
            for (const json& j : value) {
                if (!j.is_object()) return fail(error, "each transition must be an object");
                AnimTransition t;
                for (const auto& [k, v] : j.items()) {
                    const std::string where = "transition \"" + j.value("name", j.value("clip", std::string("?"))) + "\": ";
                    if (k == "name" && v.is_string()) t.name = v.get<std::string>();
                    else if (k == "clip" && v.is_string()) t.clip = v.get<std::string>();
                    else if (k == "fade" && v.is_number()) t.play.fade = v.get<float>();
                    else if (k == "speed" && v.is_number()) t.play.speed = v.get<float>();
                    else if (k == "layer" && v.is_number_integer()) t.play.layer = v.get<int>();
                    else if (k == "loop" && v.is_boolean()) t.play.loop = v.get<bool>();
                    else if (k == "start" && v.is_number()) t.play.startTime = v.get<float>();
                    else if (k == "inertialize" && v.is_boolean()) t.play.inertialize = v.get<bool>();
                    else if (k == "end" && v.is_number()) t.endTime = v.get<float>();
                    else if (k == "mode" && v.is_string()) {
                        if (!parseMode(v.get<std::string>(), t.play.mode)) return fail(error, where + "unknown mode \"" + v.get<std::string>() + "\"");
                    } else if (k == "curve" && v.is_string()) {
                        if (!parseCurve(v.get<std::string>(), t.play.curve)) return fail(error, where + "unknown curve \"" + v.get<std::string>() + "\"");
                    } else if (k == "events" && v.is_array()) {
                        for (const json& e : v) {
                            if (!e.is_object() || !e.contains("at") || !e["at"].is_number() || !e.contains("name") || !e["name"].is_string())
                                return fail(error, where + "each event needs \"at\" (0..1) and \"name\"");
                            addAnimEvent(t.events, std::clamp(e["at"].get<float>(), 0.0f, 1.0f), e["name"].get<std::string>());
                        }
                    } else {
                        return fail(error, concat(where, "unknown or wrongly typed field \"", k, "\""));
                    }
                }
                if (t.clip.empty()) return fail(error, "a transition has no \"clip\"");
                if (findClip(t.clip) < 0) return fail(error, "transition clip \"" + t.clip + "\" is not in this model");
                transitions.push_back(std::move(t));
            }
        } else if (field == "fades") {
            if (!value.is_array()) return fail(error, "\"fades\" must be a list");
            for (const json& j : value) {
                if (!j.is_object()) return fail(error, "each fade rule must be an object");
                AnimFadeRule r;
                for (const auto& [k, v] : j.items()) {
                    if (k == "from" && v.is_string()) r.from = v.get<std::string>();
                    else if (k == "to" && v.is_string()) r.to = v.get<std::string>();
                    else if (k == "fade" && v.is_number()) r.fade = v.get<float>();
                    else if (k == "mode" && v.is_string()) {
                        FadeMode m;
                        if (!parseMode(v.get<std::string>(), m)) return fail(error, "fade rule: unknown mode \"" + v.get<std::string>() + "\"");
                        r.mode = m;
                    } else {
                        return fail(error, "fade rule: unknown or wrongly typed field \"" + k + "\"");
                    }
                }
                if (r.from.empty() || r.to.empty()) return fail(error, "a fade rule needs \"from\" and \"to\" (\"*\" = any)");
                rules.push_back(std::move(r));
            }
        } else {
            return fail(error, "unknown field \"" + field + "\"");
        }
    }
    for (const AnimTransition& t : transitions) addTransition(t);
    for (const AnimFadeRule& r : rules) addFadeRule(r);
    return true;
}

// ---- running

void AnimPlayer::computeMix(AnimState& s) {
    const size_t n = s.m_children.size();
    s.m_mix.assign(n, 0.0f);
    if (n == 0) return;
    if (!s.m_bind.empty()) {
        if (s.m_kind == AnimState::Kind::Mixer2D) s.m_param2 = glm::vec2(parameter(s.m_bind), parameter(s.m_bindY));
        else s.m_param = parameter(s.m_bind);
    }
    if (s.m_kind == AnimState::Kind::LinearMixer) {
        const std::vector<float>& th = s.m_thresholds;
        const float v = s.m_param;
        if (v <= th.front()) s.m_mix.front() = 1.0f;
        else if (v >= th.back()) s.m_mix.back() = 1.0f;
        else {
            size_t i = 0;
            while (i + 1 < n && th[i + 1] < v) ++i;
            const float span = th[i + 1] - th[i];
            const float f = span > 0.0f ? (v - th[i]) / span : 1.0f;
            s.m_mix[i] = 1.0f - f;
            s.m_mix[i + 1] = f;
        }
    } else if (s.m_kind == AnimState::Kind::Mixer2D) {
        BlendSpace2D space;
        space.polar = s.polar;
        for (size_t i = 0; i < n; ++i) space.points.push_back({static_cast<int>(i), s.m_points[i]});
        std::vector<float> w;
        blendSpace2DWeights(space, s.m_param2, w);
        for (size_t i = 0; i < n && i < w.size(); ++i) s.m_mix[i] = w[i];
    } else {
        float total = 0.0f;
        for (float w : s.m_manual) total += w;
        for (size_t i = 0; i < n; ++i) s.m_mix[i] = total > 0.0f ? s.m_manual[i] / total : 0.0f;
    }
    for (size_t i = 0; i < n; ++i) s.m_children[i]->m_fade.set(s.m_mix[i]);
}

void AnimPlayer::fireEvents(AnimState& s, float before, float after) {
    if (s.isCopy() || !(after > before || (s.m_started && after >= before))) return;
    m_passed.clear();
    passedEvents(s.m_events, before, after - before, 1.0f, s.loop, s.m_started, m_passed);
    // A mixer's child has no key of its own: it reports its clip's name.
    const std::string& key = s.m_key.empty() && s.m_clip >= 0 ? m_set->clipName(s.m_clip) : s.m_key;
    for (const AnimEvent* e : m_passed) m_fired.push_back({s.m_id, key, e->name, false});
    // The clip's own events, placed in the editor (khy/AnimEdits.h ClipEventMark), on every state that plays it.
    if (const ClipLayer* layer = s.m_clip >= 0 ? m_set->clipLayer(s.m_clip) : nullptr; layer && !layer->events.empty()) {
        m_passed.clear();
        passedEvents(layer->events, before, after - before, 1.0f, s.loop, s.m_started, m_passed);
        for (const AnimEvent* e : m_passed) m_fired.push_back({s.m_id, key, e->name, false});
    }
    // The end event: each time the normalized time passes endTime. A
    // mixer's children don't have one (the mixer does: its cycle is theirs).
    if (s.m_parent) return;
    int ends = 0;
    if (s.loop) {
        ends = static_cast<int>(std::floor(after - s.endTime) - std::floor(before - s.endTime));
        if (s.m_started && before == s.endTime) ++ends;
        ends = std::clamp(ends, 0, 4);
    } else if ((before < s.endTime || (s.m_started && before == s.endTime)) && after >= s.endTime) {
        ends = 1;
    }
    for (int i = 0; i < ends; ++i) m_fired.push_back({s.m_id, key, "end", true});
}

void AnimPlayer::syncTo(AnimState& s, float normalized, bool fire) {
    if (s.isMixer()) computeMix(s);
    const float before = s.m_moved ? s.m_movedFrom : s.normalizedTime();
    s.m_lastNormalized = before;
    s.setNormalizedTime(normalized);
    s.m_moved = false;
    if (fire && s.weight() > 0.0f) fireEvents(s, before, normalized);
    for (size_t i = 0; i < s.m_children.size(); ++i) {
        AnimState& c = *s.m_children[i];
        if (s.m_sync[i]) syncTo(c, normalized, fire && s.m_mix[i] > 0.0f);
    }
    s.m_started = false;
}

void AnimPlayer::advance(AnimState& s, float dt, bool fire) {
    if (s.isMixer()) computeMix(s);
    const float now = s.normalizedTime();
    if (!s.m_playing) {
        s.m_lastNormalized = now;
        s.m_lastDt = 0.0f;
        s.m_moved = false;
        return;
    }
    const float before = s.m_moved ? s.m_movedFrom : now;
    s.m_lastNormalized = before;
    s.m_moved = false;
    const float step = dt * s.speed;
    s.m_lastDt = step;
    if (s.isMixer()) {
        // The phase moves by this step over the length the weights give now.
        const float len = s.length();
        s.m_phase += len > 0.0f ? step / len : 0.0f;
    } else {
        s.m_time += step;
    }
    const float after = s.normalizedTime();
    if (fire) fireEvents(s, before, after);
    // Children: synchronised ones follow the mixer's normalized time (so
    // their own speeds don't apply); the rest keep their own clocks.
    for (size_t i = 0; i < s.m_children.size(); ++i) {
        AnimState& c = *s.m_children[i];
        const bool childFire = fire && s.m_mix[i] > 0.0f;
        if (s.m_sync[i]) {
            c.m_lastDt = step;
            syncTo(c, after, childFire);
        } else {
            advance(c, step, childFire);
        }
    }
    s.m_started = false;
}

Pose& AnimPlayer::scratch(size_t i) {
    while (m_scratch.size() <= i) m_scratch.emplace_back();
    return m_scratch[i];
}

void AnimPlayer::evaluate(AnimState& s, Pose& out, int depth, bool reference) {
    switch (s.m_kind) {
    case AnimState::Kind::Clip:
        if (reference && s.m_layer && s.m_layer->additiveFromRest) out = m_set->restPose();
        else m_set->sample(s.m_clip, reference ? 0.0f : s.m_time, s.loop, out);
        return;
    case AnimState::Kind::Custom:
        if (reference || !s.m_source) out = m_set->restPose();
        else {
            out = m_set->restPose();
            s.m_source(s.m_lastDt, out);
            if (out.size() != m_set->boneCount()) out.resize(m_set->boneCount());
        }
        return;
    default: break;
    }
    // Mixers: the weighted children, blended.
    float total = 0.0f;
    Pose& child = scratch(static_cast<size_t>(depth) + 1);
    for (size_t i = 0; i < s.m_children.size(); ++i) {
        const float w = s.m_mix[i];
        if (w <= 0.0f) continue;
        evaluate(*s.m_children[i], child, depth + 1, reference);
        accumulate(out, total, child, w);
    }
    if (total <= 0.0f) out = m_set->restPose();
}

glm::vec3 AnimPlayer::travel(const AnimState& s) const {
    if (s.m_kind == AnimState::Kind::Clip) {
        const float len = s.length();
        return m_set->rootTravel(s.m_clip, s.m_lastNormalized * len, s.m_time, s.loop);
    }
    if (s.m_kind == AnimState::Kind::Custom) return s.m_travelSource ? s.m_travelSource() : glm::vec3(0.0f);
    glm::vec3 sum(0.0f);
    for (size_t i = 0; i < s.m_children.size(); ++i)
        if (s.m_mix[i] > 0.0f) sum += s.m_mix[i] * travel(*s.m_children[i]);
    return sum;
}

void AnimPlayer::update(float dt) {
    dt = std::max(0.0f, dt) * speed;
    ++m_updates;
    m_fired.clear();
    m_rootDelta = glm::vec3(0.0f);
    for (auto& [name, sm] : m_smooth) {
        float& p = m_params[name];
        p += (sm.target - p) * (1.0f - std::exp(-sm.rate * dt));
    }

    // Time, fades, events.
    for (auto& lp : m_layers) {
        AnimLayer& l = *lp;
        l.m_fade.advance(dt);
        const float ldt = dt * l.speed;
        // By index: a layer's list doesn't change in here (destroying waits).
        for (size_t i = 0; i < l.m_states.size(); ++i) {
            AnimState& s = *l.m_states[i];
            s.m_fade.advance(ldt);
            const bool fire = s.m_fade.to > 0.0f || eventsWhileFadingOut;
            advance(s, ldt, fire);
            if (s.weight() <= 0.0f && s.m_fade.to <= 0.0f && !s.m_fade.active()) {
                if (s.isCopy()) m_doomed.push_back(s.m_id);
                else if (s.m_playing) {
                    s.m_playing = false;
                    s.setTime(0.0f);
                }
            }
        }
    }

    // Pose: the base layer from the rest pose, each layer over the ones below.
    m_pose = m_set->restPose();
    for (size_t li = 0; li < m_layers.size(); ++li) {
        AnimLayer& l = *m_layers[li];
        if (l.weight() <= 0.0f) continue;
        float total = 0.0f;
        for (AnimState* s : l.m_states) {
            const float w = s->weight();
            if (w <= 0.0f) continue;
            Pose& p = scratch(0);
            evaluate(*s, p, 0, false);
            accumulate(m_layerPose, total, p, w);
        }
        if (total <= 0.0f) continue;
        const float w = l.weight() * std::min(total, 1.0f);
        if (l.additive) {
            float rt = 0.0f;
            for (AnimState* s : l.m_states) {
                if (s->weight() <= 0.0f) continue;
                Pose& p = scratch(0);
                evaluate(*s, p, 0, true);
                accumulate(m_refPose, rt, p, s->weight());
            }
            addPose(m_pose, m_layerPose, m_refPose, li == 0 ? BoneMask{} : l.mask, w, m_pose);
        } else {
            blendPosesMasked(m_pose, m_layerPose, li == 0 ? BoneMask{} : l.mask, w, m_pose);
        }
        if (li == 0) { // clips without a root track add nothing; a custom state may add its own (motion matching)
            for (AnimState* s : l.m_states)
                if (s->weight() > 0.0f) m_rootDelta += s->weight() * travel(*s);
            m_rootDelta *= w / total;
        }
    }

    // The old motion dying out after an inertialized switch.
    if (m_inertiaUsed) {
        m_inertia.halfLife = inertialization.halfLife;
        m_inertia.apply(m_pose, dt);
    }

    // Callbacks last: they may play or destroy states.
    for (size_t i = 0; i < m_fired.size(); ++i) {
        const Fired f = m_fired[i];
        AnimState* s = get(f.state);
        if (!s) continue;
        if (f.end) {
            if (s->onEnd) s->onEnd(*s);
        } else if (s->onEvent) {
            s->onEvent(*s, f.name);
        }
    }
    for (int id : m_doomed)
        if (AnimState* s = get(id)) destroy(*s);
    m_doomed.clear();
}

} // namespace khy
