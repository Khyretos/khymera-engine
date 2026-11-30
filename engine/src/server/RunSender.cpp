#include "khy/server/RunSender.h"

#include "khy/net/NetSession.h"
#include "khy/net/SecureTransport.h"
#if KHY_NET_UDP
#include "khy/net/EnetTransport.h"
#else
#include "khy/net/WebSocketTransport.h" // a browser: the server's WebSocket port
#endif
#include "khy/server/ServerConfig.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <deque>
#include <string>
#include <vector>

namespace khy::server {

struct RunSender::Net {
#if KHY_NET_UDP
    net::EnetTransport socket;
#else
    net::WebSocketTransport socket;
#endif
    net::SecureTransport secure{ socket };
    std::unique_ptr<net::NetClient> client;
    std::deque<RunResult> results;
};

RunSender::RunSender() = default;
RunSender::~RunSender() { cancel(); }

bool RunSender::start(const std::string& address, const std::string& gameId, const std::string& playerName, const std::string& board,
                      const std::string& replayText, std::string* error) {
    cancel();
    std::string host = address;
    uint16_t port = 27960;
#if KHY_NET_UDP
    const bool url = false;
#else
    const bool url = net::ws::isUrl(address); // ws:// or wss://, used as it is
#endif
    if (!url && address.find(':') != std::string::npos && !splitHostPort(address, host, port)) {
        if (error) *error = "'" + address + "' isn't host or host:port";
        return false;
    }
#if !KHY_NET_UDP
    // A page served over https may only open wss://.
    if (!url) host = net::ws::urlFor(host, port, net::WebSocketTransport::pageIsSecure());
#endif
    if (!Leaderboard::validBoardName(board)) {
        if (error) *error = "'" + board + "' isn't a board name";
        return false;
    }
    m_parts = splitRun(board, 0, replayText);
    if (m_parts.empty()) {
        if (error) *error = "the run is too big to send";
        return false;
    }
    // A new number for each run, so the server never mixes two.
    static uint32_t counter = 0;
    m_upload = (static_cast<uint32_t>(std::chrono::system_clock::now().time_since_epoch().count()) ^ (++counter * 0x9E3779B9u)) | 1u; // determinism: ok (an upload's number, no simulation)
    for (RunUpload& p : m_parts) p.upload = m_upload;
    m_board = board;
    m_result = RunResult{};
    m_result.board = board;
    m_failure.clear();
    m_sent = 0;
    m_startedAt = m_sendStart = m_lastSent = -1;
    m_net = std::make_unique<Net>();
    net::NetConfig nc;
    nc.gameId = gameId;
    nc.password = password;
    m_net->client = std::make_unique<net::NetClient>(m_net->secure, nc);
    m_net->client->onEvent = [n = m_net.get(), board](const net::GameEventMsg& e) {
        if (e.kind != kEventRunResult) return;
        if (auto r = decodeRunResult(e.payload); r && r->board == board) n->results.push_back(*r);
    };
    std::string why;
    if (!m_net->client->connect(host, port, playerName, "", &why)) {
        m_net.reset();
        if (error) *error = "can't reach " + address + (why.empty() ? "" : ": " + why);
        return false;
    }
    m_state = State::Connecting;
    return true;
}

void RunSender::cancel() {
    if (m_net && m_net->client) m_net->client->disconnect();
    m_net.reset();
    if (busy()) m_state = State::Idle;
}

void RunSender::update(double now) {
    if (!m_net || !busy()) return;
    if (m_startedAt < 0) m_startedAt = now;
    net::NetClient& c = *m_net->client;
    c.update(now);
    auto fail = [&](const std::string& why) {
        m_failure = why;
        m_state = State::Failed;
        c.disconnect();
        m_net.reset();
    };
    const net::NetClient::Status st = c.status();
    if (st == net::NetClient::Status::Rejected || st == net::NetClient::Status::Disconnected)
        return fail(c.statusText().empty() ? "the server closed the connection" : c.statusText());
    if (m_state == State::Connecting) {
        if (st != net::NetClient::Status::Connected) {
            if (now - m_startedAt > connectTimeout) fail("no answer from the server");
            return;
        }
        m_state = State::Sending;
        m_sendStart = now;
    }
    if (m_state == State::Sending) {
        const size_t due = std::min(m_parts.size(), static_cast<size_t>((now - m_sendStart) * kRunPartsPerSecond) + 1);
        while (m_sent < due) c.sendEvent(kEventRunUpload, encode(m_parts[m_sent++]));
        if (m_sent == m_parts.size()) {
            m_state = State::Verifying;
            m_lastSent = now;
        }
    }
    while (m_net && !m_net->results.empty()) {
        const RunResult r = m_net->results.front();
        m_net->results.pop_front();
        if (r.upload != m_upload) continue;
        if (r.status == RunResult::Status::Queued) continue; // still verifying
        m_result = r;
        m_state = r.status == RunResult::Status::Verified ? State::Verified : r.status == RunResult::Status::Rejected ? State::Rejected : State::Refused;
        c.disconnect();
        m_net.reset();
        return;
    }
    if (m_state == State::Verifying && now - m_lastSent > verifyTimeout) fail("the server didn't say how the run went");
}

std::string RunSender::statusText() const {
    switch (m_state) {
    case State::Idle: return {};
    case State::Connecting: return "Connecting to the leaderboard...";
    case State::Sending: return "Sending the run " + std::to_string(m_parts.empty() ? 0 : m_sent * 100 / m_parts.size()) + "%";
    case State::Verifying: return "The server is checking the run...";
    case State::Verified: return "Verified" + (m_result.rank ? ": place " + std::to_string(m_result.rank) + " on " + m_board : std::string(" and on the board"));
    case State::Rejected: return "Not verified: " + m_result.reason;
    case State::Refused: return "Not sent: " + m_result.reason;
    case State::Failed: return "Not sent: " + m_failure;
    }
    return {};
}

std::string boardSlug(const std::vector<std::string>& parts) {
    std::string out;
    for (const std::string& part : parts) {
        for (char ch : part) {
            const char c = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out += c;
            else if (!out.empty() && out.back() != '-') out += '-';
        }
        if (!out.empty() && out.back() != '-') out += '-';
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    if (out.size() > Leaderboard::kMaxBoardName) out.resize(Leaderboard::kMaxBoardName);
    while (!out.empty() && out.back() == '-') out.pop_back();
    return out;
}

} // namespace khy::server
