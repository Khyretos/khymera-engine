// WebSocketTransport: plain sockets on the desktop (hosts and connects),
// the browser's WebSocket in a web build (connects only).

#include "khy/net/WebSocketTransport.h"
#include "khy/Parse.h"

#include "khy/Platform.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <random>

#if defined(__EMSCRIPTEN__)
#include <emscripten/em_js.h>
#include <emscripten/websocket.h>
#else
#include "khy/net/EnetTransport.h" // bindHost(): the tests keep every socket on 127.0.0.1
#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#endif

#if defined(__EMSCRIPTEN__)
// A page served over https may only open wss://.
EM_JS(int, khy_page_is_https, (), { return (typeof location !== 'undefined' && location.protocol === 'https:') ? 1 : 0; });
#endif

namespace khy::net {

namespace {

#if !defined(__EMSCRIPTEN__)
double steadySeconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
#endif

// One wire message: the channel, then the game's bytes.
std::vector<uint8_t> wrap(Channel channel, const uint8_t* data, size_t size) {
    std::vector<uint8_t> m(size + 1);
    m[0] = static_cast<uint8_t>(channel);
    if (size) std::memcpy(m.data() + 1, data, size);
    return m;
}

bool unwrap(const std::vector<uint8_t>& payload, NetEvent& e) {
    if (payload.empty() || payload[0] > static_cast<uint8_t>(Channel::Unreliable)) return false;
    e.channel = static_cast<Channel>(payload[0]);
    e.data.assign(payload.begin() + 1, payload.end());
    return true;
}

} // namespace

#if defined(__EMSCRIPTEN__)

// ------------------------------------------------------------------ browser

struct WebSocketTransport::Impl {
    EMSCRIPTEN_WEBSOCKET_T socket = 0;
    bool open = false;
    std::string url;
    std::mutex mutex;              // callbacks may come from the browser thread
    std::vector<NetEvent> events;
    PeerStats stats;

    static EM_BOOL onOpen(int, const EmscriptenWebSocketOpenEvent*, void* user) {
        auto* self = static_cast<Impl*>(user);
        std::lock_guard<std::mutex> lock(self->mutex);
        self->open = true;
        NetEvent e;
        e.type = NetEvent::Type::Connected;
        e.peer = 1;
        self->events.push_back(std::move(e));
        return EM_TRUE;
    }
    static EM_BOOL onMessage(int, const EmscriptenWebSocketMessageEvent* m, void* user) {
        auto* self = static_cast<Impl*>(user);
        if (m->isText) return EM_TRUE; // the protocol is binary only
        std::vector<uint8_t> payload(m->data, m->data + m->numBytes);
        NetEvent e;
        e.type = NetEvent::Type::Received;
        e.peer = 1;
        if (!unwrap(payload, e)) return EM_TRUE;
        std::lock_guard<std::mutex> lock(self->mutex);
        self->stats.bytesReceived += m->numBytes;
        self->events.push_back(std::move(e));
        return EM_TRUE;
    }
    static EM_BOOL onClose(int, const EmscriptenWebSocketCloseEvent*, void* user) {
        auto* self = static_cast<Impl*>(user);
        std::lock_guard<std::mutex> lock(self->mutex);
        if (!self->socket) return EM_TRUE;
        self->open = false;
        NetEvent e;
        e.type = NetEvent::Type::Disconnected;
        e.peer = 1;
        self->events.push_back(std::move(e));
        return EM_TRUE;
    }
    static EM_BOOL onError(int, const EmscriptenWebSocketErrorEvent*, void*) { return EM_TRUE; } // a close follows

    void shut() {
        if (!socket) return;
        const EMSCRIPTEN_WEBSOCKET_T s = socket;
        {
            std::lock_guard<std::mutex> lock(mutex);
            socket = 0;
            open = false;
        }
        emscripten_websocket_close(s, 1000, "bye");
        emscripten_websocket_delete(s);
    }
};

WebSocketTransport::WebSocketTransport() : m_impl(std::make_unique<Impl>()) {}
WebSocketTransport::~WebSocketTransport() { close(); }

bool WebSocketTransport::canHost() { return false; }

bool WebSocketTransport::host(uint16_t, size_t, std::string* error) {
    if (error) *error = "a game in a browser can't host: join a host on a PC, or a server";
    return false;
}

PeerId WebSocketTransport::connect(const std::string& address, uint16_t port, std::string* error) {
    close();
    if (!emscripten_websocket_is_supported()) {
        if (error) *error = "this browser has no WebSocket";
        return kNoPeer;
    }
    m_impl->url = ws::urlFor(address, port, khy_page_is_https() != 0);
    EmscriptenWebSocketCreateAttributes attr;
    emscripten_websocket_init_create_attributes(&attr);
    attr.url = m_impl->url.c_str();
    attr.protocols = kProtocol;
    attr.createOnMainThread = EM_TRUE;
    const EMSCRIPTEN_WEBSOCKET_T s = emscripten_websocket_new(&attr);
    if (s <= 0) {
        if (error) *error = "can't open " + m_impl->url;
        return kNoPeer;
    }
    m_impl->socket = s;
    emscripten_websocket_set_onopen_callback(s, m_impl.get(), &Impl::onOpen);
    emscripten_websocket_set_onmessage_callback(s, m_impl.get(), &Impl::onMessage);
    emscripten_websocket_set_onclose_callback(s, m_impl.get(), &Impl::onClose);
    emscripten_websocket_set_onerror_callback(s, m_impl.get(), &Impl::onError);
    return 1;
}

void WebSocketTransport::send(PeerId peer, Channel channel, const uint8_t* data, size_t size) {
    if (peer != 1 || !m_impl->socket || !m_impl->open) return;
    if (channel == Channel::Unreliable) {
        size_t queued = 0;
        if (emscripten_websocket_get_buffered_amount(m_impl->socket, &queued) == EMSCRIPTEN_RESULT_SUCCESS && queued > kMaxBacklog) return;
    }
    std::vector<uint8_t> m = wrap(channel, data, size);
    if (emscripten_websocket_send_binary(m_impl->socket, m.data(), static_cast<uint32_t>(m.size())) == EMSCRIPTEN_RESULT_SUCCESS)
        m_impl->stats.bytesSent += m.size();
}

void WebSocketTransport::disconnect(PeerId peer) {
    if (peer == 1) m_impl->shut();
}

void WebSocketTransport::poll(std::vector<NetEvent>& out) {
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    for (NetEvent& e : m_impl->events) out.push_back(std::move(e));
    m_impl->events.clear();
}

PeerStats WebSocketTransport::stats(PeerId peer) const { return peer == 1 ? m_impl->stats : PeerStats{}; }

std::string WebSocketTransport::address(PeerId peer) const { return peer == 1 ? m_impl->url : std::string(); }
std::string WebSocketTransport::requestPath(PeerId) const { return {}; }
bool WebSocketTransport::pageIsSecure() { return khy_page_is_https() != 0; }

void WebSocketTransport::close() {
    m_impl->shut();
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    m_impl->events.clear();
    m_impl->stats = {};
}

#else

// ------------------------------------------------------------------ desktop sockets

namespace {

#if defined(_WIN32)
using Socket = SOCKET;
const Socket kBadSocket = INVALID_SOCKET;
void closeSocket(Socket s) { closesocket(s); }
bool wouldBlock() {
    const int e = WSAGetLastError();
    return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS;
}
bool setNonBlocking(Socket s) {
    u_long on = 1;
    return ioctlsocket(s, FIONBIO, &on) == 0;
}
constexpr int kSendFlags = 0;
using PollFd = WSAPOLLFD;
int pollSockets(PollFd* fds, size_t n) { return WSAPoll(fds, static_cast<ULONG>(n), 0); }
bool startSockets() {
    WSADATA data;
    return WSAStartup(MAKEWORD(2, 2), &data) == 0;
}
void stopSockets() { WSACleanup(); }
#else
using Socket = int;
const Socket kBadSocket = -1;
void closeSocket(Socket s) { ::close(s); }
bool wouldBlock() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS; }
bool setNonBlocking(Socket s) {
    const int flags = fcntl(s, F_GETFL, 0);
    return flags >= 0 && fcntl(s, F_SETFL, flags | O_NONBLOCK) == 0;
}
#if defined(MSG_NOSIGNAL)
constexpr int kSendFlags = MSG_NOSIGNAL;
#else
constexpr int kSendFlags = 0; // macOS: SO_NOSIGPIPE per socket instead
#endif
using PollFd = pollfd;
int pollSockets(PollFd* fds, size_t n) { return ::poll(fds, static_cast<nfds_t>(n), 0); }
bool startSockets() { return true; }
void stopSockets() {}
#endif

void tuneSocket(Socket s) {
    int one = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one), sizeof one); // game messages go out now
#if defined(SO_NOSIGPIPE)
    setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
}

std::string peerAddress(const sockaddr_storage& a) {
    char text[INET6_ADDRSTRLEN] = {};
    if (a.ss_family == AF_INET) inet_ntop(AF_INET, &reinterpret_cast<const sockaddr_in&>(a).sin_addr, text, sizeof text);
    else if (a.ss_family == AF_INET6) inet_ntop(AF_INET6, &reinterpret_cast<const sockaddr_in6&>(a).sin6_addr, text, sizeof text);
    return text;
}

constexpr size_t kMaxHandshake = 8192;

} // namespace

struct WebSocketTransport::Impl {
    enum class State : uint8_t { Connecting, Handshake, Open, Closing };
    struct Conn {
        Socket socket = kBadSocket;
        bool serverSide = true;
        State state = State::Handshake;
        std::vector<uint8_t> in;     // handshake bytes so far
        std::vector<uint8_t> out;    // bytes not yet taken by the socket
        ws::FrameReader reader{ true, kMaxMessage };
        std::string address;
        std::string path = "/";      // what the client asked for (server side)
        std::string clientKey;       // our Sec-WebSocket-Key (client side)
        std::string request;         // our HTTP request (client side)
        double started = 0.0, lastHeard = 0.0, nextPing = 0.0, closeBy = 0.0;
        PeerStats stats;
        bool announced = false;      // Connected was reported
    };

    bool sockets = false;
    Socket listener = kBadSocket;
    size_t maxPeers = 0;
    std::map<PeerId, Conn> conns;
    std::vector<Conn> closing;       // disconnected by us: flushing the close frame
    PeerId nextPeer = 1;
    std::mt19937 maskRandom;

    Impl() {
        sockets = startSockets();
        uint32_t seed = 0;
        platform::secureRandom(reinterpret_cast<uint8_t*>(&seed), sizeof seed);
        maskRandom.seed(seed);
    }
    ~Impl() {
        closeAll();
        if (sockets) stopSockets();
    }

    void closeAll() {
        for (auto& [id, c] : conns) closeSocket(c.socket);
        for (Conn& c : closing) closeSocket(c.socket);
        conns.clear();
        closing.clear();
        if (listener != kBadSocket) closeSocket(listener);
        listener = kBadSocket;
    }

    void queueFrame(Conn& c, ws::Opcode op, const uint8_t* data, size_t size) {
        ws::encodeFrame(c.out, op, data, size, !c.serverSide, c.serverSide ? 0u : static_cast<uint32_t>(maskRandom()));
    }

    // Sends what the socket takes now. False when the connection broke.
    bool flush(Conn& c) {
        size_t sent = 0;
        while (sent < c.out.size()) {
            const auto n = ::send(c.socket, reinterpret_cast<const char*>(c.out.data() + sent), static_cast<size_t>(static_cast<int>(c.out.size() - sent)), kSendFlags);
            if (n > 0) {
                sent += static_cast<size_t>(n);
                continue;
            }
            if (n < 0 && wouldBlock()) break;
            return false;
        }
        c.stats.bytesSent += sent;
        c.out.erase(c.out.begin(), c.out.begin() + static_cast<std::ptrdiff_t>(sent));
        return true;
    }

    // Reads what arrived, at most kMaxReadPerPoll (a peer that never stops sending would hold the program here). False when the peer closed or the socket broke.
    bool receive(Conn& c, std::vector<uint8_t>& got) {
        uint8_t buf[16384];
        const size_t before = got.size();
        while (got.size() - before < kMaxReadPerPoll) {
            const auto n = ::recv(c.socket, reinterpret_cast<char*>(buf), sizeof buf, 0);
            if (n > 0) {
                got.insert(got.end(), buf, buf + n);
                c.stats.bytesReceived += static_cast<uint64_t>(n);
                continue;
            }
            if (n < 0 && wouldBlock()) return true;
            return false;
        }
        return true; // the rest at the next poll()
    }

    void reject(Socket s, const char* status) {
        const std::string r = std::string("HTTP/1.1 ") + status + "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        ::send(s, r.data(), static_cast<size_t>(static_cast<int>(r.size())), kSendFlags);
        closeSocket(s);
    }

    // Server side: the client's HTTP upgrade. 1 = done, 0 = need more, -1 = refused.
    int serverHandshake(Conn& c, std::vector<uint8_t>& rest) {
        const std::string text(c.in.begin(), c.in.end());
        const size_t end = text.find("\r\n\r\n");
        if (end == std::string::npos) return c.in.size() > kMaxHandshake ? -1 : 0;
        const std::string head = text.substr(0, end + 2);
        rest.assign(c.in.begin() + static_cast<std::ptrdiff_t>(end + 4), c.in.end());
        c.in.clear();
        const std::string key = ws::headerValue(head, "Sec-WebSocket-Key");
        if (head.rfind("GET ", 0) != 0 || !ws::headerHasToken(ws::headerValue(head, "Upgrade"), "websocket") ||
            !ws::headerHasToken(ws::headerValue(head, "Connection"), "upgrade") || ws::headerValue(head, "Sec-WebSocket-Version") != "13" ||
            key.empty()) {
            const std::string r = "HTTP/1.1 426 Upgrade Required\r\nSec-WebSocket-Version: 13\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            c.out.insert(c.out.end(), r.begin(), r.end());
            return -1;
        }
        {
            const size_t sp = head.find(' ', 4);
            if (sp != std::string::npos && sp > 4 && sp - 4 <= 256) c.path = head.substr(4, sp - 4);
        }
        // Behind a web proxy on this machine (SERVER_HOSTING.md "Browser
        // players"), the player is whoever the proxy says: bans and logs
        // need their address, not the proxy's.
        if (c.address == "127.0.0.1" || c.address == "::1") {
            // The last entry: a proxy that adds to the list (nginx) writes the address it saw at the end, and what
            // stands before it is the player's own text (a banned player could give any address there, G1043).
            const std::string forwarded = ws::headerValue(head, "X-Forwarded-For");
            std::string last = forwarded.substr(forwarded.find_last_of(',') + 1); // (no comma: npos + 1 = 0, all of it)
            last.erase(0, last.find_first_not_of(" \t"));
            last.erase(last.find_last_not_of(" \t") + 1);
            in6_addr address{}; // room for either kind
            if (::inet_pton(AF_INET, last.c_str(), &address) == 1 || ::inet_pton(AF_INET6, last.c_str(), &address) == 1) c.address = last;
        }
        std::string reply = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " +
                            ws::acceptKey(key) + "\r\n";
        if (ws::headerHasToken(ws::headerValue(head, "Sec-WebSocket-Protocol"), kProtocol)) reply += std::string("Sec-WebSocket-Protocol: ") + kProtocol + "\r\n";
        reply += "\r\n";
        c.out.insert(c.out.end(), reply.begin(), reply.end());
        return 1;
    }

    // Client side: the server's answer to our upgrade.
    int clientHandshake(Conn& c, std::vector<uint8_t>& rest) {
        const std::string text(c.in.begin(), c.in.end());
        const size_t end = text.find("\r\n\r\n");
        if (end == std::string::npos) return c.in.size() > kMaxHandshake ? -1 : 0;
        const std::string head = text.substr(0, end + 2);
        rest.assign(c.in.begin() + static_cast<std::ptrdiff_t>(end + 4), c.in.end());
        c.in.clear();
        const bool ok = head.rfind("HTTP/1.1 101", 0) == 0 && ws::headerHasToken(ws::headerValue(head, "Upgrade"), "websocket") &&
                        ws::headerValue(head, "Sec-WebSocket-Accept") == ws::acceptKey(c.clientKey);
        return ok ? 1 : -1;
    }

    void handleMessages(PeerId id, Conn& c, const std::vector<ws::Message>& messages, std::vector<NetEvent>& out, double now) {
        const ws::Message* ping = nullptr;
        for (const ws::Message& m : messages) {
            switch (m.op) {
            case ws::Opcode::Binary: {
                NetEvent e;
                e.type = NetEvent::Type::Received;
                e.peer = id;
                if (unwrap(m.payload, e)) out.push_back(std::move(e));
                break;
            }
            case ws::Opcode::Ping:
                ping = &m; // only the newest is answered (RFC 6455 5.5.3)
                break;
            case ws::Opcode::Pong:
                if (m.payload.size() == sizeof(double)) {
                    double sentAt = 0.0;
                    std::memcpy(&sentAt, m.payload.data(), sizeof sentAt);
                    const float rtt = static_cast<float>((now - sentAt) * 1000.0);
                    if (rtt >= 0.0f && rtt < 60000.0f) c.stats.rttMs = c.stats.rttMs == 0.0f ? rtt : c.stats.rttMs * 0.875f + rtt * 0.125f;
                }
                break;
            case ws::Opcode::Close:
                if (c.state != State::Closing) queueFrame(c, ws::Opcode::Close, m.payload.data(), std::min<size_t>(m.payload.size(), 2));
                c.state = State::Closing;
                c.closeBy = now; // flush the answer, then go
                break;
            default: // text: not ours
                break;
            }
        }
        // A peer that pings without reading gets no pile of answers: none while its queue is backed up.
        if (ping && c.state == State::Open && c.out.size() <= kMaxBacklog) queueFrame(c, ws::Opcode::Pong, ping->payload.data(), ping->payload.size());
    }
};

WebSocketTransport::WebSocketTransport() : m_impl(std::make_unique<Impl>()) {}
WebSocketTransport::~WebSocketTransport() { close(); }

bool WebSocketTransport::canHost() { return true; }

bool WebSocketTransport::host(uint16_t port, size_t maxPeers, std::string* error) {
    close();
    if (!m_impl->sockets) {
        if (error) *error = "sockets didn't start";
        return false;
    }
    const Socket s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == kBadSocket) {
        if (error) *error = "can't make a TCP socket";
        return false;
    }
#if !defined(_WIN32)
    int one = 1; // a restarted host gets its port back at once (Windows' SO_REUSEADDR would share it)
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
#endif
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = bindHost(); // ENet's host field is in network order already
    a.sin_port = htons(port);
    if (::bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || ::listen(s, 16) != 0 || !setNonBlocking(s)) {
        closeSocket(s);
        if (error) *error = "TCP port " + std::to_string(port) + " is taken";
        return false;
    }
    socklen_t len = sizeof a;
    getsockname(s, reinterpret_cast<sockaddr*>(&a), &len);
    m_impl->listener = s;
    m_impl->maxPeers = maxPeers;
    m_port = ntohs(a.sin_port);
    return true;
}

PeerId WebSocketTransport::connect(const std::string& address, uint16_t port, std::string* error) {
    if (!m_impl->sockets) {
        if (error) *error = "sockets didn't start";
        return kNoPeer;
    }
    // ws://host[:port][/path], or a bare host. wss:// needs TLS, which only
    // the browser build has.
    std::string host = address, path = "/";
    if (ws::isUrl(address)) {
        if (address[2] == 's' || address[2] == 'S') {
            if (error) *error = "wss:// (TLS) works in a browser build only; use ws:// or the server's game port";
            return kNoPeer;
        }
        std::string rest = address.substr(5);
        const size_t slash = rest.find('/');
        if (slash != std::string::npos) {
            path = rest.substr(slash);
            rest = rest.substr(0, slash);
        }
        host = rest;
        if (!host.empty() && host.front() == '[') { // [IPv6]:port
            const size_t close = host.find(']');
            if (close != std::string::npos && close + 1 < host.size() && host[close + 1] == ':')
                port = static_cast<uint16_t>(khy::toInt(host.c_str() + close + 2));
            host = host.substr(1, close == std::string::npos ? std::string::npos : close - 1);
        } else if (const size_t colon = host.rfind(':'); colon != std::string::npos) {
            port = static_cast<uint16_t>(khy::toInt(host.c_str() + colon + 1));
            host = host.substr(0, colon);
        } else {
            port = 80;
        }
    }
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* found = nullptr;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &found) != 0 || !found) {
        if (error) *error = "can't find '" + host + "'";
        return kNoPeer;
    }
    const Socket s = ::socket(found->ai_family, SOCK_STREAM, IPPROTO_TCP);
    if (s == kBadSocket || !setNonBlocking(s)) {
        if (s != kBadSocket) closeSocket(s);
        freeaddrinfo(found);
        if (error) *error = "can't make a TCP socket";
        return kNoPeer;
    }
    tuneSocket(s);
    const int rc = ::connect(s, found->ai_addr, static_cast<socklen_t>(found->ai_addrlen));
    sockaddr_storage remote{};
    std::memcpy(&remote, found->ai_addr, std::min<size_t>(found->ai_addrlen, sizeof remote));
    freeaddrinfo(found);
    if (rc != 0 && !wouldBlock()) {
        closeSocket(s);
        if (error) *error = "can't reach " + host + ":" + std::to_string(port);
        return kNoPeer;
    }
    Impl::Conn c;
    c.socket = s;
    c.serverSide = false;
    c.state = Impl::State::Connecting;
    c.reader = ws::FrameReader(false, kMaxMessage);
    c.address = peerAddress(remote);
    c.started = c.lastHeard = steadySeconds();
    uint8_t nonce[16] = {};
    platform::secureRandom(nonce, sizeof nonce);
    c.clientKey = ws::base64(nonce, sizeof nonce);
    const bool ipv6 = host.find(':') != std::string::npos;
    c.request = "GET " + path + " HTTP/1.1\r\nHost: " + (ipv6 ? "[" + host + "]" : host) + ":" + std::to_string(port) +
                "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + c.clientKey +
                "\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Protocol: " + kProtocol + "\r\n\r\n";
    const PeerId id = m_impl->nextPeer++;
    m_impl->conns.emplace(id, std::move(c));
    return id;
}

void WebSocketTransport::send(PeerId peer, Channel channel, const uint8_t* data, size_t size) {
    auto it = m_impl->conns.find(peer);
    if (it == m_impl->conns.end() || it->second.state != Impl::State::Open) return;
    Impl::Conn& c = it->second;
    if (channel == Channel::Unreliable && c.out.size() > kMaxBacklog) return; // lost, like a UDP packet on a full link
    const std::vector<uint8_t> m = wrap(channel, data, size);
    m_impl->queueFrame(c, ws::Opcode::Binary, m.data(), m.size());
    if (!m_impl->flush(c)) { /* poll() notices and reports the disconnect */ }
    if (c.out.size() > kMaxWaiting) { // it stopped reading: hung up on, not kept waiting in this program's memory
        std::vector<uint8_t>().swap(c.out);
        c.state = Impl::State::Closing; // takes nothing more
        c.closeBy = -1.0;               // poll() closes it and reports the disconnect
    }
}

void WebSocketTransport::disconnect(PeerId peer) {
    auto it = m_impl->conns.find(peer);
    if (it == m_impl->conns.end()) return;
    Impl::Conn c = std::move(it->second);
    m_impl->conns.erase(it);
    if (c.state == Impl::State::Open) {
        const uint8_t normal[2] = { 0x03, 0xE8 }; // 1000: normal closure
        m_impl->queueFrame(c, ws::Opcode::Close, normal, 2);
        c.state = Impl::State::Closing;
        c.closeBy = steadySeconds() + 1.0;
        m_impl->closing.push_back(std::move(c));
    } else {
        closeSocket(c.socket);
    }
}

void WebSocketTransport::poll(std::vector<NetEvent>& out) {
    Impl& im = *m_impl;
    const double now = steadySeconds();
    // New players.
    while (im.listener != kBadSocket) {
        sockaddr_storage from{};
        socklen_t len = sizeof from;
        const Socket s = ::accept(im.listener, reinterpret_cast<sockaddr*>(&from), &len);
        if (s == kBadSocket) break;
        if (!setNonBlocking(s)) {
            closeSocket(s);
            continue;
        }
        tuneSocket(s);
        // Full: a connection that hasn't finished its handshake makes place, the one that has waited longest (G1009;
        // ids go up, so it is the first one).
        if (im.conns.size() >= im.maxPeers) {
            const auto waiting = std::find_if(im.conns.begin(), im.conns.end(),
                                              [](const auto& kv) { return kv.second.serverSide && kv.second.state == Impl::State::Handshake; });
            if (waiting != im.conns.end()) {
                closeSocket(waiting->second.socket);
                im.conns.erase(waiting);
            }
        }
        if (im.conns.size() >= im.maxPeers) {
            im.reject(s, "503 Service Unavailable");
            continue;
        }
        Impl::Conn c;
        c.socket = s;
        c.address = peerAddress(from);
        c.started = c.lastHeard = now;
        im.conns.emplace(im.nextPeer++, std::move(c));
    }
    // Connections still finding out whether TCP connected.
    for (auto& [id, c] : im.conns) {
        if (c.state != Impl::State::Connecting) continue;
        PollFd fd{};
        fd.fd = c.socket;
        fd.events = POLLOUT;
        if (pollSockets(&fd, 1) > 0) {
            int err = 0;
            socklen_t len = sizeof err;
            getsockopt(c.socket, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&err), &len);
            if (err == 0 && !(fd.revents & (POLLERR | POLLHUP))) {
                c.state = Impl::State::Handshake;
                c.out.insert(c.out.end(), c.request.begin(), c.request.end());
            } else {
                c.closeBy = -1.0; // refused
            }
        }
    }
    std::vector<PeerId> gone;
    for (auto& [id, c] : im.conns) {
        if (c.closeBy < 0.0 || (c.state != Impl::State::Open && now - c.started > kTimeout)) {
            gone.push_back(id);
            continue;
        }
        if (c.state == Impl::State::Connecting) continue;
        std::vector<uint8_t> got;
        bool alive = im.receive(c, got);
        if (!got.empty()) c.lastHeard = now;
        if (c.state == Impl::State::Handshake && !got.empty()) {
            c.in.insert(c.in.end(), got.begin(), got.end());
            std::vector<uint8_t> rest;
            const int r = c.serverSide ? im.serverHandshake(c, rest) : im.clientHandshake(c, rest);
            got.clear();
            if (r < 0) {
                im.flush(c); // the server's 426 goes out
                alive = false;
            } else if (r > 0) {
                c.state = Impl::State::Open;
                c.announced = true;
                c.nextPing = now + kPingEvery;
                NetEvent e;
                e.type = NetEvent::Type::Connected;
                e.peer = id;
                out.push_back(std::move(e));
                got = std::move(rest);
            }
        }
        if (alive && (c.state == Impl::State::Open || c.state == Impl::State::Closing) && !got.empty()) {
            std::vector<ws::Message> messages;
            if (!c.reader.feed(got.data(), got.size(), messages)) {
                const uint8_t protocolError[2] = { 0x03, 0xEA }; // 1002
                im.queueFrame(c, ws::Opcode::Close, protocolError, 2);
                im.flush(c);
                alive = false;
            } else {
                im.handleMessages(id, c, messages, out, now);
            }
        }
        if (alive && c.state == Impl::State::Open && now >= c.nextPing) {
            im.queueFrame(c, ws::Opcode::Ping, reinterpret_cast<const uint8_t*>(&now), sizeof now);
            c.nextPing = now + kPingEvery;
        }
        if (alive && !im.flush(c)) alive = false;
        if (c.state == Impl::State::Open && now - c.lastHeard > kTimeout) alive = false;
        if (c.state == Impl::State::Closing && (c.out.empty() || now > c.closeBy + 1.0)) alive = false;
        if (!alive) gone.push_back(id);
    }
    for (PeerId id : gone) {
        auto it = im.conns.find(id);
        const bool tell = it->second.announced || !it->second.serverSide; // a client always hears how its connect ended
        closeSocket(it->second.socket);
        im.conns.erase(it);
        if (tell) {
            NetEvent e;
            e.type = NetEvent::Type::Disconnected;
            e.peer = id;
            out.push_back(std::move(e));
        }
    }
    // Ones we hung up on: the close frame goes out, then the socket closes.
    for (size_t i = 0; i < im.closing.size();) {
        Impl::Conn& c = im.closing[i];
        std::vector<uint8_t> ignored;
        const bool alive = im.flush(c) && im.receive(c, ignored);
        if (!alive || c.out.empty() || now > c.closeBy) {
            closeSocket(c.socket);
            im.closing.erase(im.closing.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
}

PeerStats WebSocketTransport::stats(PeerId peer) const {
    auto it = m_impl->conns.find(peer);
    return it == m_impl->conns.end() ? PeerStats{} : it->second.stats;
}

std::string WebSocketTransport::address(PeerId peer) const {
    auto it = m_impl->conns.find(peer);
    return it == m_impl->conns.end() ? std::string() : it->second.address;
}

std::string WebSocketTransport::requestPath(PeerId peer) const {
    auto it = m_impl->conns.find(peer);
    return it == m_impl->conns.end() ? std::string() : it->second.path;
}

bool WebSocketTransport::pageIsSecure() { return false; }

void WebSocketTransport::close() {
    m_impl->closeAll();
    m_port = 0;
}

#endif

} // namespace khy::net
