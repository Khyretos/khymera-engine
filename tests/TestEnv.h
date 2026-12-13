#pragma once
// An environment variable set for one test and put back after (setenv is POSIX; Windows has _putenv_s, "" removes it).

#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>
#if defined(_WIN32)
#include <process.h>
#else
#include <unistd.h>
#endif

namespace khy_test {

inline void setEnv(const char* name, const std::string& value) {
#if defined(_WIN32)
    _putenv_s(name, value.c_str());
#else
    if (value.empty()) unsetenv(name);
    else setenv(name, value.c_str(), 1);
#endif
}

// Sets `name` to `value` while it lives.
struct ScopedEnv {
    const char* name;
    std::string old;
    ScopedEnv(const char* n, const std::string& value) : name(n) {
        if (const char* v = std::getenv(n)) old = v;
        setEnv(n, value);
    }
    ~ScopedEnv() { setEnv(name, old); }
    ScopedEnv(const ScopedEnv&) = delete;
    ScopedEnv& operator=(const ScopedEnv&) = delete;
};

// This test process's own temp folder, made on first use: temp/khy_tests_<process id>. Every test takes its scratch files
// from here (or ownTemp), never from std::filesystem::temp_directory_path() itself: the gate runs khy_tests in several
// shards at once and suite-repeat runs copies side by side, and two processes using one fixed name removed each other's
// files mid-test (G630; GameManifestTest, Windows 13 Dec). tools/ci/check_test_temp.py refuses the plain temp folder in
// tests/ unless the line says "system temp" (a test about the temp folder itself).
inline const std::filesystem::path& tempRoot() {
    static const std::filesystem::path root = [] {
#if defined(_WIN32)
        const int pid = _getpid();
#else
        const int pid = static_cast<int>(getpid());
#endif
        std::filesystem::path p = std::filesystem::temp_directory_path() / ("khy_tests_" + std::to_string(pid)); // system temp: the root
        std::error_code ec;
        std::filesystem::create_directories(p, ec);
        return p;
    }();
    return root;
}

// A scratch folder that only this test process uses: temp/khy_tests_<process id>/<name>. The name stays as given (a
// test may read it, as a pack's name). The gate runs khy_tests in several shards at once, and two tests in two shards
// that built the same named folder removed each other's files mid-scan (G630).
inline std::filesystem::path ownTemp(const std::string& name) {
    return tempRoot() / name;
}

} // namespace khy_test
