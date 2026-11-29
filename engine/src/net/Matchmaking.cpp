#include "khy/net/Matchmaking.h"

#include "khy/PackSeal.h"

#include <algorithm>

namespace khy::net {

namespace {
constexpr double kQueueEvery = 1.0; // the relay forgets a ticket after a few seconds of silence
}

bool MatchSearch::start(const MatchRequest& request, double now, std::string* error) {
    cancel();
    m_request = request;
    m_request.players = std::clamp(request.players, 2, 8);
    m_request.rating = std::clamp(request.rating, 0, 65535);
    if (request.game.empty()) {
        if (error) *error = "no game id";
        return false;
    }
    if (!parseRelayAddress(request.relay, m_relayName, m_relayPort)) {
        if (error) *error = request.relay.empty() ? "no relay to search on (set the game's relay)" : "'" + request.relay + "' isn't a relay address";
        return false;
    }
    m_relayHost = m_socket.resolve(m_relayName);
    if (m_relayHost.empty()) {
        if (error) *error = "relay '" + m_relayName + "': no such host";
        return false;
    }
    if (!seal::randomBytes(m_ticket.data(), m_ticket.size(), error)) return false;
    m_matched = relay::Matched{};
    m_code.clear();
    m_error.clear();
    m_searching = 0;
    m_state = State::Searching;
    m_status = "looking for a match";
    m_started = m_lastAnswer = m_now = now;
    m_nextSend = now;
    return true;
}

void MatchSearch::send() {
    relay::Queue q;
    q.game = m_request.game;
    q.mode = m_request.mode;
    q.ticket = m_ticket;
    q.players = static_cast<uint8_t>(m_request.players);
    q.rating = static_cast<uint16_t>(m_request.rating);
    q.name = m_request.name;
    q.hostCode = m_code;
    m_socket.sendRaw(m_relayHost, m_relayPort, relay::encode(q));
}

void MatchSearch::update(double now) {
    m_now = now;
    if (m_state == State::Idle || m_state == State::Failed || m_state == State::Ready) return;
    if (now - m_lastAnswer > answerTimeout) {
        fail("no answer from the matchmaker at " + m_relayName + " (is it a relay with matchmaking?)");
        return;
    }
    if (m_state == State::Matched && m_matched.seat != 0 && now - m_matchedAt > hostTimeout) {
        fail("the host never got a join code");
        return;
    }
    if (now >= m_nextSend) {
        send();
        m_nextSend = now + kQueueEvery;
    }
}

void MatchSearch::onDatagram(const std::string& host, uint16_t port, const std::vector<uint8_t>& data) {
    if (m_state == State::Idle || m_state == State::Failed || host != m_relayHost || port != m_relayPort) return;
    const auto type = relay::typeOf(data);
    if (!type) return;
    if (*type == relay::Type::Queued) {
        const auto m = relay::decodeQueued(data);
        if (!m || m->ticket != m_ticket) return;
        m_lastAnswer = m_now;
        m_searching = m->searching;
        if (m_state != State::Searching) { // the match fell apart (someone left): back in the queue
            m_matched = relay::Matched{};
            m_code.clear();
            m_state = State::Searching;
        }
        m_status = "looking for a match (" + std::to_string(m->searching) + " searching)";
    } else if (*type == relay::Type::Matched) {
        const auto m = relay::decodeMatched(data);
        if (!m || m->ticket != m_ticket || static_cast<int>(m->names.size()) != m_request.players) return;
        m_lastAnswer = m_now;
        if (m_state == State::Searching || m->match != m_matched.match) {
            m_matched = *m;
            m_matchedAt = m_now;
            m_state = State::Matched;
        }
        m_matched.code = m->code;
        if (m->seat != 0 && !m->code.empty()) {
            m_state = State::Ready;
            m_status = "match found: joining " + formatJoinCode(m->code);
        } else {
            m_status = m->seat == 0 ? "match found: hosting" : "match found: waiting for the host";
        }
    } else if (*type == relay::Type::Refused) {
        const auto m = relay::decodeRefused(data);
        if (m) fail(m->reason);
    }
}

void MatchSearch::setHostCode(const std::string& code) {
    if (m_state != State::Matched || m_matched.seat != 0) return;
    const auto c = normalizeJoinCode(code.substr(0, code.find('@')));
    if (!c) return;
    m_code = *c;
    m_nextSend = 0; // tell the relay at once
}

void MatchSearch::cancel() {
    if (m_state == State::Searching || m_state == State::Matched || m_state == State::Ready)
        m_socket.sendRaw(m_relayHost, m_relayPort, relay::encode(relay::Leave{ m_ticket }));
    m_state = State::Idle;
    m_status.clear();
}

std::string MatchSearch::joinText() const {
    if (m_matched.code.empty()) return {};
    std::string text = formatJoinCode(m_matched.code) + "@" + m_relayName;
    if (m_relayPort != kDefaultRelayPort) text += ":" + std::to_string(m_relayPort);
    return text;
}

void MatchSearch::fail(const std::string& why) {
    m_state = State::Failed;
    m_error = why;
    m_status = "no match: " + why;
}

} // namespace khy::net
