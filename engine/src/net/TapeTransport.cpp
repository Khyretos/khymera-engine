#include "khy/net/TapeTransport.h"
#include "khy/Parse.h"

#include "khy/Log.h"

#include <cstdio>
#include <sstream>
#include <utility>

namespace khy::net {

namespace {

constexpr char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int sextet(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

// The rest of a line after `fields` space-separated fields ("" when there is none).
std::string restAfter(const std::string& line, int fields) {
    size_t at = 0;
    for (int i = 0; i < fields; ++i) {
        at = line.find(' ', at);
        if (at == std::string::npos) return {};
        ++at;
    }
    return line.substr(at);
}

} // namespace

std::string TapeTransport::base64(const uint8_t* data, size_t size) {
    if (size == 0) return "-";
    std::string out;
    out.reserve((size + 2) / 3 * 4);
    for (size_t i = 0; i < size; i += 3) {
        const uint32_t n = (uint32_t(data[i]) << 16) | (i + 1 < size ? uint32_t(data[i + 1]) << 8 : 0u) | (i + 2 < size ? uint32_t(data[i + 2]) : 0u);
        out += kAlphabet[(n >> 18) & 63];
        out += kAlphabet[(n >> 12) & 63];
        out += i + 1 < size ? kAlphabet[(n >> 6) & 63] : '=';
        out += i + 2 < size ? kAlphabet[n & 63] : '=';
    }
    return out;
}

bool TapeTransport::unbase64(const std::string& text, std::vector<uint8_t>& out) {
    out.clear();
    if (text == "-") return true;
    if (text.empty() || text.size() % 4 != 0) return false;
    out.reserve(text.size() / 4 * 3);
    for (size_t i = 0; i < text.size(); i += 4) {
        int v[4];
        for (int k = 0; k < 4; ++k) {
            const char c = text[i + static_cast<size_t>(k)];
            v[k] = c == '=' && k >= 2 && i + 4 == text.size() ? 0 : sextet(c);
            if (v[k] < 0) return false;
        }
        const uint32_t n = (uint32_t(v[0]) << 18) | (uint32_t(v[1]) << 12) | (uint32_t(v[2]) << 6) | uint32_t(v[3]);
        out.push_back(static_cast<uint8_t>(n >> 16));
        if (text[i + 2] != '=') out.push_back(static_cast<uint8_t>(n >> 8));
        if (text[i + 3] != '=') out.push_back(static_cast<uint8_t>(n));
        if (text[i + 2] == '=' && text[i + 3] != '=') return false;
    }
    return true;
}

std::string TapeTransport::eventLine(uint64_t poll, const NetEvent& e) {
    std::string line = "e " + std::to_string(poll) + ' ';
    switch (e.type) {
    case NetEvent::Type::Connected: return line + "c " + std::to_string(e.peer);
    case NetEvent::Type::Disconnected: return line + "d " + std::to_string(e.peer);
    case NetEvent::Type::Received:
        return line + "r " + std::to_string(e.peer) + ' ' + (e.channel == Channel::Reliable ? '0' : '1') + ' ' + base64(e.data.data(), e.data.size());
    }
    return {};
}

std::optional<NetEvent> TapeTransport::parseEventLine(const std::string& line, uint64_t& poll) {
    std::istringstream in(line);
    std::string tag, kind;
    NetEvent e;
    if (!(in >> tag >> poll >> kind >> e.peer) || tag != "e") return std::nullopt;
    if (kind == "c") {
        e.type = NetEvent::Type::Connected;
    } else if (kind == "d") {
        e.type = NetEvent::Type::Disconnected;
    } else if (kind == "r") {
        int channel = -1;
        std::string data;
        if (!(in >> channel >> data) || (channel != 0 && channel != 1) || !unbase64(data, e.data)) return std::nullopt;
        e.type = NetEvent::Type::Received;
        e.channel = channel == 0 ? Channel::Reliable : Channel::Unreliable;
    } else {
        return std::nullopt;
    }
    return e;
}

TapeTransport::TapeTransport(ITransport& inner, TapeIo io) : m_inner(&inner), m_io(std::move(io)) {}

TapeTransport::TapeTransport(TapeIo io) : m_io(std::move(io)) {}

void TapeTransport::wrong(const std::string& what) {
    if (!m_mismatch.empty()) return;
    m_mismatch = what;
    log::get("Replay")->error("online replay: {} (the game took another path than the recording)", what);
}

bool TapeTransport::host(uint16_t port, size_t maxPeers, std::string* error) {
    if (!playing()) {
        std::string err;
        const bool ok = m_inner->host(port, maxPeers, &err);
        if (recordingNow()) m_io.write("h " + std::to_string(port) + ' ' + (ok ? '1' : '0') + (err.empty() ? "" : " " + err));
        if (error) *error = err;
        return ok;
    }
    const std::string* line = m_io.next ? m_io.next() : nullptr;
    unsigned recordedPort = 0;
    int ok = 0;
    std::string_view fields = line ? std::string_view(*line) : std::string_view();
    const bool isHost = takeChar(fields, 'h');
    const std::optional<unsigned> hostPort = isHost ? takeNumber<unsigned>(fields) : std::nullopt;
    const std::optional<int> hostOk = hostPort ? takeNumber<int>(fields) : std::nullopt;
    if (hostPort && hostOk) {
        recordedPort = *hostPort;
        ok = *hostOk;
    }
    if (!line || !hostOk) {
        wrong("hosting on port " + std::to_string(port) + ", but the replay holds no host here");
        if (error) *error = "the replay holds no host here";
        return false;
    }
    const std::string err = restAfter(*line, 3);
    m_io.take();
    if (recordedPort != port) wrong("hosting on port " + std::to_string(port) + ", the recording hosted on " + std::to_string(recordedPort));
    if (error) *error = err;
    if (ok) m_port = port;
    return ok != 0;
}

PeerId TapeTransport::connect(const std::string& address, uint16_t port, std::string* error) {
    if (!playing()) {
        std::string err;
        const PeerId peer = m_inner->connect(address, port, &err);
        if (recordingNow()) m_io.write("c " + std::to_string(peer) + (err.empty() ? "" : " " + err));
        if (error) *error = err;
        return peer;
    }
    const std::string* line = m_io.next ? m_io.next() : nullptr;
    unsigned peer = 0;
    std::string_view fields = line ? std::string_view(*line) : std::string_view();
    const std::optional<unsigned> peerNumber = takeChar(fields, 'c') ? takeNumber<unsigned>(fields) : std::nullopt;
    if (peerNumber) peer = *peerNumber;
    if (!line || !peerNumber) {
        wrong("connecting to " + address + ", but the replay holds no connection here");
        if (error) *error = "the replay holds no connection here";
        return kNoPeer;
    }
    if (error) *error = restAfter(*line, 2);
    m_io.take();
    return peer;
}

void TapeTransport::send(PeerId peer, Channel channel, const uint8_t* data, size_t size) {
    if (m_inner) m_inner->send(peer, channel, data, size);
}

void TapeTransport::disconnect(PeerId peer) {
    if (m_inner) m_inner->disconnect(peer);
}

void TapeTransport::poll(std::vector<NetEvent>& out) {
    const uint64_t poll = m_polls++;
    if (!playing()) {
        const size_t first = out.size();
        m_inner->poll(out);
        if (recordingNow())
            for (size_t i = first; i < out.size(); ++i)
                m_io.write(eventLine(poll, out[i]));
        return;
    }
    while (const std::string* line = m_io.next ? m_io.next() : nullptr) {
        if (line->rfind("e ", 0) != 0) break; // the next host/connect: not this poll's
        uint64_t at = 0;
        std::optional<NetEvent> e = parseEventLine(*line, at);
        if (!e) {
            wrong("a broken line in the replay: '" + line->substr(0, 60) + "'");
            m_io.take();
            continue;
        }
        if (at > poll) break; // a later poll's
        if (at < poll) wrong("a message for poll " + std::to_string(at) + " came up at poll " + std::to_string(poll));
        out.push_back(std::move(*e));
        m_io.take();
    }
}

PeerStats TapeTransport::stats(PeerId peer) const { return m_inner ? m_inner->stats(peer) : PeerStats{}; }

std::string TapeTransport::address(PeerId peer) const { return m_inner ? m_inner->address(peer) : std::string(); }

uint16_t TapeTransport::port() const { return m_inner ? m_inner->port() : m_port; }

void TapeTransport::close() {
    if (m_inner) m_inner->close();
}

} // namespace khy::net
