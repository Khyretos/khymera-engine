#include "khy/net/Storm.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace khy::net {

namespace {

uint64_t stormMix(uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

// A number in [0, 1) from a bot, a stream and an index.
double stormUnit(uint32_t seed, uint32_t stream, int64_t index) {
    const uint64_t h = stormMix(stormMix((static_cast<uint64_t>(seed) << 32) | stream) ^ static_cast<uint64_t>(index));
    return static_cast<double>(h >> 11) * (1.0 / 9007199254740992.0);
}

constexpr double kStormLeg = 8.0;           // seconds per leg: walk to the next point, maybe stand there a while
constexpr double kStormMaxPause = 0.4;      // at most this part of a leg is standing
constexpr double kStormPi = 3.14159265358979323846;

// The bot's home, spread evenly over the area.
glm::vec2 stormHome(uint32_t seed, float radius) {
    const double r = double(radius) * std::sqrt(stormUnit(seed, 1, 0));
    const double a = 2.0 * kStormPi * stormUnit(seed, 2, 0);
    return { static_cast<float>(r * std::cos(a)), static_cast<float>(r * std::sin(a)) };
}

// Part of leg k spent standing at its end (0 = walks the whole leg).
double stormPauseShare(uint32_t seed, int64_t k, double pauseEvery) {
    const double chance = pauseEvery > 0.0 ? std::min(1.0, kStormLeg / pauseEvery) : 0.0;
    if (stormUnit(seed, 5, k) >= chance) return 0.0;
    return kStormMaxPause * (0.25 + 0.75 * stormUnit(seed, 6, k));
}

// How long leg k walks before any standing.
double stormMoveTime(uint32_t seed, int64_t k, double pauseEvery) { return kStormLeg * (1.0 - stormPauseShare(seed, k, pauseEvery)); }

// The legs go out from home and back, like someone pacing up and down: even
// points are out at the bot's pace for that point, odd ones are home. A
// point lies as far out as the pace covers in the shorter of its two legs,
// so neither leg is ever faster than the pace.
glm::vec2 stormPoint(uint32_t seed, int64_t j, glm::vec2 centre, float roam, const StormBotSettings& s) {
    if (j % 2 != 0) return centre;
    const double pace = double(s.walkSpeed) + (double(s.runSpeed - s.walkSpeed)) * stormUnit(seed, 3, j);
    const double reach = std::min<double>(double(roam), pace * std::min(stormMoveTime(seed, j - 1, s.pauseEvery), stormMoveTime(seed, j, s.pauseEvery)));
    const double a = 2.0 * kStormPi * stormUnit(seed, 4, j);
    return centre + glm::vec2(static_cast<float>(reach * std::cos(a)), static_cast<float>(reach * std::sin(a)));
}

} // namespace

NetPlayerState stormBotState(uint32_t seed, double t, const StormBotSettings& s) {
    NetPlayerState p;
    const double local = std::max(0.0, t) + kStormLeg * stormUnit(seed, 7, 0); // bots don't all turn at the same moment
    const int64_t k = static_cast<int64_t>(std::floor(local / kStormLeg));
    const double inLeg = local - static_cast<double>(k) * kStormLeg;
    const double moveTime = stormMoveTime(seed, k, s.pauseEvery);
    const float roam = std::min(s.areaRadius, s.runSpeed * static_cast<float>(kStormLeg));
    const glm::vec2 centre = stormHome(seed, std::max(0.0f, s.areaRadius - roam));
    const glm::vec2 from = stormPoint(seed, k, centre, roam, s), to = stormPoint(seed, k + 1, centre, roam, s);
    const glm::vec2 leg = to - from;
    const float legSpeed = glm::length(leg) / static_cast<float>(moveTime);

    glm::vec2 at = to, vel{ 0.0f };
    if (inLeg < moveTime) {
        at = from + leg * static_cast<float>(inLeg / moveTime);
        vel = leg / static_cast<float>(moveTime);
    }
    p.position = { at.x, 0.0f, at.y };
    p.velocity = { vel.x, 0.0f, vel.y };
    float yaw = glm::length(leg) > 1e-4f ? static_cast<float>(double(std::atan2(leg.x, leg.y)) * 180.0 / kStormPi) : 0.0f;
    if (yaw < 0.0f) yaw += 360.0f;
    p.yaw = yaw;
    p.speed = std::min(20.0f, glm::length(vel));
    p.progress = static_cast<float>(std::clamp(inLeg / kStormLeg, 0.0, 1.0));
    const bool moving = glm::length(vel) > 0.0f;
    p.state = static_cast<uint8_t>(!moving ? (stormUnit(seed, 8, k) < 0.3 ? StormAnim::Emote : StormAnim::Idle)
                                           : legSpeed < 0.5f * (s.walkSpeed + s.runSpeed) ? StormAnim::Walk : StormAnim::Run);

    // Jumps: one somewhere in each slot of jumpEvery seconds.
    const double air = s.gravity > 0.0f ? 2.0 * double(s.jumpSpeed) / double(s.gravity) : 0.0;
    if (s.jumpEvery > air && air > 0.0) {
        const double jt = local + 1000.0; // slots of their own, not lined up with the legs
        const int64_t m = static_cast<int64_t>(std::floor(jt / s.jumpEvery));
        const double startAt = static_cast<double>(m) * s.jumpEvery + stormUnit(seed, 9, m) * (s.jumpEvery - air);
        const double tau = jt - startAt;
        if (tau >= 0.0 && tau < air) {
            const double y = double(s.jumpSpeed) * tau - 0.5 * double(s.gravity) * tau * tau;
            p.position.y = static_cast<float>(std::max(0.0, y));
            p.velocity.y = static_cast<float>(double(s.jumpSpeed) - double(s.gravity) * tau);
            p.flags |= kStormJumped;
            p.state = static_cast<uint8_t>(StormAnim::Jump);
            p.aux = std::min(32.0f, p.position.y);
        }
    }

    const size_t extra = std::min(s.extraBytes, kMaxPlayerExtraBytes);
    if (extra) {
        // Changes ten times a second, like animation layers would.
        const int64_t tenth = static_cast<int64_t>(std::floor(local * 10.0));
        p.extra.resize(extra);
        for (size_t i = 0; i < extra; ++i) p.extra[i] = static_cast<uint8_t>(stormMix((static_cast<uint64_t>(tenth) << 8) ^ i ^ (static_cast<uint64_t>(seed) << 40)));
    }
    return p;
}

TickMeter::Summary TickMeter::take() {
    Summary s;
    s.budgetMs = m_budgetMs;
    s.ticks = m_ms.size();
    if (m_ms.empty()) return s;
    std::vector<double> v;
    v.swap(m_ms);
    double sum = 0.0;
    for (double ms : v) {
        sum += ms;
        if (ms > m_budgetMs) ++s.overBudget;
    }
    std::sort(v.begin(), v.end());
    auto rank = [&](double q) { // nearest rank
        const size_t r = static_cast<size_t>(std::ceil(q * static_cast<double>(v.size())));
        return v[std::min(v.size() - 1, r == 0 ? 0 : r - 1)];
    };
    s.averageMs = sum / static_cast<double>(v.size());
    s.p50Ms = rank(0.50);
    s.p99Ms = rank(0.99);
    s.maxMs = v.back();
    return s;
}

std::vector<uint8_t> stormGarbage(uint32_t seed, uint32_t n, size_t minBytes, size_t maxBytes) {
    maxBytes = std::clamp<size_t>(maxBytes, 1, 1400);
    minBytes = std::clamp<size_t>(minBytes, 1, maxBytes);
    uint64_t state = stormMix((static_cast<uint64_t>(seed) << 32) ^ n);
    const size_t len = minBytes + static_cast<size_t>(state % (maxBytes - minBytes + 1));
    std::vector<uint8_t> out(len);
    switch (n % 8) {
    case 0: std::fill(out.begin(), out.end(), uint8_t(0)); break;
    case 1: std::fill(out.begin(), out.end(), uint8_t(0xFF)); break;
    default:
        for (size_t i = 0; i < len; ++i) {
            state = stormMix(state);
            out[i] = static_cast<uint8_t>(state);
        }
        out[0] = static_cast<uint8_t>(n / 8); // every first byte in turn
        break;
    }
    return out;
}

namespace {

std::string stormQuoted(const std::string& s) {
    std::string out = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        if (static_cast<unsigned char>(c) < 0x20) continue;
        out += c;
    }
    return out + "\"";
}

std::string stormNum(double v, int decimals = 2) {
    char buf[48];
    std::snprintf(buf, sizeof buf, "%.*f", decimals, std::isfinite(v) ? v : 0.0);
    return buf;
}

double stormPerBot(uint64_t bytes, const StormBotWindow& w) {
    return w.connected && w.seconds > 0.0 ? static_cast<double>(bytes) / static_cast<double>(w.connected) / w.seconds : 0.0;
}

} // namespace

std::string stormBotJson(const std::string& label, double time, const StormBotWindow& w) {
    return "{\"kind\":\"bots\",\"label\":" + stormQuoted(label) + ",\"t\":" + stormNum(time, 1) + ",\"bots\":" + std::to_string(w.bots) +
           ",\"connected\":" + std::to_string(w.connected) + ",\"connecting\":" + std::to_string(w.connecting) +
           ",\"refused\":" + std::to_string(w.refused) + ",\"dropped\":" + std::to_string(w.dropped) +
           ",\"upBytesPerPlayerPerSec\":" + stormNum(stormPerBot(w.bytesUp, w), 1) +
           ",\"downBytesPerPlayerPerSec\":" + stormNum(stormPerBot(w.bytesDown, w), 1) + ",\"rttMs\":" + stormNum(w.rttMs, 1) +
           ",\"lossPercent\":" + stormNum(w.lossPercent, 2) + ",\"badPackets\":" + std::to_string(w.badPackets) +
           ",\"playersSeen\":" + stormNum(w.playersSeen, 1) + "}";
}

std::string stormBotText(const StormBotWindow& w) {
    return "bots " + std::to_string(w.connected) + "/" + std::to_string(w.bots) + " in (" + std::to_string(w.connecting) + " joining, " +
           std::to_string(w.refused) + " refused, " + std::to_string(w.dropped) + " dropped), per player " +
           stormNum(stormPerBot(w.bytesUp, w), 0) + " B/s up " + stormNum(stormPerBot(w.bytesDown, w), 0) + " B/s down, rtt " +
           stormNum(w.rttMs, 0) + " ms, loss " + stormNum(w.lossPercent, 1) + "%, sees " + stormNum(w.playersSeen, 0) + " others";
}

std::string stormServerJson(const std::string& label, double time, const StormServerWindow& w) {
    const TickMeter::Summary& s = w.ticks;
    return "{\"kind\":\"server\",\"label\":" + stormQuoted(label) + ",\"t\":" + stormNum(time, 1) + ",\"server\":" + std::to_string(w.server) +
           ",\"players\":" + std::to_string(w.players) + ",\"ticks\":" + std::to_string(s.ticks) + ",\"budgetMs\":" + stormNum(s.budgetMs, 2) +
           ",\"avgMs\":" + stormNum(s.averageMs, 3) + ",\"p50Ms\":" + stormNum(s.p50Ms, 3) + ",\"p99Ms\":" + stormNum(s.p99Ms, 3) +
           ",\"maxMs\":" + stormNum(s.maxMs, 3) + ",\"overBudget\":" + std::to_string(s.overBudget) +
           ",\"badPackets\":" + std::to_string(w.badPackets) + ",\"refusedMoves\":" + std::to_string(w.refusedMoves) +
           ",\"corrections\":" + std::to_string(w.corrections) +
           ",\"floodDropped\":" + std::to_string(w.floodDropped) + "}";
}

std::string stormServerText(const StormServerWindow& w) {
    const TickMeter::Summary& s = w.ticks;
    return "server " + std::to_string(w.server) + ": " + std::to_string(w.players) + " players, tick " + stormNum(s.averageMs, 2) + " ms avg, " +
           stormNum(s.p99Ms, 2) + " p99, " + stormNum(s.maxMs, 2) + " max of " + stormNum(s.budgetMs, 2) + " budget, " + std::to_string(s.overBudget) + "/" +
           std::to_string(s.ticks) + " over, " + std::to_string(w.badPackets) + " bad packets, " + std::to_string(w.refusedMoves) + " moves refused, " +
           std::to_string(w.corrections) + " corrections, " +
           std::to_string(w.floodDropped) + " flood packets dropped";
}

} // namespace khy::net
