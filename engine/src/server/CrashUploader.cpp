#include "khy/server/CrashUploader.h"

#include "khy/Log.h"
#if KHY_NET_UDP
#include "khy/net/EnetTransport.h"
#endif
#include "khy/net/NetSession.h"
#include "khy/net/SecureTransport.h"
#include "khy/server/Leaderboard.h"
#include "khy/server/ServerConfig.h"

#include <atomic>
#include <chrono>
#include <thread>

namespace khy::server {

void CrashSender::hook() {
    m_client.onEvent = [this](const net::GameEventMsg& e) {
        if (e.kind != kEventCrashResult) return;
        if (auto r = decodeCrashResult(e.payload)) m_results.push_back(*r);
    };
}

namespace {
// Upload numbers unique across senders in a process and across runs: a server drops the rest of a refused
// upload by its number, and a player who reconnects may get the same player id.
std::atomic<uint32_t> g_nextUpload{ static_cast<uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count()) | 1u };
} // namespace

CrashSender::CrashSender(net::NetClient& client) : m_client(client) {}

void CrashSender::queue(const std::string& fileName, const std::string& contents) { m_files.push_back({ fileName, contents }); }

bool CrashSender::update(double now) {
    if (!m_current) {
        if (m_files.empty()) return true;
        File f = std::move(m_files.front());
        m_files.pop_front();
        m_upload = g_nextUpload.fetch_add(1);
        if (m_upload == 0) m_upload = g_nextUpload.fetch_add(1);
        m_parts = splitCrash(f.name, m_upload, f.contents);
        if (m_parts.empty()) {
            ++m_refused;
            m_lastError = f.name + " is too big to send";
            return idle();
        }
        m_current = true;
        m_sent = 0;
        m_sendStart = now;
        m_lastProgress = now;
    }
    if (m_client.status() != net::NetClient::Status::Connected) return false;
    // kRunPartsPerSecond: the pace a server takes a player's events at (60 a second at most).
    const size_t due = static_cast<size_t>((now - m_sendStart) * kRunPartsPerSecond) + 1;
    while (m_sent < m_parts.size() && m_sent < due) {
        m_client.sendEvent(kEventCrashUpload, encode(m_parts[m_sent++]));
        m_lastProgress = now;
    }
    while (!m_results.empty()) {
        const CrashResult r = m_results.front();
        m_results.pop_front();
        if (r.upload != m_upload) continue; // an answer to an earlier file
        m_current = false;
        if (r.status == CrashResult::Status::Stored) ++m_stored;
        else {
            ++m_refused;
            m_lastError = r.reason;
        }
        return idle();
    }
    return false;
}

crash::Uploader crashServerUploader(const std::string& address, const std::string& gameId, const std::string& password, double timeoutSeconds) {
#if !KHY_NET_UDP
    (void)gameId, (void)password, (void)timeoutSeconds; // only a networked build sends
    return [address](const std::string&, const std::string&) {
        log::get("Crash")->warn("crash server {}: this build has no UDP networking (KHY_ENABLE_NET off, or a browser)", address);
        return false;
    };
#else
    return [address, gameId, password, timeoutSeconds](const std::string& path, const std::string& contents) {
        std::string host;
        uint16_t port = 0;
        if (!splitHostPort(address, host, port)) {
            log::get("Crash")->warn("crash server '{}' isn't host:port", address);
            return false;
        }
        net::EnetTransport udp;
        net::SecureTransport secure(udp);
        net::NetConfig nc;
        nc.gameId = gameId;
        nc.password = password;
        net::NetClient client(secure, nc);
        CrashSender sender(client);
        sender.hook();
        // The file's own name: either kind of slash, so a Windows path reads the same everywhere.
        const size_t slash = path.find_last_of("/\\");
        sender.queue(slash == std::string::npos ? path : path.substr(slash + 1), contents);
        std::string error;
        if (!client.connect(host, port, "crash-report", "", &error)) {
            log::get("Crash")->info("crash server {}: {}", address, error);
            return false;
        }
        using clock = std::chrono::steady_clock;
        const auto start = clock::now();
        bool done = false;
        while (!done) {
            const double now = std::chrono::duration<double>(clock::now() - start).count();
            if (now > timeoutSeconds) break;
            client.update(now);
            if (client.status() == net::NetClient::Status::Rejected || client.status() == net::NetClient::Status::Disconnected) {
                log::get("Crash")->info("crash server {}: {}", address, client.statusText());
                break;
            }
            done = sender.update(now);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        client.disconnect();
        if (sender.stored() == 1) return true;
        if (!sender.lastError().empty()) log::get("Crash")->info("crash server {} refused {}: {}", address, path, sender.lastError());
        return false;
    };
#endif
}

} // namespace khy::server
