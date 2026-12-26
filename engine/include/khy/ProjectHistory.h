#pragma once

// ProjectHistory: what happened in a project, and best-effort time travel (task 233,
// docs/PROJECT_REGISTRY.md).
//
//   .khy/history.jsonl          one JSON object per line: {"t":"2026-11-25T00:12:03Z","event":"asset.moved",...}
//   .khy/snapshots/             copies of small text files (scripts, levels, scenes, UI, data), by content
//
// Git stays the real backup: history here is for the engine, the editor and AI helpers to answer "what
// changed, and when?" in a folder that is not under git, and to get one file back after a bad edit.
// What it keeps is text only (the sources of a game), up to a size limit; models, pictures and sounds
// are not copied. Restoring first keeps the file as it is now, so a restore can be undone.

#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace khy::project {

// Adds one line to history.jsonl: {"t": now, "event": event, ...fields}. Makes `.khy/` (with its project.json) when the folder
// can be written; false when it cannot (never an error for the caller: history is a convenience).
bool logEvent(const std::filesystem::path& projectDir, const std::string& event, const nlohmann::json& fields);
// The last `count` lines (0: all), oldest first. Damaged lines are skipped.
std::vector<nlohmann::json> readHistory(const std::filesystem::path& projectDir, size_t count = 0);

namespace snapshots {

// Which files are copied: text sources up to this size.
constexpr uintmax_t kMaxFileBytes = 2u * 1024u * 1024u;
// True for a file history keeps: a text source inside the project, not in a hidden or build folder.
bool wanted(const std::string& relative);

// One file as it was.
struct Version {
    std::string time;   // when it was kept
    std::string path;   // inside the project
    std::string hash;   // content id (32 hex)
    uintmax_t size = 0;
    std::string why;    // "before save", "before restore", ...
};

// Keeps the file's current content (skipped when it is not wanted, missing, or the same as the last kept version).
// True when a new version was kept.
bool keep(const std::filesystem::path& projectDir, const std::string& relative, const std::string& why);
// Every kept version of a file (or of all files when `relative` is empty), oldest first.
std::vector<Version> versions(const std::filesystem::path& projectDir, const std::string& relative = {});
// The text of a kept version; false when the content is gone.
bool contentOf(const std::filesystem::path& projectDir, const Version& v, std::string& out);
// Puts a file back as it was in `v`: its current content is kept first ("before restore"). False and why on failure.
[[nodiscard]] bool restore(const std::filesystem::path& projectDir, const Version& v, std::string* error = nullptr);

// One thing that was inside a JSON file (a placed model under "added", a light, a brush) and is gone from it now.
struct LostPart {
    std::string pointer; // JSON pointer inside the file: "/added/Crate_3"
    std::string time;    // the kept version it was last seen in
};
// What the file had in some kept version, one level down inside its top-level objects, and has no longer. Newest version
// wins per thing; at most `limit`. Empty for a file that is not JSON.
std::vector<LostPart> lostParts(const std::filesystem::path& projectDir, const std::string& relative, size_t limit = 200);
// Puts one such thing back into the current file, leaving the rest of the file as it is (the file is kept first, "before restore").
// False and why when no kept version has it or the file cannot be read or written.
// `fromTime` (a LostPart/changedParts time) names the version to take it from and puts every section's copy of the thing back, even
// where the file still has one (a moved thing); empty = the newest version that has it, and only what is missing comes back.
[[nodiscard]] bool restorePart(const std::filesystem::path& projectDir, const std::string& relative, const std::string& pointer, std::string* error = nullptr, const std::string& fromTime = {});
// Things the file still has but a kept version had differently (a moved model, a recoloured light): the pointer of the first section
// holding it and the newest version that differs. One thing = one row; at most `limit`. Empty for a file that is not JSON.
std::vector<LostPart> changedParts(const std::filesystem::path& projectDir, const std::string& relative, size_t limit = 200);

// A named point in time for the whole project: every wanted file, by hash.
struct Point {
    std::string id;     // "20261125T001203Z"
    std::string time;
    std::string label;
    size_t files = 0;
};
// Keeps every wanted file of the project now and writes the point's list. Returns its id ("" when nothing could be kept).
std::string takePoint(const std::filesystem::path& projectDir, const std::string& label);
std::vector<Point> points(const std::filesystem::path& projectDir); // every point kept, by id
// What putting the project back to a point would change: files that differ, files the point has that are gone now,
// and files made since (listed, never deleted).
struct PointDiff {
    std::vector<std::string> changed, missing, added;
};
// Fills `out` with what restoring the point would change; false and why when there is no such point.
bool diffPoint(const std::filesystem::path& projectDir, const std::string& pointId, PointDiff& out, std::string* error = nullptr);
// Restores the files that changed or went missing (each one kept first); files made since stay. Returns how many files were put back.
int restorePoint(const std::filesystem::path& projectDir, const std::string& pointId, std::string* error = nullptr);

} // namespace snapshots

// Code edits that were not saved when the editor closed (G151): each text in .khy/unsaved/<file>, the list in unsaved.json there.
namespace unsaved {

// One of them.
struct Kept {
    std::string path; // the code file it belongs to, in full; always inside the project
    std::string file; // the kept text's name in .khy/unsaved, never a path
    std::string when; // "2026-11-28 15:40"
};

// The folder they are in.
std::filesystem::path folder(const std::filesystem::path& projectDir);
// The list. The file comes with the project, so with anyone's project: an entry whose kept text is not in the folder itself, or whose
// code file is not in the project, is left out (and said in the log), so that Open and Discard touch nothing else.
std::vector<Kept> read(const std::filesystem::path& projectDir);
// Writes the list (empty: takes it away). False when it could not be written.
bool write(const std::filesystem::path& projectDir, const std::vector<Kept>& kept);
// Lets one go: takes its text away and writes the list without it, which it returns.
std::vector<Kept> drop(const std::filesystem::path& projectDir, std::vector<Kept> kept, size_t which);

} // namespace unsaved

} // namespace khy::project
