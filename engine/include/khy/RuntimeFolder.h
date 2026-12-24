#pragma once
// Where a program's shared files are: shaders/, assets/, ui/, scenes/ and
// the rest that the build copies for every game (docs/WHERE_IS_WHAT.md).
//
// In a build tree the programs sit in folders by kind (bin/editor/,
// bin/games/, bin/demos/, bin/tools/, bin/tests/, bin/benchmark/) and share
// one bin/runtime/ folder. In a download, or in an older flat build, the
// files are next to the program. Both work from anywhere: a double-click, a
// terminal in any folder, a desktop launcher.
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace khy {

// The folder with the shared files, ending in a separator like
// SDL_GetBasePath(), whose answer it starts from: the program's own folder
// if it has compiled shaders, else <program>/../runtime/, else
// <program>/runtime/, else <program>/.. (a flat download's benchmark/
// folder). When none has them (Android unpacks its files
// elsewhere, the web preloads them) it is SDL_GetBasePath() itself.
// nullptr when even that is unknown. Use it wherever "next to the
// executable" means "with the game's files".
const char* runtimeBasePath();

// What runtimeBasePath() does, for a given program folder (tests).
std::string runtimeFolderFor(const std::string& programFolder);

// True when dir/shaders/ holds at least one .spv: the GLSL sources in the
// repository (engine/shaders/) don't count (BUG-093).
bool hasCompiledShaders(const std::filesystem::path& dir);

// The build tree's or download's top folder: the parent of runtime/ when
// the files are in a runtime/ folder, else the runtime folder itself.
// Programs are looked for under it by findProgram().
std::filesystem::path programsRoot();

// Another program of the engine by name ("khy_demo", "cloth_demo"; ".exe"
// is added on Windows): in <root>/editor, games, demos, tools, benchmark,
// tests, or <root> itself (a flat download). Empty when not found.
std::filesystem::path findProgram(const std::string& name);

// How a setting holds its path (anchorSettingPath).
enum class SettingPath {
    Whole,          // the whole value: KHY_LOG_FILE=run.log
    UnlessSwitch,   // a path, or "0"/"1" to switch it off/on: KHY_TEXTURE_CACHE=0
    AfterFrameColon,// "<frame>:<file>": KHY_LOD_DUMP=600:lod.txt
    AfterFrameComma,// "<frame>,<file>": KHY_TENNIS_POSEDUMP=120,pose.txt
    CaptureSuffix,  // "<file>[:<frames>][@<start>]": KHY_PROFILE=trace.json:300@60
};

// The value with its path made absolute from startDir, when the path is
// relative; anything else comes back as it was.
std::string anchorSettingPath(std::string_view value, SettingPath kind, const std::filesystem::path& startDir);

// Settings that name a file or folder, with relative examples in the docs
// (KHY_ASSETS_DIR=../packs, KHY_INPUT_RECORD=run.tape). A program that
// moves to its runtime folder first makes them absolute from the folder it
// was started in (Application), so they still mean what was typed.
// KHY_SHOTS carries its paths inside a list: give it absolute ones.
void anchorRelativePathSettings(const std::filesystem::path& startDir);

// True when this program is an exported game that must read ONLY its own folder (project isolation,
// docs/ISOLATION.md): the export puts a file called "isolated" in runtime/, and KHY_ISOLATE=1 turns it
// on for any program (tests). An isolated program ignores KHY_ASSETS_DIR, KHY_ANIMATIONS_DIR and the other
// asset-folder settings, KHY_ASSET_ROOT, and the walk up the folders above it: assets are found in its
// own runtime/ folder or not at all, so a friend's copy and yours load the same files.
bool isolatedProject();
// True only for an exported game (runtime/isolated is there): its folder is all it has, so it never looks for a
// The Python that runs the engine's own tools (File > Export Game, the AI assistant): the one a download carries in
// python/ beside the program folders (tools/packaging/python_runtime.py), else the PC's own ("python3", on Windows
// "python"). `programs` is the folder that holds editor/, games/, ...; "" for this program's.
std::string pythonProgram(const std::string& programs = {});

// project folder in a source tree it may sit inside.
bool isExportedGame();
// Whether this program may read `folder`, a folder of the source tree it was built from (its scripts while you develop), instead of its
// own copy: only a program that runs from its build tree, where the build wrote bin/.source-dir. In a download or an install that path is the
// build machine's: on another PC anyone may have made a folder there, and what lies in it is not ours.
bool sourceFolderUsable(const std::filesystem::path& folder);
// The rule behind it: `programs` (programsRoot()) holds a .source-dir that names a folder above `folder`, and `folder` is there.
bool builtFromSource(const std::filesystem::path& programs, const std::filesystem::path& folder);
// `from` and every folder above it, nearest first, without the drive's own root (C:\, /): there every account of a Windows PC may make
// folders, so what a program looks for above itself is not looked for there.
std::vector<std::filesystem::path> foldersAbove(const std::filesystem::path& from);
// "" for a program that is not an exported game; for one, a short name of its own folder ("export-1a2b3c4d"). The engine's disk caches
// (models, textures) of an exported game live under it, so a cache this PC made while developing, which remembers where it found
// textures (the global assets/), can never be read by an exported game: it starts with empty caches, as on a friend's PC.
std::string exportedCacheName();
// Whether the developer panels (Ctrl+` : Rigid body, Performance, Network, Scripts with the Lua console, the node/scene
// viewer) may open. Always in a development build; in an exported game only when the game opted in (game.json
// "debugTools": true makes the export write runtime/debug-tools). Default off. The editor never opens in an export.
bool debugToolsAllowed();
// True for an exported game whose export marked it a proof build: runtime/proof-build is there (build-setup/android/
// build_apk.py writes it into a private --cooked app whose --version-name starts with "proof", never into a --store one).
bool isProofExport();
// Whether the developer console (~, khy/modules/DevConsoleModule.h) runs, and with it KHY_SCENARIO: always in a development
// build that is not an export; in an export only when it is a proof build (isProofExport) AND this run sets KHY_DEV_CONSOLE=1
// (on a phone: adb shell am start ... --esa env KHY_DEV_CONSOLE=1). Never in a shipping build (dev::env reads nothing there)
// and never in a public or store export (no marker).
bool devConsoleAllowed();
// The rule behind devConsoleAllowed: `exported` (isExportedGame), `proofBuild` (isProofExport), `asked` (KHY_DEV_CONSOLE=1).
bool devConsoleAllowedFor(bool exported, bool proofBuild, bool asked);

// Sets an environment variable so that every reader sees it: std::getenv
// (the C runtime's copy, which SDL_setenv_unsafe does not change on
// Windows), SDL_getenv and child processes. Text is UTF-8.
void setEnvironment(const char* name, const std::string& value, bool overwrite = true);

// The folder of the project this program belongs to, where the editor keeps what it saves for it
// (editor_cloth.json, editor_hair.json): KHY_PROJECT_DIR when the project was opened from the
// Projects page or ./khy open, else the project in the engine's source folder whose program this
// is (./khy demo NAME runs it from the build tree). Empty when it has none (a program built
// outside the source tree, a shipped game).
std::filesystem::path currentProjectFolder();

} // namespace khy
