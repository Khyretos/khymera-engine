// The agent tools' C++ side (task 227, docs/AGENT_TOOLS.md): the project list
// the editor's Projects page shows (engine/src/ProjectList.h) and the live
// link's socket and requests (engine/src/live/LiveServer.h,
// engine/src/modules/LiveLinkModule.h).

#include "../engine/src/ProjectList.h"
#include "../engine/src/live/LiveServer.h"
#include "../engine/src/modules/LiveLinkModule.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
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

using namespace kke;
namespace fs = std::filesystem;

namespace {

void write(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

struct TempRepo {
    fs::path root = fs::temp_directory_path() / ("kke_projects_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    TempRepo() {
        fs::create_directories(root / "engine" / "include" / "kke");
        fs::create_directories(root / "bin" / "engine"); // a build folder has demos/, games/ and engine/ too: not the repo
        fs::create_directories(root / "bin" / "demos");
        write(root / "demos" / "cloth_demo" / "game.json", R"({"id":"a","title":"Cloth and Hair","description":"Capes.","tags":["demo","cloth"]})");
        write(root / "demos" / "cloth_demo" / "CMakeLists.txt", "kke_add_game(cloth_demo main.cpp)\n");
        write(root / "demos" / "cloth_demo" / "README.md", "# Cloth\n");
        write(root / "games" / "my_game" / "CMakeLists.txt", "set(GAME_NAME my_game)\nkke_add_game(${GAME_NAME} main.cpp)\n");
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
void closeSocket(Socket s) { closesocket(s); }
#else
using Socket = int;
void closeSocket(Socket s) { ::close(s); }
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

TEST(Projects, AnyGameFolderOpensEvenOutsideTheEngine) {
    TempRepo repo;
    // In the engine's games/: the same project the list has.
    auto p = projects::projectAt(repo.root / "games" / "lua_game", repo.root / "bin");
    ASSERT_TRUE(p.has_value());
    EXPECT_EQ(p->target, "my_game");
    // A file inside a game opens the game it is in.
    p = projects::projectAt(repo.root / "games" / "lua_game" / "scripts" / "main.lua", repo.root / "bin");
    ASSERT_TRUE(p.has_value());
    EXPECT_EQ(p->name, "lua_game");
    // A game.json anywhere, naming no program: it runs in the starter game, with its own scripts/.
    write(repo.root / "elsewhere" / "my_own" / "game.json", R"({"id":"o","title":"My own"})");
    p = projects::projectAt(repo.root / "elsewhere" / "my_own", repo.root / "bin");
    ASSERT_TRUE(p.has_value());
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
    write(install / ".kke-install", "{}");
    fs::create_directories(install / "bin" / "editor");
    EXPECT_EQ(projects::findRepo(install / "bin" / "editor"), install);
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

TEST(Projects, TargetAndKinds) {
    EXPECT_EQ(projects::targetOf("# x\n  kke_add_game(flying_demo a.cpp)\n"), "flying_demo");
    EXPECT_EQ(projects::targetOf("set(GAME_NAME starter_game)\nkke_add_game(${GAME_NAME} main.cpp)\n"), "starter_game");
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
    ASSERT_EQ(::send(c, msg.data(), static_cast<int>(msg.size()), 0), static_cast<int>(msg.size()));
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

TEST(LiveLink, BadRequestsGetAReasonNotACrash) {
    LiveLinkModule link; // not started: requests that need the program fail before reaching it
    EXPECT_NE(link.handle(1, "not json").find("not JSON"), std::string::npos);
    EXPECT_NE(link.handle(1, "{\"arg\":1}").find("give \\\"what\\\""), std::string::npos);
    EXPECT_EQ(link.port(), 0);
}
