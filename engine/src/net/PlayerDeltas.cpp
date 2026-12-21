#include "khy/net/PlayerDeltas.h"

#include "khy/net/BitStream.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace khy::net {
namespace {

constexpr int32_t kXZOffset = int32_t(kWorldXZ * 1024.0f);   // 4096 m in 1/1024 m
constexpr int32_t kYOffset = int32_t(-kWorldYMin * 1024.0f); // 512 m
constexpr int kXZBits = 23, kYBits = 21;                     // 8192 m and 2048 m in 1/1024 m
constexpr int32_t kVelMax = int32_t(kMaxVelocity * 128.0f);  // 64 m/s in 1/128 m/s
constexpr int kVelBits = 15;                                 // signed: holds +-kVelMax
constexpr int kPosChangeBits[2] = {8, 14};                   // a position change per axis: 12 cm, 8 m (signed)
constexpr int kVelChangeBits = 8;                            // a velocity change per axis: 1 m/s (signed), else whole
constexpr int kYawBits = 10, kYawChangeBits = 6;             // yaw whole, and a change of up to 11 degrees (signed)

// The packet's head: tick (32), how far back its baseline is (8; 0 = none), players listed (8: ids 0..254).
constexpr int kBackBits = 8, kCountBits = 8;

// How a listed player comes.
enum Kind : uint32_t { kSame = 0, kChanged = 1, kWhole = 2, kPresent = 3 };

int32_t clampi(int64_t v, int64_t lo, int64_t hi) { return int32_t(std::min(std::max(v, lo), hi)); }
double finite(float x) { return std::isfinite(x) ? double(x) : 0.0; }

// Counts what a WriteStream would write (a snapshot's budget asks before writing).
struct BitCounter {
    int64_t n = 0;
    void bits(uint32_t, int count) { n += count; }
};

template <typename Sink> void putSigned(Sink& w, int32_t v, int bits) { w.bits(uint32_t(v + (1 << (bits - 1))), bits); }
int32_t getSigned(ReadStream& r, int bits) { return int32_t(r.readBits(bits)) - (1 << (bits - 1)); }

// Elias gamma of n >= 1: as many zeros as n has bits after its top one, then n.
template <typename Sink> void putGamma(Sink& w, uint32_t n) {
    int top = 0;
    while ((n >> (top + 1)) != 0) ++top;
    for (int i = 0; i < top; ++i) w.bits(0u, 1);
    for (int i = top; i >= 0; --i) w.bits((n >> i) & 1u, 1);
}
bool getGamma(ReadStream& r, uint32_t& n) {
    int top = 0;
    while (r.ok() && r.readBits(1) == 0u)
        if (++top > 9) return false; // ids are 0..254: a gap is at most 255
    n = 1u;
    for (int i = 0; i < top; ++i) n = (n << 1) | r.readBits(1);
    return r.ok();
}

template <typename Sink> void putBytes(Sink& w, const std::vector<uint8_t>& b, size_t maxLength) {
    const size_t n = std::min(b.size(), maxLength);
    w.bits(uint32_t(n), bitsRequired(uint32_t(maxLength)));
    for (size_t i = 0; i < n; ++i) w.bits(b[i], 8);
}
bool getBytes(ReadStream& r, std::vector<uint8_t>& b, size_t maxLength) {
    const uint32_t n = r.readBits(bitsRequired(uint32_t(maxLength)));
    if (!r.ok() || n > maxLength || size_t(n) * 8 > r.bitsLeft()) return false;
    b.resize(n);
    for (uint32_t i = 0; i < n; ++i) b[i] = uint8_t(r.readBits(8));
    return r.ok();
}

template <typename Sink> void putPosition(Sink& w, const QuantPlayer& q) {
    w.bits(uint32_t(q.p[0] + kXZOffset), kXZBits);
    w.bits(uint32_t(q.p[1] + kYOffset), kYBits);
    w.bits(uint32_t(q.p[2] + kXZOffset), kXZBits);
}
void getPosition(ReadStream& r, QuantPlayer& q) {
    q.p[0] = int32_t(r.readBits(kXZBits)) - kXZOffset;
    q.p[1] = int32_t(r.readBits(kYBits)) - kYOffset;
    q.p[2] = int32_t(r.readBits(kXZBits)) - kXZOffset;
}

// The shortest way round from yaw `from` to `to`, in -512..511.
int32_t yawChange(uint16_t to, uint16_t from) { return int32_t((int32_t(to) - int32_t(from) + 512) & 1023) - 512; }
bool smallYaw(int32_t d) { return d >= -(1 << (kYawChangeBits - 1)) && d < (1 << (kYawChangeBits - 1)); }

// A player the baseline lacks.
template <typename Sink> void putWhole(Sink& w, const QuantPlayer& q) {
    putPosition(w, q);
    for (int k = 0; k < 3; ++k) putSigned(w, q.v[k], kVelBits);
    w.bits(q.yaw, kYawBits);
    w.bits(q.state, 4);
    w.bits(q.flags, 8);
    w.bits(q.speed, 8);
    w.bits(q.progress, 6);
    w.bits(q.aux, 8);
    putBytes(w, q.extra, kMaxPlayerExtraBytes);
    putBytes(w, q.anim, kMaxPlayerAnimBytes);
}
bool getWhole(ReadStream& r, QuantPlayer& q) {
    getPosition(r, q);
    for (int k = 0; k < 3; ++k) q.v[k] = int16_t(std::clamp(getSigned(r, kVelBits), -kVelMax, kVelMax));
    q.yaw = uint16_t(r.readBits(kYawBits));
    q.state = uint8_t(r.readBits(4));
    q.flags = uint8_t(r.readBits(8));
    q.speed = uint8_t(r.readBits(8));
    q.progress = uint8_t(r.readBits(6));
    q.aux = uint8_t(r.readBits(8));
    return getBytes(r, q.extra, kMaxPlayerExtraBytes) && getBytes(r, q.anim, kMaxPlayerAnimBytes);
}

// One small field: a bit saying it changed, then its new value.
template <typename Sink> void putField(Sink& w, uint8_t now, uint8_t was, int bits) {
    w.bits(now != was ? 1u : 0u, 1);
    if (now != was) w.bits(now, bits);
}
uint8_t getField(ReadStream& r, uint8_t was, int bits) { return r.readBits(1) ? uint8_t(r.readBits(bits)) : was; }

// A player the baseline holds, with something changed: only what changed.
template <typename Sink> void putChanged(Sink& w, const QuantPlayer& q, const QuantPlayer& b) {
    int32_t most = 0;
    for (int k = 0; k < 3; ++k) most = std::max(most, std::abs(q.p[k] - b.p[k]));
    const uint32_t pc = most == 0 ? 0u : most < (1 << (kPosChangeBits[0] - 1)) ? 1u : most < (1 << (kPosChangeBits[1] - 1)) ? 2u : 3u;
    w.bits(pc, 2);
    if (pc == 3) putPosition(w, q);
    else if (pc > 0)
        for (int k = 0; k < 3; ++k) putSigned(w, q.p[k] - b.p[k], kPosChangeBits[pc - 1]);

    int32_t turn = 0;
    for (int k = 0; k < 3; ++k) turn = std::max(turn, std::abs(int32_t(q.v[k]) - int32_t(b.v[k])));
    w.bits(turn != 0 ? 1u : 0u, 1);
    if (turn != 0) {
        const bool big = turn >= (1 << (kVelChangeBits - 1));
        w.bits(big ? 1u : 0u, 1);
        for (int k = 0; k < 3; ++k) {
            if (big) putSigned(w, q.v[k], kVelBits);
            else putSigned(w, int32_t(q.v[k]) - int32_t(b.v[k]), kVelChangeBits);
        }
    }

    w.bits(q.yaw != b.yaw ? 1u : 0u, 1);
    if (q.yaw != b.yaw) {
        const int32_t d = yawChange(q.yaw, b.yaw);
        w.bits(smallYaw(d) ? 0u : 1u, 1);
        if (smallYaw(d)) putSigned(w, d, kYawChangeBits);
        else w.bits(q.yaw, kYawBits);
    }

    putField(w, q.state, b.state, 4);
    putField(w, q.flags, b.flags, 8);
    putField(w, q.speed, b.speed, 8);
    putField(w, q.progress, b.progress, 6);
    putField(w, q.aux, b.aux, 8);
    w.bits(q.extra != b.extra ? 1u : 0u, 1);
    if (q.extra != b.extra) putBytes(w, q.extra, kMaxPlayerExtraBytes);
    w.bits(q.anim != b.anim ? 1u : 0u, 1);
    if (q.anim != b.anim) putBytes(w, q.anim, kMaxPlayerAnimBytes);
}
bool getChanged(ReadStream& r, QuantPlayer& q, const QuantPlayer& b) {
    const uint32_t pc = r.readBits(2);
    if (pc == 3) getPosition(r, q);
    else
        for (int k = 0; k < 3; ++k) q.p[k] = b.p[k] + (pc > 0 ? getSigned(r, kPosChangeBits[pc - 1]) : 0);

    for (int k = 0; k < 3; ++k) q.v[k] = b.v[k];
    if (r.readBits(1)) {
        const bool big = r.readBits(1) != 0;
        for (int k = 0; k < 3; ++k) {
            const int32_t v = big ? getSigned(r, kVelBits) : int32_t(b.v[k]) + getSigned(r, kVelChangeBits);
            q.v[k] = int16_t(std::clamp(v, -kVelMax, kVelMax));
        }
    }

    q.yaw = b.yaw;
    if (r.readBits(1)) {
        if (r.readBits(1)) q.yaw = uint16_t(r.readBits(kYawBits));
        else q.yaw = uint16_t((int32_t(b.yaw) + getSigned(r, kYawChangeBits)) & 1023);
    }

    q.state = getField(r, b.state, 4);
    q.flags = getField(r, b.flags, 8);
    q.speed = getField(r, b.speed, 8);
    q.progress = getField(r, b.progress, 6);
    q.aux = getField(r, b.aux, 8);
    q.extra = b.extra;
    if (r.readBits(1) && !getBytes(r, q.extra, kMaxPlayerExtraBytes)) return false;
    q.anim = b.anim;
    if (r.readBits(1) && !getBytes(r, q.anim, kMaxPlayerAnimBytes)) return false;
    return r.ok();
}

const QuantPlayer* findId(const std::vector<QuantPlayer>& v, uint8_t id) {
    const auto it = std::lower_bound(v.begin(), v.end(), id, [](const QuantPlayer& p, uint8_t i) { return p.id < i; });
    return it != v.end() && it->id == id ? &*it : nullptr;
}

// What a player costs after its id: its kind, then nothing, the changes, or the whole player.
template <typename Sink> void putPlayer(Sink& w, const QuantPlayer& q, const QuantPlayer* b) {
    if (!b) {
        w.bits(kWhole, 2);
        putWhole(w, q);
    } else if (*b == q) {
        w.bits(kSame, 2);
    } else {
        w.bits(kChanged, 2);
        putChanged(w, q, *b);
    }
}

} // namespace

bool QuantPlayer::operator==(const QuantPlayer& o) const {
    return id == o.id && p[0] == o.p[0] && p[1] == o.p[1] && p[2] == o.p[2] && v[0] == o.v[0] && v[1] == o.v[1] && v[2] == o.v[2] &&
           yaw == o.yaw && state == o.state && flags == o.flags && speed == o.speed && progress == o.progress && aux == o.aux &&
           extra == o.extra && anim == o.anim;
}

QuantPlayer quantizePlayer(uint8_t id, const NetPlayerState& s) {
    QuantPlayer q;
    q.id = id;
    q.p[0] = clampi(std::llround(finite(s.position.x) * 1024.0), -kXZOffset, kXZOffset - 1);
    q.p[1] = clampi(std::llround(finite(s.position.y) * 1024.0), -kYOffset, (1 << kYBits) - kYOffset - 1);
    q.p[2] = clampi(std::llround(finite(s.position.z) * 1024.0), -kXZOffset, kXZOffset - 1);
    for (int k = 0; k < 3; ++k) q.v[k] = int16_t(clampi(std::llround(finite(s.velocity[k]) * 128.0), -kVelMax, kVelMax));
    double yaw = std::fmod(finite(s.yaw), 360.0);
    if (yaw < 0.0) yaw += 360.0;
    q.yaw = uint16_t(std::llround(yaw / 360.0 * 1024.0) & 1023);
    q.state = uint8_t(std::min<int>(s.state, 15));
    q.flags = s.flags;
    q.speed = uint8_t(clampi(std::llround(std::clamp(finite(s.speed), 0.0, 20.0) / 20.0 * 255.0), 0, 255));
    q.progress = uint8_t(clampi(std::llround(std::clamp(finite(s.progress), 0.0, 1.0) * 63.0), 0, 63));
    q.aux = uint8_t(clampi(std::llround(std::clamp(finite(s.aux), 0.0, 32.0) / 32.0 * 255.0), 0, 255));
    q.extra.assign(s.extra.begin(), s.extra.begin() + std::ptrdiff_t(std::min(s.extra.size(), kMaxPlayerExtraBytes)));
    q.anim.assign(s.anim.begin(), s.anim.begin() + std::ptrdiff_t(std::min(s.anim.size(), kMaxPlayerAnimBytes)));
    return q;
}

NetPlayerState unquantizePlayer(const QuantPlayer& q) {
    NetPlayerState s;
    s.position = glm::vec3(float(q.p[0]), float(q.p[1]), float(q.p[2])) / 1024.0f;
    s.velocity = glm::vec3(float(q.v[0]), float(q.v[1]), float(q.v[2])) / 128.0f;
    s.yaw = float(q.yaw) * (360.0f / 1024.0f);
    s.state = q.state;
    s.flags = q.flags;
    s.speed = float(q.speed) * (20.0f / 255.0f);
    s.progress = float(q.progress) / 63.0f;
    s.aux = float(q.aux) * (32.0f / 255.0f);
    s.extra = q.extra;
    s.anim = q.anim;
    return s;
}

void PlayerDeltaWriter::findBase() {
    m_baseAt = SIZE_MAX;
    if (m_acked == 0) return;
    for (size_t i = 0; i < m_sent.size(); ++i)
        if (m_sent[i].tick == m_acked) m_baseAt = i;
}

bool PlayerDeltaWriter::holds(uint8_t id) const {
    const std::vector<QuantPlayer>* b = base();
    return b && findId(*b, id) != nullptr;
}

int64_t PlayerDeltaWriter::bits(const SnapshotMsg::Player& player) const {
    return bits(quantizePlayer(player.id, player.state));
}

int64_t PlayerDeltaWriter::bits(const QuantPlayer& q) const {
    const std::vector<QuantPlayer>* b = base();
    BitCounter c;
    putGamma(c, uint32_t(q.id) + 1u); // the gap from the id before it is at most this
    putPlayer(c, q, b ? findId(*b, q.id) : nullptr);
    return c.n;
}

std::vector<uint8_t> PlayerDeltaWriter::write(uint32_t tick, const std::vector<SnapshotMsg::Player>& players, const std::vector<uint8_t>& present) {
    std::vector<QuantPlayer> now;
    now.reserve(players.size());
    for (const SnapshotMsg::Player& p : players)
        if (p.id <= kMaxPlayers) now.push_back(quantizePlayer(p.id, p.state));
    return writeQuantized(tick, std::move(now), present);
}

std::vector<uint8_t> PlayerDeltaWriter::writeQuantized(uint32_t tick, std::vector<QuantPlayer> now, const std::vector<uint8_t>& present) {
    std::erase_if(now, [](const QuantPlayer& q) { return q.id > kMaxPlayers; });
    std::stable_sort(now.begin(), now.end(), [](const QuantPlayer& a, const QuantPlayer& b) { return a.id < b.id; });
    now.erase(std::unique(now.begin(), now.end(), [](const QuantPlayer& a, const QuantPlayer& b) { return a.id == b.id; }), now.end());

    // The baseline: the newest acked tick still kept, no more than 255 ticks back.
    const std::vector<QuantPlayer>* baseline = nullptr;
    uint32_t back = 0;
    if (m_acked != 0 && tick > m_acked && tick - m_acked <= 255) {
        baseline = base();
        if (baseline) back = tick - m_acked;
    }
    static const std::vector<QuantPlayer> kNone;
    const std::vector<QuantPlayer>& was = baseline ? *baseline : kNone;

    // Every listed player, sorted by id: what the client holds once it reads this (a present one as the baseline has it).
    struct Entry {
        const QuantPlayer* q;
        bool present;
    };
    // The baseline's player with `id`, for ids asked in rising order (both lists are sorted by id): a walk, not a search.
    struct Walk {
        const std::vector<QuantPlayer>& v;
        size_t at = 0;
        const QuantPlayer* find(uint8_t id) {
            while (at < v.size() && v[at].id < id) ++at;
            return at < v.size() && v[at].id == id ? &v[at] : nullptr;
        }
    };
    std::vector<uint8_t> kept(present);
    std::sort(kept.begin(), kept.end());
    kept.erase(std::unique(kept.begin(), kept.end()), kept.end());
    std::vector<Entry> list;
    list.reserve(now.size() + kept.size());
    size_t i = 0, j = 0;
    Walk presentIn{ was };
    while (i < now.size() || j < kept.size()) {
        if (j == kept.size() || (i < now.size() && now[i].id <= kept[j])) {
            if (j < kept.size() && now[i].id == kept[j]) ++j; // sent counts over present
            list.push_back({ &now[i++], false });
        } else {
            if (const QuantPlayer* b = presentIn.find(kept[j])) list.push_back({ b, true }); // never held: nothing to keep
            ++j;
        }
    }

    std::vector<uint8_t> out;
    std::vector<QuantPlayer> held;
    held.reserve(list.size());
    {
        WriteStream w(out);
        w.bits(tick, 32);
        w.bits(back, kBackBits);
        w.bits(uint32_t(list.size()), kCountBits);
        int32_t prev = -1;
        Walk sentIn{ was };
        for (const Entry& e : list) {
            putGamma(w, uint32_t(int32_t(e.q->id) - prev)); // gap + 1 >= 1
            prev = e.q->id;
            if (e.present) w.bits(kPresent, 2);
            else putPlayer(w, *e.q, sentIn.find(e.q->id));
            held.push_back(*e.q);
        }
    }
    m_sent.push_back({ tick, std::move(held) });
    while (m_sent.size() > kKeep) m_sent.pop_front();
    findBase();
    return out;
}

void PlayerDeltaWriter::ack(uint32_t tick) {
    if (tick <= m_acked) return;
    for (const Sent& s : m_sent)
        if (s.tick == tick) m_acked = tick;
    findBase();
}

bool PlayerDeltaReader::read(const uint8_t* data, size_t size, std::vector<SnapshotMsg::Player>& players, std::vector<uint8_t>& present,
                             uint32_t& tick) {
    if (!data || size < 6) return false;
    ReadStream r(data, size);
    const uint32_t t = r.readBits(32);
    const uint32_t back = r.readBits(kBackBits);
    const uint32_t count = r.readBits(kCountBits);
    if (!r.ok() || t == 0 || back > t || count > kMaxPlayers + 1 || size_t(count) * 3 > r.bitsLeft()) return false; // a player is 3 bits at least
    for (const Held& h : m_held)
        if (h.tick == t) return false; // read before (a copy)
    const std::vector<QuantPlayer>* base = nullptr;
    if (back != 0) {
        for (const Held& h : m_held)
            if (h.tick == t - back) base = &h.players;
        if (!base) return false; // its baseline is gone: wait for a packet against a newer one
    }
    static const std::vector<QuantPlayer> kNone;
    const std::vector<QuantPlayer>& was = base ? *base : kNone;
    std::vector<QuantPlayer> held;
    held.reserve(count);
    std::vector<SnapshotMsg::Player> got;
    std::vector<uint8_t> kept;
    int64_t prev = -1;
    for (uint32_t n = 0; n < count; ++n) {
        uint32_t gap = 0;
        if (!getGamma(r, gap)) return false;
        const int64_t id = prev + int64_t(gap);
        if (id > int64_t(kMaxPlayers)) return false;
        prev = id;
        const uint32_t kind = r.readBits(2);
        const QuantPlayer* b = findId(was, uint8_t(id));
        QuantPlayer q;
        q.id = uint8_t(id);
        if (kind == kWhole) {
            if (!getWhole(r, q)) return false;
        } else {
            if (!b) return false; // a change to a player the baseline lacks
            if (kind == kChanged) {
                if (!getChanged(r, q, *b)) return false;
            } else {
                q = *b;
            }
        }
        if (!r.ok()) return false;
        if (kind == kPresent) kept.push_back(q.id);
        else got.push_back({ q.id, unquantizePlayer(q) });
        held.push_back(std::move(q));
    }
    if (!r.ok()) return false;
    const auto at = std::lower_bound(m_held.begin(), m_held.end(), t, [](const Held& x, uint32_t v) { return x.tick < v; });
    m_held.insert(at, Held{ t, std::move(held) });
    while (m_held.size() > PlayerDeltaWriter::kKeep) m_held.pop_front();
    players = std::move(got);
    present = std::move(kept);
    tick = t;
    return true;
}

} // namespace khy::net
