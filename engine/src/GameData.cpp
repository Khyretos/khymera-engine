// Game data files (khy/GameData.h, docs/api/lua/data.yaml).
#include "khy/GameData.h"

#include "khy/DataFile.h"

#include <algorithm>
#include <cctype>
#include <system_error>

namespace khy {

namespace fs = std::filesystem;

void GameData::setFolder(const fs::path& folder) {
    m_folder = folder;
    m_seen.clear();
}

bool GameData::validName(const std::string& name) {
    if (name.empty() || name.size() > 200) return false;
    size_t partStart = 0;
    for (size_t i = 0; i <= name.size(); ++i) {
        if (i == name.size() || name[i] == '/') {
            if (i == partStart) return false; // an empty part: "a//b", "/a", "a/"
            partStart = i + 1;
            continue;
        }
        const unsigned char c = static_cast<unsigned char>(name[i]);
        if (!std::isalnum(c) && c != '_' && c != '-') return false; // (no '.', so never "..", never an extension)
    }
    return true;
}

fs::path GameData::fileOf(const std::string& name) const {
    if (m_folder.empty() || !validName(name)) return {};
    const fs::path full = dataFolder() / name;
    if (!datafile::exists(full.parent_path(), full.filename().string())) return {};
    return datafile::saveTarget(full.parent_path(), full.filename().string());
}

bool GameData::exists(const std::string& name) const { return !fileOf(name).empty(); }

bool GameData::load(const std::string& name, nlohmann::json& out, std::string* error) {
    if (!validName(name)) {
        if (error) *error = "'" + name + "' is not a data name (letters, digits, _ and -, parts split by /)";
        return false;
    }
    if (m_folder.empty()) {
        if (error) *error = "no game folder";
        return false;
    }
    const fs::path full = dataFolder() / name;
    datafile::Loaded loaded;
    if (!datafile::load(full.parent_path(), full.filename().string(), loaded, error)) {
        if (error && !datafile::exists(full.parent_path(), full.filename().string())) *error = "no data/" + name + ".json (or .yml)";
        return false;
    }
    std::error_code ec;
    m_seen[name] = fs::last_write_time(loaded.file, ec);
    out = std::move(loaded.data);
    return true;
}

bool GameData::save(const std::string& name, const nlohmann::json& data, std::string* error) {
    if (!validName(name)) {
        if (error) *error = "'" + name + "' is not a data name";
        return false;
    }
    if (m_folder.empty()) return true; // in memory only
    const fs::path full = dataFolder() / name;
    std::error_code ec;
    fs::create_directories(full.parent_path(), ec);
    const fs::path file = datafile::saveTarget(full.parent_path(), full.filename().string());
    if (!datafile::saveFile(file, data, error)) return false;
    m_seen[name] = fs::last_write_time(file, ec);
    return true;
}

bool GameData::set(const std::string& name, const std::string& pointer, const nlohmann::json& value, std::string* error) {
    nlohmann::json doc;
    const bool had = m_seen.count(name) != 0;
    if (!load(name, doc, error)) return false; // (notes the time before the edit: the write below differs from it)
    try {
        doc[nlohmann::json::json_pointer(pointer)] = value;
    } catch (const std::exception& e) {
        if (error) *error = "data/" + name + ": " + pointer + ": " + e.what();
        return false;
    }
    const fs::path file = fileOf(name);
    if (!datafile::saveFile(file, doc, error)) return false;
    if (!had) m_seen.erase(name); // never loaded by the game: nothing to tell it
    return true;
}

std::vector<std::string> GameData::list() const {
    std::vector<std::string> out;
    const fs::path root = dataFolder();
    std::error_code ec;
    if (root.empty() || !fs::is_directory(root, ec)) return out;
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string leaf = it->path().filename().string();
        if (!leaf.empty() && leaf[0] == '.') {
            if (it->is_directory(ec)) it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(ec) || !datafile::formatOf(it->path())) continue;
        std::string name = fs::relative(it->path(), root, ec).replace_extension().generic_string();
        if (name.size() > 7 && name.compare(name.size() - 7, 7, ".schema") == 0) continue;
        if (validName(name)) out.push_back(std::move(name));
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end()); // balance.json and balance.yml are one name
    return out;
}

std::vector<std::string> GameData::changed() {
    std::vector<std::string> out;
    for (auto& [name, when] : m_seen) {
        const fs::path file = fileOf(name);
        if (file.empty()) continue; // deleted: the game keeps what it has
        std::error_code ec;
        const auto now = fs::last_write_time(file, ec);
        if (ec || now == when) continue;
        when = now;
        out.push_back(name);
    }
    return out;
}

std::vector<std::string> GameData::loaded() const {
    std::vector<std::string> out;
    for (const auto& [name, when] : m_seen) out.push_back(name);
    return out;
}

} // namespace khy
