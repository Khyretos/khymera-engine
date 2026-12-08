// Texture prefetch (khy/TexturePrefetch.h): the last start's textures decoded on workers, taken by Texture::loadFile.
#include "khy/TexturePrefetch.h"
#include "TestEnv.h"

#include <gtest/gtest.h>

#include <stb_image_write.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;

// PC n121 CB start: 1327 ms of models.load made textures on the main thread. A listed texture comes back decoded
// (the same pixels as the file), an unlisted one is decoded by the caller, and the next start's list holds both.
TEST(TexturePrefetch, TheLastStartsTexturesComeBackDecodedAndTheNextListHoldsWhatWasAsked) {
    const fs::path dir = fs::temp_directory_path() / ("khy-texprefetch-" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()));
    fs::remove_all(dir);
    fs::create_directories(dir);
    const unsigned char px[2 * 2 * 4] = { 255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 10, 20, 30, 40 };
    const std::string a = (dir / "a.png").string(), b = (dir / "b.png").string();
    ASSERT_NE(stbi_write_png(a.c_str(), 2, 2, 4, px, 8), 0);
    ASSERT_NE(stbi_write_png(b.c_str(), 2, 2, 4, px, 8), 0);
    const fs::path list = dir / "start.textures";
    std::ofstream(list) << a << "\n";
    const khy_test::ScopedEnv workers("KHY_TEXTURE_PREFETCH", "1");
    ASSERT_EQ(khy::texprefetch::start(list.string()), 1);
    // take() gives up on an entry no worker has begun (the caller is then faster on its own): let the worker start.
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    std::vector<uint8_t> bytes, rgba;
    uint32_t w = 0, h = 0;
    ASSERT_TRUE(khy::texprefetch::take(a, bytes, rgba, w, h));
    EXPECT_EQ(w, 2u);
    EXPECT_EQ(h, 2u);
    ASSERT_EQ(rgba.size(), sizeof px);
    EXPECT_TRUE(std::equal(rgba.begin(), rgba.end(), px));
    EXPECT_EQ(bytes.size(), fs::file_size(a));
    EXPECT_FALSE(khy::texprefetch::take(a, bytes, rgba, w, h)) << "taken once";
    EXPECT_FALSE(khy::texprefetch::take(b, bytes, rgba, w, h)) << "not on the list";
    const fs::path next = dir / "next.textures";
    EXPECT_EQ(khy::texprefetch::finishStart(next.string()), 2);
    std::ifstream in(next);
    std::stringstream text;
    text << in.rdbuf();
    EXPECT_EQ(text.str(), a + "\n" + b + "\n");
    fs::remove_all(dir);
}

// queue (G474 follow-up: a breakable's pictures behind the load screen): files asked for now are decoded on workers and
// taken decoded, also after an earlier start's list was finished; one already queued is not queued again; off: none.
TEST(TexturePrefetch, QueuedFilesComeBackDecoded) {
    const fs::path dir = fs::temp_directory_path() / ("khy-texqueue-" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()));
    fs::remove_all(dir);
    fs::create_directories(dir);
    const unsigned char px[2 * 2 * 4] = { 1, 2, 3, 255, 4, 5, 6, 255, 7, 8, 9, 255, 10, 11, 12, 13 };
    const std::string a = (dir / "qa.png").string(), b = (dir / "qb.png").string();
    ASSERT_NE(stbi_write_png(a.c_str(), 2, 2, 4, px, 8), 0);
    ASSERT_NE(stbi_write_png(b.c_str(), 2, 2, 4, px, 8), 0);
    {
        const khy_test::ScopedEnv off("KHY_TEXTURE_PREFETCH", "0");
        EXPECT_EQ(khy::texprefetch::queue({ a }), 0);
    }
    const khy_test::ScopedEnv workers("KHY_TEXTURE_PREFETCH", "2");
    khy::texprefetch::finishStart((dir / "none.textures").string()); // as after the 20 s of a start
    EXPECT_EQ(khy::texprefetch::queue({ a, b, a, "" }), 2);
    EXPECT_EQ(khy::texprefetch::queue({ b }), 0) << "already queued";
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    std::vector<uint8_t> bytes, rgba;
    uint32_t w = 0, h = 0;
    for (const std::string& f : { b, a }) {
        ASSERT_TRUE(khy::texprefetch::take(f, bytes, rgba, w, h)) << f;
        EXPECT_EQ(w, 2u);
        ASSERT_EQ(rgba.size(), sizeof px);
        EXPECT_TRUE(std::equal(rgba.begin(), rgba.end(), px));
    }
    EXPECT_EQ(khy::texprefetch::queue({}), 0);
    fs::remove_all(dir);
}

// Off (KHY_TEXTURE_PREFETCH=0): no list, nothing taken.
TEST(TexturePrefetch, OffMeansNoList) {
    const khy_test::ScopedEnv off("KHY_TEXTURE_PREFETCH", "0");
    EXPECT_TRUE(khy::texprefetch::listFile("Chaos Buddies").empty());
}
