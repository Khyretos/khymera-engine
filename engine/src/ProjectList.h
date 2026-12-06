#pragma once

// Every demo and game as a project (task 227): what the editor's Projects
// page lists and opens. The same rules as ./khy projects
// (tools/agent/khy_agent.py): a project is a folder in demos/ or games/ with
// a game.json or a CMakeLists.txt; its program is the khy_add_game() target
// in that CMakeLists.txt, built into bin/demos/ or bin/games/. A project
// written only in Lua names the program it runs in with game.json's "host"
// (two_d_demo: "starter_game"); it runs there with KHY_SCRIPTS_DIR set to its
// scripts/ folder. A project with neither is a library (tag "library",
// command_kit): other projects build it in, there is nothing to open.

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace khy::platform {
class Process;
}

namespace khy::projects {

struct Project {
    std::string name;  // the folder's name: climb_race, cloth_demo
    std::string kind;  // "demo" or "game"
    std::string title; // game.json's title, else the name
    std::string description;
    std::vector<std::string> tags;
    std::string target;           // the program's name (khy_add_game, else game.json's "host"), "" when it has none
    std::filesystem::path scripts;// a Lua-only project's scripts/ folder (KHY_SCRIPTS_DIR), empty otherwise
    bool library = false;         // no program of its own: other projects build it in
    std::filesystem::path dir;    // the project's folder
    std::filesystem::path program;// the built program, empty when it is not built
    std::filesystem::path icon;   // game.json's "icon" (a picture in the folder), empty when it has none
    // A game made from a process diagram (docs/PROCESS.md, task 209h): its process.gpmn.json, empty when it has none;
    // whether the diagram can be finished, and else its first problem in plain words.
    std::filesystem::path process;
    bool processOk = false;
    std::string processProblem;
};

// The engine's source folder: KHY_REPO, else the first folder up from `from`
// (the programs' folder) that holds demos/, games/ and engine/include/khy/. Empty when none.
// A package without a source folder: its install/ payload (or the install folder above bin/). Empty when none.
std::filesystem::path findRepo(const std::filesystem::path& from);
// The folder the editor's AI assistant runs in: one with tools/agent/khy_assistant.py. KHY_REPO when it has them, else
// findRepo(programs) when it has them, else the first folder up from `programs` that has them itself or in install/ (a
// download's payload, an install whose games/ were moved), else the same from `project`. No environment variable is needed in an install or a download.
// Empty when none has them; `looked` then lists the places tried (for the message).
std::filesystem::path findAgentTools(const std::filesystem::path& programs, const std::filesystem::path& project,
                                     std::vector<std::filesystem::path>* looked = nullptr);
// The khy_add_game() target a CMakeLists.txt names ("${GAME_NAME}" read from its set()), or "".
std::string targetOf(const std::string& cmakeText);
// Every project under `repo`, demos then games, by name; `programs` is the bin/ folder.
std::vector<Project> list(const std::filesystem::path& repo, const std::filesystem::path& programs);
// The mini-game launcher's list (docs/plans/gpmn.md section 8): the projects made from a process diagram, those that
// can be finished first, then by title. A broken one stays in the list with its problem, so its maker can fix it.
std::vector<Project> processGames(const std::vector<Project>& all);
// Reads a project's process.gpmn.json into p.process, p.processOk and p.processProblem (nothing when it has none).
void readProcess(Project& p);

// The project a folder is (or the project a file is in): any folder with a game.json, inside the engine's games/ and
// demos/ or anywhere else. One without a program of its own runs in the program its game.json's "host" names, else in
// the starter game (Lua only). nullopt and why when the folder is not a game.
std::optional<Project> projectAt(const std::filesystem::path& folder, const std::filesystem::path& programs, std::string* why = nullptr);

// Which project File > Export Game starts on, as an index into `list`: the project that is open (`open`), else the one
// exported last (`last`). A project outside the engine's games/ and demos/ (any folder with a game.json) is added at the
// front of `list`. -1 when neither is a game that can be exported: the window then asks, it never takes another game.
int exportChoice(std::vector<Project>& list, const std::filesystem::path& open, const std::filesystem::path& last, const std::filesystem::path& programs);

// The folder this program was started with, as its first argument ("" when none, or when it is not a folder): how
// "Open with Khymera Engine" on a folder (the file manager's right-click, docs/INSTALL.md) and dropping a folder on the
// editor's program reach the start screen.
std::string folderArgument();

// True when this program was started as the editor (bin/editor/khy_editor, the menu entry, the desktop icon), not as a
// game: it then shows the start screen when no project was named.
bool startedAsEditor();

// The projects opened last, newest first (the start screen's Recent list): kept as a JSON list of folders in `file`.
// Folders that are gone are left out.
std::vector<std::filesystem::path> readRecent(const std::filesystem::path& file);
// Puts `folder` first in that list (at most 12 kept), with the time it was opened.
void addRecent(const std::filesystem::path& file, const std::filesystem::path& folder);
// The same list with when each was opened (seconds since 1970; 0 for an entry written before times were kept).
struct Opened {
    std::filesystem::path folder;
    long long when = 0;
};
std::vector<Opened> readOpened(const std::filesystem::path& file);
// Takes `folder` out of that list (the launcher's Remove from list); its files stay.
void removeRecent(const std::filesystem::path& file, const std::filesystem::path& folder);
// "just now", "5 minutes ago", "yesterday", "3 days ago", "12 Nov 2026" ("" for 0).
std::string ago(long long when, long long now);

// The launcher's project folders (Kees 2026-11-24: "you set the folder where your projects will live"): each is a
// folder that holds games, one per subfolder, read again every time the launcher shows. Kept in `file` as JSON
// {"folders": [...], "hidden": [...]}. When the file is missing: the folder new games go to (myProjectsFolder) and,
// next to the engine's source, its games/ and demos/.
struct LauncherPrefs {
    std::vector<std::filesystem::path> folders;
    std::vector<std::filesystem::path> hidden; // games taken off the list (Remove from list): their files stay
};
LauncherPrefs readLauncher(const std::filesystem::path& file, const std::filesystem::path& repo);
void writeLauncher(const std::filesystem::path& file, const LauncherPrefs& prefs);
// Where a beginner's games go unless they pick another folder: "Kreative Kompas Projects" in their Documents
// (Windows, macOS) or home folder (Linux). Not made until the first game is.
std::filesystem::path myProjectsFolder();
// Every game in a project folder: the folder itself when it is one, else each subfolder with a game.json (or a
// CMakeLists.txt in the engine's games/ and demos/), by title. A subfolder of "demos" is a demo.
std::vector<Project> scan(const std::filesystem::path& folder, const std::filesystem::path& programs);

// A new game's folder name from what a person typed as its name: "My Space Game!" -> "my_space_game".
std::string folderNameOf(const std::string& title);
// The other way: "my_game" -> "My Game" (a title for a folder that has none).
std::string titleOf(const std::string& name);
// Why `folder`/`name` can't be made ("" when it can): the same name rules as nameProblem, and nothing there yet.
std::string nameProblemIn(const std::filesystem::path& folder, const std::string& name);
// A starter kit (kits/<name>/, kits/README.md): what a new project starts with. Blank (nothing), 3D base (the
// character and the stairs world), 2D base (a tile level and a hero).
struct Kit {
    std::string name;  // its folder: "blank", "3d_base", "2d_base"
    std::string title; // "3D base"
    std::string description;
    std::filesystem::path dir;
    int order = 0;
    bool own = false; // one this person made (File > Export as Starter Kit), in ownKitsFolder()
};
// Where this person's own starter kits go (File > Export as Starter Kit...): KHY_USER_KITS when set, else the user data
// folder's kits/ (~/.local/share/KreativeKompas/kits/ on Linux). Empty when neither can be made.
std::filesystem::path ownKitsFolder();
// The engine's kits, in their order (Blank first), then this person's own kits (ownKitsFolder()). An own kit never
// hides an engine kit of the same name.
std::vector<Kit> kits(const std::filesystem::path& repo);
// Saves `project` as a starter kit in `intoFolder` (ownKitsFolder()), named after `title` ("My Shooter" ->
// my_shooter/): every file of the project but its game.json, README.md, hidden folders (.khy, .git) and build
// outputs (AssetIds' skipFolder), listed in kit.json's "include"; its game.json's modules, packs, tags and mood in the
// kit's game.json. An earlier kit of the same name in that folder is replaced. False and why when it can't (no title,
// a name an engine kit has, nothing to save). `made` is the kit's folder.
bool exportKit(const std::filesystem::path& repo, const std::filesystem::path& project, const std::filesystem::path& intoFolder,
               const std::string& title, const std::string& description, std::filesystem::path* made, std::string* error);
// Adds a kit to a project: copies its files (never over a file the project has) and joins its game.json into the
// project's ("modules", "packs" and "tags" joined, "kits" notes it). An engine kit (kits/<name>/) first, else one of this
// person's own (ownKitsFolder()/<name>/). The editor's File > Import Starter Kit... and New
// project. False and why when it can't.
bool applyKit(const std::filesystem::path& repo, const std::string& kit, const std::filesystem::path& project, std::string* error);

// Makes <folder>/<name> as a Lua game (no compiler needed: it runs in the starter game's program, game.json "host"),
// titled `title`, started from `kit` ("blank" when empty). The launcher's New project. False and why when it can't.
bool makeIn(const std::filesystem::path& repo, const std::filesystem::path& folder, const std::string& name, const std::string& title,
            const std::string& kit, std::string* error);

// A game that came with the engine (the Showcase, the demos): inside the engine's games/ or demos/ (its source folder
// or its download's payload, findRepo(programs)), or inside the program's own folder. Saving there changes the
// engine's own files, so the editor offers "Make my own copy" first.
bool shippedProject(const std::filesystem::path& folder, const std::filesystem::path& programs);
// Copies a game that came with the engine into `intoFolder` (myProjectsFolder() for a beginner) as "<name>_copy"
// (then _copy_2, ...), so it can be changed and saved. Its C++ (src/, CMakeLists.txt) and the engine's notes
// (.khy/, build folders) stay behind; its scripts come from `scriptsNow` (the folder the running game reads, which
// for a compiled game holds every script it uses) when given. A game with a program of its own then runs in that
// program (game.json "host"), and its title says "(my copy)". The copy's folder, or nullopt and why.
std::optional<std::filesystem::path> makeOwnCopy(const Project& from, const std::filesystem::path& scriptsNow,
                                                 const std::filesystem::path& intoFolder, std::string* error);

// What a download user opens when they open a game that came with the engine (b60 download test: Starter Game opened
// inside the download and wrote its log there): their own copy in `intoFolder`, made the first time (game.json
// "copiedFrom" names the original) and the same copy every time after. nullopt: open it where it is (not one of the
// engine's games, or the engine's own source folder, where a developer changes them on purpose); *made says a new copy
// was made; an empty path with *error when the copy failed.
std::optional<std::filesystem::path> userCopyToOpen(const Project& p, const std::filesystem::path& programs,
                                                    const std::filesystem::path& intoFolder, bool* made, std::string* error);

// Changes one text value of a project's game.json ("title", "description"), keeping the rest as it was.
bool setManifestText(const std::filesystem::path& dir, const std::string& key, const std::string& value, std::string* error);
// Copies a picture into the project as icon.<ext> and names it in game.json's "icon": the launcher's card, the
// window and the exported program's icon.
bool setIcon(const std::filesystem::path& dir, const std::filesystem::path& picture, std::string* error);

// What a file is, by extension (the same groups as ./khy project): scripts, code, data, ui, docs,
// models, animations (a model file in an animations/ folder too), textures, sounds, shaders, other.
std::string kindOf(const std::filesystem::path& file);
// A project's files counted by kind, most first.
std::vector<std::pair<std::string, int>> countFiles(const std::filesystem::path& dir);

// The scripts folder the project runs: its own (project.dir/scripts) whenever it has one, also for a compiled game whose
// program was built from another folder (a copy of a C++ game ran, and saved into, the original's scripts: b41 mouse test).
std::filesystem::path scriptsToRun(const Project& project);

// Starts the project's program with the editor open and the live link on
// (KHY_EDITOR=1, KHY_LIVE=1, KHY_PROJECT_DIR, and KHY_SCRIPTS_DIR = scriptsToRun),
// on its own, in its folder.
// False and why when it isn't built or can't start.
bool open(const Project& project, std::string* error);

// Opens the launcher in a new window (the editor's File > Projects...): this program again, started as the editor with
// no project. False and why when it can't start.
bool openLauncher(std::string* error);
// This program again on the same project, as it was started (the assistant's "Restart the editor now?"): call it right
// before closing this window. `livePort`: the live link's port to answer on again (0: as it was asked for).
bool reopen(const std::filesystem::path& projectDir, uint16_t livePort, std::string* error);

// Why `name` can't be a new game's name ("" when it can): lower-case letters, digits and _, starting with a
// letter, not taken by a folder in games/ or demos/ (the same rules as tools/new_game.cmake).
std::string nameProblem(const std::filesystem::path& repo, const std::string& name);
// Makes games/<name> from games/template with tools/new_game.cmake (cmake -P, as ./khy new and tools/new_game do).
// False and why when the name is wrong or cmake fails. Build it next: ./khy build <name>.
bool make(const std::filesystem::path& repo, const std::string& name, std::string* error);

// The build folder a project's program is built in: KHY_BUILD, else the one `programs` (its bin/ folder) is in, when it
// has a CMakeCache.txt. Empty in an install without the engine's source: there only Lua games run (in the starter game).
std::filesystem::path buildFolder(const std::filesystem::path& programs);

// Builds one project's program in the background, as ./khy build NAME does (cmake --build <build> --target <target>):
// the start screen's Build button, Open on a project that is not built, and Export. Poll it each frame.
class BuildJob {
public:
    // nullptr and why when there is nothing to build with (an install, no target) or cmake can't start.
    static std::unique_ptr<BuildJob> start(const Project& project, const std::filesystem::path& programs, std::string* error);
    ~BuildJob();
    BuildJob(const BuildJob&) = delete;
    BuildJob& operator=(const BuildJob&) = delete;
    // Reads what the compiler printed so far; true once it has ended (ok() then says how).
    bool poll();
    bool done() const { return m_done; }
    bool ok() const { return m_done && m_code == 0; }
    const std::string& target() const { return m_target; }
    const std::string& output() const { return m_output; } // everything it printed
    // For a progress bar: ninja's "[42/310]" as 42/310 (0..1), -1 before the first step.
    float progress() const { return m_progress; }
    // The last line it printed, or the first error ("file:line: error: ...") once it failed.
    std::string status() const;

private:
    BuildJob() = default;
    std::unique_ptr<platform::Process> m_process;
    std::string m_target, m_output, m_line;
    float m_progress = -1.0f;
    bool m_done = false;
    int m_code = -1;
};

} // namespace khy::projects
