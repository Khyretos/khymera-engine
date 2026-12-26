// The agent tools' C++ side (task 227, docs/AGENT_TOOLS.md): the project list
// the editor's Projects page shows (engine/src/ProjectList.h) and the live
// link's socket and requests (engine/src/live/LiveServer.h,
// engine/src/modules/LiveLinkModule.h).

#include "TestEnv.h"
#include "../engine/src/ExportStatus.h"
#include "../engine/src/ProjectList.h"
#include "khy/GameManifest.h"
#include "khy/RuntimeFolder.h"
#include "../engine/src/live/LiveServer.h"
#include "../engine/src/modules/LiveLinkModule.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <thread>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

using namespace khy;
namespace fs = std::filesystem;

namespace {

void write(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

std::string readAll(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

struct TempRepo {
    fs::path root = khy_test::tempRoot() / ("khy_projects_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    TempRepo() {
        fs::create_directories(root / "engine" / "include" / "khy");
        fs::create_directories(root / "bin" / "engine"); // a build folder has demos/, games/ and engine/ too: not the repo
        fs::create_directories(root / "bin" / "demos");
        write(root / "demos" / "cloth_demo" / "game.json", R"({"id":"a","title":"Cloth and Hair","description":"Capes.","tags":["demo","cloth"]})");
        write(root / "demos" / "cloth_demo" / "CMakeLists.txt", "khy_add_game(cloth_demo main.cpp)\n");
        write(root / "demos" / "cloth_demo" / "README.md", "# Cloth\n");
        write(root / "games" / "my_game" / "CMakeLists.txt", "set(GAME_NAME my_game)\nkhy_add_game(${GAME_NAME} main.cpp)\n");
        write(root / "games" / "my_game" / "scripts" / "main.lua", "print('hi')\n");
        write(root / "games" / "my_game" / "animations" / "Walk.fbx", "x");
        write(root / "games" / "my_game" / "models" / "Knight.fbx", "x");
        write(root / "games" / "not_a_project" / "notes.txt", "no game.json, no CMakeLists.txt");
        write(root / "games" / "lua_game" / "game.json", R"({"id":"l","title":"Lua only","host":"my_game"})");
        write(root / "games" / "lua_game" / "scripts" / "main.lua", "print('lua')\n");
        write(root / "games" / "kit" / "game.json", R"({"id":"k","title":"Kit","tags":["library"]})");
        write(root / "bin" / "games" / "my_game", "#!/bin/sh\n");
    }
    ~TempRepo() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
};

#if defined(_WIN32)
using Socket = SOCKET;
using SendSize = int; // what ::send takes as a length here
void closeSocket(Socket s) { closesocket(s); }
#else
using Socket = int;
using SendSize = size_t;
void closeSocket(Socket s) { ::close(s); }
#endif
// Sending to a server that hung up is an error here, not a signal that ends the tests.
#if defined(MSG_NOSIGNAL)
constexpr int kNoSignal = MSG_NOSIGNAL;
#else
constexpr int kNoSignal = 0;
#endif

Socket connectTo(uint16_t port) {
    Socket s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    EXPECT_EQ(::connect(s, reinterpret_cast<const sockaddr*>(&a), sizeof a), 0);
    return s;
}

} // namespace

TEST(Projects, ListsDemosThenGamesWithTheirPrograms) {
    TempRepo repo;
    const auto list = projects::list(repo.root, repo.root / "bin");
    ASSERT_EQ(list.size(), 4u); // not_a_project has neither file
    EXPECT_EQ(list[0].name, "cloth_demo");
    EXPECT_EQ(list[0].kind, "demo");
    EXPECT_EQ(list[0].title, "Cloth and Hair");
    EXPECT_EQ(list[0].tags.size(), 2u);
    EXPECT_TRUE(list[0].program.empty()); // not built
    EXPECT_EQ(list[1].name, "kit"); // games by name: kit, lua_game, my_game
    EXPECT_TRUE(list[1].library);
    EXPECT_TRUE(list[1].target.empty());
    EXPECT_EQ(list[2].name, "lua_game");
    EXPECT_EQ(list[2].target, "my_game"); // Lua only: runs in its host with its scripts/
    EXPECT_EQ(list[2].scripts, repo.root / "games" / "lua_game" / "scripts");
    EXPECT_FALSE(list[2].library);
    EXPECT_EQ(list[3].name, "my_game");
    EXPECT_EQ(list[3].title, "my_game"); // no game.json: its name
    EXPECT_EQ(list[3].target, "my_game");
#if !defined(_WIN32)
    EXPECT_EQ(list[3].program, repo.root / "bin" / "games" / "my_game");
    EXPECT_EQ(list[2].program, list[3].program);
#endif
    std::string error;
    EXPECT_FALSE(projects::open(list[0], &error));
    EXPECT_NE(error.find("not built"), std::string::npos);
    EXPECT_FALSE(projects::open(list[1], &error));
    EXPECT_NE(error.find("library"), std::string::npos);
}

TEST(Projects, ExportStartsOnTheOpenProjectThenTheLastOneNeverAnother) {
    TempRepo repo;
    const fs::path programs = repo.root / "bin";
    auto all = projects::list(repo.root, programs);
    const size_t listed = all.size();
    // The open project wins over the last exported one.
    int pick = projects::exportChoice(all, repo.root / "games" / "lua_game", repo.root / "games" / "my_game", programs);
    ASSERT_GE(pick, 0);
    EXPECT_EQ(all[size_t(pick)].name, "lua_game");
    // Nothing open, or a library open: the last exported one.
    pick = projects::exportChoice(all, {}, repo.root / "games" / "my_game", programs);
    ASSERT_GE(pick, 0);
    EXPECT_EQ(all[size_t(pick)].name, "my_game");
    pick = projects::exportChoice(all, repo.root / "games" / "kit", repo.root / "games" / "my_game", programs);
    ASSERT_GE(pick, 0);
    EXPECT_EQ(all[size_t(pick)].name, "my_game");
    // Neither: no choice, not the first game of the list.
    EXPECT_EQ(projects::exportChoice(all, {}, {}, programs), -1);
    EXPECT_EQ(projects::exportChoice(all, repo.root / "gone", {}, programs), -1);
    EXPECT_EQ(all.size(), listed);
    // A project outside the engine's folders is added to the list and chosen.
    const fs::path outside = repo.root / "elsewhere" / "uitest_export";
    fs::create_directories(outside / "scripts");
    std::ofstream(outside / "game.json") << R"({"title":"UI test export","host":"my_game"})";
    std::ofstream(outside / "scripts" / "main.lua") << "print('hi')\n";
    pick = projects::exportChoice(all, outside, repo.root / "games" / "my_game", programs);
    ASSERT_EQ(pick, 0);
    EXPECT_EQ(all.size(), listed + 1);
    EXPECT_EQ(all[0].name, "uitest_export");
    EXPECT_EQ(all[0].target, "my_game");
    EXPECT_FALSE(all[0].scripts.empty());
}

TEST(ExportStatus, ARunAlwaysSaysWhatItIsDoingAndAFailureSaysWhy) {
    namespace st = khy::exportstatus;
    EXPECT_EQ(st::running("copying 12 files", 4.2, 0.5), "Exporting... 4 s: copying 12 files");
    const std::string quiet = st::running("recording which art starter_game opens", 140.0, 135.0);
    EXPECT_NE(quiet.find("still working: nothing new for 135 s"), std::string::npos);
    EXPECT_EQ(st::running("", 1.0, 1.0), "Exporting... 1 s");
    const std::vector<std::string> head = { "export uitest (starter_game) for host" };
    EXPECT_NE(st::failure(127, head).find("Python 3 was not found"), std::string::npos);
    EXPECT_NE(st::failure(9009, head).find("Python 3 was not found"), std::string::npos);
    EXPECT_NE(st::failure(2, head).find("without saying why (code 2)"), std::string::npos);
    auto with = head;
    with.push_back("== uitest for this-pc");
    with.push_back("export: uitest for this-pc failed: there are no programs in /x to export");
    with.push_back("{\"ok\": false}");
    EXPECT_EQ(st::failure(1, with), "Nothing was exported: uitest for this-pc failed: there are no programs in /x to export");
    auto crashed = head;
    crashed.push_back("Traceback (most recent call last):");
    crashed.push_back("PermissionError: [Errno 13] Permission denied");
    crashed.push_back("");
    EXPECT_EQ(st::failure(1, crashed), "Nothing was exported (code 1): PermissionError: [Errno 13] Permission denied");
}

TEST(ExportStatus, TheToolsWarningsAreShownWithTheResults) {
    namespace st = khy::exportstatus;
    EXPECT_EQ(st::warning("!! NO LEVEL YET: make one"), "NO LEVEL YET: make one");
    EXPECT_EQ(st::warning("!! WITHOUT ITS ART: 3 models\r"), "WITHOUT ITS ART: 3 models"); // Windows line ends
    EXPECT_EQ(st::warning("  copying 12 files"), "");
    EXPECT_EQ(st::warning("!!"), "");
}

TEST(ExportStatus, SaysWhyTheGameWillBeSilent) {
    namespace st = khy::exportstatus;
    EXPECT_EQ(st::soundNote(true, true, true), ""); // the library's sounds go in
    EXPECT_NE(st::soundNote(true, false, true).find("tick Include assets"), std::string::npos);
    EXPECT_NE(st::soundNote(false, false, true).find("can't pack"), std::string::npos);
    EXPECT_NE(st::soundNote(true, true, false).find("no sound library"), std::string::npos);
}

TEST(ExportStatus, ADownloadOffersOnlyThisKindOfPc) {
    namespace st = khy::exportstatus;
    for (const char* target : { "host", "linux", "windows", "android", "appimage", "msi", "web" })
        EXPECT_EQ(st::unavailableHere(target, true, "linux"), "") << target; // a source checkout builds them all
    EXPECT_EQ(st::unavailableHere("host", false, "linux"), "");
    EXPECT_EQ(st::unavailableHere("linux", false, "linux"), "");
    EXPECT_EQ(st::unavailableHere("windows", false, "windows"), "");
    for (const char* target : { "windows", "android", "appimage", "msi", "web" })
        EXPECT_NE(st::unavailableHere(target, false, "linux").find("built from its source"), std::string::npos) << target;
    EXPECT_EQ(st::unavailableHere("", false, "linux"), ""); // not supported anywhere: its own reason
}

TEST(ExportStatus, IncludeAssetsWorksOnlyWhereTheArtCanBeCooked) {
    namespace st = khy::exportstatus;
    TempRepo repo;
    const fs::path play = repo.root / "play";
    fs::create_directories(play / "tools");
    EXPECT_TRUE(st::canCookArt(true, play, repo.root));   // a source checkout builds the cooker with the games
    EXPECT_FALSE(st::canCookArt(false, play, repo.root)); // a download leaves it out
    fs::create_directories(repo.root / "build-docker" / "linux" / "bin" / "tools");
    std::ofstream(repo.root / "build-docker" / "linux" / "bin" / "tools" / "khy_cook") << "x";
    EXPECT_TRUE(st::canCookArt(false, play, repo.root)); // a container build of the checkout has it
    fs::remove(repo.root / "build-docker" / "linux" / "bin" / "tools" / "khy_cook");
    std::ofstream(play / "tools" / "khy_cook.exe") << "x";
    EXPECT_TRUE(st::canCookArt(false, play, repo.root));
}

TEST(Projects, ANewGameNeedsAFreeLowerCaseName) {
    TempRepo repo;
    EXPECT_EQ(projects::nameProblem(repo.root, "my_racer2"), "");
    EXPECT_NE(projects::nameProblem(repo.root, ""), "");
    EXPECT_NE(projects::nameProblem(repo.root, "2fast"), "");
    EXPECT_NE(projects::nameProblem(repo.root, "My Game"), "");
    EXPECT_NE(projects::nameProblem(repo.root, "../evil"), "");
    EXPECT_NE(projects::nameProblem(repo.root, "my_game"), ""); // already in games/
    std::string error;
    EXPECT_FALSE(projects::make(repo.root, "Bad-Name", &error));
    EXPECT_FALSE(error.empty());
}

TEST(Projects, FindsTheRepoFromAFolderInsideIt) {
    TempRepo repo;
    EXPECT_EQ(projects::findRepo(repo.root / "bin" / "games"), repo.root);
}

// An install's games/template is what New project copies ("Starter Game"), not one of the person's games.
TEST(Projects, AnInstallDoesNotListItsStarterTemplate) {
    const fs::path root = khy_test::tempRoot() / "khy_projects_installed";
    fs::remove_all(root);
    write(root / ".khy-install", "{}");
    write(root / "games" / "template" / "game.json", R"({"id":"t","title":"Starter Game"})");
    write(root / "games" / "mine" / "game.json", R"({"id":"m","title":"Mine"})");
    const auto list = projects::scan(root / "games", root / "bin");
    ASSERT_EQ(list.size(), 1u);
    EXPECT_EQ(list[0].name, "mine");
    // Anywhere else, a folder that happens to be called template is a game like any other.
    write(root / "elsewhere" / "games" / "template" / "game.json", R"({"id":"e","title":"My template"})");
    EXPECT_EQ(projects::scan(root / "elsewhere" / "games", root / "bin").size(), 1u);
    fs::remove_all(root);
}

TEST(Projects, AnyGameFolderOpensEvenOutsideTheEngine) {
    TempRepo repo;
    // In the engine's games/: the same project the list has.
    auto p = projects::projectAt(repo.root / "games" / "lua_game", repo.root / "bin");
    if (!p) FAIL() << "nothing there";
    EXPECT_EQ(p->target, "my_game");
    // A file inside a game opens the game it is in.
    p = projects::projectAt(repo.root / "games" / "lua_game" / "scripts" / "main.lua", repo.root / "bin");
    if (!p) FAIL() << "nothing there";
    EXPECT_EQ(p->name, "lua_game");
    // A game.json anywhere, naming no program: it runs in the starter game, with its own scripts/.
    write(repo.root / "elsewhere" / "my_own" / "game.json", R"({"id":"o","title":"My own"})");
    p = projects::projectAt(repo.root / "elsewhere" / "my_own", repo.root / "bin");
    if (!p) FAIL() << "nothing there";
    EXPECT_EQ(p->title, "My own");
    EXPECT_EQ(p->target, "starter_game");
    EXPECT_EQ(p->scripts, fs::weakly_canonical(repo.root / "elsewhere" / "my_own") / "scripts");
    // Not a game: why.
    std::string why;
    EXPECT_FALSE(projects::projectAt(repo.root / "games" / "not_a_project", repo.root / "bin", &why).has_value());
    EXPECT_NE(why.find("game.json"), std::string::npos);
}

TEST(Projects, AnInstallIsTheEnginesFolderToo) {
    TempRepo repo;
    const fs::path install = repo.root / "installed";
    write(install / "games" / "template" / "game.json", "{}");
    write(install / ".khy-install", "{}");
    fs::create_directories(install / "bin" / "editor");
    EXPECT_EQ(projects::findRepo(install / "bin" / "editor"), install);
}

TEST(Projects, ABuildFolderElsewhereFindsItsSourceThroughTheCMakeCache) {
    TempRepo repo;
    const fs::path build = khy_test::tempRoot() / ("khy_build_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    write(build / "CMakeCache.txt", "# cache\nCMAKE_HOME_DIRECTORY:INTERNAL=" + repo.root.string() + "\n");
    fs::create_directories(build / "bin" / "editor");
    EXPECT_EQ(projects::findRepo(build / "bin" / "editor"), repo.root);
    std::error_code ec;
    fs::remove_all(build, ec);
}

TEST(Projects, APackageFindsItsBundledGamesNextToThePrograms) {
    // A download's folder: the programs (editor/, games/ with the built games) and the installer's payload in install/,
    // no source folder and no KHY_REPO (coordinator 2026-11-25: a packaged editor listed "0 games").
    const fs::path pkg = khy_test::tempRoot() / ("khy_pkg_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(pkg / "editor");
    write(pkg / "games" / "climb_race", "program");
    write(pkg / "install" / "games" / "climb_race" / "game.json", "{}");
    write(pkg / "install" / "AGENT-RULES.md", "rules");
    EXPECT_EQ(projects::findRepo(pkg / "editor"), pkg / "install");
    // install_layout.py's own layout: the programs in bin/, the games beside it.
    const fs::path out = khy_test::tempRoot() / ("khy_out_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(out / "bin" / "editor");
    write(out / "games" / "template" / "game.json", "{}");
    write(out / "AGENT-RULES.md", "rules");
    EXPECT_EQ(projects::findRepo(out / "bin" / "editor"), out);
    std::error_code ec;
    fs::remove_all(pkg, ec);
    fs::remove_all(out, ec);
}

// The assistant's tools are found from where the editor is, with no KHY_REPO (Kees's PC 2026-12-01: an installed editor
// said "the engine's tools were not found next to this program"): an install whose games/ moved, a download with its
// install/ payload, and the game's folder as a last way in.
TEST(Projects, TheAssistantsToolsAreFoundFromTheEditorsOwnFolder) {
    const auto unique = [](const char* what) {
        return khy_test::tempRoot() / (std::string(what) + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    };
    const char* had = std::getenv("KHY_REPO");
    const std::string keep = had ? had : "";
#ifdef _WIN32
    _putenv_s("KHY_REPO", "");
#else
    unsetenv("KHY_REPO");
#endif
    // An install: tools/ beside bin/, no games/ (a person moved them), so it is no "repo".
    const fs::path install = unique("khy_inst_");
    fs::create_directories(install / "bin" / "editor");
    write(install / "tools" / "agent" / "khy_assistant.py", "# tool");
    EXPECT_EQ(projects::findAgentTools(install / "bin" / "editor", {}), install);
    // A download: editor/ and the payload in install/.
    const fs::path pkg = unique("khy_dl_");
    fs::create_directories(pkg / "editor");
    write(pkg / "install" / "tools" / "agent" / "khy_assistant.py", "# tool");
    EXPECT_EQ(projects::findAgentTools(pkg / "editor", {}), pkg / "install");
    // An editor copied on its own: not found from it, but from the game's folder inside an install.
    const fs::path alone = unique("khy_alone_");
    fs::create_directories(alone / "editor");
    std::vector<fs::path> looked;
    EXPECT_TRUE(projects::findAgentTools(alone / "editor", {}, &looked).empty());
    EXPECT_FALSE(looked.empty()) << "it says where it looked";
    fs::create_directories(install / "games" / "mine");
    EXPECT_EQ(projects::findAgentTools(alone / "editor", install / "games" / "mine"), install);
    std::error_code ec;
    for (const fs::path& d : { install, pkg, alone }) fs::remove_all(d, ec);
    if (had) {
#ifdef _WIN32
        _putenv_s("KHY_REPO", keep.c_str());
#else
        setenv("KHY_REPO", keep.c_str(), 1);
#endif
    }
}

TEST(Projects, RecentProjectsNewestFirst) {
    TempRepo repo;
    const fs::path file = repo.root / "prefs" / "recent.json";
    EXPECT_TRUE(projects::readRecent(file).empty());
    projects::addRecent(file, repo.root / "games" / "my_game");
    projects::addRecent(file, repo.root / "games" / "lua_game");
    projects::addRecent(file, repo.root / "games" / "my_game"); // again: to the front, once
    const auto recent = projects::readRecent(file);
    ASSERT_EQ(recent.size(), 2u);
    EXPECT_EQ(recent[0].filename(), "my_game");
    EXPECT_EQ(recent[1].filename(), "lua_game");
    fs::remove_all(repo.root / "games" / "lua_game"); // gone: left out
    EXPECT_EQ(projects::readRecent(file).size(), 1u);
}

// The launcher (Kees 2026-11-24 20:58): project folders, cards, New project with a name, properties.
TEST(Projects, LauncherFoldersScanAndNewProject) {
    TempRepo repo;
    write(repo.root / "games" / "template" / "game.json", R"({"id":"local.starter_game","title":"Starter Game","modules":["Scripts"]})");
    write(repo.root / "games" / "template" / "scripts" / "main.lua", "print('start')\n");
    write(repo.root / "games" / "template" / "src" / "main.cpp", "int main() {}\n");
    write(repo.root / "games" / "template" / "CMakeLists.txt", "set(GAME_NAME starter_game)\nkhy_add_game(${GAME_NAME} src/main.cpp)\n");
    const fs::path prefs = repo.root / "prefs" / "launcher.json";
    // No file yet: the beginner's folder, then the engine's games and demos.
    projects::LauncherPrefs lp = projects::readLauncher(prefs, repo.root);
    ASSERT_EQ(lp.folders.size(), 3u);
    EXPECT_EQ(lp.folders[0], projects::myProjectsFolder());
    EXPECT_EQ(lp.folders[1], repo.root / "games");
    // The engine's games/: C++ games and Lua games, not the template; a library is one too.
    const auto games = projects::scan(repo.root / "games", repo.root / "bin");
    std::vector<std::string> names;
    names.reserve(games.size());
    for (const auto& p : games) names.push_back(p.name);
    EXPECT_EQ(std::count(names.begin(), names.end(), "template"), 0);
    EXPECT_EQ(std::count(names.begin(), names.end(), "my_game"), 1);
    EXPECT_EQ(std::count(names.begin(), names.end(), "not_a_project"), 0);
    EXPECT_EQ(projects::scan(repo.root / "demos", repo.root / "bin").at(0).kind, "demo");

    // New project in a folder of your own: a name as typed, a folder name made from it, a Lua game.
    EXPECT_EQ(projects::folderNameOf("My Space Game!"), "my_space_game");
    EXPECT_EQ(projects::folderNameOf("  3D  Racer "), "3d_racer");
    EXPECT_EQ(projects::folderNameOf("\xC3\x9Cnicode kit"), "unicode_kit"); // Ü
    EXPECT_EQ(projects::folderNameOf("Stra\xC3\x9F\x65 \xE2\x9C\x93 ok"), "strasse_ok"); // ß, a check mark
    EXPECT_FALSE(projects::nameProblemIn(repo.root / "mine", "").empty());
    const fs::path mine = repo.root / "mine";
    fs::create_directories(mine);
    std::string why;
    write(repo.root / "kits" / "blank" / "kit.json", R"({"title":"Blank","order":0})");
    write(repo.root / "kits" / "blank" / "game.json", R"({"modules":["Scripts","UI"],"packs":[]})");
    write(repo.root / "kits" / "blank" / "scripts" / "main.lua", "-- empty\n");
    write(repo.root / "kits" / "3d_base" / "kit.json", R"({"title":"3D base","order":1,"from":"games/template","files":["scripts/main.lua"],"copy":["assets/animations/UAL1_Standard.fbx","assets/animations/not_here.fbx","assets/animations/only_in_root.fbx"]})");
    write(repo.root / "assets" / "animations" / "UAL1_Standard.fbx", "fbx");
    write(repo.root / "kits" / "3d_base" / "game.json", R"({"modules":["Scripts","Player"],"packs":[]})");
    khy::setEnvironment("KHY_USER_KITS", (repo.root / "own_kits").string()); // none of this computer's own kits
    ASSERT_EQ(projects::kits(repo.root).size(), 2u);
    EXPECT_EQ(projects::kits(repo.root)[0].name, "blank");
    ASSERT_TRUE(projects::makeIn(repo.root, mine, "my_space_game", "My Space Game!", "", &why)) << why;
    EXPECT_TRUE(fs::exists(mine / "my_space_game" / ".khy" / "project.json")); // its registry from the start
    // Blank: its one script, no player, no packs, no template.
    EXPECT_EQ(readAll(mine / "my_space_game" / "scripts" / "main.lua"), "-- empty\n");
    EXPECT_FALSE(fs::exists(mine / "my_space_game" / "src"));
    EXPECT_FALSE(fs::exists(mine / "my_space_game" / "CMakeLists.txt"));
    EXPECT_TRUE(fs::exists(mine / "my_space_game" / ".khy" / "project.json")) << "New project makes .khy at once";
    {
        const khy::GameManifest m = khy::loadGameManifest((mine / "my_space_game").string());
        EXPECT_FALSE(m.wants("Player"));
        EXPECT_TRUE(m.packsListed);
        EXPECT_TRUE(m.packs.empty());
    }
    // The 3D base imported later: the player joins, the blank script stays as it was.
    // A file the repository does not have comes from KHY_ASSET_ROOT (or the program's runtime folder) instead.
    write(repo.root / "elsewhere" / "assets" / "animations" / "only_in_root.fbx", "root");
    const char* hadRoot = std::getenv("KHY_ASSET_ROOT");
    const std::string oldRoot = hadRoot ? hadRoot : "";
    khy::setEnvironment("KHY_ASSET_ROOT", (repo.root / "elsewhere").string());
    ASSERT_TRUE(projects::applyKit(repo.root, "3d_base", mine / "my_space_game", &why)) << why;
    khy::setEnvironment("KHY_ASSET_ROOT", oldRoot); // empty: as if not set
    EXPECT_EQ(readAll(mine / "my_space_game" / "assets" / "animations" / "only_in_root.fbx"), "root");
    EXPECT_EQ(readAll(mine / "my_space_game" / "scripts" / "main.lua"), "-- empty\n");
    EXPECT_TRUE(khy::loadGameManifest((mine / "my_space_game").string()).wants("Player"));
    EXPECT_EQ(readAll(mine / "my_space_game" / "assets" / "animations" / "UAL1_Standard.fbx"), "fbx"); // the character's model comes with the kit
    EXPECT_FALSE(fs::exists(mine / "my_space_game" / "assets" / "animations" / "not_here.fbx"));
    EXPECT_FALSE(projects::applyKit(repo.root, "no_such_kit", mine / "my_space_game", &why));
    // A 3D kit into a 2D game is refused before anything is copied (U3 sweep b54: its scripts errored there).
    const fs::path flat = repo.root / "flat_games" / "my_flat_game"; // not in `mine`: the scan below counts those
    write(flat / "game.json", R"({"id":"local.my_flat_game","title":"My Flat Game","modules":["Scripts","UI"],"packs":[],"tags":["2d"]})");
    EXPECT_FALSE(projects::applyKit(repo.root, "3d_base", flat, &why));
    EXPECT_NE(why.find("this game is 2D"), std::string::npos) << why;
    EXPECT_FALSE(khy::loadGameManifest(flat.string()).wants("Player"));
    EXPECT_FALSE(fs::exists(flat / "assets" / "animations" / "UAL1_Standard.fbx"));
    EXPECT_FALSE(projects::nameProblemIn(mine, "my_space_game").empty()); // taken now
    const auto found = projects::scan(mine, repo.root / "bin");
    ASSERT_EQ(found.size(), 1u);
    EXPECT_EQ(found[0].title, "My Space Game!");
    EXPECT_EQ(found[0].target, "starter_game"); // runs in the starter game's program

    // Properties: the name, and an icon copied in.
    ASSERT_TRUE(projects::setManifestText(found[0].dir, "title", "Space!", &why)) << why;
    write(repo.root / "pic.png", "png");
    ASSERT_TRUE(projects::setIcon(found[0].dir, repo.root / "pic.png", &why)) << why;
    EXPECT_FALSE(projects::setIcon(found[0].dir, repo.root / "notes.txt", &why));
    const auto again = projects::scan(mine, repo.root / "bin");
    EXPECT_EQ(again.at(0).title, "Space!");
    EXPECT_EQ(again.at(0).icon, found[0].dir / "icon.png");

    // Folders and hidden games are kept.
    lp.folders = { mine };
    lp.hidden = { mine / "old" };
    projects::writeLauncher(prefs, lp);
    const projects::LauncherPrefs back = projects::readLauncher(prefs, repo.root);
    EXPECT_EQ(back.folders, lp.folders);
    EXPECT_EQ(back.hidden, lp.hidden);

    // Recent keeps when; an old list of plain folders still reads.
    write(repo.root / "prefs" / "recent.json", "[\"" + (repo.root / "games" / "my_game").generic_string() + "\"]");
    ASSERT_EQ(projects::readOpened(repo.root / "prefs" / "recent.json").size(), 1u);
    EXPECT_EQ(projects::readOpened(repo.root / "prefs" / "recent.json")[0].when, 0);
    projects::addRecent(repo.root / "prefs" / "recent.json", mine / "my_space_game");
    EXPECT_GT(projects::readOpened(repo.root / "prefs" / "recent.json")[0].when, 0);
    projects::removeRecent(repo.root / "prefs" / "recent.json", mine / "my_space_game");
    EXPECT_EQ(projects::readOpened(repo.root / "prefs" / "recent.json").size(), 1u);
    EXPECT_EQ(projects::ago(1000, 1030), "just now");
    EXPECT_EQ(projects::ago(1000, 1000 + 7200), "2 hours ago");
    EXPECT_EQ(projects::ago(1000, 1000 + 86400 + 5), "yesterday");
    khy::setEnvironment("KHY_USER_KITS", "");
}

// G66: File > Export as Starter Kit saves the open project as a kit of the person's own, and New project offers it.
TEST(Projects, AProjectSavedAsAStarterKitStartsTheNextGame) {
    TempRepo repo;
    write(repo.root / "kits" / "blank" / "kit.json", R"({"title":"Blank","order":0})");
    write(repo.root / "kits" / "blank" / "game.json", R"({"modules":["Scripts"],"packs":[]})");
    const fs::path own = repo.root / "own_kits";
    khy::setEnvironment("KHY_USER_KITS", own.string());
    EXPECT_EQ(projects::ownKitsFolder(), own);
    const fs::path game = repo.root / "mine" / "shooter";
    write(game / "game.json", R"({"id":"local.shooter","title":"Shooter","modules":["Scripts","UI"],"packs":["kenney"],"tags":["2d"],"mood":"bright"})");
    write(game / "README.md", "# Shooter\n");
    write(game / "scripts" / "main.lua", "-- shoot\n");
    write(game / "assets" / "hero.png", "png");
    write(game / "assets" / "hero.png.meta", "{}");
    write(game / ".khy" / "project.json", "{}");          // hidden: not in the kit
    write(game / "logs" / "game.log", "log");              // build output: not in the kit
    std::string why;
    fs::path made;
    EXPECT_FALSE(projects::exportKit(repo.root, game, own, "", "", &made, &why)); // a kit needs a name
    EXPECT_FALSE(projects::exportKit(repo.root, game, own, "Blank", "", &made, &why)); // the engine's own kit keeps its name
    ASSERT_TRUE(projects::exportKit(repo.root, game, own, "My Shooter", "A hero that shoots.", &made, &why)) << why;
    EXPECT_EQ(made, own / "my_shooter");
    EXPECT_TRUE(fs::exists(made / "scripts" / "main.lua"));
    EXPECT_TRUE(fs::exists(made / "assets" / "hero.png.meta"));
    EXPECT_FALSE(fs::exists(made / ".khy"));
    EXPECT_FALSE(fs::exists(made / "logs"));
    EXPECT_FALSE(fs::exists(made / "README.md"));
    // Listed after the engine's kits, marked as one's own.
    const std::vector<projects::Kit> kits = projects::kits(repo.root);
    ASSERT_EQ(kits.size(), 2u);
    EXPECT_EQ(kits[1].name, "my_shooter");
    EXPECT_EQ(kits[1].title, "My Shooter");
    EXPECT_EQ(kits[1].description, "A hero that shoots.");
    EXPECT_TRUE(kits[1].own);
    EXPECT_FALSE(kits[0].own);
    // New project from it: the files and the game's modules, packs, tags and mood.
    ASSERT_TRUE(projects::makeIn(repo.root, repo.root / "mine", "second", "Second", "my_shooter", &why)) << why;
    EXPECT_EQ(readAll(repo.root / "mine" / "second" / "scripts" / "main.lua"), "-- shoot\n");
    EXPECT_EQ(readAll(repo.root / "mine" / "second" / "assets" / "hero.png"), "png");
    const khy::GameManifest m = khy::loadGameManifest((repo.root / "mine" / "second").string());
    EXPECT_TRUE(m.wants("UI"));
    ASSERT_EQ(m.packs.size(), 1u);
    EXPECT_EQ(m.packs[0], "kenney");
    // Exported again: the kit is the project as it is now (a removed file is gone from it too).
    fs::remove(game / "assets" / "hero.png");
    fs::remove(game / "assets" / "hero.png.meta");
    ASSERT_TRUE(projects::exportKit(repo.root, game, own, "My Shooter", "", &made, &why)) << why;
    EXPECT_FALSE(fs::exists(made / "assets" / "hero.png"));
    khy::setEnvironment("KHY_USER_KITS", "");
}

TEST(Projects, TargetAndKinds) {
    EXPECT_EQ(projects::targetOf("# x\n  khy_add_game(flying_demo a.cpp)\n"), "flying_demo");
    EXPECT_EQ(projects::targetOf("set(GAME_NAME starter_game)\nkhy_add_game(${GAME_NAME} main.cpp)\n"), "starter_game");
    EXPECT_EQ(projects::targetOf("add_executable(x a.cpp)\n"), "");
    EXPECT_EQ(projects::kindOf("animations/Walk.fbx"), "animations");
    EXPECT_EQ(projects::kindOf("models/Knight.FBX"), "models");
    EXPECT_EQ(projects::kindOf("CMakeLists.txt"), "build");
    EXPECT_EQ(projects::kindOf("ui/hud.rcss"), "ui");
    TempRepo repo;
    int animations = 0, models = 0, scripts = 0;
    for (const auto& [kind, n] : projects::countFiles(repo.root / "games" / "my_game")) {
        if (kind == "animations") animations = n;
        if (kind == "models") models = n;
        if (kind == "scripts") scripts = n;
    }
    EXPECT_EQ(animations, 1);
    EXPECT_EQ(models, 1);
    EXPECT_EQ(scripts, 1);
}

TEST(LiveLink, ReadsLinesAndAnswersOnLocalhost) {
    live::LiveServer a, b;
    std::string error;
    ASSERT_TRUE(a.listen(47357, 10, &error)) << error;
    ASSERT_TRUE(b.listen(a.port(), 10, &error)) << error; // the first port is taken: the next one
    EXPECT_NE(a.port(), b.port());
    const Socket c = connectTo(a.port());
    const std::string msg = "{\"what\":\"ping\"}\r\n{\"what\":\"log\"}\npartial";
    ASSERT_EQ(::send(c, msg.data(), static_cast<SendSize>(msg.size()), 0), static_cast<int>(msg.size()));
    std::vector<live::Request> got;
    for (int i = 0; i < 200 && got.size() < 2; ++i) {
        for (live::Request& r : a.poll()) got.push_back(std::move(r));
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    ASSERT_EQ(got.size(), 2u); // "partial" waits for its newline
    EXPECT_EQ(got[0].line, "{\"what\":\"ping\"}");
    EXPECT_EQ(got[1].line, "{\"what\":\"log\"}");
    EXPECT_TRUE(a.reply(got[0].client, "{\"ok\":true}"));
    char buf[64] = {};
    int n = 0;
    for (int i = 0; i < 200 && n <= 0; ++i) {
        n = static_cast<int>(::recv(c, buf, sizeof buf - 1, 0));
        if (n <= 0) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    EXPECT_EQ(std::string(buf, n > 0 ? size_t(n) : 0), "{\"ok\":true}\n");
    closeSocket(c);
    for (int i = 0; i < 200 && a.clients() > 0; ++i) {
        a.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    EXPECT_EQ(a.clients(), 0u); // it noticed the client left
    EXPECT_FALSE(a.reply(got[0].client, "late"));
}

// A web page can make the browser POST to 127.0.0.1: the HTTP lines are no requests, but the JSON lines in the page's body were
// (code review 22 Dec 2026, R1). The connection must go at its first line, and a tool that connects next must still work.
TEST(LiveLink, AWebPageCannotSendRequestsThroughTheBrowser) {
    live::LiveServer server;
    std::string error;
    ASSERT_TRUE(server.listen(47377, 10, &error)) << error;
    server.setEarlyPing([](double) { return std::string("{\"ok\":true}"); }); // it answers on the server's thread: not to a web page
    const std::string body = "{\"what\":\"ping\"}\n{\"what\":\"lua\",\"arg\":\"print(1)\"}\n";
    const std::string http = " / HTTP/1.1\r\nHost: 127.0.0.1:47377\r\nContent-Type: text/plain\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
    // Whole at once, in two pieces with the JSON arriving later, and with an empty line in front.
    const std::vector<std::vector<std::string>> pages = { { "POST" + http }, { "P", "OST" + http }, { "\r\nPOST" + http } };
    for (const std::vector<std::string>& pieces : pages) {
        const Socket page = connectTo(server.port());
        for (const std::string& piece : pieces) {
            // The server may have hung up after the first piece: then this send fails, which is what the test wants.
            (void)::send(page, piece.data(), static_cast<SendSize>(piece.size()), kNoSignal);
            std::this_thread::sleep_for(std::chrono::milliseconds(60)); // the server's own thread reads it first, as in a program that is starting
            for (int i = 0; i < 20; ++i) {
                EXPECT_TRUE(server.poll().empty()) << "a web page's request was taken";
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        }
        EXPECT_EQ(server.clients(), 0u) << "the web page is still connected";
        if (server.clients() == 0) { // hung up: the read below returns at once
            char buf[64];
            EXPECT_LE(static_cast<int>(::recv(page, buf, sizeof buf, 0)), 0) << "the web page got an answer";
        }
        closeSocket(page);
    }
    // A tool that connects and waits before it asks stays connected, and its request arrives.
    const Socket tool = connectTo(server.port());
    for (int i = 0; i < 200 && server.clients() == 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    EXPECT_EQ(server.clients(), 1u);
    const std::string ask = "{\"what\":\"log\"}\n";
    ASSERT_EQ(::send(tool, ask.data(), static_cast<SendSize>(ask.size()), kNoSignal), static_cast<int>(ask.size()));
    std::vector<live::Request> got;
    for (int i = 0; i < 200 && got.empty(); ++i) {
        got = server.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    ASSERT_EQ(got.size(), 1u);
    EXPECT_EQ(got[0].line, "{\"what\":\"log\"}");
    closeSocket(tool);
}

TEST(LiveLink, BadRequestsGetAReasonNotACrash) {
    LiveLinkModule link; // not started: requests that need the program fail before reaching it
    EXPECT_NE(link.handle(1, "not json").find("not JSON"), std::string::npos);
    EXPECT_NE(link.handle(1, "{\"arg\":1}").find("give \\\"what\\\""), std::string::npos);
    EXPECT_EQ(link.port(), 0);
}

// Row G1117: {"down":"left"} threw out of the frame and closed the editor with everything unsaved in it.
TEST(LiveLink, AnActionOfTheWrongKindIsRefusedNotACrash) {
    for (const char* list : { R"([{"down":"left"}])", R"([{"up":[1]}])", R"([{"move":["a",2]}])", R"([{"wheel":[null,1]}])", R"([{"key":5}])", R"([{"keydown":{}}])",
                              R"([{"tap":3}])", R"([{"tap":"Space","frames":"three"}])", R"([{"text":7}])", R"([{"wait":"long"}])", R"([{"drop":false}])", R"([{"pad":1}])",
                              R"([{"axis":[1,0.5]}])", R"([{"axis":["leftx","far"]}])", R"([5])", R"(["down"])", R"([null])", R"({"down":1})", "[", "" }) {
        std::vector<LiveLinkModule::UiAction> a;
        std::string error;
        bool ok = true;
        EXPECT_NO_THROW(ok = LiveLinkModule::parseUiActions(list, &a, &error)) << list;
        EXPECT_FALSE(ok) << list;
        EXPECT_FALSE(error.empty()) << list;
    }
}

TEST(LiveLink, UiInputTapsAKeyForExactlyTheFramesAsked) {
    using A = LiveLinkModule::UiAction;
    auto parse = [](const std::string& list, std::vector<A>* out, std::string* error) { return LiveLinkModule::parseUiActions(list, out, error); };
    std::vector<A> a;
    std::string error;
    // One frame: down and up in the same action (the same frame).
    ASSERT_TRUE(parse(R"([{"tap":"Space"}])", &a, &error)) << error;
    ASSERT_EQ(a.size(), 1u);
    EXPECT_EQ(a[0].kind, "key");
    // Three frames: down, a wait of one frame, up (the down and the wait take a frame each, the up the frame after: held 3 frames).
    ASSERT_TRUE(parse(R"([{"tap":"Space","frames":3}])", &a, &error)) << error;
    ASSERT_EQ(a.size(), 3u);
    EXPECT_EQ(a[0].kind, "keydown");
    EXPECT_EQ(a[1].kind, "wait");
    EXPECT_EQ(a[1].button, 1);
    EXPECT_EQ(a[2].kind, "keyup");
    // One frame held: down, then up the next frame.
    ASSERT_TRUE(parse(R"([{"tap":"E","frames":1}])", &a, &error)) << error;
    ASSERT_EQ(a.size(), 2u);
    EXPECT_EQ(a[0].kind, "keydown");
    EXPECT_EQ(a[1].kind, "keyup");
    EXPECT_FALSE(parse(R"([{"tap":"NotAKey"}])", &a, &error));
    EXPECT_NE(error.find("no key named 'NotAKey'"), std::string::npos) << error;
    EXPECT_FALSE(parse(R"([{"tap":"Space","frames":-1}])", &a, &error));
    EXPECT_NE(error.find("frames must be"), std::string::npos) << error;
    EXPECT_FALSE(parse(R"([{"tap":"Space","frames":601}])", &a, &error));
}

// Coordinator 2026-11-25 (R7): a game that came with the engine (the Showcase from the launcher) is the engine's own
// files; the editor offers "Make my own copy" before saving. The copy runs in the game's program with its own scripts.
TEST(Projects, AGameThatCameWithTheEngineCanBeCopiedToYourOwn) {
    TempRepo repo;
    const fs::path bin = repo.root / "bin";
    EXPECT_TRUE(projects::shippedProject(repo.root / "games" / "my_game", bin));
    EXPECT_TRUE(projects::shippedProject(repo.root / "demos" / "cloth_demo", bin));
    EXPECT_FALSE(projects::shippedProject(repo.root / "mine" / "space_game", bin));
    EXPECT_FALSE(projects::shippedProject(repo.root / "games", bin)) << "the games folder itself is no game";

    // The running game reads a runtime copy of its scripts, with one script more than its source folder.
    const fs::path runtime = bin / "runtime" / "scripts";
    write(runtime / "main.lua", "print('hi')\n");
    write(runtime / "shared.lua", "print('from another game')\n");
    std::optional<projects::Project> from = projects::projectAt(repo.root / "games" / "my_game", bin);
    if (!from) FAIL() << "nothing there";
    const fs::path mine = repo.root / "mine";
    std::string error;
    std::optional<fs::path> copy = projects::makeOwnCopy(*from, runtime, mine, &error);
    if (!copy) FAIL() << error;
    EXPECT_EQ(*copy, mine / "my_game_copy");
    EXPECT_TRUE(fs::exists(*copy / "scripts" / "shared.lua")) << "every script the game runs";
    EXPECT_TRUE(fs::exists(*copy / "models" / "Knight.fbx"));
    EXPECT_FALSE(fs::exists(*copy / "CMakeLists.txt")) << "the engine's C++ side stays behind";
    EXPECT_FALSE(projects::shippedProject(*copy, bin));
    std::optional<projects::Project> mineProject = projects::projectAt(*copy, bin);
    if (!mineProject) FAIL() << "nothing there";
    EXPECT_EQ(mineProject->title, "my_game (my copy)");
    std::optional<projects::Project> luaGame = projects::projectAt(repo.root / "games" / "lua_game", bin);
    if (!luaGame) FAIL() << "nothing there";
    std::optional<fs::path> luaCopy = projects::makeOwnCopy(*luaGame, {}, mine, &error);
    if (!luaCopy) FAIL() << error;
    std::ifstream manifest(*luaCopy / "game.json");
    const std::string text((std::istreambuf_iterator<char>(manifest)), std::istreambuf_iterator<char>());
    EXPECT_NE(text.find("\"id\": \"l.lua_game_copy\""), std::string::npos) << "its own id: " << text;
    EXPECT_NE(text.find("\"host\": \"my_game\""), std::string::npos) << "keeps the program it runs in";
    EXPECT_EQ(mineProject->target, "my_game") << "runs in the game's own program";
    EXPECT_EQ(mineProject->scripts, *copy / "scripts");
    std::optional<fs::path> again = projects::makeOwnCopy(*from, runtime, mine, &error);
    if (!again) FAIL() << error;
    EXPECT_EQ(*again, mine / "my_game_copy_2") << "a second copy never overwrites the first";
}

TEST(Projects, ACopiedCompiledGameRunsAndSavesItsOwnScripts) {
    // b41 mouse test: a copy of a C++ game (its CMakeLists.txt too, copied by hand) ran the original's scripts, and Save
    // wrote into the original folder. The copy is opened with its own scripts folder.
    TempRepo repo;
    const fs::path bin = repo.root / "bin";
    const fs::path copy = repo.root / "mine" / "my_game_by_hand";
    fs::create_directories(copy.parent_path());
    fs::copy(repo.root / "games" / "my_game", copy, fs::copy_options::recursive);
    write(copy / "scripts" / "main.lua", "print('mine')\n");
    std::optional<projects::Project> p = projects::projectAt(copy, bin);
    if (!p) FAIL() << "nothing there";
    EXPECT_EQ(projects::scriptsToRun(*p), copy / "scripts");
    std::optional<projects::Project> original = projects::projectAt(repo.root / "games" / "my_game", bin);
    if (!original) FAIL() << "nothing there";
    EXPECT_EQ(projects::scriptsToRun(*original), repo.root / "games" / "my_game" / "scripts");
}

// b60 download test: Starter Game opened inside the download and wrote its log there. In a download (an install, no
// engine source), opening a game that came with it opens the person's own copy, made once and found again after.
TEST(Projects, ADownloadOpensYourOwnCopyOfItsGames) {
    TempRepo repo;
    const fs::path bin = repo.root / "bin";
    std::optional<projects::Project> from = projects::projectAt(repo.root / "games" / "lua_game", bin);
    if (!from) FAIL() << "nothing there";
    const fs::path mine = repo.root / "mine";
    bool made = true;
    std::string error;
    // The engine's source folder: a developer changes its games where they are.
    EXPECT_FALSE(projects::userCopyToOpen(*from, bin, mine, &made, &error));
    EXPECT_FALSE(made);
    // The same folder as a download: no engine/, the install mark.
    fs::remove_all(repo.root / "engine");
    write(repo.root / ".khy-install", "");
    std::optional<fs::path> first = projects::userCopyToOpen(*from, bin, mine, &made, &error);
    if (!(first && !first->empty())) FAIL() << error;
    EXPECT_TRUE(made);
    EXPECT_EQ(first->parent_path(), mine);
    EXPECT_TRUE(fs::exists(*first / "game.json"));
    std::optional<fs::path> again = projects::userCopyToOpen(*from, bin, mine, &made, &error);
    if (!again) FAIL() << "nothing there";
    EXPECT_EQ(*again, *first) << "the same copy every time";
    EXPECT_FALSE(made);
    // A game of your own opens where it is.
    std::optional<projects::Project> own = projects::projectAt(*first, bin);
    if (!own) FAIL() << "nothing there";
    EXPECT_FALSE(projects::userCopyToOpen(*own, bin, mine, &made, &error));
}

// Task 236 click proof (2026-12-06): "where is the jump code" marked games/uitest_lua/scripts/player_jump.lua, a path from
// the engine folder, and the editor read it from its own working folder: "can't read ... No such file or directory".
TEST(AgentLink, AnAiToolsFileIsFoundFromTheProjectOrTheEngineFolderAboveIt) {
    namespace fs = std::filesystem;
    const fs::path engine = khy_test::tempRoot() / ("khy_resolve_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const fs::path game = engine / "games" / "jumper";
    fs::create_directories(game / "scripts");
    std::ofstream(game / "scripts" / "player_jump.lua") << "-- jump\n";
    const std::vector<fs::path> bases = { game };
    // The project's own way of naming it, and the engine folder's.
    EXPECT_EQ(fs::path(khy::LiveLinkModule::resolveFile("scripts/player_jump.lua", bases)), game / "scripts" / "player_jump.lua");
    EXPECT_EQ(fs::path(khy::LiveLinkModule::resolveFile("games/jumper/scripts/player_jump.lua", bases)).lexically_normal(),
              (game / "scripts" / "player_jump.lua").lexically_normal());
    // An absolute path, and a file nobody has, are left as they are.
    const std::string absolute = (game / "scripts" / "player_jump.lua").string();
    EXPECT_EQ(khy::LiveLinkModule::resolveFile(absolute, bases), absolute);
    EXPECT_EQ(khy::LiveLinkModule::resolveFile("scripts/nothing.lua", bases), "scripts/nothing.lua");
    std::error_code ec;
    fs::remove_all(engine, ec);
}

// Code review 22 Dec 2026, R62: "shot" and "ui_items" write a file where the asker says.
TEST(LiveLink, ARequestWritesOnlyItsOwnKindOfFile) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_live_write_test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir / "folder.png");
    EXPECT_TRUE(live::mayWrite(dir / "a.png", ".png"));
    EXPECT_TRUE(live::mayWrite(dir / "A.PNG", ".png"));
    EXPECT_TRUE(live::mayWrite(dir / "items.json", ".json"));
    std::string why;
    EXPECT_FALSE(live::mayWrite(dir / "main.lua", ".png", &why));
    EXPECT_NE(why.find(".png"), std::string::npos);
    for (const char* name : { ".bashrc", "autostart.desktop", "a.png.sh", "noending", "" }) EXPECT_FALSE(live::mayWrite(dir / name, ".png")) << name;
    EXPECT_FALSE(live::mayWrite(dir / "folder.png", ".png")) << "a folder";
    std::filesystem::remove_all(dir, ec);
}
