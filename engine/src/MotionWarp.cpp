// Credit: see khy/MotionWarp.h.
#include "khy/MotionWarp.h"

#include "khy/AnimRig.h"
#include "khy/Animator.h"
#include "khy/Index.h"
#include "khy/JsonRead.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace khy {

namespace {

using nlohmann::json;

glm::vec3 dirOfYaw(float yaw) {
    const float r = glm::radians(yaw);
    return glm::vec3(std::sin(r), 0.0f, -std::cos(r));
}
// The right of a horizontal forward (x right, y up, z forward stays right-handed with Locomotion's frame).
glm::vec3 rightOf(const glm::vec3& f) { return glm::vec3(-f.z, 0.0f, f.x); }

// Fritsch-Carlson slopes: a monotone curve through the knots (no overshoot).
template <typename Knot> void monotoneSlopes(std::vector<Knot>& k) {
    const size_t n = k.size();
    if (n < 2) {
        for (Knot& x : k) x.slope = 0.0f;
        return;
    }
    std::vector<float> d(n - 1);
    for (size_t i = 0; i + 1 < n; ++i) d[i] = (k[i + 1].value - k[i].value) / std::max(1e-5f, k[i + 1].time - k[i].time);
    k[0].slope = d[0];
    k[n - 1].slope = d[n - 2];
    for (size_t i = 1; i + 1 < n; ++i) {
        const float a = d[i - 1], b = d[i];
        k[i].slope = a * b <= 0.0f ? 0.0f : 2.0f / (1.0f / a + 1.0f / b); // harmonic mean: never more than twice the smaller
    }
}

template <typename Knot> float sampleKnots(const std::vector<Knot>& k, float t) {
    if (k.empty()) return 0.0f;
    if (t <= k.front().time) return k.front().value;
    if (t >= k.back().time) return k.back().value;
    size_t i = 0;
    while (i + 2 < k.size() && t > k[i + 1].time) ++i;
    const Knot& a = k[i];
    const Knot& b = k[i + 1];
    const float h = std::max(1e-5f, b.time - a.time);
    const float u = (t - a.time) / h;
    const float u2 = u * u, u3 = u2 * u;
    return (2 * u3 - 3 * u2 + 1) * a.value + (u3 - 2 * u2 + u) * h * a.slope + (-2 * u3 + 3 * u2) * b.value + (u3 - u2) * h * b.slope;
}

} // namespace

glm::vec3 WarpTrack::at(float time) const {
    if (path.empty()) return glm::vec3(0.0f);
    const float f = std::clamp(time * sampleRate, 0.0f, static_cast<float>(path.size() - 1));
    const size_t i = std::min(static_cast<size_t>(f), path.size() - 1);
    const size_t j = std::min(i + 1, path.size() - 1);
    return glm::mix(path[i], path[j], f - static_cast<float>(i));
}

const WarpWindow* WarpTrack::window(const std::string& target) const {
    for (const WarpWindow& w : windows)
        if (w.target == target) return &w;
    return nullptr;
}

const WarpContact* WarpTrack::contactAt(uint8_t limb, float time) const {
    for (const WarpContact& c : contacts)
        if (c.limb == limb && time >= c.start && time <= c.end) return &c;
    return nullptr;
}

float WarpTrack::peak() const {
    float top = 0.0f;
    for (const glm::vec3& p : path) top = std::max(top, p.y);
    return top;
}

bool WarpTrack::fromJson(const std::string& text, std::string* error) try {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    const json j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return fail("not a JSON object");
    WarpTrack out = *this;
    for (auto it = j.begin(); it != j.end(); ++it) {
        const std::string& key = it.key();
        const json& v = it.value();
        if (key == "clip" && v.is_string()) out.clip = v.get<std::string>();
        else if (key == "sampleRate" && v.is_number() && v.get<float>() > 0.0f) out.sampleRate = v.get<float>();
        else if (key == "obstacleHeight" && v.is_number()) out.obstacleHeight = v.get<float>();
        else if (key == "path" && v.is_array()) {
            out.path.clear();
            for (const json& p : v) {
                if (!p.is_array() || p.size() != 3 || !p[0].is_number() || !p[1].is_number() || !p[2].is_number())
                    return fail("path: each point is [x, y, z]");
                out.path.emplace_back(p[0].get<float>(), p[1].get<float>(), p[2].get<float>());
            }
        } else if (key == "windows" && v.is_array()) {
            out.windows.clear();
            for (const json& w : v) {
                if (!w.is_object()) return fail("windows: each is {\"target\", \"start\", \"end\"}");
                WarpWindow win;
                for (auto f = w.begin(); f != w.end(); ++f) {
                    if (f.key() == "target" && f.value().is_string()) win.target = f.value().get<std::string>();
                    else if (f.key() == "start" && f.value().is_number()) win.start = f.value().get<float>();
                    else if (f.key() == "end" && f.value().is_number()) win.end = f.value().get<float>();
                    else return fail("windows: unknown or wrong field '" + f.key() + "'");
                }
                if (win.target.empty() || win.end < win.start) return fail("windows: a window needs a target and end >= start");
                out.windows.push_back(win);
            }
            std::sort(out.windows.begin(), out.windows.end(), [](const WarpWindow& a, const WarpWindow& b) { return a.start < b.start; });
        } else if (key == "contacts" && v.is_array()) {
            static const char* names[] = { "handL", "handR", "footL", "footR" };
            out.contacts.clear();
            for (const json& c : v) {
                if (!c.is_object()) return fail("contacts: each is {\"limb\", \"start\", \"end\", \"offset\"}");
                WarpContact wc;
                for (auto f = c.begin(); f != c.end(); ++f) {
                    const json& fv = f.value();
                    if (f.key() == "limb" && fv.is_string()) {
                        const auto n = std::find(std::begin(names), std::end(names), fv.get<std::string>());
                        if (n == std::end(names)) return fail("contacts: limb is handL, handR, footL or footR");
                        wc.limb = static_cast<uint8_t>(n - std::begin(names));
                    } else if (f.key() == "start" && fv.is_number()) wc.start = fv.get<float>();
                    else if (f.key() == "end" && fv.is_number()) wc.end = fv.get<float>();
                    else if (f.key() == "offset" && fv.is_array() && fv.size() == 3 && fv[0].is_number() && fv[1].is_number() && fv[2].is_number())
                        wc.offset = glm::vec3(fv[0].get<float>(), fv[1].get<float>(), fv[2].get<float>());
                    else return fail("contacts: unknown or wrong field '" + f.key() + "'");
                }
                out.contacts.push_back(wc);
            }
        } else {
            return fail("unknown or wrong field '" + key + "'");
        }
    }
    *this = std::move(out);
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
}

std::string WarpTrack::toJson() const {
    json j;
    j["clip"] = clip;
    j["sampleRate"] = sampleRate;
    j["obstacleHeight"] = obstacleHeight;
    json p = json::array();
    for (const glm::vec3& v : path) p.push_back({ std::round(v.x * 1e4f) / 1e4f, std::round(v.y * 1e4f) / 1e4f, std::round(v.z * 1e4f) / 1e4f });
    j["path"] = p;
    json w = json::array();
    for (const WarpWindow& win : windows) w.push_back({ { "target", win.target }, { "start", win.start }, { "end", win.end } });
    j["windows"] = w;
    static const char* names[] = { "handL", "handR", "footL", "footR" };
    json c = json::array();
    for (const WarpContact& x : contacts)
        c.push_back({ { "limb", names[std::min<int>(x.limb, 3)] }, { "start", x.start }, { "end", x.end }, { "offset", { x.offset.x, x.offset.y, x.offset.z } } });
    j["contacts"] = c;
    return j.dump(1);
}

WarpTrack bakeWarpTrack(const AnimationSet& set, const ModelData& model, int clip, int bone) {
    WarpTrack out;
    if (clip < 0 || clip >= static_cast<int>(set.clipCount())) return out;
    out.clip = set.clipName(clip);
    const float len = set.duration(clip);
    if (len <= 0.0f) return out;
    const int samples = std::max(2, static_cast<int>(std::ceil(len * 30.0f)) + 1);
    const std::vector<glm::vec3> track = set.boneTrack(model, bone, clip, samples);
    if (track.size() < 2) return out;
    out.sampleRate = static_cast<float>(samples - 1) / len;
    glm::vec3 fwd = modelForward(model);
    fwd.y = 0.0f;
    fwd = glm::length(fwd) > 1e-4f ? glm::normalize(fwd) : glm::vec3(0, 0, 1);
    const glm::vec3 right = rightOf(fwd);
    out.path.reserve(track.size());
    for (const glm::vec3& p : track) {
        const glm::vec3 d = p - track.front();
        out.path.emplace_back(glm::dot(d, right), d.y, glm::dot(d, fwd));
    }
    return out;
}

bool bakeContactPath(WarpTrack& track, const AnimationSet& set, const ModelData& model, int clip, int pelvis, const int limbs[4],
                     float floorY, float topY, float edgeY) {
    if (clip < 0 || clip >= static_cast<int>(set.clipCount()) || pelvis < 0) return false;
    const float len = set.duration(clip);
    if (len <= 0.0f) return false;
    const int n = std::max(3, static_cast<int>(std::ceil(len * 30.0f)) + 1);
    const float rate = static_cast<float>(n - 1) / len;
    const std::vector<glm::vec3> pel = set.boneTrack(model, pelvis, clip, n);
    if (static_cast<int>(pel.size()) != n) return false;
    std::vector<glm::vec3> limb[4];
    for (int l = 0; l < 4; ++l)
        if (limbs[l] >= 0) limb[l] = set.boneTrack(model, limbs[l], clip, n);
    // Which frames each limb holds on (clip heights; the clip's root is on
    // the floor it starts from, so these are heights above that floor).
    glm::vec3 fwd = modelForward(model);
    fwd.y = 0.0f;
    fwd = glm::length(fwd) > 1e-4f ? glm::normalize(fwd) : glm::vec3(0, 0, 1);
    // A limb going forward isn't holding on, it is reaching (a hand on its
    // way to the edge at edge height, a foot stepping): one that holds
    // stays put or goes back as the body passes over it.
    const float reach = 0.5f; // m/s forward
    const float tol = 0.1f, still = 1.0f; // m, m/s up or down (a quick climb's hands slide a little as they push)
    std::vector<char> hold[4];
    int firstHand = n;
    for (int l = 0; l < 4; ++l) {
        hold[l].assign(static_cast<size_t>(n), 0);
        if (static_cast<int>(limb[l].size()) != n) continue;
        for (int i = 0; i < n; ++i) {
            const int a = std::max(0, i - 1), b = std::min(n - 1, i + 1);
            const float vy = (limb[l][toIndex(b)].y - limb[l][toIndex(a)].y) * rate / static_cast<float>(b - a);
            const float y = limb[l][toIndex(i)].y;
            const float vf = glm::dot(limb[l][toIndex(b)] - limb[l][toIndex(a)], fwd) * rate / static_cast<float>(b - a);
            if (std::abs(vy) > still || vf > reach) continue;
            if (l < 2) hold[l][toIndex(i)] = y > edgeY - tol && y < edgeY + 2.5f * tol ? 1 : 0; // a hand pressing on the top lifts its wrist as the arm straightens
            else hold[l][toIndex(i)] = std::abs(y - floorY) < tol || std::abs(y - topY) < tol ? 1 : 0;
        }
        // A blip isn't a hold: at least 3 frames.
        for (int i = 0; i < n;) {
            int j = i;
            while (j < n && hold[l][toIndex(j)] == hold[l][toIndex(i)]) ++j;
            if (hold[l][toIndex(i)] && j - i < 3)
                for (int k = i; k < j; ++k) hold[l][toIndex(k)] = 0;
            i = j;
        }
        if (l < 2)
            for (int i = 0; i < n; ++i)
                if (hold[l][toIndex(i)]) {
                    firstHand = std::min(firstHand, i);
                    break;
                }
    }
    // A foot on the top only counts once a hand has held the edge (before,
    // a foot that high is on the wall or in the air).
    for (int l = 2; l < 4; ++l)
        for (int i = 0; i < n; ++i)
            if (hold[l][toIndex(i)] && std::abs(limb[l][toIndex(i)].y - topY) < tol && std::abs(topY - floorY) > 2.0f * tol && i < firstHand) hold[l][toIndex(i)] = 0;
    bool any = false;
    for (int l = 0; l < 4; ++l) any = any || std::find(hold[l].begin(), hold[l].end(), 1) != hold[l].end();
    if (!any) return false;

    // The body path (model space, from frame 0). Up: the floor under the
    // feet, from where they start to where they end (down to up, never
    // back), so the body's origin is always where the feet stand and only
    // that rise comes out of the clip (the played clip = clip - path up).
    // Across: while limbs hold on, the body moves so they stay where they
    // took hold (in-place clips move the limbs back instead of the body
    // forward); with none, it carries on as it was going.
    std::vector<float> up(static_cast<size_t>(n), 0.0f);
    if (static_cast<int>(limb[2].size()) == n && static_cast<int>(limb[3].size()) == n) {
        auto low = [&](int i) { return std::min(limb[2][static_cast<size_t>(i)].y, limb[3][static_cast<size_t>(i)].y); };
        const float from = low(0), to = low(n - 1);
        const float rise = topY - floorY; // how far the feet's floor rises
        float best = 0.0f;
        for (int i = 0; i < n; ++i) {
            const float s = std::abs(to - from) > 0.05f ? std::clamp((low(i) - from) / (to - from), 0.0f, 1.0f) : 1.0f;
            best = std::max(best, s);
            up[static_cast<size_t>(i)] = rise * best;
        }
    }
    auto offset = [&](int l, int i) { return limb[l][static_cast<size_t>(i)] - glm::vec3(0.0f, up[static_cast<size_t>(i)], 0.0f); };
    std::vector<glm::vec3> body(static_cast<size_t>(n), glm::vec3(0.0f));
    glm::vec3 anchor[4];
    int since[4] = { -1, -1, -1, -1 };
    glm::vec3 drift(0.0f); // horizontal speed per frame with nothing holding on
    for (int i = 0; i < n; ++i) {
        const glm::vec3 prev = i == 0 ? glm::vec3(0.0f) : body[static_cast<size_t>(i - 1)];
        const glm::vec3 free = prev + drift;
        glm::vec3 sum(0.0f);
        float weight = 0.0f;
        for (int l = 0; l < 4; ++l) {
            if (hold[l].empty() || !hold[l][static_cast<size_t>(i)]) {
                since[l] = -1;
                continue;
            }
            if (since[l] < 0) {
                since[l] = i;
                anchor[l] = free + offset(l, i); // takes hold where it is
            }
            const float w = std::min(1.0f, static_cast<float>(i - since[l] + 1) / 3.0f); // no jerk where a hold starts
            sum += (anchor[l] - offset(l, i)) * w;
            weight += w;
        }
        glm::vec3 b = weight > 0.0f ? glm::mix(free, sum / weight, std::min(1.0f, weight)) : free;
        b.y = up[static_cast<size_t>(i)];
        body[static_cast<size_t>(i)] = b;
        if (i > 0) drift = weight > 0.0f ? glm::vec3(b.x - prev.x, 0.0f, b.z - prev.z) : drift * 0.85f; // a swing slows down
    }
    // The holds, per limb, for the runtime's contact IK.
    std::vector<WarpContact> contacts;
    for (int l = 0; l < 4; ++l) {
        for (int i = 0; i < n && !hold[l].empty();) {
            if (!hold[l][static_cast<size_t>(i)]) {
                ++i;
                continue;
            }
            int j = i;
            while (j < n && hold[l][static_cast<size_t>(j)]) ++j;
            WarpContact c;
            c.limb = static_cast<uint8_t>(l);
            c.start = static_cast<float>(i) / rate;
            c.end = static_cast<float>(j - 1) / rate;
            c.offset = offset(l, i); // turned into the clip frame below
            contacts.push_back(c);
            i = j;
        }
    }
    const glm::vec3 right = rightOf(fwd);
    auto toClip = [&](const glm::vec3& d) { return glm::vec3(glm::dot(d, right), d.y, glm::dot(d, fwd)); };
    track.clip = set.clipName(clip);
    track.sampleRate = rate;
    track.path.clear();
    for (const glm::vec3& b : body) track.path.push_back(toClip(b));
    // Offsets from the body origin (the model's origin: the feet).
    for (WarpContact& c : contacts) c.offset = toClip(c.offset);
    track.contacts = std::move(contacts);
    return true;
}

bool findVaultWindows(WarpTrack& track, const AnimationSet* set, const ModelData* model, int clip, int handL, int handR) {
    const size_t n = track.path.size();
    if (n < 4) return false;
    size_t top = 0;
    for (size_t i = 0; i < n; ++i)
        if (track.path[i].y > track.path[top].y) top = i;
    const float rise = track.path[top].y;
    if (rise < 0.2f || top == 0 || top == n - 1 || track.path.back().y > 0.5f * rise) return false;
    auto time = [&](size_t i) { return static_cast<float>(i) / track.sampleRate; };
    size_t up = 0, down = top, floor = n - 1;
    while (up < top && track.path[up].y < 0.5f * rise) ++up;
    while (down < n - 1 && track.path[down].y > 0.5f * rise) ++down;
    for (size_t i = down; i < n; ++i)
        if (track.path[i].y <= 0.05f * rise) {
            floor = i;
            break;
        }
    if (!(up < down && down <= floor)) return false;
    track.windows = { { "frontLedge", 0.0f, time(up) }, { "backLedge", time(up), time(down) }, { "backFloor", time(down), time(floor) } };
    if (set && model && clip >= 0 && handL >= 0 && handR >= 0) {
        const std::vector<glm::vec3> l = set->boneTrack(*model, handL, clip, static_cast<int>(n));
        const std::vector<glm::vec3> r = set->boneTrack(*model, handR, clip, static_cast<int>(n));
        if (l.size() == n && r.size() == n) {
            auto spread = [&](const std::vector<glm::vec3>& h, float& mean) {
                float lo = 1e9f, hi = -1e9f, sum = 0.0f;
                for (size_t i = up; i <= down; ++i) {
                    lo = std::min(lo, h[i].y);
                    hi = std::max(hi, h[i].y);
                    sum += h[i].y;
                }
                mean = sum / static_cast<float>(down - up + 1);
                return hi - lo;
            };
            float meanL = 0.0f, meanR = 0.0f;
            const float sl = spread(l, meanL), sr = spread(r, meanR);
            track.obstacleHeight = std::max(0.2f, (sl < sr ? meanL : meanR) - 0.05f); // the wrist sits a palm above the top
            // The planted hand (the one that moves least) holds the fence from where it lands to where the body is halfway down again: a
            // contact for the runtime to pin (task 46b; before, the clip's hand drifted 3 to 15 cm off the top and let go early).
            track.contacts.erase(std::remove_if(track.contacts.begin(), track.contacts.end(), [](const WarpContact& c) { return c.limb == WarpHandL || c.limb == WarpHandR; }),
                                 track.contacts.end());
            WarpContact c;
            c.limb = sl < sr ? WarpHandL : WarpHandR;
            c.start = time(up);
            c.end = time(down);
            track.contacts.push_back(c);
        }
    }
    return true;
}

void MotionWarp::start(std::shared_ptr<const WarpTrack> track, const glm::vec3& startFeet, float yaw, const std::vector<WarpTarget>& targets,
                       float heightScale, float startTime) {
    m_track = std::move(track);
    for (auto& k : m_knots) k.clear();
    if (!m_track || m_track->path.empty()) {
        m_track.reset();
        return;
    }
    m_origin = startFeet;
    m_forward = dirOfYaw(yaw);
    m_right = rightOf(m_forward);
    m_scale = heightScale;
    m_startTime = std::clamp(startTime, 0.0f, m_track->duration());
    m_clipStart = m_track->at(m_startTime);
    for (int a = 0; a < 3; ++a) m_knots[a].push_back({ m_startTime, 0.0f, 0.0f });
    const glm::vec3 gain(1.0f, m_scale, 1.0f);
    for (const WarpWindow& w : m_track->windows) {
        if (w.end <= m_startTime + 1e-4f) continue;
        const auto t = std::find_if(targets.begin(), targets.end(), [&](const WarpTarget& x) { return x.name == w.target; });
        if (t == targets.end()) continue;
        const glm::vec3 d = t->position - m_origin;
        const glm::vec3 want(glm::dot(d, m_right), d.y, glm::dot(d, m_forward));
        const glm::vec3 clip = gain * (m_track->at(w.end) - m_clipStart);
        for (int a = 0; a < 3; ++a) {
            if (!(t->axes & (1 << a))) continue;
            std::vector<Knot>& k = m_knots[a];
            const float s = std::max(w.start, k.back().time);
            const float e = std::max(w.end, s + 1e-3f);
            if (s > k.back().time + 1e-5f) k.push_back({ s, k.back().value, 0.0f }); // held until the window opens
            k.push_back({ e, want[a] - clip[a], 0.0f });
        }
    }
    for (auto& k : m_knots) monotoneSlopes(k);
}

glm::vec3 MotionWarp::local(float time) const {
    const glm::vec3 gain(1.0f, m_scale, 1.0f);
    glm::vec3 p = gain * (m_track->at(time) - m_clipStart);
    for (int a = 0; a < 3; ++a) p[a] += sampleKnots(m_knots[a], time);
    return p;
}

glm::vec3 MotionWarp::at(float time) const {
    if (!m_track) return m_origin;
    const glm::vec3 l = local(time);
    return m_origin + m_right * l.x + glm::vec3(0.0f, l.y, 0.0f) + m_forward * l.z;
}

} // namespace khy
