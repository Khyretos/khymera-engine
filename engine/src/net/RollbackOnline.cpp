#include "kke/net/RollbackOnline.h"

#include "kke/PackSeal.h"
#include "kke/net/EnetTransport.h"
#include "kke/net/SecureTransport.h"

#include <algorithm>
#include <cstdlib>
#include <string>

namespace kke::net {

RollbackOnline::RollbackOnline(RollbackGame game, const RollbackOnlineConfig& config) : m_game(std::move(game)), m_config(config) {}

RollbackOnline::~RollbackOnline() { leave(); }

void RollbackOnline::note(const std::string& line) {
    if (m_config.tape.write && !playingTape() && (!m_config.tape.recording || m_config.tape.recording())) m_config.tape.write(line);
}

const std::string* RollbackOnline::tapeLine(const char* prefix) {
    const std::string* line = playingTape() ? m_config.tape.next() : nullptr;
    return line && line->rfind(prefix, 0) == 0 ? line : nullptr;
}

bool RollbackOnline::openTransport(bool listen, uint16_t port, std::string* error) {
    const size_t peers = static_cast<size_t>(std::max(1, m_config.link.rollback.players - 1 + m_config.link.maxSpectators));
    if (playingTape()) { // a replay: the recording answers
        auto tape = std::make_unique<TapeTransport>(m_config.tape);
        if (listen && !tape->host(port, peers, error)) return false;
        m_tape = std::move(tape);
        return true;
    }
    auto enet = std::make_unique<EnetTransport>();
    EnetTransport* raw = enet.get();
    auto conditioned = std::make_unique<ConditionedTransport>(std::move(enet));
    conditioned->conditions = m_config.simulated;
    auto secure = std::make_unique<SecureTransport>(*conditioned); // a fresh key for every match we host
    auto tape = std::make_unique<TapeTransport>(*secure, m_config.tape); // what the match hears goes into the replay
    if (listen ? !tape->host(port, peers, error) : !raw->open(error)) return false;
    m_transport = std::move(conditioned);
    m_secure = std::move(secure);
    m_tape = std::move(tape);
    m_enet = raw;
    m_enet->onRaw = [this](const std::string& h, uint16_t p, const std::vector<uint8_t>& d) {
        if (m_relayHost) m_relayHost->onDatagram(h, p, d);
        if (m_join) m_join->onDatagram(h, p, d);
        if (m_search) m_search->onDatagram(h, p, d);
    };
    m_enet->realAddress = [this](const std::string& h, uint16_t p) { return m_relayHost ? m_relayHost->realAddress(h, p) : std::string(); };
    return true;
}

void RollbackOnline::startLink() {
    RollbackLinkConfig c = m_config.link;
    if (c.seed == 0 && playingTape()) { // the recording's pick
        if (const std::string* line = tapeLine("seed ")) {
            c.seed = std::strtoull(line->c_str() + 5, nullptr, 10);
            m_config.tape.take();
        }
    } else if (c.seed == 0) {
        seal::randomBytes(reinterpret_cast<uint8_t*>(&c.seed), sizeof c.seed); // the host's pick, shared with Start
        note("seed " + std::to_string(c.seed));
    }
    m_link = std::make_unique<RollbackLink>(*m_tape, m_game, c);
    m_link->closesTransport = false; // ours: a match that falls apart searches again on the same socket
}

void RollbackOnline::startRelayHost() {
    if (m_config.relay.empty() || !m_enet) return;
    m_relayHost = std::make_unique<RelayHost>(*m_enet);
    std::string error;
    if (!m_relayHost->start({ m_config.relay }, m_config.link.game, m_secure->identity().publicKey, nullptr, &error)) {
        m_status = "no join code: " + error;
        m_relayHost.reset();
    }
}

bool RollbackOnline::host(const std::string& name, std::string* error) {
    leave();
    m_name = name;
    std::string err;
    bool open = false;
    for (uint32_t p = m_config.firstPort; p < uint32_t(m_config.firstPort) + std::max<uint16_t>(m_config.portRange, 1) && p <= 65535 && !open; ++p)
        open = openTransport(true, static_cast<uint16_t>(p), &err);
    if (!open) {
        if (error) *error = err;
        m_status = "can't host: " + err;
        return false;
    }
    startLink();
    if (!m_link->listen(name)) {
        m_status = "can't host: the link is busy";
        return false;
    }
    m_status = "hosting on port " + std::to_string(port());
    startRelayHost();
    return true;
}

bool RollbackOnline::join(const std::string& typed, const std::string& name, bool spectate, std::string* error) {
    leave();
    m_name = name;
    m_spectate = spectate;
    std::string err;
    auto failed = [&](const std::string& why) {
        if (error) *error = why;
        m_status = "can't join: " + why;
        leave();
        m_status = "can't join: " + why;
        return false;
    };
    if (looksLikeJoinCode(typed) && playingTape()) {
        if (!openTransport(false, 0, &err)) return failed(err);
        m_tapeJoin = true; // the relay was asked live; connect where and when the recording did
        m_status = "asking the relay";
        return true;
    }
    if (looksLikeJoinCode(typed)) {
        const auto target = parseJoinTarget(typed, m_config.relay, &err);
        if (!target || !openTransport(false, 0, &err)) return failed(err);
        m_join = std::make_unique<RelayJoin>(*m_enet);
        if (!m_join->start(*target, m_config.link.game, m_now, &err)) return failed(err);
        m_status = m_join->status();
        return true;
    }
    std::string address = typed;
    uint16_t port = m_config.firstPort;
    const size_t colon = typed.rfind(':');
    if (colon != std::string::npos && typed.find(':') == colon) { // host:port (a bare IPv6 address has several colons)
        const std::string digits = typed.substr(colon + 1);
        if (digits.empty() || digits.size() > 5 || digits.find_first_not_of("0123456789") != std::string::npos || std::stoul(digits) == 0 ||
            std::stoul(digits) > 65535)
            return failed("'" + typed + "' isn't an address, address:port or join code");
        address = typed.substr(0, colon);
        port = static_cast<uint16_t>(std::stoul(digits));
    }
    if (address.empty()) return failed("type an address or a join code first");
    if (!openTransport(false, 0, &err)) return failed(err);
    startLink();
    if (!m_link->join(address, port, name, spectate, &err)) return failed(err);
    m_status = "joining " + address + ":" + std::to_string(port);
    return true;
}

bool RollbackOnline::findMatch(const std::string& name, int rating, std::string* error) {
    leave();
    m_name = name;
    std::string err;
    // one socket for everything: the relay sees it, seat 0 hosts on it, the others join from it
    if (!openTransport(true, 0, &err)) {
        if (error) *error = err;
        m_status = "can't search: " + err;
        return false;
    }
    if (playingTape()) {
        m_tapeMatch = true;
        m_status = "looking for a match";
        return true;
    }
    m_search = std::make_unique<MatchSearch>(*m_enet);
    MatchRequest r;
    r.relay = m_config.relay;
    r.game = m_config.link.game;
    r.mode = m_config.mode;
    r.players = m_config.link.rollback.players;
    r.rating = rating;
    r.name = name;
    if (!m_search->start(r, m_now, &err)) {
        if (error) *error = err;
        leave();
        m_status = "can't search: " + err;
        return false;
    }
    m_status = m_search->status();
    return true;
}

void RollbackOnline::connectJoined() {
    if (m_join->state() == RelayJoin::State::Failed) {
        const std::string why = m_join->error();
        note("relayfail " + why);
        leave();
        m_status = "can't join: " + why;
        return;
    }
    const bool direct = m_join->state() == RelayJoin::State::Direct;
    m_secure->expectServerKey(m_join->serverKey()); // the key the relay vouched for, or no connection
    startLink();
    std::string err;
    if (!m_link->join(m_join->connectHost(), m_join->connectPort(), m_name, m_spectate, &err)) {
        leave();
        m_status = "can't join: " + err;
        return;
    }
    m_status = direct ? "connecting directly" : "connecting through the relay";
    m_join.reset();
}

// Playing a replay: the relay and the matchmaker's answers, as recorded.
void RollbackOnline::updateFromTape() {
    if (m_tapeMatch) {
        if (tapeLine("mm host")) { // seat 0: we host
            m_config.tape.take();
            startLink();
            if (m_link->listen(m_name)) m_matchHosting = true;
            else m_status = "can't host: the link is busy";
        } else if (tapeLine("mm search")) { // the match fell apart: back to searching
            m_config.tape.take();
            m_link.reset();
            m_matchHosting = false;
        } else if (tapeLine("mm join")) {
            m_config.tape.take();
            m_tapeMatch = false;
            m_tapeJoin = true;
        } else if (tapeLine("mm stop")) {
            m_config.tape.take();
            m_tapeMatch = false;
            m_status = "can't join the match";
        } else if (const std::string* fail = tapeLine("mm fail ")) {
            const std::string why = fail->substr(8);
            m_config.tape.take();
            leave();
            m_status = why;
            return;
        }
    }
    if (m_tapeJoin) {
        if (const std::string* fail = tapeLine("relayfail ")) {
            const std::string why = fail->substr(10);
            m_config.tape.take();
            leave();
            m_status = "can't join: " + why;
            return;
        }
        if (tapeLine("c ")) {
            m_tapeJoin = false;
            startLink();
            std::string err;
            if (!m_link->join("", 0, m_name, m_spectate, &err)) {
                leave();
                m_status = "can't join: " + err;
                return;
            }
            m_status = "connecting";
        }
    }
    if (m_tapeMatch && m_link && m_link->phase() == RollbackLink::Phase::Playing) m_tapeMatch = false; // everyone is in
}

void RollbackOnline::update(double now) {
    m_now = now;
    if (!m_tape) return;
    if (playingTape()) updateFromTape();
    if (!m_tape) return; // it left
    if (!m_link && m_transport) {
        // nothing connected yet: service the socket so the relay's answers come in
        std::vector<NetEvent> ignored;
        m_transport->poll(ignored);
    }
    if (m_relayHost) m_relayHost->update(now);
    if (m_join) {
        m_join->update(now);
        if (m_join->done()) connectJoined();
        else m_status = m_join->status();
    }
    if (m_search) {
        m_search->update(now);
        switch (m_search->state()) {
        case MatchSearch::State::Matched:
            if (m_search->seat() == 0 && !m_link) { // we host this one
                note("mm host");
                startLink();
                if (m_link->listen(m_name)) {
                    startRelayHost();
                    m_matchHosting = true;
                } else {
                    m_status = "can't host: the link is busy";
                }
            }
            if (m_matchHosting && m_relayHost && m_relayHost->registered()) m_search->setHostCode(m_relayHost->code());
            m_status = m_search->status();
            break;
        case MatchSearch::State::Searching:
            if (m_matchHosting) { // the match fell apart before it started: back to searching
                note("mm search");
                m_relayHost.reset();
                m_link.reset();
                m_matchHosting = false;
            }
            m_status = m_search->status();
            break;
        case MatchSearch::State::Ready: {
            const auto target = parseJoinTarget(m_search->joinText(), m_config.relay);
            m_search->finish();
            m_search.reset();
            std::string err;
            if (!target) {
                note("mm stop");
                m_status = "can't join the match";
                break;
            }
            m_join = std::make_unique<RelayJoin>(*m_enet);
            if (!m_join->start(*target, m_config.link.game, now, &err)) {
                note("mm stop");
                m_join.reset();
                m_status = "can't join the match: " + err;
                break;
            }
            note("mm join");
            break;
        }
        case MatchSearch::State::Failed: {
            const std::string why = m_search->status();
            note("mm fail " + why);
            leave();
            m_status = why;
            return;
        }
        case MatchSearch::State::Idle: break;
        }
        if (m_search && m_link && m_link->phase() == RollbackLink::Phase::Playing) {
            m_search->finish(); // everyone is in: the matchmaker can forget us
            m_search.reset();
        }
    }
    if (m_link) {
        m_link->update();
        if (m_link->phase() == RollbackLink::Phase::Playing || m_link->phase() == RollbackLink::Phase::Spectating) {
            if (!m_relayHost || !m_relayHost->registered()) m_status = m_link->isHost() ? "playing (host)" : "playing";
            else m_status = "playing, join code " + m_relayHost->joinText();
        } else if (m_link->phase() == RollbackLink::Phase::Lobby && m_link->isHost()) {
            m_status = m_relayHost && m_relayHost->registered() ? "waiting for players, join code " + m_relayHost->joinText()
                                                                : "waiting for players on port " + std::to_string(port());
        }
    }
}

void RollbackOnline::leave() {
    if (m_search) m_search->cancel();
    m_search.reset();
    if (m_relayHost) m_relayHost->stop();
    m_relayHost.reset();
    m_join.reset();
    if (m_link) m_link->leave(); // closes the transport after its goodbyes
    m_link.reset();
    m_tape.reset();
    m_tapeJoin = m_tapeMatch = false;
    if (m_enet) {
        m_enet->onRaw = nullptr;
        m_enet->realAddress = nullptr;
    }
    if (m_transport) {
        std::vector<NetEvent> ignored;
        m_transport->poll(ignored);
        m_transport->close();
    }
    m_secure.reset();
    m_transport.reset();
    m_enet = nullptr;
    m_matchHosting = false;
    m_status = "offline";
}

std::string RollbackOnline::joinCode() const { return m_relayHost && m_relayHost->registered() ? m_relayHost->joinText() : std::string(); }

uint16_t RollbackOnline::port() const { return m_tape ? m_tape->port() : 0; }

} // namespace kke::net
