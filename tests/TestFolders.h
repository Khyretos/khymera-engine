#pragma once

// Test folders that go away on every platform. Windows can't remove a read-only file (git makes its objects
// read-only), so fs::remove_all threw "Access is denied" there (khy_tests on MSYS2, n76).

#include <filesystem>
#include <system_error>

namespace khy_test {

// Removes `dir` and everything in it, read-only files too; quietly does nothing when it is not there.
inline void removeTree(const std::filesystem::path& dir) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::exists(dir, ec)) return;
    for (fs::recursive_directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        fs::permissions(it->path(), fs::perms::owner_write, fs::perm_options::add, ec);
    fs::remove_all(dir, ec);
}

} // namespace khy_test
