#include "khy/PartSync.h"
#include "khy/Log.h"
#include <cstring>

#include <algorithm>
#include <cmath>

namespace khy::parts {

namespace {

class BitWriter {
public:
    void write(uint64_t v, int bits) {
        for (int i = 0; i < bits; ++i) {
            if (m_bit == 0) m_bytes.push_back(0);
            ++m_bits;
            if ((v >> i) & 1u) m_bytes.back() = uint8_t(m_bytes.back() | (1u << m_bit));
            m_bit = (m_bit + 1) & 7;
        }
    }
    void varint(uint64_t v) {
        do {
            const uint64_t part = v & 0x7f;
            v >>= 7;
            write(part | (v ? 0x80u : 0u), 8);
        } while (v);
    }
    void text(const std::string& s) {
        varint(s.size());
        for (char c : s) write(uint8_t(c), 8);
    }
    std::vector<uint8_t> bytes() const { return m_bytes; }
    size_t size() const { return m_bytes.size(); }
    size_t bits() const { return m_bits; }
    // Another writer's bits, exactly (no padding between).
    void append(const BitWriter& o) {
        for (size_t i = 0; i < o.m_bits; ++i) write((o.m_bytes[i / 8] >> (i % 8)) & 1u, 1);
    }

private:
    std::vector<uint8_t> m_bytes;
    int m_bit = 0;
    size_t m_bits = 0;
};

class BitReader {
public:
    explicit BitReader(const std::vector<uint8_t>& b) : m_bytes(b) {}
    bool read(uint64_t& out, int bits) {
        out = 0;
        for (int i = 0; i < bits; ++i) {
            if (m_pos / 8 >= m_bytes.size()) return false;
            out |= uint64_t((m_bytes[m_pos / 8] >> (m_pos % 8)) & 1u) << i;
            ++m_pos;
        }
        return true;
    }
    bool varint(uint64_t& out) {
        out = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            uint64_t b;
            if (!read(b, 8)) return false;
            out |= (b & 0x7f) << shift;
            if (!(b & 0x80)) return true;
        }
        return false;
    }
    bool text(std::string& out) {
        uint64_t n;
        if (!varint(n) || n > 1 << 20) return false;
        out.clear();
        for (uint64_t i = 0; i < n; ++i) {
            uint64_t c;
            if (!read(c, 8)) return false;
            out.push_back(char(c));
        }
        return true;
    }

private:
    const std::vector<uint8_t>& m_bytes;
    size_t m_pos = 0;
};

int enumBits(const FieldDesc& f) {
    int bits = 1;
    while ((size_t(1) << bits) < f.options.size()) ++bits;
    return bits;
}

uint64_t maxQ(int bits) { return bits >= 32 ? 0xffffffffull : (1ull << bits) - 1; }

uint64_t quantise(double v, double lo, double hi, int bits) {
    if (hi <= lo) return 0;
    const double t = std::clamp((v - lo) / (hi - lo), 0.0, 1.0);
    return uint64_t(std::llround(t * double(maxQ(bits))));
}
double dequantise(uint64_t q, double lo, double hi, int bits) { return lo + double(q) / double(maxQ(bits)) * (hi - lo); }

// A field's range as sent: Colours are 0..1.
void rangeOf(const FieldDesc& f, double& lo, double& hi) {
    lo = f.type == FieldType::Colour ? 0.0 : f.min;
    hi = f.type == FieldType::Colour ? 1.0 : f.max;
}

// The value as the other side will have it after the trip.
Value roundTrip(const FieldDesc& f, const Value& v) {
    double lo, hi;
    rangeOf(f, lo, hi);
    switch (f.type) {
    case FieldType::Float: return dequantise(quantise(std::get<double>(v), lo, hi, f.syncBits), lo, hi, f.syncBits);
    case FieldType::Int: return int64_t(std::llround(dequantise(quantise(double(std::get<int64_t>(v)), lo, hi, f.syncBits), lo, hi, f.syncBits)));
    case FieldType::Vec3:
    case FieldType::Colour: {
        const glm::vec3 g = std::get<glm::vec3>(v);
        glm::vec3 r;
        for (int i = 0; i < 3; ++i) r[i] = float(dequantise(quantise(double(g[i]), lo, hi, f.syncBits), lo, hi, f.syncBits));
        return r;
    }
    default: return v;
    }
}

void writeValue(BitWriter& w, const FieldDesc& f, const Value& v) {
    double lo, hi;
    rangeOf(f, lo, hi);
    switch (f.type) {
    case FieldType::Bool: w.write(std::get<bool>(v) ? 1 : 0, 1); break;
    case FieldType::Int: w.write(quantise(double(std::get<int64_t>(v)), lo, hi, f.syncBits), f.syncBits); break;
    case FieldType::Float: w.write(quantise(std::get<double>(v), lo, hi, f.syncBits), f.syncBits); break;
    case FieldType::String: w.text(std::get<std::string>(v)); break;
    case FieldType::Vec3:
    case FieldType::Colour:
        for (int i = 0; i < 3; ++i) w.write(quantise(double(std::get<glm::vec3>(v)[i]), lo, hi, f.syncBits), f.syncBits);
        break;
    default: {
        const auto it = std::find(f.options.begin(), f.options.end(), std::get<std::string>(v));
        w.write(uint64_t(it == f.options.end() ? 0 : it - f.options.begin()), enumBits(f));
        break;
    }
    }
}

bool readValue(BitReader& r, const FieldDesc& f, Value& out) {
    double lo, hi;
    rangeOf(f, lo, hi);
    uint64_t q = 0;
    switch (f.type) {
    case FieldType::Bool:
        if (!r.read(q, 1)) return false;
        out = q != 0;
        return true;
    case FieldType::Int:
        if (!r.read(q, f.syncBits)) return false;
        out = int64_t(std::llround(dequantise(q, lo, hi, f.syncBits)));
        return true;
    case FieldType::Float:
        if (!r.read(q, f.syncBits)) return false;
        out = dequantise(q, lo, hi, f.syncBits);
        return true;
    case FieldType::String: {
        std::string s;
        if (!r.text(s)) return false;
        out = s;
        return true;
    }
    case FieldType::Vec3:
    case FieldType::Colour: {
        glm::vec3 g;
        for (int i = 0; i < 3; ++i) {
            if (!r.read(q, f.syncBits)) return false;
            g[i] = float(dequantise(q, lo, hi, f.syncBits));
        }
        out = g;
        return true;
    }
    default:
        if (!r.read(q, enumBits(f)) || q >= f.options.size()) return false;
        out = f.options[size_t(q)];
        return true;
    }
}

// Open fields: a name and a typed value (numbers go as 32-bit floats).
void writeOpen(BitWriter& w, const std::string& name, const Value& v) {
    w.text(name);
    if (std::holds_alternative<bool>(v)) {
        w.write(0, 2);
        w.write(std::get<bool>(v) ? 1 : 0, 1);
    } else if (std::holds_alternative<std::string>(v)) {
        w.write(2, 2);
        w.text(std::get<std::string>(v));
    } else if (std::holds_alternative<glm::vec3>(v)) {
        w.write(3, 2);
        for (int i = 0; i < 3; ++i) {
            float f = std::get<glm::vec3>(v)[i];
            uint32_t bits;
            std::memcpy(&bits, &f, 4);
            w.write(bits, 32);
        }
    } else {
        w.write(1, 2);
        const double d = std::holds_alternative<int64_t>(v) ? double(std::get<int64_t>(v)) : std::get<double>(v);
        const float f = float(d);
        uint32_t bits;
        std::memcpy(&bits, &f, 4);
        w.write(bits, 32);
    }
}

bool readOpen(BitReader& r, std::string& name, Value& out) {
    uint64_t tag, q;
    if (!r.text(name) || !r.read(tag, 2)) return false;
    auto f32 = [&](float& f) {
        if (!r.read(q, 32)) return false;
        const uint32_t bits = uint32_t(q);
        std::memcpy(&f, &bits, 4);
        return true;
    };
    if (tag == 0) {
        if (!r.read(q, 1)) return false;
        out = q != 0;
    } else if (tag == 1) {
        float f;
        if (!f32(f)) return false;
        out = double(f);
    } else if (tag == 2) {
        std::string s;
        if (!r.text(s)) return false;
        out = s;
    } else {
        glm::vec3 g;
        for (int i = 0; i < 3; ++i)
            if (!f32(g[i])) return false;
        out = g;
    }
    return true;
}

Value openRound(const Value& v) { // what an open value is after the trip: numbers through a float
    if (const auto* d = std::get_if<double>(&v)) return double(float(*d));
    if (const auto* i = std::get_if<int64_t>(&v)) return double(float(double(*i)));
    return v;
}

} // namespace

std::vector<uint8_t> Sync::encode(const Store& store) {
    BitWriter out;
    m_byKind.clear();
    uint64_t records = 0;
    BitWriter body;
    const std::vector<std::string> kindOrder = store.kindNames();
    auto kindIndex = [&](const std::string& k) { return uint64_t(std::find(kindOrder.begin(), kindOrder.end(), k) - kindOrder.begin()); };

    std::map<ThingId, Thing> next;
    for (ThingId id : store.ids()) {
        const Thing& t = *store.get(id);
        const bool fresh = !m_known.count(id);
        const Thing known = fresh ? Thing{ id, {}, {} } : m_known.at(id);
        uint64_t changes = 0;
        BitWriter changesBits;
        // parts added or changed
        Thing sent = known;
        sent.id = id;
        sent.name = t.name;
        for (const Part& p : t.parts) {
            const KindDesc* k = store.kind(p.kind);
            if (!k) continue;
            const Part* had = known.find(p.kind);
            Part now;
            now.kind = p.kind;
            BitWriter pb;
            bool any = !had;
            // described fields: a changed bit each (new parts: against the defaults)
            for (const FieldDesc& f : k->fields) {
                if (f.syncBits == 0) {
                    now.values[f.name] = f.def;
                    continue;
                }
                const Value rt = roundTrip(f, p.values.at(f.name));
                const Value base = had ? had->values.at(f.name) : roundTrip(f, f.def);
                const bool changed = !(rt == base);
                now.values[f.name] = rt;
                pb.write(changed ? 1 : 0, 1);
                if (changed) {
                    writeValue(pb, f, p.values.at(f.name));
                    any = true;
                }
            }
            if (k->open) {
                std::vector<std::pair<std::string, Value>> extras;
                for (const auto& [name, v] : p.values) {
                    if (k->find(name) >= 0) continue;
                    const Value rt = openRound(v);
                    now.values[name] = rt;
                    const auto old = had ? had->values.find(name) : std::map<std::string, Value>::const_iterator();
                    if (had && old != had->values.end() && old->second == rt) continue;
                    extras.push_back({ name, v });
                }
                pb.varint(extras.size());
                for (const auto& [name, v] : extras) writeOpen(pb, name, v);
                if (!extras.empty()) any = true;
            }
            if (!any) {
                if (had) *sent.find(p.kind) = now;
                continue;
            }
            changesBits.varint(kindIndex(p.kind));
            changesBits.write(0, 1); // not removed
            const std::vector<uint8_t> raw = pb.bytes();
            // the part's bits are appended whole bytes at a time so the reader stays simple: length first
            changesBits.varint(raw.size());
            for (uint8_t b : raw) changesBits.write(b, 8);
            m_byKind[p.kind] += raw.size();
            ++changes;
            if (Part* sp = sent.find(p.kind)) *sp = now;
            else sent.parts.push_back(now);
        }
        // parts removed
        for (const Part& p : known.parts)
            if (!t.find(p.kind)) {
                changesBits.varint(kindIndex(p.kind));
                changesBits.write(1, 1);
                ++changes;
                sent.parts.erase(std::remove_if(sent.parts.begin(), sent.parts.end(), [&](const Part& x) { return x.kind == p.kind; }), sent.parts.end());
            }
        const bool nameChanged = fresh || known.name != t.name;
        if (!fresh && changes == 0 && !nameChanged) {
            next[id] = sent;
            continue;
        }
        body.varint(id);
        body.write(fresh ? 1 : 0, 2); // 0 update, 1 new, 2 removed
        body.write(nameChanged ? 1 : 0, 1);
        if (nameChanged) body.text(t.name);
        body.varint(changes);
        body.append(changesBits);
        ++records;
        next[id] = sent;
    }
    for (const auto& [id, t] : m_known)
        if (!store.get(id)) {
            body.varint(id);
            body.write(2, 2);
            ++records;
        }
    m_known = std::move(next);
    if (records == 0) {
        m_lastBytes = 0;
        return {};
    }
    out.varint(records);
    for (uint8_t b : body.bytes()) out.write(b, 8);
    const std::vector<uint8_t> bytes = out.bytes();
    m_lastBytes = bytes.size();
    return bytes;
}

bool Sync::decode(const std::vector<uint8_t>& bytes, Store& guest, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    BitReader r(bytes);
    uint64_t records;
    if (!r.varint(records)) return fail("cut short");
    const std::vector<std::string> kindOrder = guest.kindNames();
    for (uint64_t n = 0; n < records; ++n) {
        uint64_t id, mode, nameChanged = 0;
        if (!r.varint(id) || !r.read(mode, 2)) return fail("cut short");
        if (mode == 2) {
            guest.destroy(ThingId(id));
            continue;
        }
        if (!r.read(nameChanged, 1)) return fail("cut short");
        std::string name;
        if (nameChanged && !r.text(name)) return fail("cut short");
        if (mode == 1) {
            if (!guest.createWithId(ThingId(id), name)) log::get("PartSync")->warn("a new thing {} came but this side already has it (or the id is 0)", id);
        } else if (nameChanged) {
            if (!guest.rename(ThingId(id), name)) log::get("PartSync")->warn("a rename came for thing {} that this side does not have", id);
        }
        uint64_t changes;
        if (!r.varint(changes)) return fail("cut short");
        for (uint64_t c = 0; c < changes; ++c) {
            uint64_t kindIx, removed;
            if (!r.varint(kindIx) || !r.read(removed, 1)) return fail("cut short");
            if (kindIx >= kindOrder.size()) return fail("a kind of part this side does not have");
            const std::string& kindName = kindOrder[size_t(kindIx)];
            const KindDesc* k = guest.kind(kindName);
            if (removed) {
                guest.removePart(ThingId(id), kindName);
                continue;
            }
            uint64_t len;
            if (!r.varint(len)) return fail("cut short");
            std::vector<uint8_t> raw;
            for (uint64_t i = 0; i < len; ++i) {
                uint64_t b;
                if (!r.read(b, 8)) return fail("cut short");
                raw.push_back(uint8_t(b));
            }
            BitReader pr(raw);
            if (!guest.hasPart(ThingId(id), kindName)) guest.addPart(ThingId(id), kindName);
            for (const FieldDesc& f : k->fields) {
                if (f.syncBits == 0) continue;
                uint64_t changed;
                if (!pr.read(changed, 1)) return fail("cut short");
                if (!changed) continue;
                Value v;
                if (!readValue(pr, f, v)) return fail("a field is cut short or out of range");
                guest.setField(ThingId(id), kindName, f.name, v);
            }
            if (k->open) {
                uint64_t extras;
                if (!pr.varint(extras)) return fail("cut short");
                for (uint64_t i = 0; i < extras; ++i) {
                    std::string fname;
                    Value v;
                    if (!readOpen(pr, fname, v)) return fail("an open field is cut short");
                    guest.setField(ThingId(id), kindName, fname, v);
                }
            }
        }
    }
    return true;
}

size_t fullSyncBytes(const Store& store) {
    Sync s;
    return s.encode(store).size();
}

} // namespace khy::parts
