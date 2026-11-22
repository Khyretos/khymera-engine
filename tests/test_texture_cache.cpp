#include "kke/Ktx2.h"
#include "kke/TextureCache.h"
#include "kke/TextureCompress.h"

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
    const std::string a = kke::texcache::pathFor("/c", 0x1234, true);
    const std::string b = kke::texcache::pathFor("/c", 0x1234, false);
    EXPECT_EQ(fs::path(a).filename().string(), "0000000000001234.ktx2");
    EXPECT_EQ(fs::path(b).filename().string(), "0000000000001234-linear.ktx2");
}

TEST(TextureCache, FolderFollowsTheEnvironment) {
    const char* old = std::getenv("KKE_TEXTURE_CACHE");
    const std::string keep = old ? old : "";
    setEnv("KKE_TEXTURE_CACHE", "0");
    EXPECT_EQ(kke::texcache::folder(), "");
    setEnv("KKE_TEXTURE_CACHE", "somewhere");
    EXPECT_EQ(kke::texcache::folder(), "somewhere");
    setEnv("KKE_TEXTURE_CACHE", keep);
}

// A cooked file comes out complete (all mips, the right format) and decodes
// close to the picture it was made from.
TEST(TextureCache, CooksInTheBackgroundToAWholeKtx2) {
    const fs::path dir = fs::temp_directory_path() / "kke_texcache_test";
    fs::remove_all(dir);
    const uint32_t w = 64, h = 32;
    const std::vector<uint8_t> px = checker(w, h);
    const std::string colour = kke::texcache::pathFor(dir.string(), 42, true);
    const std::string data = kke::texcache::pathFor(dir.string(), 42, false);
    ASSERT_TRUE(kke::texcache::cookLater(colour, px, w, h, true));
    ASSERT_TRUE(kke::texcache::cookLater(data, px, w, h, false));
    kke::texcache::finish();
    EXPECT_EQ(kke::texcache::pending(), 0u);
    for (const auto& [path, srgb] : { std::pair{ colour, true }, std::pair{ data, false } }) {
        std::ifstream in(path, std::ios::binary);
        ASSERT_TRUE(in) << path;
        const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        kke::ktx2::Image img;
        std::string why;
        ASSERT_TRUE(kke::ktx2::read(bytes.data(), bytes.size(), img, &why)) << why;
        EXPECT_EQ(img.pixelFormat, srgb ? kke::ktx2::kBc7Srgb : kke::ktx2::kBc7Unorm);
        EXPECT_EQ(img.width, w);
        EXPECT_EQ(img.height, h);
        EXPECT_EQ(img.levels.size(), 7u); // 64x32 down to 1x1
        std::vector<uint8_t> back(size_t(w) * h * 4);
        kke::decodeBc7(img.levels[0].data(), w, h, back.data());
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
    const fs::path dir = fs::temp_directory_path() / "kke_texcache_cap";
    const size_t big = size_t(300) << 20; // more than the whole cap
    std::vector<uint8_t> huge(big);
    EXPECT_FALSE(kke::texcache::cookLater(kke::texcache::pathFor(dir.string(), 7, true), std::move(huge), 8192, 9600, true));
    kke::texcache::finish();
    EXPECT_FALSE(fs::exists(kke::texcache::pathFor(dir.string(), 7, true)));
}
