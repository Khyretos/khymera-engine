// ProjectConvert: the kke -> khy conversion of an old project (khy/ProjectConvert.h).
#include "khy/ProjectConvert.h"

#include "khy/ProjectRegistry.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iterator>
#include <sstream>
#include <system_error>

namespace khy::project {

namespace fs = std::filesystem;

namespace {

bool isLower(char c) { return c >= 'a' && c <= 'z'; }
bool isUpper(char c) { return c >= 'A' && c <= 'Z'; }

// The swap, and how many places it changed (khy_rename.py: LOWER, UPPER and CAMEL in one pass; the replacements
// keep the case class of the letter after them, so one pass gives what the script's three passes give).
std::string swapCounting(const std::string& s, int* count) {
    std::string out;
    out.reserve(s.size());
    int n = 0;
    for (size_t i = 0; i < s.size();) {
        const char before = i > 0 ? s[i - 1] : '\0';
        const bool afterLib = i >= 3 && s.compare(i - 3, 3, "lib") == 0;
        const bool afterEscape = i >= 2 && (s.compare(i - 2, 2, "\\n") == 0 || s.compare(i - 2, 2, "\\t") == 0);
        if (s.compare(i, 3, "kke") == 0 && (!isLower(before) || afterLib || afterEscape)) {
            out += "khy";
        } else if (s.compare(i, 3, "KKE") == 0 && (!isUpper(before) || before == 'D')) {
            out += "KHY";
        } else if (s.compare(i, 3, "Kke") == 0) {
            out += "Khy";
        } else {
            out += s[i++];
            continue;
        }
        i += 3;
        ++n;
    }
    if (count) *count = n;
    return out;
}

bool readFile(const fs::path& p, std::string& out) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

// The first few KB have no zero byte: a script or data file, not a picture or model (read before the whole file).
bool looksLikeText(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    char b[8192];
    in.read(b, sizeof b);
    return in.gcount() >= 0 && std::find(b, b + in.gcount(), '\0') == b + in.gcount();
}

bool writeFile(const fs::path& p, const std::string& text) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out << text;
    return bool(out);
}

// Folders the conversion never looks into: the project's own records, git, and build output.
bool skipFolder(const std::string& name) {
    return name == ".khy" || name == ".kke" || name == ".git" || name.rfind("build", 0) == 0;
}

constexpr const char* kManifest = "_khy-conversion.json"; // what was done, beside the originals
constexpr uintmax_t kMaxText = 16u * 1024u * 1024u; // larger files are art, not scripts or data

std::string rel(const fs::path& p, const fs::path& root) { return p.lexically_relative(root).generic_string(); }

std::string stamp() {
    const std::time_t t = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char b[32];
    std::strftime(b, sizeof b, "%Y%m%d-%H%M%S", &tm);
    return b;
}

} // namespace

std::string swapOldEngineName(const std::string& text) { return swapCounting(text, nullptr); }

int countOldEngineName(const std::string& text) {
    int n = 0;
    swapCounting(text, &n);
    return n;
}

OldNames findOldEngineName(const fs::path& projectDir) {
    OldNames found;
    std::error_code ec;
    std::vector<std::pair<int, std::pair<std::string, std::string>>> renames; // depth, (old, new)
    for (fs::recursive_directory_iterator it(projectDir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        const fs::directory_entry& e = *it;
        const std::string name = e.path().filename().string();
        if (e.is_symlink(ec)) {
            if (e.is_directory(ec)) it.disable_recursion_pending();
            continue;
        }
        if (e.is_directory(ec) && skipFolder(name)) {
            it.disable_recursion_pending();
            continue;
        }
        const std::string relNow = rel(e.path(), projectDir);
        if (const std::string newName = swapOldEngineName(name); newName != name) {
            const fs::path to = e.path().parent_path() / newName;
            renames.push_back({ it.depth(), { relNow, rel(to, projectDir) } });
        }
        if (!e.is_regular_file(ec) || e.file_size(ec) > kMaxText) continue;
        std::string text;
        if (!looksLikeText(e.path()) || !readFile(e.path(), text) || text.find('\0') != std::string::npos) continue; // not text
        if (const int n = countOldEngineName(text); n > 0) {
            found.files.push_back({ swapOldEngineName(relNow), n });
            found.hits += n;
        }
    }
    std::stable_sort(renames.begin(), renames.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (auto& r : renames) found.renames.push_back(std::move(r.second));
    std::sort(found.files.begin(), found.files.end(), [](const OldNameFile& a, const OldNameFile& b) { return a.file < b.file; });
    return found;
}

ConvertResult convertOldEngineName(const fs::path& projectDir) {
    ConvertResult r;
    std::error_code ec;
    if (!fs::is_directory(projectDir, ec)) {
        r.error = projectDir.string() + " is not a folder";
        return r;
    }
    const OldNames todo = findOldEngineName(projectDir);
    r.changed = todo;
    if (!todo.any()) {
        r.ok = true;
        return r;
    }
    // The originals first, under the names they have now: nothing is changed until every one is copied.
    r.backup = khyDir(projectDir) / "before-khy" / stamp();
    for (int n = 2; fs::exists(r.backup, ec); ++n) r.backup = r.backup.parent_path() / (stamp() + "-" + std::to_string(n));
    fs::create_directories(r.backup, ec);
    if (ec) {
        r.error = "couldn't make the backup folder " + r.backup.string() + ": " + ec.message();
        return r;
    }
    // The name each changed file has now (before the renames): the swap of its new name is not reversible, so look again.
    std::vector<std::string> originals;
    for (fs::recursive_directory_iterator it(projectDir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (it->is_symlink(ec)) {
            if (it->is_directory(ec)) it.disable_recursion_pending();
            continue;
        }
        if (it->is_directory(ec) && skipFolder(name)) {
            it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(ec)) continue;
        const std::string relNow = rel(it->path(), projectDir);
        const std::string relNew = swapOldEngineName(relNow);
        const bool contentChanges = std::any_of(todo.files.begin(), todo.files.end(), [&](const OldNameFile& f) { return f.file == relNew; });
        if (!contentChanges) continue; // a file that is only renamed (or sits in a renamed folder) needs no copy: undo renames it back
        const fs::path copy = r.backup / relNow;
        fs::create_directories(copy.parent_path(), ec);
        std::error_code e2;
        fs::copy_file(it->path(), copy, fs::copy_options::overwrite_existing, e2);
        if (e2) {
            r.error = "couldn't back up " + relNow + ": " + e2.message() + " (nothing was changed)";
            return r;
        }
        originals.push_back(relNow);
    }
    nlohmann::ordered_json manifest;
    manifest["what"] = "The files of this project as they were before Convert to Khymera (khy). Undo puts them back.";
    manifest["renames"] = nlohmann::ordered_json::array();
    for (const auto& [a, b] : todo.renames) manifest["renames"].push_back({ a, b });
    manifest["files"] = originals;
    writeFile(r.backup / kManifest, manifest.dump(2) + "\n");

    for (const auto& [from, to] : todo.renames) {
        fs::rename(projectDir / from, projectDir / to, ec);
        if (ec) {
            r.error = "couldn't rename " + from + " to " + to + ": " + ec.message() + ". The originals are in " + r.backup.string();
            return r;
        }
    }
    for (const OldNameFile& f : todo.files) {
        std::string text;
        const fs::path p = projectDir / f.file;
        if (!readFile(p, text) || !writeFile(p, swapOldEngineName(text))) {
            r.error = "couldn't rewrite " + f.file + ". The originals are in " + r.backup.string();
            return r;
        }
    }
    r.ok = true;
    return r;
}

bool undoConvertOldEngineName(const fs::path& projectDir, const ConvertResult& done, std::string* error) {
    std::error_code ec;
    if (done.backup.empty() || !fs::is_directory(done.backup, ec)) {
        if (error) *error = "the backup folder is gone";
        return false;
    }
    for (auto it = done.changed.renames.rbegin(); it != done.changed.renames.rend(); ++it) {
        if (!fs::exists(projectDir / it->second, ec)) continue;
        fs::rename(projectDir / it->second, projectDir / it->first, ec);
        if (ec) {
            if (error) *error = "couldn't rename " + it->second + " back: " + ec.message();
            return false;
        }
    }
    for (fs::recursive_directory_iterator it(done.backup, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec) || it->path().filename() == kManifest) continue;
        const fs::path to = projectDir / it->path().lexically_relative(done.backup);
        fs::create_directories(to.parent_path(), ec);
        std::error_code e2;
        fs::copy_file(it->path(), to, fs::copy_options::overwrite_existing, e2);
        if (e2) {
            if (error) *error = "couldn't put " + to.string() + " back: " + e2.message();
            return false;
        }
    }
    return true;
}

} // namespace khy::project
