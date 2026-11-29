#include "khy/server/Matchmaker.h"

#include "khy/PackSeal.h"

#include <algorithm>
#include <cmath>

namespace khy::server {

using namespace net;

size_t Matchmaker::searching() const {
    return static_cast<size_t>(std::count_if(m_tickets.begin(), m_tickets.end(), [](const auto& kv) { return !kv.second.inMatch; }));
}

double Matchmaker::windowOf(const Ticket& t, double now) const {
    return std::min(m_settings.maxWindow, m_settings.window + m_settings.widenPerSecond * std::max(0.0, now - t.queuedAt));
}

void Matchmaker::answer(const Ticket& t) {
    if (!send) return;
    if (t.inMatch) {
        const auto m = m_matches.find(t.match);
        if (m == m_matches.end()) return;
        relay::Matched out;
        out.ticket = t.id;
        out.match = m->second.id;
        out.seat = static_cast<uint8_t>(t.seat);
        for (const Token& id : m->second.tickets) {
            const auto it = m_tickets.find(id);
            out.names.push_back(it != m_tickets.end() ? it->second.name : std::string());
        }
        out.code = m->second.code;
        send(t.host, t.port, relay::encode(out));
        return;
    }
    relay::Queued out;
    out.ticket = t.id;
    out.searching = static_cast<uint16_t>(std::min<size_t>(65535, static_cast<size_t>(std::count_if(m_tickets.begin(), m_tickets.end(), [&](const auto& kv) {
                                                                       const Ticket& o = kv.second;
                                                                       return !o.inMatch && o.game == t.game && o.mode == t.mode && o.players == t.players;
                                                                   }))));
    out.waited = static_cast<uint16_t>(std::clamp(t.lastSeen - t.queuedAt, 0.0, 65535.0));
    send(t.host, t.port, relay::encode(out));
}

void Matchmaker::onQueue(const std::string& host, uint16_t port, const relay::Queue& q, double now) {
    if (!m_queues.allow(host, now)) return;
    auto it = m_tickets.find(q.ticket);
    if (it == m_tickets.end()) {
        const size_t here = static_cast<size_t>(std::count_if(m_tickets.begin(), m_tickets.end(), [&](const auto& kv) { return kv.second.host == host; }));
        if (here >= m_settings.ticketsPerAddress || m_tickets.size() >= m_settings.maxTickets) {
            if (send) send(host, port, relay::encode(relay::Refused{ "the matchmaker is full, try again soon" }));
            return;
        }
        Ticket t;
        t.id = q.ticket;
        t.host = host;
        t.port = port;
        t.game = q.game;
        t.mode = q.mode;
        t.name = q.name;
        t.players = q.players;
        t.rating = q.rating;
        t.queuedAt = now;
        it = m_tickets.emplace(q.ticket, t).first;
        if (log) log("match: " + q.game + "/" + q.mode + " queued '" + q.name + "' (" + std::to_string(q.rating) + ")");
    }
    Ticket& t = it->second;
    if (t.host != host || t.port != port) return; // somebody else's ticket
    t.lastSeen = now;
    if (t.inMatch && t.seat == 0 && !q.hostCode.empty()) {
        auto m = m_matches.find(t.match);
        if (m != m_matches.end() && m->second.code != q.hostCode) {
            m->second.code = q.hostCode;
            m->second.codeAt = now;
            // tell the others now rather than at their next Queue
            for (const Token& id : m->second.tickets) {
                const auto o = m_tickets.find(id);
                if (o != m_tickets.end()) answer(o->second);
            }
            return;
        }
    }
    if (!t.inMatch) tryMatch(now);
    answer(m_tickets.at(q.ticket));
}

void Matchmaker::onLeave(const std::string& host, uint16_t port, const relay::Leave& l, double now) {
    (void)now;
    const auto it = m_tickets.find(l.ticket);
    if (it == m_tickets.end() || it->second.host != host || it->second.port != port) return;
    Ticket t = it->second;
    m_tickets.erase(it);
    if (!t.inMatch) return;
    auto m = m_matches.find(t.match);
    if (m == m_matches.end()) return;
    if (m->second.code.empty()) {
        undo(t.match, &t.id); // the match can't happen without them: the others go back in the queue
        return;
    }
    // A match that has its code: the player got what they needed. Forget the match when the last one has.
    const bool anyLeft = std::any_of(m->second.tickets.begin(), m->second.tickets.end(), [&](const Token& id) { return m_tickets.count(id) > 0; });
    if (!anyLeft) m_matches.erase(m);
}

void Matchmaker::undo(const Token& match, const Token* without) {
    const auto m = m_matches.find(match);
    if (m == m_matches.end()) return;
    for (const Token& id : m->second.tickets) {
        if (without && id == *without) continue;
        const auto it = m_tickets.find(id);
        if (it == m_tickets.end()) continue;
        it->second.inMatch = false; // their waiting time is kept: they are first in line
        it->second.seat = 0;
        answer(it->second);
    }
    m_matches.erase(m);
}

void Matchmaker::tryMatch(double now) {
    // oldest first, by queue
    std::vector<Ticket*> waiting;
    for (auto& [id, t] : m_tickets)
        if (!t.inMatch) waiting.push_back(&t);
    std::stable_sort(waiting.begin(), waiting.end(), [](const Ticket* a, const Ticket* b) { return a->queuedAt < b->queuedAt; });
    for (size_t i = 0; i < waiting.size(); ++i) {
        Ticket* first = waiting[i];
        if (first->inMatch) continue;
        std::vector<Ticket*> group{ first };
        for (size_t j = i + 1; j < waiting.size() && static_cast<int>(group.size()) < first->players; ++j) {
            Ticket* c = waiting[j];
            if (c->inMatch || c->game != first->game || c->mode != first->mode || c->players != first->players) continue;
            const bool fits = std::all_of(group.begin(), group.end(), [&](const Ticket* g) {
                const double d = std::abs(static_cast<double>(g->rating - c->rating));
                return d <= windowOf(*g, now) && d <= windowOf(*c, now);
            });
            if (fits) group.push_back(c);
        }
        if (static_cast<int>(group.size()) < first->players) continue;
        Match m;
        if (!seal::randomBytes(m.id.data(), m.id.size())) return;
        m.madeAt = now;
        for (size_t s = 0; s < group.size(); ++s) {
            group[s]->inMatch = true;
            group[s]->match = m.id;
            group[s]->seat = static_cast<int>(s);
            m.tickets.push_back(group[s]->id);
        }
        m_matches[m.id] = m;
        ++m_made;
        if (log) {
            std::string names;
            for (const Ticket* g : group) names += (names.empty() ? "" : ", ") + g->name;
            log("match: " + first->game + "/" + first->mode + " " + names);
        }
        for (const Ticket* g : group) answer(*g);
    }
}

void Matchmaker::update(double now) {
    // silent tickets go (and a match they were in, if it had no code yet)
    std::vector<Token> gone;
    for (const auto& [id, t] : m_tickets)
        if (now - t.lastSeen > m_settings.ticketTimeout) gone.push_back(id);
    for (const Token& id : gone) {
        const auto it = m_tickets.find(id);
        if (it == m_tickets.end()) continue;
        const std::string host = it->second.host;
        const uint16_t port = it->second.port;
        onLeave(host, port, relay::Leave{ id }, now);
    }
    // a host that never reported its code: undo the match without it
    std::vector<std::pair<Token, Token>> stuck;
    std::vector<Token> done;
    for (const auto& [id, m] : m_matches) {
        if (m.code.empty() && now - m.madeAt > m_settings.hostTimeout) stuck.emplace_back(id, m.tickets.front());
        else if (!m.code.empty() && now - m.codeAt > m_settings.matchLinger) done.push_back(id);
    }
    for (const auto& [match, host] : stuck) {
        if (log) log("match: the host never got a join code; the others are queued again");
        m_tickets.erase(host);
        undo(match, &host);
    }
    for (const Token& id : done) {
        const auto m = m_matches.find(id);
        if (m == m_matches.end()) continue;
        for (const Token& t : m->second.tickets) m_tickets.erase(t);
        m_matches.erase(m);
    }
    if (!m_tickets.empty()) tryMatch(now);
}

} // namespace khy::server
