# khy/Isolation.h

Isolation: the runtime guard behind "a game reads only its own folder" (R7, docs/ISOLATION.md).

- `enum class Mode`: How strictly reads are checked (see above).
- `bool inside(const std::filesystem::path& path, const std::vector<std::filesystem::path>& allowed)`: True when `path` lies inside one of `allowed` (compared lexically after making both absolute: no symlink games).
- `void configure(Mode mode, std::vector<std::filesystem::path> allowed, const std::string& reportFile = {})`: Sets mode, allowed folders and report file by hand (tests). reset() goes back to what the environment says.
- `void reset()`: 
- `std::vector<std::filesystem::path> engineFolders()`: Folders the engine itself reads and writes outside any project (its pipeline cache): never a leak, always allowed.
- `Mode mode()`: The mode in force now.
- `bool check(const std::string& path, std::string* why = nullptr)`: Asked by cooked::readAssetFile before it opens a file. False (and `why`) only in Strict mode for an offender.
- `std::filesystem::path saveTarget(const std::filesystem::path& project, const std::string& asked, std::string* why = nullptr)`: Where an editor Save may write (R7: the editor writes only into the open project). `asked` is what the person typed or a panel chose: a path relative to the project, or a full path. Returns the full path inside `project`, or an empty path (and `why`, in plain words) when there is no project or the path leads outside it, for example into the program's own samples/ folder. A file opened from outside the project is saved as a copy with saveCopyIn().
- `std::filesystem::path saveCopyIn(const std::filesystem::path& project, const std::string& folder, const std::filesystem::path& opened)`: The place inside `project` where a file opened from outside it (a shipped sample) is kept when it is saved: <project>/<folder>/<its file name>. Opening a sample never changes the sample.
- `std::vector<std::string> offenders()`: Every offender seen so far (each path once), in the order they were read.
- `void guardWrites(const std::filesystem::path& project)`: Arms the guard for `project` (empty: no project is open, so only the user's own folders may be written).
- `void allowWritesIn(const std::filesystem::path& folder)`: Also allows writes under `folder`: a file the person named on the command line (KHY_EDITOR_DUMP), a new project being made, a folder picked in a dialog.
- `void unguardWrites()`: Disarms the guard and forgets the allowed folders and refusals (tests).
- `[[nodiscard]] bool writesGuarded()`: True while the guard is armed.
- `std::filesystem::path guardedProject()`: The project the guard was armed with (empty when none or not armed).
- `bool checkWrite(const std::filesystem::path& file, std::string* why = nullptr)`: Asked before a write. True when the guard is not armed or `file` lies in an allowed folder.
- `std::vector<std::string> refusedWrites()`: Every refused write so far (each path once), in order.
- `bool makeFolders(const std::filesystem::path& folder, std::error_code& ec)`: std::filesystem::create_directories through the guard: a refused folder is not made (ec says permission denied). True when the folder is there afterwards (made now, or there already); false with ec set otherwise.
- `bool rename(const std::filesystem::path& from, const std::filesystem::path& to, std::error_code& ec)`: std::filesystem::rename through the guard: both ends are checked (a file moved out of the project is a write too).
- `bool copyFile(const std::filesystem::path& from, const std::filesystem::path& to, std::error_code& ec)`: std::filesystem::copy_file through the guard: `to` is checked.
- `bool copyFile(const std::filesystem::path& from, const std::filesystem::path& to, std::filesystem::copy_options options, std::error_code& ec)`: The same with copy options (overwrite_existing...).
- `[[nodiscard]] bool saveWhole(const std::filesystem::path& file, std::string_view text, std::string* error = nullptr)`: Saves a whole file or leaves it as it was: written next to it (<file>.tmp), checked once the text has left memory, then moved over it. A full disk or a crash halfway leaves the old file whole and the caller hears of it: a stream opened on the file itself empties it first, and says it is fine while a small text still waits in memory (code review R7). Every save of somebody's work goes through here. The folder must exist (makeFolders). False with why in `error`.
- `[[nodiscard]] bool replaceWhole(const std::filesystem::path& file, std::string_view text, std::string* error = nullptr)`: The same without asking the write guard: for what a game or a server keeps for itself (settings, access list, scripts changed in the game), wherever that is.
- `class ofstream : public std::ofstream`: A drop-in std::ofstream for every file the editor saves: it asks checkWrite() first and, when the guard refuses, does not open (the stream is in its failed state, so the caller's "could not write" path runs).
- `void open(const Path& file, std::ios_base::openmode openMode = std::ios_base::out)`: The same for a stream made first and opened later.
- `class ifstream : public std::ifstream`: A drop-in std::ifstream for the files a game reads (data, levels, moods, scenes, scripts, UI pages...): it asks check() first and, when the guard refuses, does not open the file (the stream is simply in its failed state, as for a missing file). Same constructor arguments: a path, string or C string and the open mode.
