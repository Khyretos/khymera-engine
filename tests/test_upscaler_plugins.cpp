#include "TestEnv.h"
#include "khy/UpscalerPlugins.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <system_error>

// Task 129: the drop-in loader finds a vendor shim in the game's upscalers/ folder, says clearly why it skips one,
// and with no folder or no file nothing changes. The shims here are stand-ins (tests/fake_upscaler.cpp).

namespace fs = std::filesystem;

namespace {

fs::path freshDir(const char* name) {
    const fs::path dir = khy_test::tempRoot() / (std::string("khy_upscaler_test_") + name);
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    return dir;
}

void install(const char* fixture, const fs::path& dir) {
    fs::copy_file(fs::path(KHY_UPSCALER_FIXTURE_DIR) / fixture, dir / fixture, fs::copy_options::overwrite_existing);
}

} // namespace

TEST(UpscalerPlugins, NoFolderOrNoFileChangesNothing) {
    EXPECT_TRUE(khy::scanUpscalerPlugins("").empty());
    EXPECT_TRUE(khy::scanUpscalerPlugins((khy_test::tempRoot() / "khy_no_such_upscalers_folder").string()).empty());
    const fs::path dir = freshDir("empty");
    std::ofstream(dir / "notes.txt") << "not a library";
    EXPECT_TRUE(khy::scanUpscalerPlugins(dir.string()).empty()) << "only .so/.dll/.dylib files are looked at";
}

TEST(UpscalerPlugins, AShimDroppedInIsFoundAndNamed) {
    const fs::path dir = freshDir("good");
    install(KHY_UPSCALER_GOOD, dir);
    const auto found = khy::scanUpscalerPlugins(dir.string());
    ASSERT_EQ(found.size(), 1u);
    EXPECT_TRUE(found[0].usable) << found[0].why;
    EXPECT_EQ(found[0].name, "Fake Vendor SR");
    EXPECT_EQ(found[0].vendor, "Khymera tests");
}

TEST(UpscalerPlugins, WrongAbiAndNoVulkanAndNotALibraryAreSkippedWithAReason) {
    const fs::path dir = freshDir("bad");
    install(KHY_UPSCALER_ABI2, dir);
    install(KHY_UPSCALER_D3D12, dir);
    std::ofstream(dir / "broken.so") << "this is text, not a library";
    const auto found = khy::scanUpscalerPlugins(dir.string());
    ASSERT_EQ(found.size(), 3u);
    for (const auto& f : found) {
        EXPECT_FALSE(f.usable) << f.path;
        EXPECT_FALSE(f.why.empty()) << f.path;
    }
    bool abi = false, vulkan = false, load = false;
    for (const auto& f : found) {
        abi |= f.why.find("ABI") != std::string::npos;
        vulkan |= f.why.find("Vulkan") != std::string::npos;
        load |= f.why.find("did not load") != std::string::npos;
    }
    EXPECT_TRUE(abi && vulkan && load);
}
