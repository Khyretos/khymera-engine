// Row 82: one animation sync for multiplayer (khy/net/AnimSync.h).
#include "khy/net/AnimSync.h"

#include "khy/net/BitStream.h"

#include <algorithm>
#include <cmath>

namespace khy::net {

namespace {

constexpr float kRateRange = 8.0f, kRateStep = 1.0f / 512.0f;   // normalized times a second
constexpr float kPlaceStep = 1.0f / 1023.0f;                    // a frozen state's place, 0..1
constexpr float kParamRange = 16.0f, kParamStep = 1.0f / 64.0f;
constexpr float kWeightStep = 1.0f / 127.0f;

double fract(double x) { return x - std::floor(x); }

// A shared-clock time as milliseconds modulo 2^16 (65.536 s), and back nearest to `clock`.
uint32_t clockBits(double seconds) {
    const double ms = std::floor(seconds * 1000.0 + 0.5);
    const double m = ms - std::floor(ms / 65536.0) * 65536.0;
    return static_cast<uint32_t>(m) & 0xffffu;
}
double clockFrom(uint32_t bits, double clock) {
    const int64_t now = static_cast<int64_t>(std::floor(clock * 1000.0 + 0.5));
    int64_t diff = (now - static_cast<int64_t>(bits)) % 65536;
    if (diff < 0) diff += 65536;
    if (diff > 32768) diff -= 65536; // a start a little ahead of the reader's clock
    return static_cast<double>(now - diff) / 1000.0;
}

} // namespace

AnimSync::AnimSync(std::vector<std::string> states, std::vector<std::string> parameters)
    : m_states(std::move(states)), m_parameters(std::move(parameters)) {
    if (m_states.size() > kMaxAnimNames) m_states.resize(kMaxAnimNames);
    if (m_parameters.size() > kMaxAnimParameters) m_parameters.resize(kMaxAnimParameters);
}

int AnimSync::stateIndex(const std::string& key) const {
    for (size_t i = 0; i < m_states.size(); ++i)
        if (m_states[i] == key) return static_cast<int>(i);
    return -1;
}

float AnimSync::placeAt(const AnimSyncLayer& l, double clock) {
    if (l.frozen) return static_cast<float>(l.start);
    const double n = (clock - l.start) * static_cast<double>(l.rate);
    return l.loop ? static_cast<float>(fract(n)) : static_cast<float>(std::max(0.0, n));
}

AnimSyncState AnimSync::capture(AnimPlayer& player, double clock) const {
    AnimSyncState out;
    const int layers = std::min(player.layerCount(), static_cast<int>(kMaxAnimLayers));
    for (int i = 0; i < layers; ++i) {
        AnimLayer& layer = player.layer(i);
        const AnimState* s = layer.current();
        if (!s) continue;
        const int index = stateIndex(s->key());
        if (index < 0) continue;
        AnimSyncLayer l;
        l.layer = static_cast<uint8_t>(i);
        l.state = static_cast<uint8_t>(index);
        l.loop = s->loop;
        l.weight = i == 0 ? 1.0f : std::clamp(layer.weight(), 0.0f, 1.0f);
        const float length = s->length();
        const float n = s->normalizedTime();
        const float rate = s->isPlaying() && length > 1e-5f ? s->speed / length : 0.0f;
        const bool ended = !s->loop && (n >= 1.0f || n <= 0.0f) && rate != 0.0f && (n >= 1.0f ? rate > 0.0f : rate < 0.0f);
        if (std::fabs(rate) < kRateStep || ended) {
            l.frozen = true;
            l.start = std::clamp(s->loop ? fract(double(n)) : static_cast<double>(n), 0.0, 1.0);
        } else {
            l.rate = std::clamp(rate, -kRateRange, kRateRange);
            // The clock time it was at 0: for a loop, the start of the time round it is in now.
            const double place = s->loop ? fract(double(n)) : static_cast<double>(n);
            l.start = clock - place / static_cast<double>(l.rate);
        }
        out.layers.push_back(l);
    }
    for (size_t i = 0; i < m_parameters.size(); ++i) {
        const auto& all = player.parameters();
        const auto it = all.find(m_parameters[i]);
        if (it == all.end()) continue;
        out.parameters.push_back({ static_cast<uint8_t>(i), std::clamp(it->second, -kParamRange, kParamRange) });
    }
    return out;
}

AnimState* AnimSync::resolve(AnimPlayer& player, uint8_t index) const {
    if (index >= m_states.size()) return nullptr;
    const std::string& key = m_states[index];
    if (AnimState* s = player.find(key)) return s;
    const int clip = player.findClip(key);
    return clip >= 0 ? player.clipState(clip) : nullptr;
}

void AnimSync::apply(AnimPlayer& player, const AnimSyncState& state, double clock, float dt, float fade, float snap) const {
    for (const AnimSyncParameter& p : state.parameters)
        if (p.index < m_parameters.size()) player.setParameter(m_parameters[p.index], p.value);
    for (const AnimSyncLayer& l : state.layers) {
        AnimState* s = resolve(player, l.state);
        if (!s) continue;
        AnimLayer& layer = player.layer(l.layer);
        const float want = placeAt(l, clock - double(std::max(dt, 0.0f))); // where it was a step ago: update(dt) brings it to `clock`
        if (layer.current() != s) {
            AnimPlay how;
            how.fade = std::max(fade, 0.0f);
            how.layer = l.layer;
            how.loop = l.loop;
            how.startTime = want;
            player.play(*s, how);
        }
        s->loop = l.loop;
        const float length = s->length();
        // Where it is now against where it should be, the short way round a loop.
        float now = s->normalizedTime();
        float diff = want - (l.loop ? static_cast<float>(fract(double(now))) : now);
        if (l.loop) diff -= std::round(diff);
        const float base = l.frozen ? 0.0f : l.rate * length; // AnimState::speed that plays at this rate
        if (l.frozen || std::fabs(diff) * std::max(length, 1e-3f) > snap) {
            // Too far off (or held still): there at once, keeping a loop's count of times round.
            s->setNormalizedTime(l.loop ? std::floor(now) + want : want);
            s->speed = base;
        } else {
            // Close: catch up over a tenth of a second instead of jumping.
            s->speed = base + diff * length / 0.1f;
        }
        if (l.frozen) s->pause();
        else s->resume();
        if (l.layer > 0) layer.setWeight(l.weight);
    }
}

std::vector<uint8_t> AnimSync::write(const AnimSyncState& state) const {
    std::vector<uint8_t> out;
    {
        WriteStream w(out);
        const uint32_t layers = static_cast<uint32_t>(std::min(state.layers.size(), kMaxAnimLayers));
        w.bits(layers, bitsRequired(static_cast<uint32_t>(kMaxAnimLayers)));
        for (uint32_t i = 0; i < layers; ++i) {
            AnimSyncLayer l = state.layers[i];
            w.integer(l.layer, 0, kMaxAnimLayers - 1);
            w.integer(l.state, 0, kMaxAnimNames - 1);
            w.boolean(l.frozen);
            w.boolean(l.loop);
            if (l.frozen) {
                float place = static_cast<float>(l.start);
                w.real(place, 0.0f, 1.0f, kPlaceStep);
            } else {
                w.bits(clockBits(l.start), 16);
                w.real(l.rate, -kRateRange, kRateRange, kRateStep);
            }
            if (l.layer > 0) w.real(l.weight, 0.0f, 1.0f, kWeightStep);
        }
        const uint32_t params = static_cast<uint32_t>(std::min(state.parameters.size(), kMaxAnimParameters));
        w.bits(params, bitsRequired(static_cast<uint32_t>(kMaxAnimParameters)));
        for (uint32_t i = 0; i < params; ++i) {
            AnimSyncParameter p = state.parameters[i];
            w.integer(p.index, 0, kMaxAnimParameters - 1);
            w.real(p.value, -kParamRange, kParamRange, kParamStep);
        }
    }
    if (out.size() > kMaxAnimBytes) out.resize(kMaxAnimBytes); // never: 4 layers and 8 parameters fit in 38
    return out;
}

bool AnimSync::read(const std::vector<uint8_t>& bytes, double clock, AnimSyncState& out) const {
    out = {};
    if (bytes.empty()) return false;
    ReadStream r(bytes.data(), bytes.size());
    uint32_t layers = 0;
    r.bits(layers, bitsRequired(static_cast<uint32_t>(kMaxAnimLayers)));
    if (!r.ok() || layers > kMaxAnimLayers) return false;
    for (uint32_t i = 0; i < layers; ++i) {
        AnimSyncLayer l;
        r.integer(l.layer, 0, kMaxAnimLayers - 1);
        r.integer(l.state, 0, kMaxAnimNames - 1);
        r.boolean(l.frozen);
        r.boolean(l.loop);
        if (l.frozen) {
            float place = 0.0f;
            r.real(place, 0.0f, 1.0f, kPlaceStep);
            l.start = double(place);
        } else {
            uint32_t ms = 0;
            r.bits(ms, 16);
            l.start = clockFrom(ms, clock);
            r.real(l.rate, -kRateRange, kRateRange, kRateStep);
        }
        if (l.layer > 0) r.real(l.weight, 0.0f, 1.0f, kWeightStep);
        if (!r.ok() || l.state >= m_states.size()) return false;
        out.layers.push_back(l);
    }
    uint32_t params = 0;
    r.bits(params, bitsRequired(static_cast<uint32_t>(kMaxAnimParameters)));
    if (!r.ok() || params > kMaxAnimParameters) return false;
    for (uint32_t i = 0; i < params; ++i) {
        AnimSyncParameter p;
        r.integer(p.index, 0, kMaxAnimParameters - 1);
        r.real(p.value, -kParamRange, kParamRange, kParamStep);
        if (!r.ok() || p.index >= m_parameters.size()) return false;
        out.parameters.push_back(p);
    }
    return r.ok();
}

} // namespace khy::net
