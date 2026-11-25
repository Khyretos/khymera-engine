#pragma once

// ProjectRegistry: the hidden `.kke/` folder every project keeps (tasks 234 and 233,
// docs/PROJECT_REGISTRY.md).
//
//   <project>/.kke/project.json     the project's own UUID, its name, who made it   (commit it)
//   <project>/.kke/history.jsonl    what happened, one JSON object per line          (commit it)
//   <project>/.kke/health.json/.md  the last Project Analyzer report                 (not committed)
//   <project>/.kke/snapshots/       copies of small text files for time travel       (not committed)
//   <project>/.kke/.gitignore       keeps the two uncommitted ones out of git
//
// Git stays the real backup. This folder is for the engine, the editor and AI helpers: it
// says what a project is, what changed and whether it is healthy, even in a folder that is
// not a git repository. Everything here can be deleted; the engine writes it again.

#include "kke/Uuid.h"

#include <nlohmann/json_fwd.hpp>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace kke::project {

// <project>/.kke
std::filesystem::path kkeDir(const std::filesystem::path& projectDir);

// What `.kke/project.json` holds.
struct Info {
    Uuid id;
    std::string name;     // the folder's name when it was made
    std::string engine;   // kEngineName when it was made
    std::string created;  // ISO 8601, UTC
};

// Reads project.json; nullopt when there is none or it is damaged.
[[nodiscard]] std::optional<Info> readInfo(const std::filesystem::path& projectDir);
// True when the folder is the build tree or the download the program runs from, or inside it (programsRoot()): shared files that no project owns.
// The registry, the history and the snapshots are never written there (R7): a project keeps them in its own folder.
bool insideProgramFiles(const std::filesystem::path& folder);
// Reads it, or makes it (and the .gitignore beside it). nullopt and why when the folder cannot be written, or is the program's own files (insideProgramFiles).
[[nodiscard]] std::optional<Info> ensureInfo(const std::filesystem::path& projectDir, std::string* error = nullptr);
// The project's id: the file's, or nil when there is no file (`create` makes one).
Uuid idOf(const std::filesystem::path& projectDir, bool create);

// Now, as "2026-11-25T00:12:03Z".
std::string nowIso();

} // namespace kke::project
