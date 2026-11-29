// WebSocket pieces without sockets (RFC 6455) and MultiTransport.
// SHA-1 after FIPS 180-4 (the handshake needs it; nothing else may).

#include "khy/Index.h"
#include "khy/net/WebSocketTransport.h"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace khy::net {

namespace ws {

namespace {

uint32_t rol(uint32_t v, int n) { return (v << n) | (v >> (32 - n)); }

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t");
    if (a == std::string::npos) return {};
    return s.substr(a, s.find_last_not_of(" \t") - a + 1);
}

} // namespace

std::array<uint8_t, 20> sha1(const void* data, size_t size) {
    uint32_t h[5] = { 0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u };
    std::vector<uint8_t> m(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
    const uint64_t bits = static_cast<uint64_t>(size) * 8;
    m.push_back(0x80);
    while (m.size() % 64 != 56) m.push_back(0);
    for (int i = 7; i >= 0; --i) m.push_back(static_cast<uint8_t>(bits >> (i * 8)));
    for (size_t chunk = 0; chunk < m.size(); chunk += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; ++i)
            w[i] = (uint32_t(m[chunk + static_cast<size_t>(4 * i)]) << 24) | (uint32_t(m[chunk + static_cast<size_t>(4 * i) + 1]) << 16) | (uint32_t(m[chunk + static_cast<size_t>(4 * i) + 2]) << 8) |
                   uint32_t(m[chunk + static_cast<size_t>(4 * i) + 3]);
        for (int i = 16; i < 80; ++i) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; ++i) {
            uint32_t f, k;
            if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999u; }
            else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1u; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCu; }
            else { f = b ^ c ^ d; k = 0xCA62C1D6u; }
            const uint32_t t = rol(a, 5) + f + e + k + w[i];
            e = d; d = c; c = rol(b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    std::array<uint8_t, 20> out{};
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 4; ++j) out[toIndex(i * 4 + j)] = static_cast<uint8_t>(h[i] >> (24 - 8 * j));
    return out;
}

std::string base64(const uint8_t* data, size_t size) {
    static const char* abc = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((size + 2) / 3 * 4);
    for (size_t i = 0; i < size; i += 3) {
        const uint32_t n = (uint32_t(data[i]) << 16) | (i + 1 < size ? uint32_t(data[i + 1]) << 8 : 0) | (i + 2 < size ? data[i + 2] : 0);
        out += abc[(n >> 18) & 63];
        out += abc[(n >> 12) & 63];
        out += i + 1 < size ? abc[(n >> 6) & 63] : '=';
        out += i + 2 < size ? abc[n & 63] : '=';
    }
    return out;
}

std::string acceptKey(const std::string& clientKey) {
    const std::string s = clientKey + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    const auto digest = sha1(s.data(), s.size());
    return base64(digest.data(), digest.size());
}

void encodeFrame(std::vector<uint8_t>& out, Opcode op, const uint8_t* payload, size_t size, bool mask, uint32_t maskKey) {
    out.push_back(static_cast<uint8_t>(0x80 | static_cast<uint8_t>(op)));
    const uint8_t maskBit = mask ? 0x80 : 0;
    if (size < 126) {
        out.push_back(static_cast<uint8_t>(maskBit | size));
    } else if (size <= 0xFFFF) {
        out.push_back(static_cast<uint8_t>(maskBit | 126));
        out.push_back(static_cast<uint8_t>(size >> 8));
        out.push_back(static_cast<uint8_t>(size));
    } else {
        out.push_back(static_cast<uint8_t>(maskBit | 127));
        for (int i = 7; i >= 0; --i) out.push_back(static_cast<uint8_t>(static_cast<uint64_t>(size) >> (i * 8)));
    }
    const uint8_t key[4] = { static_cast<uint8_t>(maskKey >> 24), static_cast<uint8_t>(maskKey >> 16), static_cast<uint8_t>(maskKey >> 8),
                             static_cast<uint8_t>(maskKey) };
    if (mask) out.insert(out.end(), key, key + 4);
    const size_t start = out.size();
    if (size) out.insert(out.end(), payload, payload + size);
    if (mask)
        for (size_t i = 0; i < size; ++i) out[start + i] ^= key[i & 3];
}

bool FrameReader::feed(const uint8_t* data, size_t size, std::vector<Message>& out, std::string* error) {
    auto fail = [&](const char* why) {
        if (error) *error = why;
        m_buffer.clear();
        return false;
    };
    m_buffer.insert(m_buffer.end(), data, data + size);
    size_t pos = 0;
    while (m_buffer.size() - pos >= 2) {
        const uint8_t* p = m_buffer.data() + pos;
        const size_t avail = m_buffer.size() - pos;
        const bool fin = (p[0] & 0x80) != 0;
        if (p[0] & 0x70) return fail("reserved bits set (no extension was agreed)");
        const auto op = static_cast<Opcode>(p[0] & 0x0F);
        const bool masked = (p[1] & 0x80) != 0;
        if (masked != m_expectMasked) return fail(m_expectMasked ? "a client frame without a mask" : "a masked frame from the server");
        uint64_t len = p[1] & 0x7F;
        size_t head = 2;
        if (len == 126) {
            if (avail < 4) break;
            len = (uint64_t(p[2]) << 8) | p[3];
            head = 4;
        } else if (len == 127) {
            if (avail < 10) break;
            len = 0;
            for (int i = 0; i < 8; ++i) len = (len << 8) | p[2 + i];
            head = 10;
        }
        const bool control = (static_cast<uint8_t>(op) & 0x8) != 0;
        if (control && (!fin || len > 125)) return fail("a control frame that is fragmented or longer than 125 bytes");
        if (len > m_maxMessage || m_fragments.size() + len > m_maxMessage) return fail("a message bigger than allowed");
        if (masked) head += 4;
        if (avail < head + len) break;
        std::vector<uint8_t> payload(p + head, p + head + len);
        if (masked) {
            const uint8_t* key = p + head - 4;
            for (size_t i = 0; i < payload.size(); ++i) payload[i] ^= key[i & 3];
        }
        pos += head + static_cast<size_t>(len);
        if (control) {
            out.push_back({ op, std::move(payload) });
            continue;
        }
        if (op == Opcode::Continuation) {
            if (!m_inFragments) return fail("a continuation frame with nothing to continue");
            m_fragments.insert(m_fragments.end(), payload.begin(), payload.end());
            if (fin) {
                out.push_back({ m_fragmentOp, std::move(m_fragments) });
                m_fragments.clear();
                m_inFragments = false;
            }
        } else if (op == Opcode::Text || op == Opcode::Binary) {
            if (m_inFragments) return fail("a new message inside a fragmented one");
            if (fin) {
                out.push_back({ op, std::move(payload) });
            } else {
                m_inFragments = true;
                m_fragmentOp = op;
                m_fragments = std::move(payload);
            }
        } else {
            return fail("an unknown opcode");
        }
    }
    m_buffer.erase(m_buffer.begin(), m_buffer.begin() + static_cast<std::ptrdiff_t>(pos));
    return true;
}

std::string headerValue(const std::string& head, const std::string& name) {
    const std::string want = lower(name);
    size_t lineStart = head.find("\r\n");
    while (lineStart != std::string::npos) {
        lineStart += 2;
        const size_t lineEnd = head.find("\r\n", lineStart);
        const std::string line = head.substr(lineStart, lineEnd == std::string::npos ? std::string::npos : lineEnd - lineStart);
        const size_t colon = line.find(':');
        if (colon != std::string::npos && lower(trim(line.substr(0, colon))) == want) return trim(line.substr(colon + 1));
        lineStart = lineEnd;
    }
    return {};
}

bool headerHasToken(const std::string& value, const std::string& token) {
    const std::string want = lower(token);
    size_t start = 0;
    while (start <= value.size()) {
        const size_t comma = value.find(',', start);
        if (lower(trim(value.substr(start, comma == std::string::npos ? std::string::npos : comma - start))) == want) return true;
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return false;
}

bool isUrl(const std::string& address) {
    const std::string l = lower(address.substr(0, 6));
    return l.rfind("ws://", 0) == 0 || l.rfind("wss://", 0) == 0;
}

std::string urlFor(const std::string& address, uint16_t port, bool secureByDefault) {
    if (isUrl(address)) return address;
    const bool ipv6 = address.find(':') != std::string::npos && address.front() != '[';
    const std::string host = ipv6 ? "[" + address + "]" : address;
    return std::string(secureByDefault ? "wss://" : "ws://") + host + ":" + std::to_string(port) + "/";
}

} // namespace ws

// ------------------------------------------------------------------ MultiTransport

MultiTransport::MultiTransport(std::vector<Member> members) : m_members(std::move(members)), m_active(m_members.size(), false) {
    for (size_t i = 0; i < m_members.size(); ++i) m_name += (i ? "+" : "") + std::string(m_members[i].transport->backendName());
}

bool MultiTransport::host(uint16_t port, size_t maxPeers, std::string* error) {
    close();
    m_warnings.clear();
    for (size_t i = 0; i < m_members.size(); ++i) {
        std::string why;
        // The primary picks the port (0 = any); the others take the same number.
        const uint16_t want = i == 0 ? port : m_members[0].transport->port();
        if (m_members[i].transport->host(want, maxPeers, &why)) {
            m_active[i] = true;
            continue;
        }
        if (i == 0) {
            if (error) *error = why;
            return false;
        }
        m_warnings.push_back(std::string(m_members[i].transport->backendName()) + ": " + why);
    }
    return true;
}

PeerId MultiTransport::connect(const std::string& address, uint16_t port, std::string* error) {
    size_t pick = 0;
    for (size_t i = 0; i < m_members.size(); ++i)
        if (m_members[i].claims && m_members[i].claims(address)) { pick = i; break; }
    const PeerId inner = m_members[pick].transport->connect(address, port, error);
    if (inner == kNoPeer) return kNoPeer;
    m_active[pick] = true;
    return outer(pick, inner);
}

PeerId MultiTransport::outer(size_t member, PeerId inner) {
    auto it = m_back.find({ member, inner });
    if (it != m_back.end()) return it->second;
    const PeerId id = m_next++;
    m_routes[id] = { member, inner };
    m_back[{ member, inner }] = id;
    return id;
}

void MultiTransport::send(PeerId peer, Channel channel, const uint8_t* data, size_t size) {
    auto it = m_routes.find(peer);
    if (it != m_routes.end()) m_members[it->second.member].transport->send(it->second.inner, channel, data, size);
}

void MultiTransport::disconnect(PeerId peer) {
    auto it = m_routes.find(peer);
    if (it == m_routes.end()) return;
    m_members[it->second.member].transport->disconnect(it->second.inner);
    m_back.erase({ it->second.member, it->second.inner });
    m_routes.erase(it);
}

void MultiTransport::poll(std::vector<NetEvent>& out) {
    for (size_t i = 0; i < m_members.size(); ++i) {
        if (!m_active[i]) continue;
        m_scratch.clear();
        m_members[i].transport->poll(m_scratch);
        for (NetEvent& e : m_scratch) {
            const PeerId inner = e.peer;
            e.peer = outer(i, inner);
            if (e.type == NetEvent::Type::Disconnected) {
                m_routes.erase(e.peer);
                m_back.erase({ i, inner });
            }
            out.push_back(std::move(e));
        }
    }
}

PeerStats MultiTransport::stats(PeerId peer) const {
    auto it = m_routes.find(peer);
    return it == m_routes.end() ? PeerStats{} : m_members[it->second.member].transport->stats(it->second.inner);
}

std::string MultiTransport::address(PeerId peer) const {
    auto it = m_routes.find(peer);
    return it == m_routes.end() ? std::string() : m_members[it->second.member].transport->address(it->second.inner);
}

uint16_t MultiTransport::port() const { return m_members.empty() ? 0 : m_members[0].transport->port(); }

void MultiTransport::close() {
    for (size_t i = 0; i < m_members.size(); ++i) {
        if (m_active[i]) m_members[i].transport->close();
        m_active[i] = false;
    }
    m_routes.clear();
    m_back.clear();
}

int MultiTransport::memberOf(PeerId peer) const {
    auto it = m_routes.find(peer);
    return it == m_routes.end() ? -1 : static_cast<int>(it->second.member);
}

} // namespace khy::net
