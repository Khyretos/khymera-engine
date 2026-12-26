// A surfer on a surf spot's waves (G371): see khy/SurfRider.h.
#include "khy/SurfRider.h"
#include "khy/JsonRead.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace khy {

namespace {
using json = nlohmann::json;
constexpr float kGravity = 9.81f;
constexpr float kMaxStep = 1.0f / 120.0f; // steps longer than this are split (a slow frame must not change the ride)

glm::vec2 flat(const glm::vec3& v) { return glm::vec2(v.x, v.z); }

// An angle in (-pi, pi].
float wrapAngle(float a) {
    while (a > 3.14159265f) a -= 6.2831853f;
    while (a < -3.14159265f) a += 6.2831853f;
    return a;
}
} // namespace

#define KHY_BOARD_FIELDS(X)                                                                                                     \
    X(length) X(paddlePush) X(paddleSpeed) X(paddleTurn) X(paddleDrag) X(paddleGrip) X(catchSteepness) X(catchShare) X(popUpTime) \
    X(slopePull) X(rideDrag) X(railGrip) X(carve) X(carveSpeed) X(carveDrag) X(sinkSpeed) X(maxSteepness) X(lipTime) X(holdDown) \
    X(leash) X(recover)

std::string SurfBoard::toJson() const {
    json j;
    j["kind"] = "khymera.surfboard";
    j["version"] = 1;
    j["name"] = name;
#define KHY_W(f) j[#f] = f;
    KHY_BOARD_FIELDS(KHY_W)
#undef KHY_W
    return j.dump(1);
}

bool SurfBoard::fromJson(const std::string& text, std::string* why) try {
    const json j = json::parse(text, nullptr, false);
    auto fail = [&](const char* m) {
        if (why) *why = m;
        return false;
    };
    if (j.is_discarded() || !j.is_object()) return fail("not JSON");
    if (j.value("kind", std::string()) != "khymera.surfboard") return fail("not a surfboard (kind is not \"khymera.surfboard\")");
    if (j.value("version", 0) > 1) return fail("made by a newer engine (version above 1)");
    SurfBoard b;
    b.name = j.value("name", b.name);
#define KHY_R(f) b.f = j.value(#f, b.f);
    KHY_BOARD_FIELDS(KHY_R)
#undef KHY_R
    // Numbers that would make the step blow up or never end.
    b.length = std::clamp(b.length, 0.5f, 6.0f);
    b.paddleSpeed = std::max(0.1f, b.paddleSpeed);
    b.popUpTime = std::clamp(b.popUpTime, 0.0f, 3.0f);
    b.carveSpeed = std::max(0.1f, b.carveSpeed);
    b.leash = std::clamp(b.leash, 0.5f, 10.0f);
    b.catchShare = std::clamp(b.catchShare, 0.0f, 2.0f);
    b.maxSteepness = std::clamp(b.maxSteepness, 0.1f, 1.0f);
    for (float* f : { &b.paddleDrag, &b.paddleGrip, &b.rideDrag, &b.railGrip, &b.carveDrag, &b.holdDown, &b.recover, &b.lipTime, &b.paddlePush, &b.carve, &b.paddleTurn })
        *f = std::clamp(*f, 0.0f, 50.0f);
    *this = std::move(b);
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(why, e);
}

bool SurfBoard::loadJson(const std::string& path, std::string* why) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        if (why) *why = "can't open " + path;
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    return fromJson(ss.str(), why);
}

bool SurfBoard::saveJson(const std::string& path, std::string* why) const {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) {
        if (why) *why = "can't write " + path;
        return false;
    }
    f << toJson() << '\n';
    return bool(f);
}

const char* SurfRider::stateName(State s) {
    switch (s) {
    case State::Paddling: return "paddling";
    case State::PoppingUp: return "popping up";
    case State::Riding: return "riding";
    case State::Wipeout: return "wipeout";
    }
    return "?";
}

SurfRider::SurfRider(SurfBoard board) : m_board(std::move(board)) {}

glm::vec2 SurfRider::headingDir() const { return glm::vec2(std::cos(m_heading), std::sin(m_heading)); }

float SurfRider::speed() const { return glm::length(flat(m_vel)); }

void SurfRider::place(const glm::vec2& xz, float heading, const SurfWaves& waves, double t) {
    const SurfFace f = waves.face(xz, t);
    m_board3 = glm::vec3(xz.x, f.height, xz.y);
    m_vel = glm::vec3(0.0f);
    m_up = f.normal;
    m_rider = m_board3;
    m_riderVel = glm::vec3(0.0f);
    m_heading = heading;
    m_caught = false;
    m_wave = f.wave;
    m_rideTime = 0.0f;
    m_under = 0.0f;
    m_state = State::Paddling;
    m_stateTime = 0.0f;
}

void SurfRider::become(State s) {
    m_state = s;
    m_stateTime = 0.0f;
}

std::vector<std::string> SurfRider::takeEvents() {
    std::vector<std::string> out;
    out.swap(m_events);
    return out;
}

void SurfRider::step(const SurfWaves& waves, double t, float dt, const SurfControl& control) {
    if (dt <= 0.0f) return;
    const int n = std::max(1, int(std::ceil(dt / kMaxStep)));
    const float h = dt / float(n);
    for (int i = 0; i < n; ++i) stepOnce(waves, t - double(dt) + double(h) * double(i + 1), h, control);
}

void SurfRider::stepOnce(const SurfWaves& waves, double t, float dt, const SurfControl& c) {
    const SurfBoard& b = m_board;
    const SurfBreak& brk = waves.spot().brk;
    const glm::vec2 travel = waves.travel();
    m_stateTime += dt;
    const float paddle = std::clamp(c.paddle, 0.0f, 1.0f), turn = std::clamp(c.turn, -1.0f, 1.0f);

    if (m_state == State::Wipeout) {
        // The rider tumbles with the water, held under for a while; the board goes with the whitewater too, and the
        // leash keeps the two within its length (the board, far lighter, does most of the moving).
        const SurfFace fr = waves.face(flat(m_rider), t), fb = waves.face(flat(m_board3), t);
        const float tumble = m_under > 0.0f ? 2.5f : 1.2f; // 1/s: how fast the water takes them along
        m_riderVel += (fr.flow - m_riderVel) * std::min(1.0f, tumble * dt);
        m_vel += (fb.flow - m_vel) * std::min(1.0f, 1.8f * dt);
        m_rider += m_riderVel * dt;
        m_board3 += m_vel * dt;
        const bool wasUnder = m_under > 0.0f;
        m_under = std::max(0.0f, m_under - dt);
        if (wasUnder && m_under <= 0.0f) m_events.emplace_back("surfaced");
        const float depth = m_under > 0.0f ? 1.0f : 0.15f;
        m_rider.y = fr.height - depth;
        m_board3.y = fb.height;
        m_up = fb.normal;
        const glm::vec3 d = m_board3 - m_rider;
        const float len = glm::length(d);
        if (len > b.leash) {
            const glm::vec3 dirn = d / len;
            const float over = len - b.leash;
            m_board3 -= dirn * (over * 0.9f);
            m_rider += dirn * (over * 0.1f);
            const float sep = glm::dot(m_vel - m_riderVel, dirn);
            if (sep > 0.0f) {
                m_vel -= dirn * (sep * 0.9f);
                m_riderVel += dirn * (sep * 0.1f);
            }
        }
        if (m_under <= 0.0f) {
            // Reel the board in and climb back on.
            m_board3 += (m_rider - m_board3) * std::min(1.0f, dt / std::max(0.05f, b.recover));
            if (glm::length(flat(m_board3 - m_rider)) < 0.3f || m_stateTime > 30.0f) {
                m_board3 = glm::vec3(m_rider.x, waves.height(flat(m_rider), t), m_rider.z);
                m_rider = m_board3;
                m_vel = m_riderVel * 0.3f;
                m_vel.y = 0.0f;
                m_caught = false;
                become(State::Paddling);
                m_events.emplace_back("recovered");
            }
        }
        return;
    }

    const SurfFace f = waves.face(flat(m_board3), t);
    m_up = f.normal;
    m_wave = f.wave;
    const glm::vec2 hd = headingDir(), side(-hd.y, hd.x);
    const bool standing = m_state == State::Riding;
    // The water's surface pulls the board down the slope (the normal's level part points downhill), the water's own
    // movement carries it, and drag holds it to the water forwards and (the rails, the body) sideways.
    glm::vec2 v = flat(m_vel);
    const glm::vec2 downhill(f.normal.x, f.normal.z);
    const float pull = standing ? b.slopePull : 0.75f * b.slopePull; // lying flat ploughs more water
    v += downhill * (kGravity * pull * dt);
    const glm::vec2 rel = v - flat(f.flow);
    const float fwd = glm::dot(rel, hd), lat = glm::dot(rel, side);
    const float drag = standing ? b.rideDrag : b.paddleDrag;
    const float grip = standing ? b.railGrip : b.paddleGrip;
    v -= hd * (fwd * std::min(1.0f, drag * dt));
    v -= side * (lat * std::min(1.0f, grip * dt));
    if (m_state == State::Paddling) {
        // The arms push up to their top speed; turning is slow lying down.
        if (paddle > 0.0f && fwd < b.paddleSpeed) v += hd * (b.paddlePush * paddle * dt);
        m_heading = wrapAngle(m_heading + turn * b.paddleTurn * dt);
    } else if (standing) {
        // The carve: a lean turns the board, more with speed; the turn costs speed.
        const float sp = glm::length(v);
        const float rate = b.carve * turn * std::clamp(sp / b.carveSpeed, 0.15f, 1.0f);
        m_heading = wrapAngle(m_heading + rate * dt);
        v -= v * (std::abs(turn) * b.carveDrag * dt);
    }
    m_vel = glm::vec3(v.x, 0.0f, v.y);
    m_board3 += m_vel * dt;
    const float hNew = waves.height(flat(m_board3), t);
    m_vel.y = (hNew - m_board3.y) / std::max(dt, 1e-4f);
    m_board3.y = hNew;
    m_rider = m_board3;

    // Caught: on a face steep enough, moving towards the beach fast enough for the wave to take the board.
    const float shoreward = glm::dot(v, travel);
    const bool wasCaught = m_caught;
    m_caught = f.onFace && !f.broken && f.steepness >= b.catchSteepness && shoreward >= b.catchShare * brk.speed;
    if (m_caught && !wasCaught && m_state == State::Paddling) m_events.emplace_back("caught");

    // The lip landing on whoever is under it, or a nose-dive down a face too steep: off the board.
    const bool lipLands = f.broken && f.stage < 1.0f + b.lipTime && f.waveHeight > 0.4f;
    const float downFace = glm::length(downhill) > 1e-4f ? glm::dot(hd, glm::normalize(downhill)) : 0.0f;
    const bool overFalls = standing && f.steepness > b.maxSteepness && downFace > 0.7f;
    if (c.bail || lipLands || (overFalls && m_state != State::Paddling)) {
        become(State::Wipeout);
        m_under = c.bail && !lipLands ? 0.6f : b.holdDown * std::clamp(f.waveHeight / std::max(0.3f, brk.height), 0.3f, 2.0f);
        m_riderVel = m_vel * 0.5f + glm::vec3(0.0f, -1.0f, 0.0f);
        m_rideTime = 0.0f;
        m_caught = false;
        m_events.emplace_back("wipeout");
        return;
    }

    switch (m_state) {
    case State::Paddling:
        if (c.popUp && m_caught) {
            become(State::PoppingUp);
            m_events.emplace_back("popup");
        }
        break;
    case State::PoppingUp:
        if (m_stateTime >= b.popUpTime) {
            become(State::Riding);
            m_rideTime = 0.0f;
            m_events.emplace_back("ride");
        }
        break;
    case State::Riding:
        m_rideTime += dt;
        // Off the wave and slow: the ride is over, back to lying down.
        if (!f.onFace && glm::length(v) < b.sinkSpeed) {
            become(State::Paddling);
            m_events.emplace_back("kickout");
        }
        break;
    case State::Wipeout: break;
    }
}

} // namespace khy
