// The live link's socket (LiveServer.h).
#include "LiveServer.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstring>
#include <mutex>
#include <system_error>
#include <thread>
#include <utility>

namespace khy::live {
bool mayWrite(const std::filesystem::path& path, std::string_view ending, std::string* why) {
    std::string has = path.extension().string();
    std::transform(has.begin(), has.end(), has.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::error_code ec;
    const std::filesystem::file_status there = std::filesystem::status(path, ec);
    if (has == ending && (!std::filesystem::exists(there) || std::filesystem::is_regular_file(there))) return true;
    if (why) *why = "give the name of a " + std::string(ending) + " file";
    return false;
}
} // namespace khy::live

#if defined(__EMSCRIPTEN__)
// A browser can't listen: the live link is a desktop developer tool.
namespace khy::live {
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
void LiveServer::setEarlyPing(std::function<std::string(double)>, double) {}
void setStage(const char*) {}
const char* stage() { return ""; }
void noteFrame(uint64_t) {}
uint64_t frameNow() { return 0; }
} // namespace khy::live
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

namespace khy::live {

namespace {

#if defined(_WIN32)
using Socket = SOCKET;
using SendSize = int; // what ::send takes as a length here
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
using SendSize = size_t;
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
    bool speaksJson = false; // its first line starts with '{' (pump())
};

} // namespace

namespace {
std::atomic<const char*> g_stage{ "starting" };
std::atomic<uint64_t> g_frame{ 0 };
int64_t nowNs() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
} // namespace

void setStage(const char* literal) { g_stage.store(literal ? literal : ""); }
const char* stage() { return g_stage.load(); }
void noteFrame(uint64_t frame) { g_frame.store(frame); }
uint64_t frameNow() { return g_frame.load(); }

struct LiveServer::Impl {
    std::mutex mu;                       // the clients, the queue and the early ping
    std::thread thread;
    std::atomic<bool> stop{ false };
    std::vector<Request> queue;          // read by the thread, taken by poll()
    std::atomic<int64_t> lastPollNs{ 0 }; // when the main thread last called poll(); 0: never
    std::function<std::string(double)> earlyPing;
    double stalledAfter = 0.5;
    int64_t startNs = nowNs();

    void pump(); // accept and read; needs mu
    Socket listener = kBad;
    uint16_t port = 0;
    uint64_t nextId = 1;
    std::vector<Client> clients;
    bool started = false;

    ~Impl() {
        stop = true;
        if (thread.joinable()) thread.join();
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
            m->thread = std::thread([impl = m.get()] {
                while (!impl->stop.load()) {
                    {
                        std::lock_guard<std::mutex> lock(impl->mu);
                        impl->pump();
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(20));
                }
            });
            return true;
        }
        closeSocket(s);
    }
    if (error) *error = "ports " + std::to_string(first) + ".." + std::to_string(first + tries - 1) + " are all taken";
    return false;
}

uint16_t LiveServer::port() const { return m->port; }
size_t LiveServer::clients() const {
    std::lock_guard<std::mutex> lock(m->mu);
    return m->clients.size();
}

void LiveServer::setEarlyPing(std::function<std::string(double)> make, double stalledAfter) {
    std::lock_guard<std::mutex> lock(m->mu);
    m->earlyPing = std::move(make);
    m->stalledAfter = stalledAfter;
}

std::vector<Request> LiveServer::poll() {
    std::vector<Request> out;
    if (m->listener == kBad) return out;
    std::lock_guard<std::mutex> lock(m->mu);
    m->lastPollNs.store(nowNs());
    m->pump(); // what arrived since the thread last looked
    out.swap(m->queue);
    return out;
}

void LiveServer::Impl::pump() {
    auto* mHere = this;
    for (;;) {
        const Socket c = ::accept(mHere->listener, nullptr, nullptr);
        if (c == kBad) break;
        if (!nonBlocking(c)) {
            closeSocket(c);
            continue;
        }
        mHere->clients.push_back({ mHere->nextId++, c, {}, false });
    }
    for (Client& c : mHere->clients) {
        char buf[4096];
        while (c.in.size() <= kMaxLine) { // the rest next time: one that never stops sending can't fill the memory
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
        // A web page can make the browser send any text to a port on this computer, but always with an HTTP line first ("POST /
        // HTTP/1.1"). Refusing only that line would still run the JSON lines in the page's body, so the client is dropped at its
        // first character and nothing it sent is read. The tools here all start with '{'.
        if (!c.speaksJson && !c.in.empty()) {
            c.speaksJson = c.in.front() == '{';
            if (!c.speaksJson && c.socket != kBad) {
                closeSocket(c.socket);
                c.socket = kBad;
            }
        }
        for (size_t nl; c.socket != kBad && (nl = c.in.find('\n')) != std::string::npos;) {
            std::string line = c.in.substr(0, nl);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            c.in.erase(0, nl + 1);
            if (line.empty()) continue;
            // `ping` while the main thread is not polling: answered here, with where the program is.
            const int64_t last = mHere->lastPollNs.load();
            const double stalled = double((last ? nowNs() - last : nowNs() - mHere->startNs)) * 1e-9;
            if (mHere->earlyPing && line.size() < 96 && line.find("\"ping\"") != std::string::npos && (last == 0 || stalled > mHere->stalledAfter)) {
                const std::string answer = mHere->earlyPing(stalled) + "\n";
                (void)::send(c.socket, answer.data(), static_cast<SendSize>(answer.size()), kSendFlags);
                continue;
            }
            mHere->queue.push_back({ c.id, std::move(line) });
        }
        if (c.in.size() > kMaxLine) {
            closeSocket(c.socket);
            c.socket = kBad;
        }
    }
    // Clients that left: their requests read above still get handled (their replies go nowhere).
    mHere->clients.erase(std::remove_if(mHere->clients.begin(), mHere->clients.end(), [](const Client& c) { return c.socket == kBad; }), mHere->clients.end());
}

bool LiveServer::reply(uint64_t client, const std::string& line) {
    std::lock_guard<std::mutex> lock(m->mu);
    for (Client& c : m->clients) {
        if (c.id != client) continue;
        std::string data = line + "\n";
        size_t sent = 0;
        // Replies are small (a picture is saved to a file, not sent): a short wait for a full buffer is fine.
        for (int spins = 0; sent < data.size() && spins < 1000; ++spins) {
            const auto n = ::send(c.socket, data.data() + sent, static_cast<SendSize>(data.size() - sent), kSendFlags);
            if (n > 0) sent += static_cast<size_t>(n);
            else if (!(n < 0 && wouldBlock())) break;
        }
        return sent == data.size();
    }
    return false;
}

} // namespace khy::live
#endif
