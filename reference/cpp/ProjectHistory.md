# khy/ProjectHistory.h

ProjectHistory: what happened in a project, and best-effort time travel (task 233, docs/PROJECT_REGISTRY.md).

- `bool logEvent(const std::filesystem::path& projectDir, const std::string& event, const nlohmann::json& fields)`: Adds one line to history.jsonl: {"t": now, "event": event, ...fields}. Makes `.khy/` (with its project.json) when the folder can be written; false when it cannot (never an error for the caller: history is a convenience).
- `std::vector<nlohmann::json> readHistory(const std::filesystem::path& projectDir, size_t count = 0)`: The last `count` lines (0: all), oldest first. Damaged lines are skipped.
- `bool wanted(const std::string& relative)`: True for a file history keeps: a text source inside the project, not in a hidden or build folder.
- `struct Version`: One file as it was.
- `bool keep(const std::filesystem::path& projectDir, const std::string& relative, const std::string& why)`: Keeps the file's current content (skipped when it is not wanted, missing, or the same as the last kept version). True when a new version was kept.
- `std::vector<Version> versions(const std::filesystem::path& projectDir, const std::string& relative = {})`: Every kept version of a file (or of all files when `relative` is empty), oldest first.
- `bool contentOf(const std::filesystem::path& projectDir, const Version& v, std::string& out)`: The text of a kept version; false when the content is gone.
- `[[nodiscard]] bool restore(const std::filesystem::path& projectDir, const Version& v, std::string* error = nullptr)`: Puts a file back as it was in `v`: its current content is kept first ("before restore"). False and why on failure.
- `struct LostPart`: One thing that was inside a JSON file (a placed model under "added", a light, a brush) and is gone from it now.
- `std::vector<LostPart> lostParts(const std::filesystem::path& projectDir, const std::string& relative, size_t limit = 200)`: What the file had in some kept version, one level down inside its top-level objects, and has no longer. Newest version wins per thing; at most `limit`. Empty for a file that is not JSON.
- `[[nodiscard]] bool restorePart(const std::filesystem::path& projectDir, const std::string& relative, const std::string& pointer, std::string* error = nullptr, const std::string& fromTime = {})`: Puts one such thing back into the current file, leaving the rest of the file as it is (the file is kept first, "before restore"). False and why when no kept version has it or the file cannot be read or written. `fromTime` (a LostPart/changedParts time) names the version to take it from and puts every section's copy of the thing back, even where the file still has one (a moved thing); empty = the newest version that has it, and only what is missing comes back.
- `std::vector<LostPart> changedParts(const std::filesystem::path& projectDir, const std::string& relative, size_t limit = 200)`: Things the file still has but a kept version had differently (a moved model, a recoloured light): the pointer of the first section holding it and the newest version that differs. One thing = one row; at most `limit`. Empty for a file that is not JSON.
- `struct Point`: A named point in time for the whole project: every wanted file, by hash.
- `std::string takePoint(const std::filesystem::path& projectDir, const std::string& label)`: Keeps every wanted file of the project now and writes the point's list. Returns its id ("" when nothing could be kept).
- `std::vector<Point> points(const std::filesystem::path& projectDir)`: every point kept, by id
- `struct PointDiff`: What putting the project back to a point would change: files that differ, files the point has that are gone now, and files made since (listed, never deleted).
- `bool diffPoint(const std::filesystem::path& projectDir, const std::string& pointId, PointDiff& out, std::string* error = nullptr)`: Fills `out` with what restoring the point would change; false and why when there is no such point.
- `int restorePoint(const std::filesystem::path& projectDir, const std::string& pointId, std::string* error = nullptr)`: Restores the files that changed or went missing (each one kept first); files made since stay. Returns how many files were put back.
- `struct Kept`: One of them.
- `std::filesystem::path folder(const std::filesystem::path& projectDir)`: The folder they are in.
- `std::vector<Kept> read(const std::filesystem::path& projectDir)`: The list. The file comes with the project, so with anyone's project: an entry whose kept text is not in the folder itself, or whose code file is not in the project, is left out (and said in the log), so that Open and Discard touch nothing else.
- `bool write(const std::filesystem::path& projectDir, const std::vector<Kept>& kept)`: Writes the list (empty: takes it away). False when it could not be written.
- `std::vector<Kept> drop(const std::filesystem::path& projectDir, std::vector<Kept> kept, size_t which)`: Lets one go: takes its text away and writes the list without it, which it returns.
