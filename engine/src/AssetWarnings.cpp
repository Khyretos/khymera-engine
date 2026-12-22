#include "khy/AssetWarnings.h"

#include "khy/Log.h"
#include "khy/RuntimeFolder.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <utility>

namespace khy::assetwarn {

namespace {
std::mutex& lock() {
    static std::mutex m;
    return m;
}
struct Entry {
    std::string id, message;
};
std::vector<Entry>& entries() {
    static std::vector<Entry> list;
    return list;
}

std::vector<std::string> readLeftOut() {
    std::vector<std::string> ids;
    const char* base = runtimeBasePath();
    if (!base) return ids;
    std::ifstream in(std::filesystem::path(base) / "assets" / "animations" / "LEFT_OUT.txt");
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty() && line.front() != '#') ids.push_back(std::move(line));
    }
    return ids;
}

std::optional<std::vector<std::string>>& leftOutIds() { // under lock()
    static std::optional<std::vector<std::string>> ids;
    return ids;
}
} // namespace

std::vector<std::string> leftOut() {
    std::lock_guard<std::mutex> guard(lock());
    std::optional<std::vector<std::string>>& ids = leftOutIds();
    if (!ids) ids = readLeftOut();
    return *ids;
}

void setLeftOut(std::vector<std::string> ids) {
    std::lock_guard<std::mutex> guard(lock());
    leftOutIds() = std::move(ids);
}

void report(const std::string& id, const std::string& message) {
    const std::vector<std::string> without = leftOut();
    if (std::find(without.begin(), without.end(), id) != without.end()) {
        log::get("Assets")->info("this download comes without it: {}", message);
        return;
    }
    {
        std::lock_guard<std::mutex> guard(lock());
        for (const Entry& e : entries())
            if (e.id == id) return;
        entries().push_back({ id, message });
    }
    log::get("Assets")->warn("ASSET WARNING: {}", message);
}

std::vector<std::string> messages() {
    std::lock_guard<std::mutex> guard(lock());
    std::vector<std::string> out;
    for (const Entry& e : entries()) out.push_back(e.message);
    return out;
}

void clear() {
    std::lock_guard<std::mutex> guard(lock());
    entries().clear();
}

std::string bannerText() {
    const std::vector<std::string> list = messages();
    if (list.empty()) return {};
    std::string out = "MISSING ASSETS: this is not how it should look";
    for (const std::string& m : list) out += "\n" + m;
    return out;
}

} // namespace khy::assetwarn
