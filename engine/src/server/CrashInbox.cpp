#include "khy/server/CrashInbox.h"

#include "khy/net/BitStream.h"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace khy::server {

namespace {

template <typename Stream> void serialize(Stream& s, CrashUpload& m) {
    s.string(m.file, kMaxCrashFileName);
    s.bits(m.upload, 32);
    s.integer(m.parts, 1, kMaxCrashParts);
    s.integer(m.part, 0, kMaxCrashParts - 1);
    s.bytes(m.bytes, kCrashPartBytes);
}
template <typename Stream> void serialize(Stream& s, CrashResult& m) {
    s.bits(m.upload, 32);
    uint8_t status = static_cast<uint8_t>(m.status);
    s.integer(status, 0, 1);
    m.status = static_cast<CrashResult::Status>(status);
    s.string(m.reason, kMaxCrashReason);
}

template <typename T> std::vector<uint8_t> write(T m) {
    std::vector<uint8_t> out;
    {
        net::WriteStream s(out);
        serialize(s, m);
    }
    return out;
}
template <typename T> std::optional<T> read(const std::vector<uint8_t>& payload) {
    T m;
    net::ReadStream s(payload.data(), payload.size());
    serialize(s, m);
    if (!s.ok()) return std::nullopt;
    return m;
}

bool digits(const std::string& s, size_t from, size_t to) {
    if (from >= to) return false;
    for (size_t i = from; i < to; ++i)
        if (s[i] < '0' || s[i] > '9') return false;
    return true;
}

// A player's name as a folder: letters, digits, - and _ only, so no name can climb out of the inbox.
std::string folderName(const std::string& player) {
    std::string out;
    for (char c : player) {
        if (out.size() >= 32) break;
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_') out += c;
        else if (c >= 'A' && c <= 'Z') out += static_cast<char>(c - 'A' + 'a');
        else if (c == ' ') out += '_';
    }
    return out.empty() ? std::string("player") : out;
}

std::string day(uint64_t unixTime) {
    const std::time_t t = static_cast<std::time_t>(unixTime);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
    return buf;
}

} // namespace

std::vector<CrashUpload> splitCrash(const std::string& file, uint32_t upload, const std::string& contents) {
    std::vector<CrashUpload> out;
    const size_t parts = std::max<size_t>(1, (contents.size() + kCrashPartBytes - 1) / kCrashPartBytes);
    if (parts > kMaxCrashParts || file.size() > kMaxCrashFileName) return out;
    for (size_t i = 0; i < parts; ++i) {
        CrashUpload u;
        u.file = file;
        u.upload = upload;
        u.part = static_cast<uint16_t>(i);
        u.parts = static_cast<uint16_t>(parts);
        const size_t from = std::min(i * kCrashPartBytes, contents.size()), n = std::min(kCrashPartBytes, contents.size() - from);
        u.bytes.assign(contents.begin() + static_cast<std::ptrdiff_t>(from), contents.begin() + static_cast<std::ptrdiff_t>(from + n));
        out.push_back(std::move(u));
    }
    return out;
}

std::vector<uint8_t> encode(const CrashUpload& m) { return write(m); }
std::vector<uint8_t> encode(const CrashResult& m) {
    CrashResult capped = m;
    if (capped.reason.size() > kMaxCrashReason) capped.reason.resize(kMaxCrashReason);
    return write(capped);
}
std::optional<CrashUpload> decodeCrashUpload(const std::vector<uint8_t>& payload) {
    std::optional<CrashUpload> m = read<CrashUpload>(payload);
    if (m && m->part >= m->parts) return std::nullopt;
    return m;
}
std::optional<CrashResult> decodeCrashResult(const std::vector<uint8_t>& payload) { return read<CrashResult>(payload); }

CrashInbox::CrashInbox(std::string folder, Limits limits) : m_folder(std::move(folder)), m_limits(limits) {}

bool CrashInbox::validFileName(const std::string& file) {
    // crash-<time>-<pid>.txt | .dmp
    if (file.size() > kMaxCrashFileName || file.rfind("crash-", 0) != 0 || file.size() < 6 + 3 + 4) return false;
    const std::string ext = file.substr(file.size() - 4);
    if (ext != ".txt" && ext != ".dmp") return false;
    const size_t dash = file.find('-', 6);
    if (dash == std::string::npos) return false;
    return digits(file, 6, dash) && digits(file, dash + 1, file.size() - 4);
}

std::optional<std::string> CrashInbox::refuse(const std::string& file, size_t bytes) const {
    if (!validFileName(file)) return std::string("'") + file.substr(0, kMaxCrashFileName) + "' isn't a crash report's name";
    if (bytes > m_limits.maxFileKB * 1024) return "the file is bigger than this server takes (" + std::to_string(m_limits.maxFileKB) + " KB)";
    if (bytesStored() + bytes > m_limits.maxTotalMB * 1024 * 1024) return "this server's crash folder is full";
    return std::nullopt;
}

size_t CrashInbox::bytesStored() const {
    if (!m_counted) {
        m_counted = true;
        m_bytes = 0;
        std::error_code ec;
        for (auto it = std::filesystem::recursive_directory_iterator(m_folder, ec); !ec && it != std::filesystem::recursive_directory_iterator();
             it.increment(ec))
            if (it->is_regular_file(ec)) m_bytes += static_cast<size_t>(it->file_size(ec));
    }
    return m_bytes;
}

std::string CrashInbox::store(const std::string& player, const std::string& file, const std::string& contents, uint64_t unixTime, std::string* why) {
    if (const auto no = refuse(file, contents.size())) {
        if (why) *why = *no;
        return {};
    }
    namespace fs = std::filesystem;
    const fs::path dir = fs::path(m_folder) / day(unixTime) / folderName(player);
    std::error_code ec;
    fs::create_directories(dir, ec);
    const fs::path path = dir / file;
    // Written beside, then renamed: a half-written file is never there under the report's name.
    const fs::path partial = dir / (file + ".part");
    {
        std::ofstream out(partial, std::ios::binary | std::ios::trunc);
        out.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        if (!out) {
            if (why) *why = "the server couldn't write it";
            fs::remove(partial, ec);
            return {};
        }
    }
    const size_t before = fs::is_regular_file(path, ec) ? static_cast<size_t>(fs::file_size(path, ec)) : 0;
    fs::rename(partial, path, ec);
    if (ec) {
        if (why) *why = "the server couldn't write it";
        fs::remove(partial, ec);
        return {};
    }
    bytesStored();
    m_bytes = m_bytes - std::min(m_bytes, before) + contents.size();
    return path.string();
}

} // namespace khy::server
