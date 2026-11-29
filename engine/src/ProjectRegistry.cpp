#include "khy/ProjectRegistry.h"

#include "khy/EngineName.h"
#include "khy/RuntimeFolder.h"

#include <nlohmann/json.hpp>

#include <chrono>
#include <ctime>
#include <fstream>
#include <system_error>

namespace fs = std::filesystem;

namespace khy::project {

fs::path khyDir(const fs::path& projectDir) { return projectDir / ".khy"; }

std::string nowIso() {
    // determinism: ok (timestamp for the registry history file)
    const std::time_t t = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &t);
#else
    gmtime_r(&t, &utc);
#endif
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &utc);
    return buf;
}

std::optional<Info> readInfo(const fs::path& projectDir) {
    std::ifstream in(khyDir(projectDir) / "project.json", std::ios::binary);
    if (!in) return std::nullopt;
    const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
    if (!j.is_object() || !j.contains("uuid") || !j["uuid"].is_string()) return std::nullopt;
    const auto id = Uuid::parse(j["uuid"].get<std::string>());
    if (!id) return std::nullopt;
    Info info;
    info.id = *id;
    auto text = [&](const char* key) { return j.contains(key) && j[key].is_string() ? j[key].get<std::string>() : std::string(); };
    info.name = text("name");
    info.engine = text("engine");
    info.created = text("created");
    return info;
}

bool insideProgramFiles(const fs::path& folder) {
    std::error_code ec;
    const fs::path root = programsRoot();
    if (root.empty() || folder.empty()) return false;
    const fs::path r = fs::weakly_canonical(root, ec);
    const fs::path f = fs::weakly_canonical(folder, ec);
    if (r.empty() || f.empty()) return false;
    const fs::path rel = f.lexically_relative(r);
    return !rel.empty() && *rel.begin() != "..";
}

void moveOldFolder(const fs::path& projectDir) {
    // Projects made before the engine was renamed (2026-11-29) keep their id, history and snapshots in ".kke": moved once
    // to ".khy" (a move, not a second name: nothing reads ".kke" after it).
    std::error_code ec;
    const fs::path old = projectDir / ".kke";
    if (fs::is_directory(old, ec) && !fs::exists(khyDir(projectDir), ec)) fs::rename(old, khyDir(projectDir), ec);
}

std::optional<Info> ensureInfo(const fs::path& projectDir, std::string* error) {
    moveOldFolder(projectDir);
    if (auto have = readInfo(projectDir)) return have;
    if (insideProgramFiles(projectDir)) {
        if (error) *error = projectDir.string() + " is the program's own files, not a project: its id, history and snapshots are not kept there";
        return std::nullopt;
    }
    std::error_code ec;
    const fs::path dir = khyDir(projectDir);
    fs::create_directories(dir, ec);
    if (ec) {
        if (error) *error = "cannot make " + dir.string() + ": " + ec.message();
        return std::nullopt;
    }
    Info info;
    info.id = Uuid::make();
    info.name = fs::weakly_canonical(projectDir, ec).filename().string();
    info.engine = kEngineName;
    info.created = nowIso();
    nlohmann::json j;
    j["format"] = "khy.project";
    j["version"] = 1;
    j["uuid"] = info.id.str();
    j["name"] = info.name;
    j["engine"] = info.engine;
    j["created"] = info.created;
    const fs::path file = dir / "project.json";
    const fs::path tmp = dir / "project.json.tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << j.dump(2) << "\n";
        if (!out) {
            if (error) *error = "cannot write " + file.string();
            return std::nullopt;
        }
    }
    fs::rename(tmp, file, ec);
    if (ec) {
        if (error) *error = "cannot write " + file.string() + ": " + ec.message();
        return std::nullopt;
    }
    if (!fs::exists(dir / ".gitignore", ec)) {
        std::ofstream ig(dir / ".gitignore", std::ios::binary);
        ig << "# Rebuilt by the engine: not part of the project.\nhealth.json\nhealth.md\nsnapshots/\n*.tmp\n";
    }
    return info;
}

Uuid idOf(const fs::path& projectDir, bool create) {
    if (auto info = create ? ensureInfo(projectDir) : readInfo(projectDir)) return info->id;
    return {};
}

} // namespace khy::project
