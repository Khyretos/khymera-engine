#include "TestEnv.h"
#include "khy/CrashReporter.h"
#include "khy/Log.h"

#include <gtest/gtest.h>

#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <utility>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#if defined(__linux__)
#include <sys/wait.h>
#include <unistd.h>
#include <csignal>
#endif

// Crash reports (docs/CRASH_REPORTS.md): the recent log lines they carry, the
// files they leave, and the player's choice about sending them. The signal
// path itself is tested by letting a child process crash.

namespace fs = std::filesystem;

namespace {

fs::path freshFolder(const char* name) {
    const fs::path dir = khy_test::tempRoot() / name;
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

// Only the Linux and Windows crash tests read files back.
[[maybe_unused]] std::string slurp(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

bool logHas(const std::string& needle) {
    for (const std::string& l : khy::log::recentLines())
        if (l.find(needle) != std::string::npos) return true;
    return false;
}

} // namespace

TEST(CrashReporter, TheLastLogLinesAreKeptForTheReport) {
    khy::log::init("crash-test");
    auto logger = khy::log::get("CrashTest");
    logger->info("ring marker {}", 12345);
    logger->flush();
    for (int i = 0; i < 200 && !logHas("ring marker 12345"); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    EXPECT_TRUE(logHas("ring marker 12345"));
    for (const std::string& l : khy::log::recentLines()) {
        EXPECT_LT(l.size(), 256u);
        EXPECT_EQ(l.find('\n'), std::string::npos);
    }
    // More than the ring holds: the oldest go, the newest stay.
    for (int i = 0; i < 300; ++i) logger->info("flood {}", i);
    logger->flush();
    for (int i = 0; i < 300 && !logHas("flood 299"); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    EXPECT_TRUE(logHas("flood 299"));
    EXPECT_FALSE(logHas("ring marker 12345"));
    EXPECT_LE(khy::log::recentLines().size(), 128u);
}

TEST(CrashReporter, ReportsAreListedAndSentOnlyWithTheOptInAndAServer) {
    const fs::path dir = freshFolder("khy_crash_list");
    std::ofstream(dir / "crash-100-1.txt") << "first";
    std::ofstream(dir / "crash-200-2.txt") << "second";
    std::ofstream(dir / "notes.txt") << "not a report";
    EXPECT_EQ(khy::crash::reports(dir.string()).size(), 2u);
    EXPECT_EQ(khy::crash::pending(dir.string()).size(), 2u);
    EXPECT_EQ(khy::crash::reports(dir.string()).front(), (dir / "crash-100-1.txt").string()); // oldest first
    EXPECT_TRUE(khy::crash::reports((dir / "missing").string()).empty());

    std::vector<std::string> received;
    khy::crash::setUploader([&](const std::string&, const std::string& text) {
        received.push_back(text);
        return true;
    });
    khy::crash::setOptIn(false);
    EXPECT_FALSE(khy::crash::optedIn());
    EXPECT_EQ(khy::crash::sendPending(dir.string()), 0); // the player has not said yes
    EXPECT_TRUE(received.empty());

    khy::crash::setOptIn(true);
    EXPECT_EQ(khy::crash::sendPending(dir.string()), 2);
    ASSERT_EQ(received.size(), 2u);
    EXPECT_EQ(received[0], "first");
    EXPECT_TRUE(khy::crash::pending(dir.string()).empty());
    EXPECT_EQ(khy::crash::reports(dir.string()).size(), 2u); // kept, so the player can still read them
    EXPECT_EQ(khy::crash::sendPending(dir.string()), 0);     // each goes once

    // A server that refuses: the report stays pending for the next time.
    std::ofstream(dir / "crash-300-3.txt") << "third";
    khy::crash::setUploader([](const std::string&, const std::string&) { return false; });
    EXPECT_EQ(khy::crash::sendPending(dir.string()), 0);
    EXPECT_EQ(khy::crash::pending(dir.string()).size(), 1u);

    // No server at all: nothing to send to, even with the opt-in.
    khy::crash::setUploader({});
    EXPECT_EQ(khy::crash::sendPending(dir.string()), 0);
    khy::crash::setOptIn(false);
    fs::remove_all(dir);
}

TEST(CrashReporter, AMinidumpGoesWithItsReportAndInTheBackground) {
    const fs::path dir = freshFolder("khy_crash_dump");
    std::ofstream(dir / "crash-100-1.txt") << "report";
    std::ofstream(dir / "crash-100-1.dmp", std::ios::binary) << std::string("MDMP\0\1", 6);
    std::ofstream(dir / "crash-200-2.txt") << "no dump";
    EXPECT_EQ(khy::crash::dumpFor((dir / "crash-100-1.txt").string()), (dir / "crash-100-1.dmp").string());
    EXPECT_EQ(khy::crash::dumpFor((dir / "crash-200-2.txt").string()), "");
    EXPECT_EQ(khy::crash::reports(dir.string()).size(), 2u); // the .dmp isn't a report of its own

    std::mutex m;
    std::vector<std::pair<std::string, std::string>> received;
    bool takeDumps = false;
    khy::crash::setUploader([&](const std::string& path, const std::string& bytes) {
        std::lock_guard lock(m);
        received.push_back({ fs::path(path).filename().string(), bytes });
        return takeDumps || fs::path(path).extension() != ".dmp";
    });
    khy::crash::setOptIn(true);
    // A server that took the text but not the dump: the report stays pending, so the dump goes again next time.
    EXPECT_EQ(khy::crash::sendPending(dir.string()), 1);
    EXPECT_EQ(khy::crash::pending(dir.string()).size(), 1u);
    takeDumps = true;
    received.clear();
    ASSERT_TRUE(khy::crash::sendPendingInBackground(dir.string()));
    for (int i = 0; i < 500 && khy::crash::sending(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    EXPECT_FALSE(khy::crash::sending());
    {
        std::lock_guard lock(m);
        ASSERT_EQ(received.size(), 2u);
        EXPECT_EQ(received[0].first, "crash-100-1.txt");
        EXPECT_EQ(received[1].first, "crash-100-1.dmp");
        EXPECT_EQ(received[1].second.size(), 6u); // binary, whole
    }
    EXPECT_TRUE(khy::crash::pending(dir.string()).empty());
    khy::crash::setOptIn(false);
    EXPECT_FALSE(khy::crash::sendPendingInBackground(dir.string())); // nothing starts without the player's yes
    khy::crash::setUploader({});
    fs::remove_all(dir);
}

TEST(CrashReporter, InstallNeedsAFolderItCanMake) {
    // A folder under a plain file can't be made, on every platform.
    const fs::path dir = freshFolder("khy_crash_nofolder");
    std::ofstream(dir / "a-file") << "x";
    khy::crash::Options o;
    o.folder = (dir / "a-file" / "crashes").string();
    o.app = "test";
    EXPECT_FALSE(khy::crash::install(o));
    EXPECT_FALSE(khy::crash::installed());
    fs::remove_all(dir);
}

#if defined(__linux__)

namespace {

// Runs `crash` in a child that has the reporter installed, and returns the child's wait status.
template <class F>
int crashInChild(const fs::path& dir, F crash) {
    khy::log::init("crash-test");
    khy::log::get("CrashTest")->info("before the crash {}", 777);
    khy::log::get("CrashTest")->flush();
    for (int i = 0; i < 200 && !logHas("before the crash 777"); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    const pid_t pid = fork();
    if (pid == 0) {
        khy::crash::Options o;
        o.folder = dir.string();
        o.app = "Crash Test Game";
        o.version = "khy test";
        if (!khy::crash::install(o)) _exit(90);
        khy::crash::setContext("scene", "level 3");
        khy::crash::setContext("scene", "level 4"); // replaces
        khy::crash::setContext("gpu", "Test GPU");
        crash();
        _exit(91); // not reached
    }
    int status = 0;
    waitpid(pid, &status, 0);
    return status;
}

} // namespace

TEST(CrashReporter, ABadPointerLeavesAReportAndStillKillsTheProcess) {
    const fs::path dir = freshFolder("khy_crash_segv");
    const int status = crashInChild(dir, [] {
        // An address in the first page, which is never mapped (Linux's
        // mmap_min_addr, macOS's page zero), read through a volatile so
        // neither the compiler nor the analyzer can fold it: the write
        // really happens and faults.
        const volatile uintptr_t bad = 16;
        const uintptr_t address = bad;
        *std::bit_cast<int*>(address) = 1;
    });
    ASSERT_TRUE(WIFSIGNALED(status)) << "the child must still die by the signal";
    EXPECT_EQ(WTERMSIG(status), SIGSEGV);
    const auto files = khy::crash::reports(dir.string());
    ASSERT_EQ(files.size(), 1u);
    const std::string text = slurp(files[0]);
    EXPECT_NE(text.find("khy crash report"), std::string::npos);
    EXPECT_NE(text.find("app: Crash Test Game"), std::string::npos);
    EXPECT_NE(text.find("engine: khy test"), std::string::npos);
    EXPECT_NE(text.find("reason: SIGSEGV (invalid memory access) at 0x10"), std::string::npos); // the address written to: 16
    EXPECT_NE(text.find("scene: level 4"), std::string::npos);
    EXPECT_EQ(text.find("level 3"), std::string::npos); // replaced
    EXPECT_NE(text.find("gpu: Test GPU"), std::string::npos);
    EXPECT_NE(text.find("-- backtrace"), std::string::npos);
    EXPECT_NE(text.find("-- last log lines --"), std::string::npos);
    EXPECT_NE(text.find("before the crash 777"), std::string::npos);
    fs::remove_all(dir);
}

TEST(CrashReporter, AnAbortAndAnUncaughtExceptionAreReportedWithTheirReason) {
    const fs::path abortDir = freshFolder("khy_crash_abort");
    int status = crashInChild(abortDir, [] { std::abort(); });
    ASSERT_TRUE(WIFSIGNALED(status));
    EXPECT_EQ(WTERMSIG(status), SIGABRT);
    ASSERT_EQ(khy::crash::reports(abortDir.string()).size(), 1u);
    EXPECT_NE(slurp(khy::crash::reports(abortDir.string())[0]).find("reason: SIGABRT (aborted)"), std::string::npos);
    fs::remove_all(abortDir);

    const fs::path throwDir = freshFolder("khy_crash_throw");
    // From a bare thread: on the test's own thread gtest's try/catch would catch it, and nothing would be uncaught.
    status = crashInChild(throwDir, [] {
        std::thread t([] { throw std::runtime_error("level file is broken"); });
        t.join();
    });
    ASSERT_TRUE(WIFSIGNALED(status));
    const auto files = khy::crash::reports(throwDir.string());
    ASSERT_GE(files.size(), 1u);
    EXPECT_NE(slurp(files[0]).find("uncaught exception: level file is broken"), std::string::npos);
    fs::remove_all(throwDir);
}

#endif

#if defined(_WIN32)

// Windows: no fork, so the test runs itself again with --gtest_filter on the one test below and
// KHY_CRASH_CHILD saying how to die, then reads what the child left.
TEST(CrashReporter, WindowsChild) {
    const char* how = std::getenv("KHY_CRASH_CHILD");
    const char* dir = std::getenv("KHY_CRASH_CHILD_DIR");
    if (!how || !dir) GTEST_SKIP() << "only run as a child of the Windows crash tests";
    khy::log::init("crash-test");
    khy::log::get("CrashTest")->info("before the crash {}", 777);
    khy::log::get("CrashTest")->flush();
    for (int i = 0; i < 200 && !logHas("before the crash 777"); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    khy::crash::Options o;
    o.folder = dir;
    o.app = "Crash Test Game";
    o.version = "khy test";
    if (!khy::crash::install(o)) std::_Exit(90);
    khy::crash::setContext("scene", "level 4");
    const std::string h = how;
    if (h == "segv") {
        // An address in the first page, which is never mapped (Linux's
        // mmap_min_addr, macOS's page zero), read through a volatile so
        // neither the compiler nor the analyzer can fold it: the write
        // really happens and faults.
        const volatile uintptr_t bad = 16;
        const uintptr_t address = bad;
        *std::bit_cast<int*>(address) = 1;
    } else if (h == "abort") {
        std::abort();
    } else if (h == "throw") {
        std::thread t([] { throw std::runtime_error("level file is broken"); });
        t.join();
    }
    std::_Exit(91);
}

namespace {

DWORD crashWindowsChild(const fs::path& dir, const char* how) {
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    SetEnvironmentVariableA("KHY_CRASH_CHILD", how);
    SetEnvironmentVariableW(L"KHY_CRASH_CHILD_DIR", dir.wstring().c_str());
    std::wstring cmd = std::wstring(L"\"") + self + L"\" --gtest_filter=CrashReporter.WindowsChild";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    DWORD code = 0;
    if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 120000);
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    SetEnvironmentVariableA("KHY_CRASH_CHILD", nullptr);
    SetEnvironmentVariableA("KHY_CRASH_CHILD_DIR", nullptr);
    return code;
}

} // namespace

TEST(CrashReporter, OnWindowsABadPointerLeavesAReportAndAMinidump) {
    const fs::path dir = freshFolder("khy_crash_win_segv");
    EXPECT_EQ(crashWindowsChild(dir, "segv"), 0xC0000005u) << "the child must still die of the access violation";
    const auto files = khy::crash::reports(dir.string());
    ASSERT_EQ(files.size(), 1u);
    const std::string text = slurp(files[0]);
    EXPECT_NE(text.find("app: Crash Test Game"), std::string::npos);
    EXPECT_NE(text.find("reason: EXCEPTION_ACCESS_VIOLATION (invalid memory access), writing at 0x10"), std::string::npos) << text; // the address written to: 16
    EXPECT_NE(text.find("scene: level 4"), std::string::npos);
    EXPECT_NE(text.find("khy_tests.exe+0x"), std::string::npos) << "the backtrace names the module";
    EXPECT_NE(text.find("before the crash 777"), std::string::npos);
    const std::string dump = khy::crash::dumpFor(files[0]);
    ASSERT_FALSE(dump.empty());
    const std::string bytes = slurp(dump);
    ASSERT_GT(bytes.size(), 1000u);
    EXPECT_EQ(bytes.substr(0, 4), "MDMP");
    fs::remove_all(dir);
}

TEST(CrashReporter, OnWindowsAnAbortAndAnUncaughtExceptionAreReported) {
    const fs::path abortDir = freshFolder("khy_crash_win_abort");
    EXPECT_EQ(crashWindowsChild(abortDir, "abort"), 3u); // abort()'s exit code
    ASSERT_EQ(khy::crash::reports(abortDir.string()).size(), 1u);
    EXPECT_NE(slurp(khy::crash::reports(abortDir.string())[0]).find("reason: abort() (SIGABRT)"), std::string::npos);
    EXPECT_FALSE(khy::crash::dumpFor(khy::crash::reports(abortDir.string())[0]).empty());
    fs::remove_all(abortDir);

    const fs::path throwDir = freshFolder("khy_crash_win_throw");
    crashWindowsChild(throwDir, "throw");
    ASSERT_EQ(khy::crash::reports(throwDir.string()).size(), 1u);
    EXPECT_NE(slurp(khy::crash::reports(throwDir.string())[0]).find("uncaught exception: level file is broken"), std::string::npos);
    fs::remove_all(throwDir);
}

#endif
