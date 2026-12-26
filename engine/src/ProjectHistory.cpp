#include "khy/Isolation.h"
#include "khy/JsonRead.h"
#include "khy/ProjectHistory.h"

#include "khy/AssetIds.h"
#include "khy/Hash.h"
#include "khy/Log.h"
#include "khy/ProjectRegistry.h"

#include <nlohmann/json.hpp>

#include <cctype>
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace khy::project {

namespace {

constexpr uintmax_t kRotateAt = 5u * 1024u * 1024u;

bool readAll(const fs::path& p, std::string& out) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

bool writeAtomic(const fs::path& p, const std::string& text) {
    std::error_code ec;
    khy::isolation::makeFolders(p.parent_path(), ec);
    return khy::isolation::saveWhole(p, text);
}

std::string hashOf(const std::string& text) {
    char buf[40];
    std::snprintf(buf, sizeof buf, "%016llx%016llx", static_cast<unsigned long long>(hash64(text, 1)),
                  static_cast<unsigned long long>(hash64(text, 0x5851f42d4c957f2dull)));
    return buf;
}

bool safeRelative(const std::string& rel) {
    if (rel.empty() || rel[0] == '/' || rel[0] == '\\' || rel.find(':') != std::string::npos) return false;
    return rel.find("..") == std::string::npos;
}

fs::path objectFile(const fs::path& dir, const std::string& hash) { return khyDir(dir) / "snapshots" / "objects" / hash.substr(0, 2) / hash; }
fs::path indexFile(const fs::path& dir) { return khyDir(dir) / "snapshots" / "index.jsonl"; }

std::string compactId(const std::string& iso) { // 2026-11-25T00:12:03Z -> 20261125T001203Z
    std::string out;
    for (char c : iso)
        if (c != '-' && c != ':') out += c;
    return out;
}

} // namespace

bool logEvent(const fs::path& projectDir, const std::string& event, const json& fields) {
    if (!project::ensureInfo(projectDir)) return false;
    json line = json::object();
    line["t"] = nowIso();
    line["event"] = event;
    if (fields.is_object())
        for (const auto& [k, v] : fields.items()) line[k] = v;
    const fs::path file = khyDir(projectDir) / "history.jsonl";
    std::error_code ec;
    if (fs::exists(file, ec) && fs::file_size(file, ec) > kRotateAt) { // one old file is kept
        khy::isolation::rename(file, khyDir(projectDir) / "history.1.jsonl", ec);
    }
    khy::isolation::ofstream out(file, std::ios::binary | std::ios::app);
    if (!out) return false;
    out << line.dump() << "\n";
    return bool(out);
}

std::vector<json> readHistory(const fs::path& projectDir, size_t count) {
    std::vector<json> all;
    std::ifstream in(khyDir(projectDir) / "history.jsonl", std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
        json j = json::parse(line, nullptr, false);
        if (j.is_object()) all.push_back(std::move(j));
    }
    if (count && all.size() > count) all.erase(all.begin(), all.end() - static_cast<std::ptrdiff_t>(count));
    return all;
}

namespace snapshots {

bool wanted(const std::string& relative) {
    if (!safeRelative(relative)) return false;
    size_t start = 0;
    while (true) { // no hidden or build folders on the way
        const size_t slash = relative.find('/', start);
        if (slash == std::string::npos) break;
        if (assetids::skipFolder(relative.substr(start, slash - start))) return false;
        start = slash + 1;
    }
    std::string name = relative.substr(relative.rfind('/') == std::string::npos ? 0 : relative.rfind('/') + 1);
    for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (name.empty() || name[0] == '.') return false;
    static const std::set<std::string> exts = { ".lua", ".json", ".yml", ".yaml", ".rml", ".rcss", ".md", ".txt", ".meta", ".toml", ".glsl", ".cpp", ".h", ".hpp" };
    const size_t dot = name.rfind('.');
    return dot != std::string::npos && exts.count(name.substr(dot)) > 0;
}

namespace {

std::vector<Version> readIndex(const fs::path& dir) {
    std::vector<Version> out;
    std::ifstream in(indexFile(dir), std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
        const json j = json::parse(line, nullptr, false);
        if (!j.is_object()) continue;
        Version v; // a damaged line has no path or hash: skipped
        v.time = jsonread::text(j, "t");
        v.path = jsonread::text(j, "path");
        v.hash = jsonread::text(j, "hash");
        if (const auto size = j.find("size"); size != j.end() && size->is_number_unsigned()) v.size = size->get<uintmax_t>();
        v.why = jsonread::text(j, "why");
        if (!v.path.empty() && v.hash.size() == 32) out.push_back(std::move(v));
    }
    return out;
}

// Stores `text` as an object (once) and returns its hash; "" when it cannot be stored.
std::string store(const fs::path& dir, const std::string& text) {
    std::string hash = hashOf(text);
    const fs::path obj = objectFile(dir, hash);
    std::error_code ec;
    if (!fs::exists(obj, ec) && !writeAtomic(obj, text)) return {};
    return hash;
}

} // namespace

bool keep(const fs::path& dir, const std::string& relative, const std::string& why) {
    if (!wanted(relative)) return false;
    std::error_code ec;
    const fs::path file = dir / relative;
    if (!fs::is_regular_file(file, ec) || fs::file_size(file, ec) > kMaxFileBytes) return false;
    std::string text;
    if (!readAll(file, text)) return false;
    if (!ensureInfo(dir)) return false;
    const std::string hash = hashOf(text);
    const std::vector<Version> have = versions(dir, relative);
    if (!have.empty() && have.back().hash == hash) return false; // nothing new
    if (store(dir, text).empty()) return false;
    json j;
    j["t"] = nowIso();
    j["path"] = relative;
    j["hash"] = hash;
    j["size"] = text.size();
    j["why"] = why;
    khy::isolation::ofstream out(indexFile(dir), std::ios::binary | std::ios::app);
    if (!out) return false;
    out << j.dump() << "\n";
    return bool(out);
}

std::vector<Version> versions(const fs::path& dir, const std::string& relative) {
    std::vector<Version> all = readIndex(dir);
    if (!relative.empty()) std::erase_if(all, [&](const Version& v) { return v.path != relative; });
    return all;
}

bool contentOf(const fs::path& dir, const Version& v, std::string& out) {
    if (v.hash.size() != 32) return false;
    if (!readAll(objectFile(dir, v.hash), out)) return false;
    return hashOf(out) == v.hash; // a damaged copy is no copy
}

bool restore(const fs::path& dir, const Version& v, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (!wanted(v.path)) return fail(v.path + " is not a file history keeps");
    std::string text;
    if (!contentOf(dir, v, text)) return fail("the kept copy of " + v.path + " is missing or damaged");
    keep(dir, v.path, "before restore"); // so a restore can be undone
    if (!writeAtomic(dir / v.path, text)) return fail("cannot write " + v.path);
    logEvent(dir, "file.restored", { { "path", v.path }, { "from", v.time }, { "hash", v.hash } });
    return true;
}

namespace {
bool readJsonFile(const fs::path& path, nlohmann::json& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out = nlohmann::json::parse(in, nullptr, false);
    return !out.is_discarded();
}
} // namespace

std::vector<LostPart> lostParts(const fs::path& dir, const std::string& relative, size_t limit) {
    std::vector<LostPart> out;
    nlohmann::json now;
    if (!readJsonFile(dir / relative, now) || !now.is_object()) return out;
    std::set<std::string> seen;
    const std::vector<Version> all = versions(dir, relative);
    for (auto it = all.rbegin(); it != all.rend() && out.size() < limit; ++it) { // newest first
        std::string text;
        if (!contentOf(dir, *it, text)) continue;
        const nlohmann::json then = nlohmann::json::parse(text, nullptr, false);
        if (then.is_discarded() || !then.is_object()) continue;
        for (const auto& [section, body] : then.items()) {
            if (!body.is_object()) continue;
            for (const auto& [key, part] : body.items()) {
                (void)part; // a placed thing is an object in one section and a plain string in another ("added")
                const std::string pointer = "/" + section + "/" + key;
                if (seen.count(key)) continue; // one thing = one row, whatever sections hold it
                const bool there = now.contains(section) && now[section].is_object() && now[section].contains(key);
                if (there) continue;
                seen.insert(key);
                out.push_back({ pointer, it->time });
                if (out.size() >= limit) break;
            }
            if (out.size() >= limit) break;
        }
    }
    return out;
}

std::vector<LostPart> changedParts(const fs::path& dir, const std::string& relative, size_t limit) {
    std::vector<LostPart> out;
    nlohmann::json now;
    if (!readJsonFile(dir / relative, now) || !now.is_object()) return out;
    std::set<std::string> seen;
    const std::vector<Version> all = versions(dir, relative);
    for (auto it = all.rbegin(); it != all.rend() && out.size() < limit; ++it) { // newest first
        std::string text;
        if (!contentOf(dir, *it, text)) continue;
        const nlohmann::json then = nlohmann::json::parse(text, nullptr, false);
        if (then.is_discarded() || !then.is_object()) continue;
        for (const auto& [section, body] : then.items()) {
            if (!body.is_object() || !now.contains(section) || !now[section].is_object()) continue;
            for (const auto& [key, part] : body.items()) {
                if (seen.count(key) || !now[section].contains(key) || now[section][key] == part) continue;
                seen.insert(key);
                out.push_back({ "/" + section + "/" + key, it->time });
                if (out.size() >= limit) break;
            }
            if (out.size() >= limit) break;
        }
    }
    return out;
}

bool restorePart(const fs::path& dir, const std::string& relative, const std::string& pointer, std::string* error, const std::string& fromTime) try {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (!wanted(relative)) return fail(relative + " is not a file history keeps");
    // "/section/key": the key may hold a slash itself, so split on the first two only
    if (pointer.size() < 4 || pointer[0] != '/') return fail("the pointer must look like /section/key");
    const size_t mid = pointer.find('/', 1);
    if (mid == std::string::npos || mid + 1 >= pointer.size()) return fail("the pointer must look like /section/key");
    const std::string section = pointer.substr(1, mid - 1), key = pointer.substr(mid + 1);
    nlohmann::json now;
    if (!readJsonFile(dir / relative, now) || !now.is_object()) return fail(relative + " is missing or not JSON");
    const std::vector<Version> all = versions(dir, relative);
    for (auto it = all.rbegin(); it != all.rend(); ++it) { // newest first
        std::string text;
        if (!contentOf(dir, *it, text)) continue;
        const nlohmann::json then = nlohmann::json::parse(text, nullptr, false);
        if (then.is_discarded() || !then.is_object() || !then.contains(section) || !then[section].is_object() || !then[section].contains(key)) continue;
        if (!fromTime.empty() && (it->time != fromTime || (now.contains(section) && now[section].is_object() && now[section].contains(key) && now[section][key] == then[section][key]))) continue; // the version that differs, not a same-second one that matches
        keep(dir, relative, "before restore");
        if (!now.contains(section) || !now[section].is_object()) now[section] = nlohmann::json::object();
        now[section][key] = then[section][key];
        // the same key in the other sections ("models", "added", "ids" of editor_placed.json) is the same thing
        for (const auto& [other, body] : then.items()) {
            if (other == section || !body.is_object() || !body.contains(key)) continue;
            if (fromTime.empty() && now.contains(other) && now[other].is_object() && now[other].contains(key)) continue;
            if (!now.contains(other) || !now[other].is_object()) now[other] = nlohmann::json::object();
            now[other][key] = body[key];
        }
        if (!writeAtomic(dir / relative, now.dump(2) + "\n")) return fail("cannot write " + relative);
        logEvent(dir, "part.restored", { { "path", relative }, { "pointer", pointer }, { "from", it->time } });
        return true;
    }
    return fail("no kept version of " + relative + " has " + pointer);
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
}

std::string takePoint(const fs::path& dir, const std::string& label) {
    if (!ensureInfo(dir)) return {};
    json files = json::object();
    std::error_code ec;
    for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->is_directory(ec)) {
            if (assetids::skipFolder(it->path().filename().string())) it.disable_recursion_pending();
            continue;
        }
        const std::string rel = fs::relative(it->path(), dir, ec).generic_string();
        if (!wanted(rel) || !it->is_regular_file(ec) || fs::file_size(it->path(), ec) > kMaxFileBytes) continue;
        std::string text;
        if (!readAll(it->path(), text)) continue;
        const std::string hash = store(dir, text);
        if (!hash.empty()) files[rel] = hash;
    }
    const std::string now = nowIso();
    std::string id = compactId(now);
    for (int n = 2; fs::exists(khyDir(dir) / "snapshots" / "points" / (id + ".json"), ec); ++n) id = compactId(now) + "-" + std::to_string(n);
    json j;
    j["id"] = id;
    j["time"] = now;
    j["label"] = label;
    j["files"] = files;
    if (!writeAtomic(khyDir(dir) / "snapshots" / "points" / (id + ".json"), j.dump(1) + "\n")) return {};
    logEvent(dir, "point.taken", { { "id", id }, { "label", label }, { "files", files.size() } });
    return id;
}

std::vector<Point> points(const fs::path& dir) {
    std::vector<Point> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(khyDir(dir) / "snapshots" / "points", ec)) {
        std::ifstream in(e.path(), std::ios::binary);
        const json j = json::parse(in, nullptr, false);
        if (!j.is_object() || !j.contains("files") || !j["files"].is_object()) continue;
        Point p;
        p.id = jsonread::text(j, "id");
        p.time = jsonread::text(j, "time");
        p.label = jsonread::text(j, "label");
        p.files = j["files"].size();
        if (!p.id.empty()) out.push_back(std::move(p));
    }
    std::sort(out.begin(), out.end(), [](const Point& a, const Point& b) { return a.id < b.id; });
    return out;
}

namespace {
bool loadPoint(const fs::path& dir, const std::string& id, json& out, std::string* error) {
    if (id.empty() || id.find('/') != std::string::npos || id.find('\\') != std::string::npos || id.find("..") != std::string::npos) {
        if (error) *error = "not a point id: " + id;
        return false;
    }
    std::ifstream in(khyDir(dir) / "snapshots" / "points" / (id + ".json"), std::ios::binary);
    out = json::parse(in, nullptr, false);
    if (!out.is_object() || !out.contains("files") || !out["files"].is_object()) {
        if (error) *error = "no point " + id + " (khy history points lists them)";
        return false;
    }
    for (const auto& [rel, hash] : out["files"].items())
        if (!hash.is_string()) {
            if (error) *error = "point " + id + " is damaged at " + rel;
            return false;
        }
    return true;
}
} // namespace

bool diffPoint(const fs::path& dir, const std::string& pointId, PointDiff& out, std::string* error) try {
    json p;
    if (!loadPoint(dir, pointId, p, error)) return false;
    out = {};
    std::set<std::string> there;
    for (const auto& [rel, h] : p["files"].items()) {
        there.insert(rel);
        std::error_code ec;
        std::string text;
        if (!fs::is_regular_file(dir / rel, ec) || !readAll(dir / rel, text)) out.missing.push_back(rel);
        else if (hashOf(text) != h.get<std::string>()) out.changed.push_back(rel);
    }
    std::error_code ec;
    for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->is_directory(ec)) {
            if (assetids::skipFolder(it->path().filename().string())) it.disable_recursion_pending();
            continue;
        }
        const std::string rel = fs::relative(it->path(), dir, ec).generic_string();
        if (wanted(rel) && it->is_regular_file(ec) && !there.count(rel)) out.added.push_back(rel);
    }
    std::sort(out.added.begin(), out.added.end());
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
}

int restorePoint(const fs::path& dir, const std::string& pointId, std::string* error) {
    json p;
    if (!loadPoint(dir, pointId, p, error)) return -1;
    PointDiff d;
    if (!diffPoint(dir, pointId, d, error)) return -1;
    int back = 0;
    for (const std::vector<std::string>* list : { &d.changed, &d.missing }) {
        for (const std::string& rel : *list) {
            Version v;
            v.path = rel;
            v.hash = p["files"][rel].get<std::string>();
            v.time = jsonread::text(p, "time");
            std::string why;
            if (restore(dir, v, &why)) ++back;
            else if (error && error->empty()) *error = why;
        }
    }
    logEvent(dir, "point.restored", { { "id", pointId }, { "files", back } });
    return back;
}

} // namespace snapshots

namespace unsaved {

namespace {

// A plain file name on every system: no folder, no drive, not "." or "..".
bool plainName(const std::string& file) {
    return !file.empty() && file != "." && file != ".." && file.find_first_of("/\\:") == std::string::npos;
}

bool inside(const fs::path& projectDir, const fs::path& file) {
    std::error_code ec;
    const fs::path rel = fs::relative(file, projectDir, ec);
    return !ec && !rel.empty() && rel != "." && *rel.begin() != "..";
}

std::string textOf(const json& j, const char* key) {
    const auto it = j.find(key);
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}

} // namespace

fs::path folder(const fs::path& projectDir) { return projectDir / ".khy" / "unsaved"; }

std::vector<Kept> read(const fs::path& projectDir) {
    std::vector<Kept> out;
    std::string text;
    if (!readAll(folder(projectDir) / "unsaved.json", text)) return out;
    const json j = json::parse(text, nullptr, false);
    if (!j.is_array()) return out;
    for (const json& e : j) {
        if (!e.is_object()) continue;
        Kept k{ textOf(e, "path"), textOf(e, "file"), textOf(e, "when") };
        if (k.path.empty() || k.file.empty()) continue;
        if (!plainName(k.file) || !inside(projectDir, k.path)) {
            static std::mutex mutex;
            static std::set<std::string> said; // the panel reads the list every few seconds: each one said once
            const std::lock_guard lock(mutex);
            if (said.insert(k.path + "\n" + k.file).second)
                log::get("Project")->warn("unsaved.json: an entry for '{}' is left out: it points outside the project ({}, in .khy/unsaved)", k.path, k.file);
            continue;
        }
        out.push_back(std::move(k));
    }
    return out;
}

bool write(const fs::path& projectDir, const std::vector<Kept>& kept) {
    const fs::path list = folder(projectDir) / "unsaved.json";
    if (kept.empty()) {
        std::error_code ec;
        fs::remove(list, ec);
        return !ec;
    }
    json j = json::array();
    for (const Kept& k : kept) j.push_back({ { "path", k.path }, { "file", k.file }, { "when", k.when } });
    return writeAtomic(list, j.dump(2, ' ', false, json::error_handler_t::replace) + "\n");
}

std::vector<Kept> drop(const fs::path& projectDir, std::vector<Kept> kept, size_t which) {
    if (which >= kept.size()) return kept;
    const std::string file = kept[which].file;
    kept.erase(kept.begin() + std::ptrdiff_t(which));
    write(projectDir, kept);
    std::error_code ec;
    if (plainName(file)) fs::remove(folder(projectDir) / file, ec);
    return kept;
}

} // namespace unsaved

} // namespace khy::project
