#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace khy::server {

// Crash reports sent to a khy_server with the "crashes" role (docs/CRASH_REPORTS.md
// "A server for them"). A game sends each report file (crash-<time>-<pid>.txt,
// and on Windows its .dmp) in parts, as a verified run is sent; the server
// keeps it in <saveDir>/crashes and answers once with CrashResult. Nothing is
// sent unless the player turned "send crash reports" on (khy::crash::setOptIn).
constexpr uint16_t kEventCrashUpload = 0xFE15; // client -> server: one part of a report file
constexpr uint16_t kEventCrashResult = 0xFE16; // server -> that client: stored or refused
constexpr size_t kCrashPartBytes = 400;        // with its header it fits in one event
constexpr size_t kMaxCrashParts = 0xFFFF;
constexpr size_t kMaxCrashFileName = 64;
constexpr size_t kMaxCrashReason = 120;

// A crash report sent to the server: its file name and bytes.
struct CrashUpload {
    std::string file;    // the file's own name, "crash-1793498810-328.txt" (no folders)
    uint32_t upload = 0; // the client's number for this file; parts of another one start over
    uint16_t part = 0, parts = 1;
    std::vector<uint8_t> bytes;
};
// The answer to an upload.
struct CrashResult {
    // Stored or refused.
    enum class Status : uint8_t { Stored, Refused };
    uint32_t upload = 0;
    Status status = Status::Refused;
    std::string reason; // Refused: why
};

// A report file, cut into the parts to send (empty when it is too big to send at all).
std::vector<CrashUpload> splitCrash(const std::string& file, uint32_t upload, const std::string& contents);
std::vector<uint8_t> encode(const CrashUpload& m); // one part as an event payload
std::vector<uint8_t> encode(const CrashResult& m); // an answer as an event payload
// Reads a part; nullopt when the payload is malformed (it comes off the network).
[[nodiscard]] std::optional<CrashUpload> decodeCrashUpload(const std::vector<uint8_t>& payload);
// Reads an answer; nullopt when the payload is malformed.
[[nodiscard]] std::optional<CrashResult> decodeCrashResult(const std::vector<uint8_t>& payload);

// Where the server keeps what it was sent, and how much it takes. Plain file
// work, no networking: DedicatedServer feeds it, tests call it directly.
class CrashInbox {
public:
    // How big one file and the whole folder may get.
    struct Limits {
        size_t maxFileKB = 4096;   // one file (a Windows minidump is usually 100-500 KB)
        size_t maxTotalMB = 1024;  // the whole folder: past it, new reports are refused until someone clears it
    };
    CrashInbox(std::string folder, Limits limits); // keeps reports under `folder`

    // Only what a game's reporter writes: crash-<digits>-<digits>.txt or .dmp.
    static bool validFileName(const std::string& file);
    // Refuses (and says why) a name that isn't a report's or a size past the limits, before the parts come.
    [[nodiscard]] std::optional<std::string> refuse(const std::string& file, size_t bytes) const;
    // Writes it as <folder>/<YYYY-MM-DD>/<player>/<file>; returns that path, or "" and `why` when it couldn't.
    std::string store(const std::string& player, const std::string& file, const std::string& contents, uint64_t unixTime, std::string* why = nullptr);
    // Bytes in the folder now (counted once, then kept up to date by store()).
    size_t bytesStored() const;
    const std::string& folder() const { return m_folder; } // where the reports go

private:
    std::string m_folder;
    Limits m_limits;
    mutable bool m_counted = false;
    mutable size_t m_bytes = 0;
};

} // namespace khy::server
