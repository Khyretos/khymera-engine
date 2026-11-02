#pragma once

#include "kke/CrashReporter.h"
#include "kke/server/CrashInbox.h"

#include <deque>
#include <string>

namespace kke::net {
class NetClient;
}

namespace kke::server {

// Sends crash report files to a kke_server with the "crashes" role over a
// connected NetClient, a few parts a frame (docs/CRASH_REPORTS.md). One file at
// a time; update() moves it along and says when everything queued is done.
class CrashSender {
public:
    explicit CrashSender(net::NetClient& client);
    // Takes the client's onEvent: the server's answers come through it.
    void hook();
    void queue(const std::string& fileName, const std::string& contents);
    // False while files are being sent or waited on.
    bool update(double now);
    bool idle() const { return m_files.empty() && !m_current; }
    int stored() const { return m_stored; }
    int refused() const { return m_refused; }
    const std::string& lastError() const { return m_lastError; }

private:
    struct File {
        std::string name, contents;
    };
    net::NetClient& m_client;
    std::deque<File> m_files;
    bool m_current = false;
    std::vector<CrashUpload> m_parts;
    size_t m_sent = 0;
    double m_sendStart = -1, m_lastProgress = 0;
    uint32_t m_upload = 0;
    int m_stored = 0, m_refused = 0;
    std::string m_lastError;
    std::deque<CrashResult> m_results;
};

// For kke::crash::setUploader: each call connects to `address` ("host:port")
// as a player of `gameId`, sends the one file and waits for the server's word
// (`timeoutSeconds` at most). True when the server stored it. Only built with
// KKE_ENABLE_NET (not in a browser); without it the uploader always says no.
crash::Uploader crashServerUploader(const std::string& address, const std::string& gameId, const std::string& password = {},
                                    double timeoutSeconds = 120.0);

} // namespace kke::server
