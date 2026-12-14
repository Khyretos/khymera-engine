#include "TestEnv.h"
#include "khy/Ktx2.h"
#include "khy/TextureCache.h"
#include "khy/TextureCompress.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace {
// setenv/unsetenv are POSIX; Windows has _putenv_s ("" removes it).
void setEnv(const char* name, const std::string& value) {
#if defined(_WIN32)
    _putenv_s(name, value.c_str());
#else
    if (value.empty()) unsetenv(name);
    else setenv(name, value.c_str(), 1);
#endif
}

std::vector<uint8_t> checker(uint32_t w, uint32_t h) {
    std::vector<uint8_t> px(size_t(w) * h * 4);
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) {
            uint8_t* p = &px[(size_t(y) * w + x) * 4];
            const bool on = ((x / 8) + (y / 8)) % 2 == 0;
            p[0] = on ? 220 : 30;
            p[1] = uint8_t(x);
            p[2] = uint8_t(y);
            p[3] = 255;
        }
    return px;
}
} // namespace

TEST(TextureCache, NamesFilesByHashAndColourSpace) {
    const std::string a = khy::texcache::pathFor("/c", 0x1234, true);
    const std::string b = khy::texcache::pathFor("/c", 0x1234, false);
    EXPECT_EQ(fs::path(a).filename().string(), "0000000000001234-m2.ktx2");
    EXPECT_EQ(fs::path(b).filename().string(), "0000000000001234-m2-linear.ktx2");
}

TEST(TextureCache, FolderFollowsTheEnvironment) {
    const char* old = std::getenv("KHY_TEXTURE_CACHE");
    const std::string keep = old ? old : "";
    setEnv("KHY_TEXTURE_CACHE", "0");
    EXPECT_EQ(khy::texcache::folder(), "");
    setEnv("KHY_TEXTURE_CACHE", "somewhere");
    EXPECT_EQ(khy::texcache::folder(), "somewhere");
    setEnv("KHY_TEXTURE_CACHE", keep);
}

// A cooked file comes out complete (all mips, the right format) and decodes
// close to the picture it was made from.
TEST(TextureCache, CooksInTheBackgroundToAWholeKtx2) {
    const fs::path dir = khy_test::tempRoot() / "khy_texcache_test";
    fs::remove_all(dir);
    const uint32_t w = 64, h = 32;
    const std::vector<uint8_t> px = checker(w, h);
    const std::string colour = khy::texcache::pathFor(dir.string(), 42, true);
    const std::string data = khy::texcache::pathFor(dir.string(), 42, false);
    ASSERT_TRUE(khy::texcache::cookLater(colour, px, w, h, true));
    ASSERT_TRUE(khy::texcache::cookLater(data, px, w, h, false));
    khy::texcache::finish();
    EXPECT_EQ(khy::texcache::pending(), 0u);
    for (const auto& [path, srgb] : { std::pair{ colour, true }, std::pair{ data, false } }) {
        std::ifstream in(path, std::ios::binary);
        ASSERT_TRUE(in) << path;
        const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        khy::ktx2::Image img;
        std::string why;
        ASSERT_TRUE(khy::ktx2::read(bytes.data(), bytes.size(), img, &why)) << why;
        EXPECT_EQ(img.pixelFormat, srgb ? khy::ktx2::kBc7Srgb : khy::ktx2::kBc7Unorm);
        EXPECT_EQ(img.width, w);
        EXPECT_EQ(img.height, h);
        EXPECT_EQ(img.levels.size(), 7u); // 64x32 down to 1x1
        std::vector<uint8_t> back(size_t(w) * h * 4);
        khy::decodeBc7(img.levels[0].data(), w, h, back.data());
        int worst = 0;
        for (size_t i = 0; i < back.size(); ++i) worst = std::max(worst, std::abs(int(back[i]) - int(px[i])));
        EXPECT_LE(worst, 24);
    }
    // No temporary files left behind.
    for (const auto& e : fs::directory_iterator(dir)) EXPECT_EQ(e.path().extension(), ".ktx2") << e.path();
    fs::remove_all(dir);
}

// Past the memory cap a job is dropped (cooked on a later start), never queued.
TEST(TextureCache, RefusesJobsPastTheMemoryCap) {
    const fs::path dir = khy_test::tempRoot() / "khy_texcache_cap";
    const size_t big = size_t(300) << 20; // more than the whole cap
    std::vector<uint8_t> huge(big);
    EXPECT_FALSE(khy::texcache::cookLater(khy::texcache::pathFor(dir.string(), 7, true), std::move(huge), 8192, 9600, true));
    khy::texcache::finish();
    EXPECT_FALSE(fs::exists(khy::texcache::pathFor(dir.string(), 7, true)));
}
