#include "khy/Isolation.h"
#include "khy/AssetIds.h"

#include "khy/ProjectHistory.h"

#include <nlohmann/json.hpp>

#include <cctype>
#include <algorithm>
#include <fstream>
#include <set>
#include <system_error>

namespace fs = std::filesystem;

namespace khy {

namespace assetids {

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool endsWith(const std::string& s, const char* suffix) {
    const std::string x = suffix;
    return s.size() >= x.size() && s.compare(s.size() - x.size(), x.size(), x) == 0;
}

// A data file (json, yaml) is an asset only inside a folder that holds assets, so game.json, editor_placed.json,
// things.json and the like stay plain configuration.
bool inAssetFolder(const std::string& relative) {
    static const std::set<std::string> folders = { "assets", "animation", "scenes", "levels", "prefabs", "ui", "sounds", "moods",
                                                   "materials", "effects", "models", "textures", "audio", "maps" };
    size_t start = 0;
    while (true) {
        const size_t slash = relative.find('/', start);
        if (slash == std::string::npos) return false;
        if (folders.count(lower(relative.substr(start, slash - start)))) return true;
        start = slash + 1;
    }
}

} // namespace

std::string kindOf(const std::string& relative) {
    const std::string name = lower(relative.substr(relative.rfind('/') == std::string::npos ? 0 : relative.rfind('/') + 1));
    if (name.empty() || name[0] == '.') return "";
    if (endsWith(name, ".meta") || endsWith(name, ".kkb")) return "";
    if (endsWith(name, ".scene.json") || endsWith(name, ".scene.yml") || endsWith(name, ".scene.yaml")) return "scene";
    if (endsWith(name, ".level.json")) return "level";
    if (endsWith(name, ".prefab.json")) return "prefab";
    const size_t dot = name.rfind('.');
    if (dot == std::string::npos) return "";
    const std::string ext = name.substr(dot);
    static const std::set<std::string> models = { ".glb", ".gltf", ".fbx", ".obj", ".vox", ".kkmesh" };
    static const std::set<std::string> images = { ".png", ".jpg", ".jpeg", ".tga", ".bmp", ".webp", ".ktx2", ".aseprite", ".ase", ".svg", ".hdr", ".exr" };
    static const std::set<std::string> sounds = { ".wav", ".ogg", ".flac", ".mp3", ".opus" };
    static const std::set<std::string> fonts = { ".ttf", ".otf", ".woff", ".woff2" };
    if (models.count(ext)) return "model";
    if (images.count(ext)) return "image";
    if (sounds.count(ext)) return "sound";
    if (fonts.count(ext)) return "font";
    if (ext == ".webm") return "video";
    if (ext == ".lua") return "script";
    if (ext == ".rml" || ext == ".rcss") return "ui";
    if (ext == ".json" || ext == ".yml" || ext == ".yaml") return inAssetFolder(relative) ? "data" : "";
    return "";
}

bool skipFolder(const std::string& name) {
    if (name.empty() || name[0] == '.') return true; // .git .khy .cache
    static const std::set<std::string> skipped = { "build", "bin", "obj", "node_modules", "logs", "out" };
    return skipped.count(lower(name)) > 0;
}

fs::path sidecarOf(const fs::path& asset) {
    fs::path p = asset;
    p += ".meta";
    return p;
}

std::optional<Uuid> read(const fs::path& asset, bool* damaged) {
    if (damaged) *damaged = false;
    std::error_code ec;
    const fs::path side = sidecarOf(asset);
    if (!fs::exists(side, ec)) return std::nullopt;
    std::ifstream in(side, std::ios::binary);
    const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
    if (j.is_object() && j.contains("uuid") && j["uuid"].is_string())
        if (auto id = Uuid::parse(j["uuid"].get<std::string>())) return id;
    if (damaged) *damaged = true;
    return std::nullopt;
}

bool write(const fs::path& asset, const Uuid& id, std::string* error) {
    nlohmann::json j;
    j["format"] = "khy.meta";
    j["version"] = 1;
    j["uuid"] = id.str();
    const fs::path side = sidecarOf(asset);
    fs::path tmp = side;
    tmp += ".tmp";
    {
        khy::isolation::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (error) *error = "cannot write " + side.string();
            return false;
        }
        out << j.dump(2) << "\n";
        if (!out) {
            if (error) *error = "cannot write " + side.string();
            return false;
        }
    }
    std::error_code ec;
    khy::isolation::rename(tmp, side, ec);
    if (ec) {
        fs::remove(tmp, ec);
        if (error) *error = "cannot write " + side.string();
        return false;
    }
    return true;
}

} // namespace assetids

// ----------------------------------------------------------------------------------------------- AssetRegistry

AssetScanReport AssetRegistry::scan(const fs::path& projectDir, bool create) {
    AssetScanReport report;
    m_root = projectDir;
    m_records.clear();
    m_byId.clear();
    m_byPath.clear();

    struct Found {
        std::string path;
        fs::file_time_type time;
    };
    std::vector<Found> found;
    std::set<std::string> metas;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(projectDir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        const fs::path& p = it->path();
        if (it->is_directory(ec)) {
            if (assetids::skipFolder(p.filename().string())) it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(ec)) continue;
        const std::string rel = fs::relative(p, projectDir, ec).generic_string();
        if (p.extension() == ".meta") {
            metas.insert(rel);
            continue;
        }
        if (assetids::kindOf(rel).empty()) continue;
        found.push_back({ rel, fs::last_write_time(p, ec) });
    }
    std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.path < b.path; });

    std::map<Uuid, std::vector<size_t>> sharing; // id -> indices into m_records
    for (const Found& f : found) {
        ++report.files;
        const fs::path abs = projectDir / f.path;
        bool damaged = false;
        std::optional<Uuid> id = assetids::read(abs, &damaged);
        metas.erase(f.path + ".meta");
        if (!id && (create || damaged)) {
            if (!create) continue;
            const Uuid fresh = Uuid::make();
            if (assetids::write(abs, fresh)) {
                id = fresh;
                damaged ? ++report.repaired : ++report.created;
            } else {
                report.unwritable.push_back(f.path);
                continue;
            }
        }
        if (!id) continue;
        m_records.push_back({ *id, f.path, assetids::kindOf(f.path) });
        sharing[*id].push_back(m_records.size() - 1);
    }

    // Two files with one id: a copy made outside the engine. The oldest keeps it (it is the original).
    for (auto& [id, list] : sharing) {
        if (list.size() < 2) continue;
        std::sort(list.begin(), list.end(), [&](size_t a, size_t b) {
            std::error_code e;
            const auto ta = fs::last_write_time(projectDir / m_records[a].path, e);
            const auto tb = fs::last_write_time(projectDir / m_records[b].path, e);
            return ta != tb ? ta < tb : m_records[a].path < m_records[b].path;
        });
        AssetScanReport::Duplicate dup;
        dup.id = id.str();
        dup.keptBy = m_records[list[0]].path;
        for (size_t k = 1; k < list.size(); ++k) {
            AssetRecord& r = m_records[list[k]];
            dup.reissued.push_back(r.path);
            if (!create) continue; // read-only: reported, ids stay shared
            const Uuid fresh = Uuid::make();
            if (assetids::write(projectDir / r.path, fresh)) r.id = fresh;
            else report.unwritable.push_back(r.path);
        }
        report.duplicates.push_back(std::move(dup));
    }

    for (const std::string& m : metas) report.orphans.push_back(m);
    index();
    if (create && (report.created || report.repaired || !report.duplicates.empty()))
        project::logEvent(projectDir, "assets.scanned", { { "assets", report.files }, { "created", report.created }, { "repaired", report.repaired }, { "duplicates", report.duplicates.size() } });
    return report;
}

void AssetRegistry::index() {
    m_byId.clear();
    m_byPath.clear();
    for (size_t i = 0; i < m_records.size(); ++i) {
        m_byId.emplace(m_records[i].id, i);
        m_byPath[m_records[i].path] = i;
    }
}

const AssetRecord* AssetRegistry::find(const Uuid& id) const {
    const auto it = m_byId.find(id);
    return it == m_byId.end() ? nullptr : &m_records[it->second];
}

const AssetRecord* AssetRegistry::find(const std::string& id) const {
    const auto parsed = Uuid::parse(id);
    return parsed ? find(*parsed) : nullptr;
}

const AssetRecord* AssetRegistry::findPath(const std::string& relative) const {
    const auto it = m_byPath.find(relative);
    return it == m_byPath.end() ? nullptr : &m_records[it->second];
}

std::optional<Uuid> AssetRegistry::idOf(const std::string& relative, bool create) {
    if (const AssetRecord* r = findPath(relative)) return r->id;
    const std::string kind = assetids::kindOf(relative);
    std::error_code ec;
    if (kind.empty() || !fs::is_regular_file(m_root / relative, ec)) return std::nullopt;
    std::optional<Uuid> id = assetids::read(m_root / relative);
    if (!id) {
        if (!create) return std::nullopt;
        const Uuid fresh = Uuid::make();
        if (!assetids::write(m_root / relative, fresh)) return std::nullopt;
        id = fresh;
    }
    m_records.push_back({ *id, relative, kind });
    index();
    return id;
}

bool AssetRegistry::move(const std::string& from, const std::string& to, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    std::error_code ec;
    const fs::path src = m_root / from, dst = m_root / to;
    if (!fs::is_regular_file(src, ec)) return fail(from + " is not a file");
    if (fs::exists(dst, ec)) return fail(to + " already exists");
    if (assetids::kindOf(to).empty() && !assetids::kindOf(from).empty())
        return fail(to + " would no longer be an asset (its file type): the id could not stay with it");
    // Make sure the id exists first so it moves along.
    const std::optional<Uuid> id = idOf(from, true);
    if (dst.has_parent_path()) khy::isolation::makeFolders(dst.parent_path(), ec);
    khy::isolation::rename(src, dst, ec);
    if (ec) return fail("cannot move " + from + ": " + ec.message());
    if (id) {
        khy::isolation::rename(assetids::sidecarOf(src), assetids::sidecarOf(dst), ec);
        if (ec) { // put the file back rather than leave it without its id
            std::error_code undo;
            khy::isolation::rename(dst, src, undo);
            return fail("cannot move the .meta of " + from + ": " + ec.message());
        }
        for (AssetRecord& r : m_records)
            if (r.path == from) { r.path = to; r.kind = assetids::kindOf(to); }
        index();
        project::logEvent(m_root, "asset.moved", { { "id", id->str() }, { "from", from }, { "to", to } });
    }
    return true;
}

} // namespace khy
