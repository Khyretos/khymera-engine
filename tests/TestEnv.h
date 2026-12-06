#pragma once
// An environment variable set for one test and put back after (setenv is POSIX; Windows has _putenv_s, "" removes it).

#include <cstdlib>
#include <string>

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

} // namespace khy_test
