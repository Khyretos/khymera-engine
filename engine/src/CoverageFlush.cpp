#include "CoverageFlush.h"

#include <csignal>
#include <unistd.h>

// Provided by clang's profile runtime; a weak reference is null when the program was not built for coverage.
extern "C" int __llvm_profile_write_file(void) __attribute__((weak));

namespace khy {
namespace {
extern "C" [[noreturn]] void flushAndExit(int sig) {
    __llvm_profile_write_file();
    _exit(128 + sig);
}
} // namespace

void installCoverageFlush() {
    if (!__llvm_profile_write_file) return;
    std::signal(SIGTERM, flushAndExit);
    std::signal(SIGINT, flushAndExit);
}
} // namespace khy
