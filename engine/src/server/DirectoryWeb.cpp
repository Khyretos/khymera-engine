#include "kke/server/DirectoryWeb.h"

#include "kke/net/WebSocketTransport.h"

#include <utility>

namespace kke::server {

namespace {
std::unique_ptr<net::ITransport> orWebSocket(std::unique_ptr<net::ITransport> t) {
    if (!t) t = std::make_unique<net::WebSocketTransport>();
    return t;
}
} // namespace

// ---- browser

DirectoryWebBrowser::DirectoryWebBrowser(std::unique_ptr<net::ITransport> transport) : m_transport(orWebSocket(std::move(transport))) {}

DirectoryWebBrowser::~DirectoryWebBrowser() { m_transport->close(); }

bool DirectoryWebBrowser::query(const std::string& host, uint16_t port, const std::string& game, std::string* error) {
    if (m_peer != net::kNoPeer) m_transport->disconnect(m_peer);
    m_peer = net::kNoPeer;
    m_servers.clear();
    m_error.clear();
    m_game = game;
    std::string e;
    m_peer = m_transport->connect(host, port, &e);
    if (m_peer == net::kNoPeer) {
        m_error = e.empty() ? "couldn't reach " + host : e;
        m_done = true;
        if (error) *error = m_error;
        return false;
    }
    m_done = false;
    return true;
}

void DirectoryWebBrowser::finish(const std::string& error) {
    if (m_done) return;
    m_done = true;
    m_error = error;
    if (m_peer != net::kNoPeer) m_transport->disconnect(m_peer);
    m_peer = net::kNoPeer;
}

void DirectoryWebBrowser::update() {
    std::vector<net::NetEvent> events;
    m_transport->poll(events);
    for (const net::NetEvent& ev : events) {
        if (ev.peer != m_peer || m_done) continue;
        if (ev.type == net::NetEvent::Type::Connected) {
            m_transport->send(m_peer, net::Channel::Reliable, encode(DirectoryQuery{ m_game, 0 }));
        } else if (ev.type == net::NetEvent::Type::Disconnected) {
            m_peer = net::kNoPeer;
            finish(m_servers.empty() ? "the directory hung up (does it take browsers? it needs its TCP port open)" : "");
        } else {
            if (ev.data.size() > kMaxReply) {
                finish("the directory's answer is too big");
                continue;
            }
            const DirectoryDecoded d = decodeDirectory(ev.data.data(), ev.data.size());
            if (d.type != DirectoryMessage::List) {
                finish("that isn't a directory");
                continue;
            }
            for (const DirectoryEntry& e : d.list.servers)
                if (m_game.empty() || e.game == m_game) m_servers.push_back(e);
            if (d.list.next && d.list.next < d.list.total && m_servers.size() < DirectoryRegistry::kMaxEntries)
                m_transport->send(m_peer, net::Channel::Reliable, encode(DirectoryQuery{ m_game, d.list.next }));
            else
                finish("");
        }
    }
}

// ---- listener (the directory's side)

#if KKE_NET_UDP
DirectoryWebListener::DirectoryWebListener(std::unique_ptr<net::ITransport> transport) : m_transport(orWebSocket(std::move(transport))) {}

DirectoryWebListener::~DirectoryWebListener() { stop(); }

bool DirectoryWebListener::start(uint16_t port, std::string* error) {
    m_running = m_transport->host(port, kMaxPeers, error);
    return m_running;
}

void DirectoryWebListener::stop() {
    if (m_running) m_transport->close();
    m_running = false;
}

void DirectoryWebListener::update(double now, const DirectoryRegistry& registry, RateLimiter& queries, size_t& refused) {
    if (!m_running) return;
    std::vector<net::NetEvent> events;
    m_transport->poll(events);
    for (const net::NetEvent& ev : events) {
        if (ev.type != net::NetEvent::Type::Received) continue;
        const DirectoryDecoded d = decodeDirectory(ev.data.data(), ev.data.size());
        // Heartbeats come over UDP only: an entry's address is where its heartbeats come from.
        if (d.type != DirectoryMessage::Query) {
            ++refused;
            m_transport->disconnect(ev.peer);
            continue;
        }
        if (!queries.allow(m_transport->address(ev.peer), now)) {
            ++refused;
            m_transport->disconnect(ev.peer);
            continue;
        }
        m_transport->send(ev.peer, net::Channel::Reliable, encodeList(registry.list(d.query.game), d.query.from));
    }
}
#endif

} // namespace kke::server
