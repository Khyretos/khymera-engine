#include "khy/AssetWarnings.h"

#include "khy/Log.h"

#include <algorithm>
#include <mutex>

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
} // namespace

void report(const std::string& id, const std::string& message) {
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
