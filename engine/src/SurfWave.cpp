// A surf spot's waves (G369): see khy/SurfWave.h.
#include "khy/SurfWave.h"
#include "khy/JsonRead.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace khy {

namespace {

using json = nlohmann::json;
constexpr float kPi = 3.14159265f;

float smooth01(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

// A number in [-1, 1] for wave n of seed s, the same on every machine (integer hash, no float state).
float spread(uint32_t seed, int64_t n) {
    uint64_t x = uint64_t(n) * 0x9E3779B97F4A7C15ull ^ (uint64_t(seed) << 32 | seed);
    x ^= x >> 30;
    x *= 0xBF58476D1CE4E5B9ull;
    x ^= x >> 27;
    x *= 0x94D049BB133111EBull;
    x ^= x >> 31;
    return float(double(x >> 11) / double(1ull << 53)) * 2.0f - 1.0f;
}

int64_t floorDiv(int64_t a, int64_t b) {
    const int64_t q = a / b;
    return (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q;
}

} // namespace

float SurfBreak::peelSpeed() const {
    // The peel line meets the crest at peelAngle: the crest moves `speed` towards the beach, so the point where it
    // breaks runs along it at speed / tan(angle) (a small angle runs fast: a close-out).
    const float a = std::clamp(peelAngle, 5.0f, 85.0f) * kPi / 180.0f;
    return speed / std::tan(a);
}

SurfSpot SurfSpot::standard() {
    SurfSpot s;
    s.name = "reef";
    GerstnerWave a;
    a.direction = glm::vec2(1.0f, 0.0f);
    a.wavelength = 60.0f;
    a.amplitude = 0.25f;
    a.steepness = 0.3f;
    GerstnerWave b = a;
    b.direction = glm::normalize(glm::vec2(1.0f, 0.35f));
    b.wavelength = 23.0f;
    b.amplitude = 0.12f;
    b.phase = 1.3f;
    GerstnerWave c = a;
    c.direction = glm::normalize(glm::vec2(0.9f, -0.4f));
    c.wavelength = 7.0f;
    c.amplitude = 0.05f;
    c.steepness = 0.5f;
    c.phase = 2.9f;
    s.swell = { a, b, c };
    return s;
}

std::string SurfSpot::toJson() const {
    json j;
    j["kind"] = "khymera.surf";
    j["version"] = 1;
    j["name"] = name;
    j["seaLevel"] = seaLevel;
    json sw = json::array();
    for (const GerstnerWave& w : swell)
        sw.push_back({ { "direction", { w.direction.x, w.direction.y } }, { "wavelength", w.wavelength }, { "amplitude", w.amplitude },
                       { "steepness", w.steepness }, { "phase", w.phase } });
    j["swell"] = sw;
    const SurfBreak& b = brk;
    j["break"] = { { "origin", { b.origin.x, b.origin.y } }, { "direction", b.direction }, { "period", b.period }, { "setSize", b.setSize },
                   { "lull", b.lull }, { "height", b.height }, { "heightSpread", b.heightSpread }, { "bigLast", b.bigLast }, { "speed", b.speed },
                   { "width", b.width }, { "startDistance", b.startDistance }, { "breakDistance", b.breakDistance }, { "endDistance", b.endDistance },
                   { "standUp", b.standUp }, { "peelAngle", b.peelAngle }, { "peelSide", b.peelSide }, { "crestLength", b.crestLength },
                   { "shoulder", b.shoulder }, { "whitewater", b.whitewater }, { "whitewaterFade", b.whitewaterFade }, { "lipCurl", b.lipCurl },
                   { "faceWall", b.faceWall }, { "spray", b.spray }, { "seed", b.seed } };
    return j.dump(1);
}

bool SurfSpot::fromJson(const std::string& text, std::string* why) try {
    const json j = json::parse(text, nullptr, false);
    auto fail = [&](const char* m) {
        if (why) *why = m;
        return false;
    };
    if (j.is_discarded() || !j.is_object()) return fail("not JSON");
    if (j.value("kind", std::string()) != "khymera.surf") return fail("not a surf spot (kind is not \"khymera.surf\")");
    if (j.value("version", 0) > 1) return fail("made by a newer engine (version above 1)");
    SurfSpot s;
    s.name = j.value("name", s.name);
    s.seaLevel = j.value("seaLevel", s.seaLevel);
    s.swell.clear();
    if (j.contains("swell") && j["swell"].is_array())
        for (const json& w : j["swell"]) {
            if (s.swell.size() >= size_t(OceanWaves::kMaxWaves)) break;
            GerstnerWave g;
            if (w.contains("direction") && w["direction"].is_array() && w["direction"].size() == 2)
                g.direction = glm::vec2(w["direction"][0].get<float>(), w["direction"][1].get<float>());
            const float len = glm::length(g.direction);
            if (len < 1e-4f) g.direction = glm::vec2(1.0f, 0.0f);
            else if (std::abs(len - 1.0f) > 1e-5f) g.direction /= len; // as saved when it was already one long: the same waves
            g.wavelength = std::max(0.5f, w.value("wavelength", g.wavelength));
            g.amplitude = std::max(0.0f, w.value("amplitude", g.amplitude));
            g.steepness = std::clamp(w.value("steepness", g.steepness), 0.0f, 1.0f);
            g.phase = w.value("phase", g.phase);
            s.swell.push_back(g);
        }
    if (j.contains("break") && j["break"].is_object()) {
        const json& b = j["break"];
        SurfBreak& o = s.brk;
        if (b.contains("origin") && b["origin"].is_array() && b["origin"].size() == 2) o.origin = glm::vec2(b["origin"][0].get<float>(), b["origin"][1].get<float>());
#define KHY_SURF_FIELD(f) o.f = b.value(#f, o.f)
        KHY_SURF_FIELD(direction);
        KHY_SURF_FIELD(period);
        KHY_SURF_FIELD(setSize);
        KHY_SURF_FIELD(lull);
        KHY_SURF_FIELD(height);
        KHY_SURF_FIELD(heightSpread);
        KHY_SURF_FIELD(bigLast);
        KHY_SURF_FIELD(speed);
        KHY_SURF_FIELD(width);
        KHY_SURF_FIELD(startDistance);
        KHY_SURF_FIELD(breakDistance);
        KHY_SURF_FIELD(endDistance);
        KHY_SURF_FIELD(standUp);
        KHY_SURF_FIELD(peelAngle);
        KHY_SURF_FIELD(peelSide);
        KHY_SURF_FIELD(crestLength);
        KHY_SURF_FIELD(shoulder);
        KHY_SURF_FIELD(whitewater);
        KHY_SURF_FIELD(whitewaterFade);
        KHY_SURF_FIELD(lipCurl);
        KHY_SURF_FIELD(faceWall);
        KHY_SURF_FIELD(spray);
        KHY_SURF_FIELD(seed);
#undef KHY_SURF_FIELD
        if (o.period <= 0.5f || o.setSize < 1 || o.speed <= 0.1f || o.width <= 0.5f) return fail("the break needs a period, a set of at least one wave, a speed and a width");
        if (!(o.startDistance < o.breakDistance && o.breakDistance < o.endDistance)) return fail("the break's distances must run start < break < end");
        o.lull = std::max(0.0f, o.lull);
        o.lipCurl = std::clamp(o.lipCurl, 0.05f, 1.5f);
        o.faceWall = std::clamp(o.faceWall, 0.0f, 1.0f);
        o.spray = std::clamp(o.spray, 0.0f, 3.0f);
        o.peelSide = o.peelSide < 0 ? -1 : 1;
    }
    *this = std::move(s);
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(why, e);
}

bool SurfSpot::loadJson(const std::string& path, std::string* why) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        if (why) *why = "can't open " + path;
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    return fromJson(ss.str(), why);
}

bool SurfSpot::saveJson(const std::string& path, std::string* why) const {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) {
        if (why) *why = "can't write " + path;
        return false;
    }
    f << toJson() << '\n';
    return bool(f);
}

SurfWaves::SurfWaves(const SurfSpot& spot) { setSpot(spot); }

void SurfWaves::setSpot(const SurfSpot& spot) {
    m_spot = spot;
    m_swell.waves() = spot.swell;
    m_swell.seaLevel = spot.seaLevel;
    m_dir = glm::vec2(std::cos(spot.brk.direction), std::sin(spot.brk.direction));
    m_side = glm::vec2(-m_dir.y, m_dir.x); // + to the right looking along the travel (at the beach)
}

float SurfWaves::waveSize(int64_t n) const {
    const SurfBreak& b = m_spot.brk;
    const int64_t j = n - floorDiv(n, b.setSize) * b.setSize; // its place in the set
    const float build = b.setSize > 1 ? b.bigLast * float(j) / float(b.setSize - 1) : 0.0f;
    return std::max(0.0f, b.height * (1.0f + build) * (1.0f + b.heightSpread * spread(b.seed, n)));
}

SurfCrest SurfWaves::crest(int64_t n, double t) const {
    const SurfBreak& b = m_spot.brk;
    const int64_t k = floorDiv(n, b.setSize);
    const int64_t j = n - k * b.setSize;
    SurfCrest c;
    c.index = n;
    c.born = double(k) * double(b.cycle()) + double(j) * double(b.period);
    c.height = waveSize(n);
    c.travelled = float(double(b.speed) * (t - c.born));
    c.breaksAt = c.born + double((b.breakDistance - b.startDistance) / b.speed);
    return c;
}

void SurfWaves::crests(double t, std::vector<SurfCrest>& out) const {
    out.clear();
    const SurfBreak& b = m_spot.brk;
    const double life = double((b.endDistance - b.startDistance + 3.0f * b.width) / b.speed);
    const double cycle = double(b.cycle());
    const int64_t k0 = int64_t(std::floor((t - life) / cycle)), k1 = int64_t(std::floor(t / cycle));
    for (int64_t k = k1; k >= k0; --k) // newest first is nearest the sea: seaward first after reversing below
        for (int j = b.setSize - 1; j >= 0; --j) {
            const SurfCrest c = crest(k * b.setSize + j, t);
            if (t < c.born || double(c.travelled) > double(b.endDistance - b.startDistance) + 3.0 * double(b.width)) continue;
            out.push_back(c);
        }
}

SurfWaves::Local SurfWaves::local(const glm::vec2& xz) const {
    const glm::vec2 d = xz - m_spot.brk.origin;
    return { glm::dot(d, m_dir), glm::dot(d, m_side) };
}

float SurfWaves::profile(const SurfCrest& c, const Local& p, double t, float* stageOut, float* toPeelOut, float* lipOut) const {
    const SurfBreak& b = m_spot.brk;
    const float crestAt = b.startDistance + c.travelled;
    const float u = p.along - crestAt; // + in front of the crest (beachward)
    if (u < -3.0f * b.width || u > 2.0f * b.width) return 0.0f;
    // Along the crest: x from the peak towards where it peels. It peels crestLength, the far side of the peak fades
    // over half the shoulder (a peak with one makeable side).
    const float x = p.side * float(b.peelSide);
    float taper;
    if (x >= 0.0f) {
        const float over = std::max(0.0f, x - b.crestLength);
        taper = (1.0f - 0.35f * std::min(1.0f, x / std::max(1.0f, b.crestLength))) * std::exp(-over * over / 400.0f);
    } else {
        const float w = std::max(1.0f, 0.5f * b.shoulder);
        taper = std::exp(-x * x / (w * w));
    }
    if (taper < 1e-3f) return 0.0f;
    // Rising out of the swell towards the break line.
    const float rise = smooth01((crestAt - b.startDistance) / std::max(1.0f, b.breakDistance - b.startDistance));
    // The peel: where along the crest it has broken by now (before the break time this is behind the peak, so the
    // same subtraction says how far ahead the break still is).
    const float peelSpeed = b.peelSpeed();
    const float peelAt = float(double(peelSpeed) * (t - c.breaksAt));
    const float toPeel = x - peelAt;
    float stage, size = 1.0f, lip = 0.0f;
    if (toPeel >= 0.0f) {
        // Far out on the shoulder it is a lower, rounder swell; it stands up and gains height as the peel comes.
        const float near = std::clamp(1.0f - toPeel / std::max(1.0f, b.shoulder), 0.0f, 1.0f);
        stage = rise * (0.45f + 0.55f * near);
        size = 0.8f + 0.2f * near;
        lip = smooth01((stage - 0.85f) / 0.15f);
    } else {
        // Broken here for tau seconds: the lip throws and collapses (0.6 s), then a bore that halves every
        // whitewaterFade m it rolls.
        const float tau = -toPeel / std::max(0.1f, peelSpeed);
        stage = 1.0f + tau;
        const float collapse = smooth01(tau / 0.6f);
        const float bore = b.whitewater * std::pow(0.5f, b.speed * tau / std::max(1.0f, b.whitewaterFade));
        size = (1.0f - collapse) + collapse * bore;
        lip = 1.0f - collapse;
    }
    const float h = c.height * taper * rise * size;
    // Front to back: the back slope is long, the face shortens as it stands up (and is a step once broken).
    const float back = 0.6f * b.width;
    const float front = std::max(0.08f * b.width, 0.4f * b.width * (1.0f - b.standUp * 0.85f * std::min(stage, 1.0f)));
    float shape;
    if (u <= 0.0f) shape = std::exp(-2.0f * (u / back) * (u / back));
    else shape = std::exp(-2.0f * (u / front) * (u / front)) - 0.12f * std::exp(-((u - 1.6f * front) / front) * ((u - 1.6f * front) / front));
    if (stageOut) *stageOut = stage;
    if (toPeelOut) *toPeelOut = toPeel;
    if (lipOut) *lipOut = lip * std::clamp(1.0f - std::abs(u) / std::max(0.5f, front), 0.0f, 1.0f);
    return h * shape;
}

float SurfWaves::crestProfile(const SurfCrest& c, float along, float side, double t, float* stage, float* toPeel, float* lip) const {
    return profile(c, { along, side }, t, stage, toPeel, lip);
}

float SurfWaves::breakerHeight(const glm::vec2& xz, double t) const {
    thread_local std::vector<SurfCrest> list; // its storage kept: no allocation per query
    crests(t, list);
    const Local p = local(xz);
    float h = 0.0f;
    for (const SurfCrest& c : list) h += profile(c, p, t, nullptr, nullptr, nullptr);
    return h;
}

float SurfWaves::height(const glm::vec2& xz, double t) const {
    const float swell = m_spot.swell.empty() ? m_spot.seaLevel : m_swell.height(xz, float(std::fmod(t, 3600.0)));
    return swell + breakerHeight(xz, t);
}

SurfFace SurfWaves::face(const glm::vec2& xz, double t) const {
    SurfFace f;
    thread_local std::vector<SurfCrest> list; // its storage kept: no allocation per query
    crests(t, list);
    const Local p = local(xz);
    const SurfBreak& b = m_spot.brk;
    float best = 0.0f;
    auto breakers = [&](const glm::vec2& at) {
        const Local q = local(at);
        float h = 0.0f;
        for (const SurfCrest& c : list) h += profile(c, q, t, nullptr, nullptr, nullptr);
        return h;
    };
    for (const SurfCrest& c : list) {
        float stage = 0.0f, toPeel = 0.0f, lip = 0.0f;
        const float h = profile(c, p, t, &stage, &toPeel, &lip);
        if (h <= best) continue;
        best = h;
        f.wave = c.index;
        f.waveHeight = h;
        f.stage = stage;
        f.toPeel = toPeel;
        f.lip = lip;
        f.broken = stage > 1.0f;
        f.onFace = p.along > b.startDistance + c.travelled && h > 0.05f;
    }
    const float swellT = float(std::fmod(t, 3600.0));
    // The slope: the swell's from its own derivatives, the breakers' with the list of crests already in hand.
    glm::vec2 swellSlope(0.0f);
    const float swell = m_spot.swell.empty() ? m_spot.seaLevel : m_swell.heightAndSlope(xz, swellT, swellSlope);
    f.height = swell + best;
    const float e = 0.1f;
    const glm::vec2 ex(e, 0.0f), ez(0.0f, e);
    const float hx = 2.0f * e * swellSlope.x + breakers(xz + ex) - breakers(xz - ex);
    const float hz = 2.0f * e * swellSlope.y + breakers(xz + ez) - breakers(xz - ez);
    f.normal = glm::normalize(glm::vec3(-hx, 2.0f * e, -hz));
    f.steepness = std::clamp(std::acos(std::clamp(f.normal.y, -1.0f, 1.0f)) / (0.5f * kPi), 0.0f, 1.0f);
    // The water's movement: the swell's orbit, and the breaker carrying water with it (a bore pushes hardest).
    glm::vec3 flow = m_spot.swell.empty() ? glm::vec3(0.0f) : m_swell.velocity(xz, swellT);
    if (f.wave >= 0) {
        // Near the top of a breaking wave the water moves with the crest at nearly its speed (what carries a
        // surfer); a small wave, or the low part of the face, carries less.
        const float carry = f.broken ? 0.9f : 0.75f;
        flow += glm::vec3(m_dir.x, 0.0f, m_dir.y) * (b.speed * carry * std::min(1.0f, f.waveHeight / std::max(0.2f, 0.6f * b.height)));
        // Up and down with the face passing under a still point: how fast the breakers' height there changes.
        flow.y += (breakers(xz - m_dir * (b.speed * 0.05f)) - breakers(xz)) / 0.05f; // the crest moves +dir: later here is behind now
    }
    f.flow = flow;
    return f;
}

} // namespace khy
