#include "khy/net/BodyDeltas.h"

#include "khy/net/BitStream.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace khy::net {
namespace {

constexpr float kQuatRange = 0.70710678f;
constexpr int32_t kRotMax = 1023;                                       // 11 bits signed
constexpr int32_t kXZOffset = int32_t(kWorldXZ * 1024.0f);              // 4096 m in 1/1024 m
constexpr int32_t kYOffset = int32_t(-kWorldYMin * 1024.0f);            // 512 m
constexpr int kXZBits = 23, kYBits = 21;                                // 8192 m and 2048 m in 1/1024 m
constexpr int kPosClassBits[3] = {4, 8, 12};                            // per-axis change sizes, signed
constexpr int kRotClassBits[2] = {5, 9};                                // rotation component change sizes, signed

// The packet's head: tick (32), how far back its baseline is (8; 0 = none), bodies (10).
constexpr int kBackBits = 8, kCountBits = 10;
constexpr size_t kMaxBodies = (1u << kCountBits) - 1u;

int32_t clampi(int64_t v, int64_t lo, int64_t hi) { return int32_t(std::min(std::max(v, lo), hi)); }

void writeSigned(WriteStream& w, int32_t v, int bits) { w.bits(uint32_t(v + (1 << (bits - 1))), bits); }
int32_t readSigned(ReadStream& r, int bits) { return int32_t(r.readBits(bits)) - (1 << (bits - 1)); }

// Elias gamma of n >= 1: as many zeros as n has bits after its top one, then n.
void writeGamma(WriteStream& w, uint32_t n) {
    int top = 0;
    while ((n >> (top + 1)) != 0) ++top;
    for (int i = 0; i < top; ++i) w.bits(0u, 1);
    for (int i = top; i >= 0; --i) w.bits((n >> i) & 1u, 1);
}
bool readGamma(ReadStream& r, uint32_t& n) {
    int top = 0;
    while (r.ok() && r.readBits(1) == 0u)
        if (++top > 16) return false; // ids are 16 bits
    n = 1u;
    for (int i = 0; i < top; ++i) n = (n << 1) | r.readBits(1);
    return r.ok();
}

int sizeClass(int32_t most, const int* bits, int classes) {
    for (int c = 0; c < classes; ++c)
        if (most < (1 << (bits[c] - 1))) return c;
    return classes; // whole
}

void writeWholePosition(WriteStream& w, const QuantBody& b) {
    w.bits(uint32_t(b.p[0] + kXZOffset), kXZBits);
    w.bits(uint32_t(b.p[1] + kYOffset), kYBits);
    w.bits(uint32_t(b.p[2] + kXZOffset), kXZBits);
}
void readWholePosition(ReadStream& r, QuantBody& b) {
    b.p[0] = int32_t(r.readBits(kXZBits)) - kXZOffset;
    b.p[1] = int32_t(r.readBits(kYBits)) - kYOffset;
    b.p[2] = int32_t(r.readBits(kXZBits)) - kXZOffset;
}
void writeWholeRotation(WriteStream& w, const QuantBody& b) {
    w.bits(b.largest, 2);
    for (int k = 0; k < 3; ++k) writeSigned(w, b.r[k], 11);
}
void readWholeRotation(ReadStream& r, QuantBody& b) {
    b.largest = uint8_t(r.readBits(2));
    for (int k = 0; k < 3; ++k) b.r[k] = int16_t(std::clamp(readSigned(r, 11), -kRotMax, kRotMax));
}

const QuantBody* findId(const std::vector<QuantBody>& v, uint16_t id) {
    const auto it = std::lower_bound(v.begin(), v.end(), id, [](const QuantBody& b, uint16_t i) { return b.id < i; });
    return it != v.end() && it->id == id ? &*it : nullptr;
}

// Everything in `base` with `changed` laid over it (both sorted by id).
std::vector<QuantBody> overlay(const std::vector<QuantBody>& base, const std::vector<QuantBody>& changed) {
    std::vector<QuantBody> out;
    out.reserve(base.size() + changed.size());
    size_t i = 0, j = 0;
    while (i < base.size() || j < changed.size()) {
        if (j == changed.size() || (i < base.size() && base[i].id < changed[j].id)) out.push_back(base[i++]);
        else {
            if (i < base.size() && base[i].id == changed[j].id) ++i;
            out.push_back(changed[j++]);
        }
    }
    return out;
}

} // namespace

bool QuantBody::operator==(const QuantBody& o) const {
    return id == o.id && p[0] == o.p[0] && p[1] == o.p[1] && p[2] == o.p[2] && largest == o.largest && r[0] == o.r[0] && r[1] == o.r[1] &&
           r[2] == o.r[2] && sleeping == o.sleeping;
}

QuantBody quantize(const NetBodyState& b) {
    QuantBody q;
    q.id = b.id;
    q.p[0] = clampi(std::llround(double(b.position.x) * 1024.0), -kXZOffset, kXZOffset - 1);
    q.p[1] = clampi(std::llround(double(b.position.y) * 1024.0), -kYOffset, (1 << kYBits) - kYOffset - 1);
    q.p[2] = clampi(std::llround(double(b.position.z) * 1024.0), -kXZOffset, kXZOffset - 1);
    glm::quat r = b.rotation;
    const float len = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z + r.w * r.w);
    r = std::isfinite(len) && len > 1e-6f ? r / len : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    const float c[4] = {r.x, r.y, r.z, r.w};
    int largest = 0;
    for (int i = 1; i < 4; ++i)
        if (std::fabs(c[i]) > std::fabs(c[largest])) largest = i;
    const float sign = c[largest] < 0.0f ? -1.0f : 1.0f; // q and -q are the same turn
    q.largest = uint8_t(largest);
    for (int i = 0, k = 0; i < 4; ++i) {
        if (i == largest) continue;
        q.r[k++] = int16_t(clampi(std::lround(double(c[i] * sign / kQuatRange) * kRotMax), -kRotMax, kRotMax));
    }
    q.sleeping = b.sleeping;
    return q;
}

NetBodyState unquantize(const QuantBody& q) {
    NetBodyState b;
    b.id = q.id;
    b.position = glm::vec3(float(q.p[0]), float(q.p[1]), float(q.p[2])) / 1024.0f;
    float c[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float sum = 0.0f;
    for (int i = 0, k = 0; i < 4; ++i) {
        if (i == q.largest) continue;
        c[i] = float(q.r[k++]) / float(kRotMax) * kQuatRange;
        sum += c[i] * c[i];
    }
    c[q.largest & 3] = std::sqrt(std::max(0.0f, 1.0f - sum));
    b.rotation = glm::normalize(glm::quat(c[3], c[0], c[1], c[2]));
    b.sleeping = q.sleeping;
    return b;
}

std::vector<uint8_t> BodyDeltaWriter::write(uint32_t tick, const std::vector<NetBodyState>& bodies) {
    std::vector<QuantBody> now;
    now.reserve(bodies.size());
    for (const NetBodyState& b : bodies) now.push_back(quantize(b));
    std::stable_sort(now.begin(), now.end(), [](const QuantBody& a, const QuantBody& b) { return a.id < b.id; });
    now.erase(std::unique(now.begin(), now.end(), [](const QuantBody& a, const QuantBody& b) { return a.id == b.id; }), now.end());

    // The baseline: the newest acked tick still kept, no more than 255 ticks back.
    const std::vector<QuantBody>* base = nullptr;
    uint32_t back = 0;
    if (m_acked != 0 && tick > m_acked && tick - m_acked <= 255)
        for (const Sent& s : m_sent)
            if (s.tick == m_acked) {
                base = &s.bodies;
                back = tick - m_acked;
            }
    static const std::vector<QuantBody> kNone;
    const std::vector<QuantBody>& was = base ? *base : kNone;

    std::vector<QuantBody> send;
    for (const QuantBody& q : now) {
        const QuantBody* b = findId(was, q.id);
        if (!b || *b != q) send.push_back(q);
    }
    if (send.size() > kMaxBodies) send.resize(kMaxBodies); // the rest wait for the next packet (they still differ from the baseline)

    std::vector<uint8_t> out;
    {
        WriteStream w(out);
        w.bits(tick, 32);
        w.bits(back, kBackBits);
        w.bits(uint32_t(send.size()), kCountBits);
        int32_t prev = -1;
        for (const QuantBody& q : send) {
            writeGamma(w, uint32_t(int32_t(q.id) - prev)); // gap + 1 >= 1
            prev = q.id;
            const QuantBody* b = findId(was, q.id);
            if (!b) { // whole
                writeWholePosition(w, q);
                writeWholeRotation(w, q);
            } else {
                int32_t most = 0;
                for (int k = 0; k < 3; ++k) most = std::max(most, std::abs(q.p[k] - b->p[k]));
                const int pc = sizeClass(most, kPosClassBits, 3);
                w.bits(uint32_t(pc), 2);
                if (pc == 3) writeWholePosition(w, q);
                else
                    for (int k = 0; k < 3; ++k) writeSigned(w, q.p[k] - b->p[k], kPosClassBits[pc]);
                int32_t turn = 0;
                for (int k = 0; k < 3; ++k) turn = std::max(turn, std::abs(int32_t(q.r[k]) - int32_t(b->r[k])));
                // 0 the same turn, 1 and 2 changes of two sizes, 3 whole (also when another component is the largest now)
                const int rc = q.largest != b->largest ? 3 : turn == 0 ? 0 : 1 + sizeClass(turn, kRotClassBits, 2);
                w.bits(uint32_t(rc), 2);
                if (rc == 3) writeWholeRotation(w, q);
                else if (rc > 0)
                    for (int k = 0; k < 3; ++k) writeSigned(w, int32_t(q.r[k]) - int32_t(b->r[k]), kRotClassBits[rc - 1]);
            }
            bool sleeping = q.sleeping;
            w.boolean(sleeping);
        }
    }
    m_sent.push_back({tick, overlay(was, send)});
    while (m_sent.size() > kKeep) m_sent.pop_front();
    return out;
}

void BodyDeltaWriter::ack(uint32_t tick) {
    if (tick <= m_acked) return;
    for (const Sent& s : m_sent)
        if (s.tick == tick) m_acked = tick;
}

bool BodyDeltaReader::read(const uint8_t* data, size_t size) {
    if (!data || size < 7) return false;
    ReadStream r(data, size);
    const uint32_t tick = r.readBits(32);
    const uint32_t back = r.readBits(kBackBits);
    const uint32_t count = r.readBits(kCountBits);
    if (!r.ok() || tick == 0 || back > tick || size_t(count) * 5 > r.bitsLeft()) return false; // a body is at least 5 bits
    for (const Held& h : m_held)
        if (h.tick == tick) return true; // read before (a copy)
    const std::vector<QuantBody>* base = nullptr;
    if (back != 0) {
        for (const Held& h : m_held)
            if (h.tick == tick - back) base = &h.bodies;
        if (!base) return false; // its baseline is gone: wait for a packet against a newer one
    }
    static const std::vector<QuantBody> kNone;
    const std::vector<QuantBody>& was = base ? *base : kNone;
    std::vector<QuantBody> changed;
    changed.reserve(count);
    int64_t prev = -1;
    for (uint32_t n = 0; n < count; ++n) {
        uint32_t gap = 0;
        if (!readGamma(r, gap)) return false;
        const int64_t id = prev + int64_t(gap);
        if (id > int64_t(kMaxBodyId)) return false;
        prev = id;
        QuantBody q;
        q.id = uint16_t(id);
        const QuantBody* b = findId(was, q.id);
        if (!b) {
            readWholePosition(r, q);
            readWholeRotation(r, q);
        } else {
            const int pc = int(r.readBits(2));
            if (pc == 3) readWholePosition(r, q);
            else
                for (int k = 0; k < 3; ++k) q.p[k] = b->p[k] + readSigned(r, kPosClassBits[pc]);
            const int rc = int(r.readBits(2));
            if (rc == 3) readWholeRotation(r, q);
            else {
                q.largest = b->largest;
                for (int k = 0; k < 3; ++k)
                    q.r[k] = int16_t(std::clamp(int32_t(b->r[k]) + (rc > 0 ? readSigned(r, kRotClassBits[rc - 1]) : 0), -kRotMax, kRotMax));
            }
        }
        bool sleeping = false;
        r.boolean(sleeping);
        q.sleeping = sleeping;
        changed.push_back(q);
    }
    if (!r.ok()) return false;
    Held h{tick, overlay(was, changed)};
    const auto at = std::lower_bound(m_held.begin(), m_held.end(), tick, [](const Held& x, uint32_t t) { return x.tick < t; });
    m_held.insert(at, std::move(h));
    while (m_held.size() > BodyDeltaWriter::kKeep) m_held.pop_front();
    return true;
}

const std::vector<QuantBody>& BodyDeltaReader::quantBodies() const {
    static const std::vector<QuantBody> kNone;
    return m_held.empty() ? kNone : m_held.back().bodies;
}

std::vector<NetBodyState> BodyDeltaReader::bodies() const {
    std::vector<NetBodyState> out;
    for (const QuantBody& q : quantBodies()) out.push_back(unquantize(q));
    return out;
}

} // namespace khy::net
