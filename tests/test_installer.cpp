// The installer (task 158-40j, engine/src/Installer.h, docs/INSTALL.md): it copies a programs folder and its payload
// into the folder picked, laid out as the manual says, and an update keeps what the person changed. Small fake
// folders stand in for a download (KHY_INSTALL_PROGRAMS, KHY_INSTALL_PAYLOAD).
#include "TestEnv.h"
#include "Installer.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <thread>

namespace fs = std::filesystem;
namespace installer = khy::installer;

namespace {

void put(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file) << text;
}

std::string read(const fs::path& file) {
    std::ifstream in(file);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void setEnv(const char* name, const std::string& value) {
#ifdef _WIN32
    _putenv_s(name, value.c_str());
#else
    setenv(name, value.c_str(), 1);
#endif
}

void unsetEnv(const char* name) {
#ifdef _WIN32
    _putenv_s(name, "");
#else
    unsetenv(name);
#endif
}

class Installer : public ::testing::Test {
protected:
    void SetUp() override {
        m_root = khy_test::tempRoot() / ("khy-installer-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        const fs::path bin = m_root / "download" / "bin", payload = bin / "install";
        put(bin / "editor" / "khy_editor", "editor");
        put(bin / "runtime" / "shaders" / "a.spv", "spv");
        put(bin / "runtime" / "manual" / "index.html", "<html>");
        put(bin / "demos" / "cloth_demo", "demo");
        put(bin / "tests" / "khy_tests", "tests");
        put(payload / "games" / "template" / "game.json", "{}");
        put(payload / "demos" / "cloth" / "game.json", "{}");
        put(payload / "kits" / "3d_base" / "kit.json", "{\"name\":\"3D base\"}");
        put(payload / "skills" / "make-a-game" / "SKILL.md", "the engine's way");
        put(payload / "config" / "assistant.yaml", "models: []\n");
        put(payload / "docs" / "index.html", "<html>");
        put(payload / "docs" / "INSTALL.md", "# Installing");
        put(payload / "tools" / "agent" / "khy_agent.py", "print()");
        put(payload / "khy", "#!/bin/sh\n");
        put(payload / "AGENT-RULES.md", "rules");
        setEnv("KHY_INSTALL_PROGRAMS", bin.string());
        setEnv("KHY_INSTALL_PAYLOAD", payload.string());
        m_to = m_root / "Kreative Kompas";
    }
    void TearDown() override {
        unsetEnv("KHY_INSTALL_PROGRAMS");
        unsetEnv("KHY_INSTALL_PAYLOAD");
        std::error_code ec;
        fs::remove_all(m_root, ec);
    }
    // Installs with these options and waits for it; "" when it went well.
    std::string install(installer::Options o) {
        o.to = m_to;
        o.shortcut = false; // never the test machine's own menu
        installer::Run run(o);
        for (int i = 0; i < 1000 && !run.finished(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        EXPECT_TRUE(run.finished());
        for (const installer::Run::Step& s : run.steps()) EXPECT_TRUE(s.done || !run.error().empty()) << s.title;
        return run.error();
    }
    fs::path m_root, m_to;
};

} // namespace

TEST_F(Installer, EveryPartGoesWhereTheManualSays) {
    ASSERT_TRUE(installer::canInstall());
    EXPECT_FALSE(installer::isInstalled(m_to));
    ASSERT_EQ(install({}), "");
    for (const char* part : { "bin/editor/khy_editor", "bin/runtime/shaders/a.spv", "bin/runtime/manual/index.html", "bin/demos/cloth_demo",
                              "games/template/game.json", "demos/cloth/game.json", "kits/3d_base/kit.json",
                              "skills/make-a-game/SKILL.md", "config/assistant.yaml",
                              "docs/index.html", "docs/INSTALL.md", "tools/agent/khy_agent.py", "khy", "AGENT-RULES.md" })
        EXPECT_TRUE(fs::exists(m_to / part)) << part;
    EXPECT_FALSE(fs::exists(m_to / "bin" / "tests"));   // a developer's tests never ship
    EXPECT_FALSE(fs::exists(m_to / "bin" / "install")); // nor the payload itself
    EXPECT_TRUE(installer::isInstalled(m_to));
}

// U1 round 3 (Windows, 3d5a0283e): the installer's own run writes runtime/session.lock and removes it after 30 s, so a copy
// that took longer stopped at "couldn't copy ...session.lock" with half an install. Such a file is never copied.
TEST_F(Installer, ALockFileOfTheRunningProgramIsNeverCopied) {
    const fs::path bin = m_root / "download" / "bin";
    put(bin / "runtime" / "session.lock", "0\n");
    put(bin / "editor" / "session.lock", "1\n");
    EXPECT_TRUE(installer::perRunFile("runtime/session.lock"));
    EXPECT_TRUE(installer::perRunFile("session.lock"));
    EXPECT_FALSE(installer::perRunFile("runtime/settings.json"));
    EXPECT_FALSE(installer::perRunFile("runtime/session.lock.txt"));
    ASSERT_EQ(install({}), "");
    EXPECT_FALSE(fs::exists(m_to / "bin" / "runtime" / "session.lock"));
    EXPECT_FALSE(fs::exists(m_to / "bin" / "editor" / "session.lock"));
    EXPECT_TRUE(fs::exists(m_to / "bin" / "runtime" / "shaders" / "a.spv"));
    EXPECT_TRUE(fs::exists(m_to / "bin" / "editor" / "khy_editor"));
}

TEST_F(Installer, WithoutTheManualAndTheDemos) {
    installer::Options o;
    o.manual = false;
    o.demos = false;
    ASSERT_EQ(install(o), "");
    EXPECT_FALSE(fs::exists(m_to / "bin" / "runtime" / "manual"));
    EXPECT_FALSE(fs::exists(m_to / "bin" / "demos"));
    EXPECT_FALSE(fs::exists(m_to / "demos"));
    EXPECT_FALSE(fs::exists(m_to / "docs" / "index.html"));
    EXPECT_TRUE(fs::exists(m_to / "docs" / "INSTALL.md")); // the pages stay, as text
}

TEST_F(Installer, AnUpdateKeepsWhatThePersonChanged) {
    ASSERT_EQ(install({}), "");
    put(m_to / "skills" / "make-a-game" / "SKILL.md", "my own way");
    put(m_to / "kits" / "my_kit" / "kit.json", "{\"name\":\"mine\"}");
    put(m_to / "config" / "assistant.yaml", "models: [mine]\n");
    put(m_to / "games" / "my_game" / "game.json", "{\"id\":\"mine\"}");
    put(m_to / "bin" / "stale", "an old program");
    put(m_to / "tools" / "stale.py", "old");
    ASSERT_EQ(install({}), "");
    EXPECT_EQ(read(m_to / "skills" / "make-a-game" / "SKILL.md"), "my own way");
    EXPECT_EQ(read(m_to / "config" / "assistant.yaml"), "models: [mine]\n");
    EXPECT_TRUE(fs::exists(m_to / "games" / "my_game" / "game.json"));
    EXPECT_TRUE(fs::exists(m_to / "kits" / "my_kit" / "kit.json"));   // a person's own kit stays (U1 round 2)
    EXPECT_TRUE(fs::exists(m_to / "kits" / "3d_base" / "kit.json"));  // and the starter kits are there
    EXPECT_FALSE(fs::exists(m_to / "bin" / "stale"));       // the programs are replaced as a whole
    EXPECT_FALSE(fs::exists(m_to / "tools" / "stale.py"));  // and the engine's tools
}

// R23 (code review 1222): picked with Browse, a folder in use (a home folder) lost its own bin/, docs/ and tools/: the installer
// replaces those as whole folders and never looked what was there.
TEST_F(Installer, AFolderWithThePersonsOwnThingsIsNeverErased) {
    const fs::path home = m_root / "home";
    const char* const theirs[] = { "bin/my_script.sh", "docs/letter.txt", "tools/saw.txt", "photos/cat.jpg", "README.md" };
    for (const char* f : theirs) put(home / f, "mine");
    auto untouched = [&](const char* when) {
        for (const char* f : theirs) EXPECT_EQ(read(home / f), "mine") << f << ", " << when;
    };
    // Installing right into it is refused, and nothing is written.
    EXPECT_FALSE(installer::mayInstallIn(home));
    m_to = home;
    EXPECT_NE(install({}), "");
    untouched("refused");
    EXPECT_FALSE(installer::isInstalled(home));
    EXPECT_FALSE(fs::exists(home / "khy"));
    // The screen sends it to a folder of its own in there.
    m_to = installer::landingFolder(home);
    EXPECT_EQ(m_to, home / "Kreative Kompas");
    ASSERT_EQ(install({}), "");
    EXPECT_TRUE(fs::exists(m_to / "bin" / "editor" / "khy_editor"));
    untouched("installed");
    // Picked again, the same folder is updated, and still nothing of theirs is touched.
    EXPECT_EQ(installer::landingFolder(home), m_to);
    ASSERT_EQ(install({}), "");
    untouched("updated");
    // Their own folder that happens to have the name is refused too.
    const fs::path other = m_root / "other";
    put(other / "notes.txt", "mine");
    put(other / "Kreative Kompas" / "docs" / "notes.txt", "mine");
    m_to = installer::landingFolder(other);
    EXPECT_FALSE(installer::mayInstallIn(m_to));
    EXPECT_NE(install({}), "");
    EXPECT_EQ(read(other / "Kreative Kompas" / "docs" / "notes.txt"), "mine");
}

TEST_F(Installer, AnEmptyFolderANewOneAndAnInstallAreUsedAsPicked) {
    EXPECT_EQ(installer::landingFolder(m_to), m_to); // not there yet
    fs::create_directories(m_to);
    EXPECT_EQ(installer::landingFolder(m_to), m_to); // empty
    ASSERT_EQ(install({}), "");
    EXPECT_EQ(installer::landingFolder(m_to), m_to); // an install: updated
    EXPECT_FALSE(installer::mayInstallIn(m_to / "khy")); // a file is no folder
}

// An install that stopped half way (a full disk) can be run again over what it left.
TEST_F(Installer, AnInstallThatStoppedHalfWayCanBeRunAgain) {
    fs::create_directories(m_to);
    put(m_to / ".khy-install", "{}"); // written before the first file
    put(m_to / "bin" / "editor" / "khy_editor", "half");
    ASSERT_EQ(install({}), "");
    EXPECT_EQ(read(m_to / "bin" / "editor" / "khy_editor"), "editor");
}

TEST_F(Installer, RefusesTheFolderItRunsFrom) {
    m_to = m_root / "download";
    EXPECT_NE(install({}), "");
}

TEST_F(Installer, TheScreensListMarksWhatAnUpdateKeeps) {
    installer::Options o;
    bool skills = false, kits = false, bin = false;
    for (const installer::Part& p : installer::parts(o)) {
        if (p.folder == "skills/") skills = p.kept;
        if (p.folder == "kits/") kits = p.kept;
        if (p.folder == "bin/") bin = !p.kept;
    }
    EXPECT_TRUE(skills);
    EXPECT_TRUE(kits);
    EXPECT_TRUE(bin);
}
