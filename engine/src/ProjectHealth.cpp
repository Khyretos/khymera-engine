#include "kke/ProjectHealth.h"

#include "kke/AssetIds.h"
#include "kke/DataFile.h"
#include "kke/EditorEdits.h"
#include "kke/Level.h"
#include "kke/ProjectHistory.h"
#include "kke/ProjectRegistry.h"
#include "kke/SceneFile.h"

#include <nlohmann/json.hpp>

#include <system_error>
#include <cctype>
#include <algorithm>
#include <fstream>
#include <functional>
#include <regex>
#include <set>
#include <sstream>
#include <unordered_set>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace kke::project {

namespace {

constexpr uintmax_t kMaxTextBytes = 4u * 1024u * 1024u;

bool readText(const fs::path& p, std::string& out) {
    std::error_code ec;
    if (fs::file_size(p, ec) > kMaxTextBytes) return false;
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool endsWith(const std::string& s, const char* x) {
    const std::string suffix = x;
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

struct Sink {
    HealthReport& report;
    size_t maxPerCode;
    void add(Severity sev, const std::string& code, const std::string& file, const std::string& message, int line = 0) {
        if (sev == Severity::Error) ++report.errorCount;
        if (sev == Severity::Warning) ++report.warningCount;
        const int n = ++report.countByCode[code];
        if (size_t(n) > maxPerCode) return;
        Diagnostic d;
        d.source = "project-health";
        d.file = file;
        d.range.line = line;
        d.range.col = line ? 1 : 0;
        d.range.endLine = line;
        d.range.endCol = line ? 1 : 0;
        d.severity = sev;
        d.code = code;
        d.message = message;
        d.tip = codeTip(code);
        report.findings.push_back(std::move(d));
    }
};

// Every file of the project the analyzer looks at (not hidden or build folders), as paths relative to the project.
std::vector<std::string> projectFiles(const fs::path& dir) {
    std::vector<std::string> out;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->is_directory(ec)) {
            if (assetids::skipFolder(it->path().filename().string())) it.disable_recursion_pending();
            continue;
        }
        if (it->is_regular_file(ec)) out.push_back(fs::relative(it->path(), dir, ec).generic_string());
    }
    std::sort(out.begin(), out.end());
    return out;
}

} // namespace

const char* codeTip(const std::string& code) {
    static const std::map<std::string, const char*> tips = {
        { "H001", "This folder has no game.json, so the engine does not treat it as a project." },
        { "H002", "game.json is not valid JSON: the project cannot start until it is fixed." },
        { "H010", "Two files shared one asset id (a copy made outside the engine); the copy got a new id." },
        { "H011", "These assets have no id yet. Open the project in the editor, or run kke analyze --fix." },
        { "H012", "A .meta file is left over from an asset that is gone. Delete the .meta, or put the asset back." },
        { "H013", "An asset's .meta file was damaged and has been replaced by a new id." },
        { "H014", "A .meta file could not be written (read-only folder?)." },
        { "H020", "A data file does not parse: fix the text or restore it (kke history)." },
        { "H021", "The level has a problem (see the message)." },
        { "H030", "A script names a file that is not in this project. Copy it into the project." },
        { "H031", "A script reaches outside the project folder; a project must be able to run from its own folder." },
        { "H032", "A link inside the project leads outside it. Copy the files in instead, so a bake carries them." },
        { "H033", "game.json names a place outside the project. Copy what it needs into the project." },
        { "H040", "Nothing in the project seems to use this asset. Remove it, or ignore this note." },
        { "H050", "The project has no id yet. kke analyze --fix (or the editor) makes it." },
        { "H051", "These are the program's own files (the build tree or download), not a project of yours. Nothing is written there: copy the game to a folder of your own." },
    };
    const auto it = tips.find(code);
    return it == tips.end() ? "" : it->second;
}

std::string HealthReport::toJson() const {
    json j;
    j["format"] = "kke.health";
    j["version"] = 1;
    j["project"] = project;
    j["projectId"] = projectId;
    j["time"] = time;
    j["isProject"] = isProject;
    j["healthy"] = healthy();
    j["errors"] = errors();
    j["warnings"] = warnings();
    j["assets"] = { { "count", assets }, { "bytes", assetBytes }, { "byKind", assetsByKind } };
    j["counts"] = countByCode;
    json list = json::array();
    for (const Diagnostic& d : findings) {
        json f;
        f["code"] = d.code;
        f["severity"] = std::string(severityName(d.severity));
        f["file"] = d.file;
        if (d.range.line) f["line"] = d.range.line;
        f["message"] = d.message;
        list.push_back(std::move(f));
    }
    j["findings"] = list;
    return j.dump(2) + "\n";
}

std::string HealthReport::toMarkdown() const {
    std::ostringstream o;
    o << "# Project health: " << project << "\n\n";
    o << "_" << time << (projectId.empty() ? std::string() : "  ·  id " + projectId) << "_\n\n";
    if (healthy()) o << "**Healthy.** No errors, no warnings.\n\n";
    else o << "**Needs a look:** " << errors() << " error(s), " << warnings() << " warning(s).\n\n";
    o << "Assets: " << assets << " (" << assetBytes / (1024 * 1024) << " MB)";
    if (!assetsByKind.empty()) {
        o << " — ";
        bool first = true;
        for (const auto& [kind, n] : assetsByKind) {
            o << (first ? "" : ", ") << n << " " << kind;
            first = false;
        }
    }
    o << "\n\n";
    std::map<std::string, std::vector<const Diagnostic*>> byCode;
    for (const Diagnostic& d : findings) byCode[d.code].push_back(&d);
    for (const auto& [code, list] : byCode) {
        const int total = countByCode.count(code) ? countByCode.at(code) : int(list.size());
        o << "## " << code << " (" << total << ") " << severityName(list[0]->severity) << "\n\n" << codeTip(code) << "\n\n";
        for (const Diagnostic* d : list) {
            o << "- ";
            if (!d->file.empty()) o << "`" << d->file << (d->range.line ? ":" + std::to_string(d->range.line) : std::string()) << "` ";
            o << d->message << "\n";
        }
        if (size_t(total) > list.size()) o << "- … and " << total - int(list.size()) << " more\n";
        o << "\n";
    }
    return o.str();
}

// Links (symbolic) inside the project whose target lies outside it.
std::vector<std::string> linksLeavingTheProject(const fs::path& dir) {
    std::vector<std::string> out;
    std::error_code ec;
    const fs::path root = fs::weakly_canonical(dir, ec);
    for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        const fs::path& path = it->path();
        std::error_code e;
        if (it->is_symlink(e)) {
            const fs::path target = fs::weakly_canonical(path, e);
            const std::string rel = fs::relative(target, root, e).generic_string();
            if (e || rel.rfind("..", 0) == 0 || target.is_relative()) out.push_back(fs::relative(path, dir, e).generic_string());
            it.disable_recursion_pending(); // what it leads to is not walked
            continue;
        }
        if (it->is_directory(e) && assetids::skipFolder(path.filename().string())) it.disable_recursion_pending();
    }
    std::sort(out.begin(), out.end());
    return out;
}

HealthReport analyze(const fs::path& projectDirIn, const HealthOptions& opt) {
    HealthReport report;
    std::error_code ec;
    const fs::path dir = projectDirIn;
    report.project = fs::weakly_canonical(dir, ec).filename().string();
    report.time = nowIso();
    Sink sink{ report, opt.maxPerCode };

    // The project itself.
    const fs::path manifest = dir / "game.json";
    report.isProject = fs::is_regular_file(manifest, ec);
    if (!report.isProject) {
        sink.add(Severity::Warning, "H001", "", "no game.json in " + report.project);
    } else {
        std::string text;
        if (readText(manifest, text) && json::parse(text, nullptr, false).is_discarded())
            sink.add(Severity::Error, "H002", "game.json", "game.json is not valid JSON");
    }
    // The program's own files (the build tree, the download) are not a project: no ids or .meta files are made there (R7).
    const bool fix = opt.fix && !project::insideProgramFiles(dir);
    if (opt.fix && !fix) sink.add(Severity::Info, "H051", "", "these are the program's own files, not a project folder of yours: nothing was written here");
    if (fix) {
        std::string infoError;
        if (!project::ensureInfo(dir, &infoError)) sink.add(Severity::Warning, "H014", ".kke/project.json", "could not write the project's id file: " + infoError);
    }
    report.projectId = project::idOf(dir, false).isNil() ? std::string() : project::idOf(dir, false).str();
    if (report.projectId.empty()) sink.add(Severity::Info, "H050", "", "this project has no .kke/project.json yet");

    // Asset ids.
    AssetRegistry assets;
    const AssetScanReport scan = assets.scan(dir, fix);
    report.assets = scan.files;
    for (const AssetRecord& r : assets.records()) {
        ++report.assetsByKind[r.kind];
        std::error_code e;
        const auto size = fs::file_size(dir / r.path, e);
        if (!e) report.assetBytes += size;
    }
    for (const auto& d : scan.duplicates)
        for (const std::string& path : d.reissued)
            sink.add(Severity::Warning, "H010", path, "had the same id as " + d.keptBy + (fix ? "; it has a new one now" : "; run kke analyze --fix to give it a new one"));
    const int noId = scan.files - int(assets.records().size()) - int(scan.unwritable.size());
    if (!fix && noId > 0) sink.add(Severity::Info, "H011", "", std::to_string(noId) + " asset(s) have no id yet");
    for (const std::string& m : scan.orphans) sink.add(Severity::Warning, "H012", m, "its asset is gone");
    if (scan.repaired) sink.add(Severity::Info, "H013", "", std::to_string(scan.repaired) + " damaged .meta file(s) were replaced");
    for (const std::string& p : scan.unwritable) sink.add(Severity::Warning, "H014", p + ".meta", "could not be written");

    // Data files, scripts.
    const std::vector<std::string> files = projectFiles(dir);
    std::unordered_set<std::string> words; // what text files mention, for "nothing uses this"
    auto tokenise = [&](const std::string& text) {
        size_t i = 0;
        while (i < text.size()) {
            while (i < text.size() && !(std::isalnum(static_cast<unsigned char>(text[i])) || text[i] == '_' || text[i] == '.' || text[i] == '-')) ++i;
            const size_t start = i;
            while (i < text.size() && (std::isalnum(static_cast<unsigned char>(text[i])) || text[i] == '_' || text[i] == '.' || text[i] == '-')) ++i;
            if (i > start) words.insert(lower(text.substr(start, i - start)));
        }
    };
    static const std::regex literal(R"(["']([^"'\n\\]*\.(?:glb|gltf|fbx|obj|png|jpg|jpeg|tga|wav|ogg|flac|mp3|opus|ttf|otf|rml|rcss|json|yml|yaml|lua|aseprite))["'])", std::regex::icase);
    for (const std::string& rel : files) {
        const std::string name = lower(rel);
        const bool isMeta = endsWith(name, ".meta");
        const bool isText = endsWith(name, ".lua") || endsWith(name, ".json") || endsWith(name, ".yml") || endsWith(name, ".yaml") || endsWith(name, ".rml") ||
                            endsWith(name, ".rcss") || endsWith(name, ".cpp") || endsWith(name, ".h") || endsWith(name, ".md") || endsWith(name, ".txt");
        if (!isText || isMeta) continue;
        std::string text;
        if (!readText(dir / rel, text)) continue;
        if (opt.unreferenced && !endsWith(name, ".md")) tokenise(text);

        if (endsWith(name, ".level.json")) {
            Level level;
            std::string why;
            if (!level.load((dir / rel).string(), &why)) {
                sink.add(Severity::Error, "H020", rel, why);
                continue;
            }
            int notes = 0;
            std::string firstNote;
            for (const LevelProblem& p : levelProblems(level)) {
                if (p.kind == LevelProblem::Kind::Info) { // small notes (off the grid ...): one line for all of them
                    if (notes++ == 0) firstNote = p.text;
                    continue;
                }
                sink.add(p.kind == LevelProblem::Kind::Error ? Severity::Error : Severity::Warning, "H021", rel, p.text);
            }
            if (notes) sink.add(Severity::Hint, "H021", rel, std::to_string(notes) + " small note(s) in the Level panel's Problems list, e.g. " + firstNote);
        } else if (endsWith(name, ".scene.json") || endsWith(name, ".scene.yml") || endsWith(name, ".scene.yaml")) {
            try {
                SceneFile::parse(text, rel);
            } catch (const std::exception& e) {
                sink.add(Severity::Error, "H020", rel, e.what());
            }
        } else if (endsWith(name, "editor_placed.json")) {
            EditorOverrides o;
            std::string why;
            if (!o.load(dir / rel, &why)) sink.add(Severity::Error, "H020", rel, why);
        } else if (endsWith(name, ".json")) {
            std::string why;
            json j = json::parse(text, nullptr, false);
            if (j.is_discarded()) sink.add(Severity::Error, "H020", rel, "not valid JSON");
        } else if (endsWith(name, ".yml") || endsWith(name, ".yaml")) {
            json j;
            std::string why;
            if (!datafile::parseAny(text, j, &why)) sink.add(Severity::Error, "H020", rel, "not valid YAML" + (why.empty() ? std::string() : ": " + why));
        }
        // R7: a script, a data file or a UI file may only name files inside the project.
        if (endsWith(name, ".lua") || endsWith(name, ".json") || endsWith(name, ".yml") || endsWith(name, ".yaml") || endsWith(name, ".rml") || endsWith(name, ".rcss")) {
            const bool lua = endsWith(name, ".lua");
            const fs::path luaDir = (dir / rel).parent_path();
            int lineNo = 0;
            std::istringstream lines(text);
            std::string line;
            while (std::getline(lines, line)) {
                ++lineNo;
                const size_t first = line.find_first_not_of(" \t");
                if (first == std::string::npos || (lua && line.compare(first, 2, "--") == 0)) continue;
                for (std::sregex_iterator it(line.begin(), line.end(), literal), stop; it != stop; ++it) {
                    const std::string path = (*it)[1].str();
                    if (path.find('/') == std::string::npos && path.find('\\') == std::string::npos) continue; // a bare name is the catalog's
                    if (path.find_first_of("%{}*<>$") != std::string::npos || path.rfind("http", 0) == 0) continue;
                    if (path[0] == '/' || path[0] == '\\' || path.find(':') != std::string::npos || path.find("..") != std::string::npos) {
                        sink.add(Severity::Warning, "H031", rel, "\"" + path + "\" is outside the project", lineNo);
                        continue;
                    }
                    std::error_code e;
                    if (fs::exists(dir / path, e) || fs::exists(luaDir / path, e) || fs::exists(dir / "scripts" / path, e) || fs::exists(dir / "assets" / path, e)) continue;
                    sink.add(Severity::Warning, "H030", rel, "\"" + path + "\" is not in the project", lineNo);
                }
            }
        }
    }

    // R7: a link inside the project that leads out of it, and a game.json that points out of it.
    for (const std::string& link : linksLeavingTheProject(dir)) sink.add(Severity::Warning, "H032", link, "this link leads outside the project, so the game would read files that a bake does not carry");
    if (report.isProject) {
        std::string text;
        if (readText(manifest, text)) {
            const json j = json::parse(text, nullptr, false);
            if (!j.is_discarded()) {
                std::function<void(const json&, const std::string&)> walk = [&](const json& v, const std::string& where) {
                    if (v.is_string()) {
                        const std::string t = v.get<std::string>();
                        const bool drive = t.size() > 2 && std::isalpha(static_cast<unsigned char>(t[0])) && t[1] == ':' && (t[2] == '/' || t[2] == '\\');
                        if (t.rfind("../", 0) == 0 || t.find("/../") != std::string::npos || (t.size() > 1 && t[0] == '/' && t.find(' ') == std::string::npos) || drive)
                            sink.add(Severity::Warning, "H033", "game.json", where + " is \"" + t + "\", a place outside the project");
                    } else if (v.is_array()) {
                        for (size_t i = 0; i < v.size(); ++i) walk(v[i], where + "[" + std::to_string(i) + "]");
                    } else if (v.is_object()) {
                        for (const auto& [k, child] : v.items()) walk(child, where.empty() ? k : where + "." + k);
                    }
                };
                walk(j, "");
            }
        }
    }

    // Assets nothing mentions.
    if (opt.unreferenced) {
        for (const AssetRecord& r : assets.records()) {
            if (r.kind == "script" || r.kind == "data") continue;
            if (r.path.rfind("assets/animations/", 0) == 0) continue; // an animation library: the game asks for its clips by name, so a fresh kit is not told to remove it
            const std::string file = lower(r.path.substr(r.path.rfind('/') == std::string::npos ? 0 : r.path.rfind('/') + 1));
            const std::string stem = file.substr(0, file.rfind('.'));
            if (words.count(file) || (stem.size() >= 3 && words.count(stem)) || words.count(r.id.str())) continue;
            sink.add(Severity::Info, "H040", r.path, "no script, scene or data file mentions it");
        }
    }

    // Keep the report beside the project when it has a .kke folder.
    if (opt.writeReport && fs::is_directory(project::kkeDir(dir), ec)) {
        std::ofstream(project::kkeDir(dir) / "health.json", std::ios::binary | std::ios::trunc) << report.toJson();
        std::ofstream(project::kkeDir(dir) / "health.md", std::ios::binary | std::ios::trunc) << report.toMarkdown();
        logEvent(dir, "health.checked", { { "errors", report.errors() }, { "warnings", report.warnings() }, { "assets", report.assets } });
    }
    return report;
}

} // namespace kke::project
