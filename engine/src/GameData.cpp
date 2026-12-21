// Game data files (khy/GameData.h, docs/api/lua/data.yaml).
#include "khy/GameData.h"

#include "khy/DataFile.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <functional>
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
    // Loaded by the game: changed() must report this write. Its time can equal the one noted before it (a file
    // system's clock ticks every few ms; the test wrote the file and the panel changed it within one tick), so the
    // name is marked rather than trusted to the time.
    if (had) m_seen[name] = fs::file_time_type::min();
    else m_seen.erase(name); // never loaded by the game: nothing to tell it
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

namespace {

constexpr int kLikeDepth = 64;

bool likeNote(const std::string& key) { return key.rfind("//", 0) == 0; }

// {"x","y","z"} numbers only: a Vec, taken whole like a list (ScriptVM::jsonIsVec; no Lua in this file).
bool likeIsVec(const nlohmann::json& j) {
    if (!j.is_object() || j.size() != 3) return false;
    for (const char* k : { "x", "y", "z" })
        if (const auto it = j.find(k); it == j.end() || !it->is_number()) return false;
    return true;
}

bool likeCopies(const std::string& key) { return key != "id" && key != "like" && !likeNote(key); }

// Fields of `from` that `to` lacks go into `to`; tables in both are merged the same way.
void likeMerge(nlohmann::json& to, const nlohmann::json& from, int depth) {
    if (depth > kLikeDepth || !to.is_object() || !from.is_object()) return;
    for (const auto& [k, v] : from.items()) {
        if (depth == 0 && !likeCopies(k)) continue;
        if (likeNote(k)) continue;
        const auto it = to.find(k);
        if (it == to.end()) to[k] = v;
        else if (it->is_object() && !likeIsVec(*it) && v.is_object() && !likeIsVec(v)) likeMerge(*it, v, depth + 1);
    }
}

// `to`'s fields equal to `from`'s go; tables in both lose their equal fields too, and go when that leaves them empty.
void likePrune(nlohmann::json& to, const nlohmann::json& from, int depth) {
    if (depth > kLikeDepth || !to.is_object() || !from.is_object()) return;
    for (auto it = to.begin(); it != to.end();) {
        const std::string k = it.key();
        const auto f = from.find(k);
        if ((depth == 0 && !likeCopies(k)) || likeNote(k) || f == from.end()) {
            ++it;
            continue;
        }
        if (*it == *f) {
            it = to.erase(it);
            continue;
        }
        if (it->is_object() && !likeIsVec(*it) && f->is_object() && !likeIsVec(*f)) {
            likePrune(*it, *f, depth + 1);
            if (it->empty()) {
                it = to.erase(it);
                continue;
            }
        }
        ++it;
    }
}

// The entries of a list or a table of tables, by the name a like uses; nothing when the node is neither.
template <class Json>
std::map<std::string, Json*> likeSiblings(Json& node) {
    std::map<std::string, Json*> out;
    if (node.is_array()) {
        for (auto& e : node) {
            if (!e.is_object()) continue;
            for (const char* field : { "id", "name" })
                if (const auto it = e.find(field); it != e.end() && it->is_string()) {
                    out.emplace(it->template get<std::string>(), &e); // the first of two with one name wins
                    break;
                }
        }
    } else if (node.is_object() && !likeIsVec(node)) {
        for (auto it = node.begin(); it != node.end(); ++it)
            if (!likeNote(it.key()) && it->is_object() && !likeIsVec(*it)) out.emplace(it.key(), &*it);
    }
    return out;
}

const std::string* likeOf(const nlohmann::json& entry) {
    const auto it = entry.find("like");
    return it != entry.end() && it->is_string() ? &it->get_ref<const std::string&>() : nullptr;
}

// The name an entry goes by among its siblings (its key in a table of tables, else its "id", else its "name").
std::string likeOwnName(const nlohmann::json& entry, const std::string& key) {
    if (!key.empty()) return key;
    for (const char* field : { "id", "name" })
        if (const auto f = entry.find(field); f != entry.end() && f->is_string()) return f->get<std::string>();
    return {};
}

// Every entry of a list or a table of tables, with its key ("" in a list).
template <class Json, class Fn>
void likeEach(Json& node, Fn&& fn) {
    if (node.is_array()) {
        for (auto& e : node)
            if (e.is_object() && !likeIsVec(e)) fn(e, std::string());
    } else if (node.is_object() && !likeIsVec(node)) {
        for (auto it = node.begin(); it != node.end(); ++it)
            if (!likeNote(it.key()) && it->is_object() && !likeIsVec(*it)) fn(*it, it.key());
    }
}

void likeFillNode(nlohmann::json& node, int depth) {
    if (depth > kLikeDepth || !(node.is_array() || node.is_object()) || likeIsVec(node)) return;
    for (auto& v : node) likeFillNode(v, depth + 1); // inner lists first: an entry copied below is already filled
    const std::map<std::string, nlohmann::json*> byName = likeSiblings(node);
    std::map<const nlohmann::json*, int> state; // 1 filling, 2 done
    std::function<void(nlohmann::json&)> fill = [&](nlohmann::json& e) {
        int& s = state[&e];
        if (s != 0) return; // done, or a loop: leave it
        s = 1;
        if (const std::string* like = likeOf(e))
            if (const auto it = byName.find(*like); it != byName.end() && it->second != &e) {
                fill(*it->second);
                if (state[it->second] == 2) likeMerge(e, *it->second, 0);
            }
        state[&e] = 2;
    };
    likeEach(node, [&](nlohmann::json& e, const std::string&) { fill(e); });
}

// True when following "like" from `entry` through `byName` ends (no loop): only then is what it shows all its sibling's.
bool likeChainEnds(const std::map<std::string, const nlohmann::json*>& byName, const nlohmann::json& entry) {
    std::vector<const nlohmann::json*> seen{ &entry };
    const nlohmann::json* at = &entry;
    while (const std::string* like = likeOf(*at)) {
        const auto it = byName.find(*like);
        if (it == byName.end()) return true;
        if (std::find(seen.begin(), seen.end(), it->second) != seen.end()) return false;
        seen.push_back(it->second);
        at = it->second;
    }
    return true;
}

// `node` as written, `filled` the same node after likeFillNode: like entries lose what their sibling gives them.
void likeDropNode(nlohmann::json& node, const nlohmann::json& filled, int depth) {
    if (depth > kLikeDepth || !(node.is_array() || node.is_object()) || likeIsVec(node)) return;
    if (node.is_array() != filled.is_array()) return;
    const std::map<std::string, const nlohmann::json*> byName = likeSiblings(filled);
    likeEach(node, [&](nlohmann::json& e, const std::string& key) {
        const std::string* like = likeOf(e);
        if (!like || *like == likeOwnName(e, key)) return;
        const auto it = byName.find(*like);
        if (it == byName.end()) return;
        // (the chain is followed in `filled`, where this entry sits at the same place under the same name)
        const auto self = byName.find(likeOwnName(e, key));
        if (self != byName.end() && !likeChainEnds(byName, *self->second)) return; // a loop: keep every value it shows
        likePrune(e, *it->second, 0);
    });
    // Then what is left, deeper (each entry against its own filled self).
    if (node.is_array()) {
        for (size_t i = 0; i < node.size() && i < filled.size(); ++i) likeDropNode(node[i], filled[i], depth + 1);
    } else {
        for (auto it = node.begin(); it != node.end(); ++it)
            if (const auto f = filled.find(it.key()); f != filled.end()) likeDropNode(*it, *f, depth + 1);
    }
}

} // namespace

bool GameData::likesOn() {
    const char* v = std::getenv("KHY_OPTION_DATA_LIKE");
    return !(v && std::string(v) == "off");
}

void GameData::fillLikes(nlohmann::json& doc) { likeFillNode(doc, 0); }

void GameData::dropLikes(nlohmann::json& doc) {
    nlohmann::json filled = doc;
    likeFillNode(filled, 0); // (a like of a like compares with what its sibling shows, filled)
    likeDropNode(doc, filled, 0);
}

std::vector<std::string> GameData::loaded() const {
    std::vector<std::string> out;
    out.reserve(m_seen.size());
    for (const auto& [name, when] : m_seen) out.push_back(name);
    return out;
}

} // namespace khy
