#pragma once

// Isolation: the runtime guard behind "a game reads only its own folder" (R7, docs/ISOLATION.md).
//
// Every art, sound and animation file goes through cooked::readAssetFile; that function asks this guard first.
// A file is allowed when it lies inside the project's own folder or the engine's runtime folder (the shared
// basics the build copied in: that is the only exception). Anything else is an offender.
//
//   Off     the default in the development tree: nothing is checked.
//   Audit   KHY_ISOLATE_AUDIT=<report file> : the read still happens, each offender is logged once and written
//           to the report (one path per line). tools/project/isolation_audit.py runs every game this way.
//   Strict  an isolated program (an exported game, or KHY_ISOLATE=1): the read is refused, so the game
//           fails loudly instead of loading a file only this PC has.

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>
#include <system_error>

namespace khy::isolation {

// How strictly reads are checked (see above).
enum class Mode { Off, Audit, Strict };

// True when `path` lies inside one of `allowed` (compared lexically after making both absolute: no symlink games).
bool inside(const std::filesystem::path& path, const std::vector<std::filesystem::path>& allowed);

// Sets mode, allowed folders and report file by hand (tests). reset() goes back to what the environment says.
void configure(Mode mode, std::vector<std::filesystem::path> allowed, const std::string& reportFile = {});
void reset();

// Folders the engine itself reads and writes outside any project (its pipeline cache): never a leak, always allowed.
std::vector<std::filesystem::path> engineFolders();

// The mode in force now.
Mode mode();

// Asked by cooked::readAssetFile before it opens a file. False (and `why`) only in Strict mode for an offender.
bool check(const std::string& path, std::string* why = nullptr);

// Where an editor Save may write (R7: the editor writes only into the open project). `asked` is what the person typed
// or a panel chose: a path relative to the project, or a full path. Returns the full path inside `project`, or an
// empty path (and `why`, in plain words) when there is no project or the path leads outside it, for example into the
// program's own samples/ folder. A file opened from outside the project is saved as a copy with saveCopyIn().
std::filesystem::path saveTarget(const std::filesystem::path& project, const std::string& asked, std::string* why = nullptr);

// The place inside `project` where a file opened from outside it (a shipped sample) is kept when it is saved:
// <project>/<folder>/<its file name>. Opening a sample never changes the sample.
std::filesystem::path saveCopyIn(const std::filesystem::path& project, const std::string& folder, const std::filesystem::path& opened);

// Every offender seen so far (each path once), in the order they were read.
std::vector<std::string> offenders();

// ---------------------------------------------------------------- writes (R7: the editor writes only into the open project)
//
// The editor arms the write guard with the open project (guardWrites). From then on every write that goes through
// isolation::ofstream, makeFolders or checkWrite must land inside the project, or in the user's own folders (the
// editor's settings and layouts, the engine's cache, the temp folder), or in a folder allowed by name
// (allowWritesIn). Anything else, the program's own folder (samples/, runtime/) above all, is refused: the write does
// not happen, the reason is logged once as a warning and kept in refusedWrites(). A game never arms it, so for a game
// nothing changes. Every editor panel and every file format the editor saves writes this way (the test
// IsolationWrites.NoRawWritersInTheEditor keeps it so).

// Arms the guard for `project` (empty: no project is open, so only the user's own folders may be written).
void guardWrites(const std::filesystem::path& project);
// Also allows writes under `folder`: a file the person named on the command line (KHY_EDITOR_DUMP), a new project
// being made, a folder picked in a dialog.
void allowWritesIn(const std::filesystem::path& folder);
// Disarms the guard and forgets the allowed folders and refusals (tests).
void unguardWrites();
// True while the guard is armed.
[[nodiscard]] bool writesGuarded();
// The project the guard was armed with (empty when none or not armed).
std::filesystem::path guardedProject();
// Asked before a write. True when the guard is not armed or `file` lies in an allowed folder.
bool checkWrite(const std::filesystem::path& file, std::string* why = nullptr);
// Every refused write so far (each path once), in order.
std::vector<std::string> refusedWrites();
// std::filesystem::create_directories through the guard: a refused folder is not made (ec says permission denied).
// True when the folder is there afterwards (made now, or there already); false with ec set otherwise.
bool makeFolders(const std::filesystem::path& folder, std::error_code& ec);

// std::filesystem::rename through the guard: both ends are checked (a file moved out of the project is a write too).
bool rename(const std::filesystem::path& from, const std::filesystem::path& to, std::error_code& ec);
// std::filesystem::copy_file through the guard: `to` is checked.
bool copyFile(const std::filesystem::path& from, const std::filesystem::path& to, std::error_code& ec);
// The same with copy options (overwrite_existing...).
bool copyFile(const std::filesystem::path& from, const std::filesystem::path& to, std::filesystem::copy_options options, std::error_code& ec);

// Saves a whole file or leaves it as it was: written next to it (<file>.tmp), checked once the text has left memory, then
// moved over it. A full disk or a crash halfway leaves the old file whole and the caller hears of it: a stream opened on
// the file itself empties it first, and says it is fine while a small text still waits in memory (code review R7). Every
// save of somebody's work goes through here. The folder must exist (makeFolders). False with why in `error`.
[[nodiscard]] bool saveWhole(const std::filesystem::path& file, std::string_view text, std::string* error = nullptr);
// The same without asking the write guard: for what a game or a server keeps for itself (settings, access list, scripts
// changed in the game), wherever that is.
[[nodiscard]] bool replaceWhole(const std::filesystem::path& file, std::string_view text, std::string* error = nullptr);

// A drop-in std::ofstream for every file the editor saves: it asks checkWrite() first and, when the guard refuses,
// does not open (the stream is in its failed state, so the caller's "could not write" path runs).
class ofstream : public std::ofstream {
public:
    ofstream() = default;
    // Opens `file` for writing unless the guard refuses it.
    template <class Path>
    explicit ofstream(const Path& file, std::ios_base::openmode openMode = std::ios_base::out) {
        open(file, openMode);
    }
    // The same for a stream made first and opened later.
    template <class Path>
    void open(const Path& file, std::ios_base::openmode openMode = std::ios_base::out) {
        const std::filesystem::path& p = file; // the path the guard checks (a string becomes one, a path is not copied)
        if (checkWrite(p)) std::ofstream::open(p, openMode);
        else setstate(std::ios_base::failbit);
    }
};

// A drop-in std::ifstream for the files a game reads (data, levels, moods, scenes, scripts, UI pages...): it asks check()
// first and, when the guard refuses, does not open the file (the stream is simply in its failed state, as for a missing
// file). Same constructor arguments: a path, string or C string and the open mode.
class ifstream : public std::ifstream {
public:
    ifstream() = default;
    // Opens `file` unless the isolation guard refuses it.
    template <class Path>
    explicit ifstream(const Path& file, std::ios_base::openmode openMode = std::ios_base::in) {
        const std::filesystem::path& p = file;
        if (check(p.string())) open(p, openMode);
        else setstate(std::ios_base::failbit);
    }
};

} // namespace khy::isolation
