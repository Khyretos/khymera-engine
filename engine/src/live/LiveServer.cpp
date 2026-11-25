// The live link's socket (LiveServer.h).
#include "LiveServer.h"

#include <algorithm>
#include <cstring>
#include <utility>

#if defined(__EMSCRIPTEN__)
// A browser can't listen: the live link is a desktop developer tool.
namespace kke::live {
struct LiveServer::Impl {};
LiveServer::LiveServer() : m(std::make_unique<Impl>()) {}
LiveServer::~LiveServer() = default;
bool LiveServer::listen(uint16_t, int, std::string* error) {
    if (error) *error = "the live link is not there in web builds";
    return false;
}
uint16_t LiveServer::port() const { return 0; }
std::vector<Request> LiveServer::poll() { return {}; }
bool LiveServer::reply(uint64_t, const std::string&) { return false; }
size_t LiveServer::clients() const { return 0; }
} // namespace kke::live
#else

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace kke::live {

namespace {

#if defined(_WIN32)
using Socket = SOCKET;
const Socket kBad = INVALID_SOCKET;
void closeSocket(Socket s) { closesocket(s); }
bool wouldBlock() { return WSAGetLastError() == WSAEWOULDBLOCK; }
bool nonBlocking(Socket s) {
    u_long on = 1;
    return ioctlsocket(s, FIONBIO, &on) == 0;
}
constexpr int kSendFlags = 0;
#else
using Socket = int;
const Socket kBad = -1;
void closeSocket(Socket s) { ::close(s); }
bool wouldBlock() { return errno == EAGAIN || errno == EWOULDBLOCK; }
bool nonBlocking(Socket s) {
    const int flags = fcntl(s, F_GETFL, 0);
    return flags >= 0 && fcntl(s, F_SETFL, flags | O_NONBLOCK) == 0;
}
#if defined(MSG_NOSIGNAL)
constexpr int kSendFlags = MSG_NOSIGNAL;
#else
constexpr int kSendFlags = 0;
#endif
#endif

// A request longer than this is not a request: the client is dropped.
constexpr size_t kMaxLine = 1u << 20;

struct Client {
    uint64_t id = 0;
    Socket socket = kBad;
    std::string in;
};

} // namespace

struct LiveServer::Impl {
    Socket listener = kBad;
    uint16_t port = 0;
    uint64_t nextId = 1;
    std::vector<Client> clients;
    bool started = false;

    ~Impl() {
        for (Client& c : clients) closeSocket(c.socket);
        if (listener != kBad) closeSocket(listener);
#if defined(_WIN32)
        if (started) WSACleanup();
#endif
    }
};

LiveServer::LiveServer() : m(std::make_unique<Impl>()) {}
LiveServer::~LiveServer() = default;

bool LiveServer::listen(uint16_t first, int tries, std::string* error) {
#if defined(_WIN32)
    if (!m->started) {
        WSADATA data;
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
            if (error) *error = "WSAStartup failed";
            return false;
        }
        m->started = true;
    }
#endif
    for (int i = 0; i < tries; ++i) {
        const uint16_t port = static_cast<uint16_t>(first + i);
        Socket s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == kBad) break;
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(port);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // this computer only
#if !defined(_WIN32)
        // A port a closing program just let go of stays in TIME_WAIT for about a minute when a client was talking to it
        // (the launcher handing its port to the project it opens, while a test pings it). SO_REUSEADDR lets this program
        // listen on it at once; on Linux it never lets two programs listen on the same port. Windows does not hold a
        // listening port in TIME_WAIT, and its SO_REUSEADDR would let another program take a port in use, so not there.
        const int yes = 1;
        ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
#endif
        if (::bind(s, reinterpret_cast<const sockaddr*>(&a), sizeof a) == 0 && ::listen(s, 4) == 0 && nonBlocking(s)) {
            m->listener = s;
            m->port = port;
            return true;
        }
        closeSocket(s);
    }
    if (error) *error = "ports " + std::to_string(first) + ".." + std::to_string(first + tries - 1) + " are all taken";
    return false;
}

uint16_t LiveServer::port() const { return m->port; }
size_t LiveServer::clients() const { return m->clients.size(); }

std::vector<Request> LiveServer::poll() {
    std::vector<Request> out;
    if (m->listener == kBad) return out;
    for (;;) {
        const Socket c = ::accept(m->listener, nullptr, nullptr);
        if (c == kBad) break;
        if (!nonBlocking(c)) {
            closeSocket(c);
            continue;
        }
        m->clients.push_back({ m->nextId++, c, {} });
    }
    for (Client& c : m->clients) {
        char buf[4096];
        for (;;) {
            const auto n = ::recv(c.socket, buf, sizeof buf, 0);
            if (n > 0) {
                c.in.append(buf, static_cast<size_t>(n));
                continue;
            }
            if (n < 0 && wouldBlock()) break;
            closeSocket(c.socket); // 0: it closed; <0: an error
            c.socket = kBad;
            break;
        }
        for (size_t nl; c.socket != kBad && (nl = c.in.find('\n')) != std::string::npos;) {
            std::string line = c.in.substr(0, nl);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            c.in.erase(0, nl + 1);
            if (!line.empty()) out.push_back({ c.id, std::move(line) });
        }
        if (c.in.size() > kMaxLine) {
            closeSocket(c.socket);
            c.socket = kBad;
        }
    }
    // Clients that left: their requests read above still get handled (their replies go nowhere).
    m->clients.erase(std::remove_if(m->clients.begin(), m->clients.end(), [](const Client& c) { return c.socket == kBad; }), m->clients.end());
    return out;
}

bool LiveServer::reply(uint64_t client, const std::string& line) {
    for (Client& c : m->clients) {
        if (c.id != client) continue;
        std::string data = line + "\n";
        size_t sent = 0;
        // Replies are small (a picture is saved to a file, not sent): a short wait for a full buffer is fine.
        for (int spins = 0; sent < data.size() && spins < 1000; ++spins) {
            const auto n = ::send(c.socket, data.data() + sent, static_cast<int>(data.size() - sent), kSendFlags);
            if (n > 0) sent += static_cast<size_t>(n);
            else if (!(n < 0 && wouldBlock())) break;
        }
        return sent == data.size();
    }
    return false;
}

} // namespace kke::live
#endif
