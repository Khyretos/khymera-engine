// ENG-F19: Aseprite sprites read as saved (khy/AsepriteFile.h) and twod.aseprite.

#include "TestEnv.h"
#include "khy/AsepriteFile.h"
#include "khy/Index.h"
#include "khy/ScriptTwoD.h"
#include "khy/ScriptVM.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <system_error>
#include <tuple>
#include <vector>

// stb_image_write's zlib compressor (built into the engine by ThumbnailModule.cpp; its header declares it only with the implementation).
extern "C" unsigned char* stbi_zlib_compress(unsigned char* data, int data_len, int* out_len, int quality);

namespace {

// Writes .aseprite files from the published format, as Aseprite lays them out.
struct AseWriter {
    std::vector<uint8_t> out;
    static void u8(std::vector<uint8_t>& b, int v) { b.push_back(uint8_t(v)); }
    static void u16(std::vector<uint8_t>& b, int v) {
        b.push_back(uint8_t(v));
        b.push_back(uint8_t(v >> 8));
    }
    static void u32(std::vector<uint8_t>& b, uint32_t v) {
        for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i)));
    }
    static void str(std::vector<uint8_t>& b, const std::string& s) {
        u16(b, int(s.size()));
        b.insert(b.end(), s.begin(), s.end());
    }
    static std::vector<uint8_t> chunk(int type, const std::vector<uint8_t>& data) {
        std::vector<uint8_t> c;
        u32(c, uint32_t(data.size() + 6));
        u16(c, type);
        c.insert(c.end(), data.begin(), data.end());
        return c;
    }
    static std::vector<uint8_t> layer(const std::string& name, int flags, int type = 0, int level = 0, int opacity = 255) {
        std::vector<uint8_t> d;
        u16(d, flags);
        u16(d, type);
        u16(d, level);
        u16(d, 0);
        u16(d, 0);
        u16(d, 0); // normal
        u8(d, opacity);
        u8(d, 0);
        u8(d, 0);
        u8(d, 0);
        str(d, name);
        return chunk(0x2004, d);
    }
    static std::vector<uint8_t> celHeader(int layer, int x, int y, int opacity, int type) {
        std::vector<uint8_t> d;
        u16(d, layer);
        u16(d, x);
        u16(d, y);
        u8(d, opacity);
        u16(d, type);
        u16(d, 0); // z-index
        for (int i = 0; i < 5; ++i) u8(d, 0);
        return d;
    }
    static std::vector<uint8_t> rawCel(int layer, int x, int y, int w, int h, const std::vector<uint8_t>& px, int opacity = 255) {
        std::vector<uint8_t> d = celHeader(layer, x, y, opacity, 0);
        u16(d, w);
        u16(d, h);
        d.insert(d.end(), px.begin(), px.end());
        return chunk(0x2005, d);
    }
    static std::vector<uint8_t> zipCel(int layer, int x, int y, int w, int h, std::vector<uint8_t> px) {
        std::vector<uint8_t> d = celHeader(layer, x, y, 255, 2);
        u16(d, w);
        u16(d, h);
        int len = 0;
        unsigned char* z = stbi_zlib_compress(px.data(), int(px.size()), &len, 8);
        d.insert(d.end(), z, z + len);
        std::free(z);
        return chunk(0x2005, d);
    }
    static std::vector<uint8_t> linkCel(int layer, int frame) {
        std::vector<uint8_t> d = celHeader(layer, 0, 0, 255, 1);
        u16(d, frame);
        return chunk(0x2005, d);
    }
    static std::vector<uint8_t> tags(const std::vector<std::tuple<std::string, int, int, int>>& list) {
        std::vector<uint8_t> d;
        u16(d, int(list.size()));
        for (int i = 0; i < 8; ++i) u8(d, 0);
        for (const auto& [name, from, to, dir] : list) {
            u16(d, from);
            u16(d, to);
            u8(d, dir);
            u16(d, 0);
            for (int i = 0; i < 10; ++i) u8(d, 0);
            str(d, name);
        }
        return chunk(0x2018, d);
    }
    static std::vector<uint8_t> palette(const std::vector<std::array<uint8_t, 4>>& colours) {
        std::vector<uint8_t> d;
        u32(d, uint32_t(colours.size()));
        u32(d, 0);
        u32(d, uint32_t(colours.size() - 1));
        for (int i = 0; i < 8; ++i) u8(d, 0);
        for (const auto& c : colours) {
            u16(d, 0);
            for (uint8_t v : c) u8(d, v);
        }
        return chunk(0x2019, d);
    }
    // The whole file: a header, then each frame's chunks.
    static std::vector<uint8_t> file(int w, int h, int depth, const std::vector<std::pair<int, std::vector<std::vector<uint8_t>>>>& frames, int transparent = 0) {
        std::vector<uint8_t> b;
        u32(b, 0);
        u16(b, 0xA5E0);
        u16(b, int(frames.size()));
        u16(b, w);
        u16(b, h);
        u16(b, depth);
        u32(b, 1); // layer opacity is valid
        u16(b, 100);
        u32(b, 0);
        u32(b, 0);
        u8(b, transparent);
        for (int i = 0; i < 3; ++i) u8(b, 0);
        u16(b, 0);
        u8(b, 1);
        u8(b, 1);
        u16(b, 0);
        u16(b, 0);
        u16(b, 16);
        u16(b, 16);
        b.resize(128, 0);
        for (const auto& [ms, chunks] : frames) {
            std::vector<uint8_t> body;
            for (const auto& c : chunks) body.insert(body.end(), c.begin(), c.end());
            std::vector<uint8_t> f;
            u32(f, uint32_t(body.size() + 16));
            u16(f, 0xF1FA);
            u16(f, int(chunks.size()));
            u16(f, ms);
            u16(f, 0);
            u32(f, uint32_t(chunks.size()));
            b.insert(b.end(), f.begin(), f.end());
            b.insert(b.end(), body.begin(), body.end());
        }
        const uint32_t size = uint32_t(b.size());
        for (int i = 0; i < 4; ++i) b[size_t(i)] = uint8_t(size >> (8 * i));
        return b;
    }
};

std::vector<uint8_t> solid(int w, int h, std::array<uint8_t, 4> c) {
    std::vector<uint8_t> px;
    for (int i = 0; i < w * h; ++i) px.insert(px.end(), c.begin(), c.end());
    return px;
}

const uint8_t* pixel(const khy::AsepriteFile& f, int frame, int x, int y) { return &f.frames[size_t(frame)].rgba[khy::toIndex((y * f.width + x) * 4)]; }

// A 4x4 knight: 3 frames (the second links the first's body), a half-see-through
// top layer, a hidden layer, a hidden group with a child, walk and bob tags.
std::vector<uint8_t> knight() {
    using W = AseWriter;
    std::vector<std::vector<uint8_t>> f0 = {
        W::layer("body", 1), W::layer("glow", 1, 0, 0, 128), W::layer("sketch", 0), W::layer("extras", 0, 1), W::layer("hat", 1, 0, 1),
        W::zipCel(0, 0, 0, 4, 4, solid(4, 4, { 200, 0, 0, 255 })),
        W::rawCel(1, 2, 2, 4, 4, solid(4, 4, { 0, 0, 200, 255 })), // runs off the right and bottom: clipped
        W::rawCel(2, 0, 0, 4, 4, solid(4, 4, { 0, 255, 0, 255 })), // hidden
        W::rawCel(4, 0, 0, 1, 1, solid(1, 1, { 255, 255, 0, 255 })), // in a hidden group
        W::tags({ { "walk", 0, 2, 0 }, { "bob", 0, 2, 2 }, { "back", 1, 2, 1 } }),
    };
    std::vector<std::vector<uint8_t>> f1 = { W::linkCel(0, 0), W::rawCel(1, -2, -2, 3, 3, solid(3, 3, { 0, 0, 200, 255 }), 128) };
    std::vector<std::vector<uint8_t>> f2 = { W::rawCel(0, 1, 1, 2, 2, solid(2, 2, { 10, 20, 30, 255 })) };
    return W::file(4, 4, 32, { { 100, f0 }, { 50, f1 }, { 250, f2 } });
}

} // namespace

TEST(AsepriteFile, FlattensVisibleLayersWithOpacityLinksAndTags) {
    khy::AsepriteFile f;
    std::string error;
    ASSERT_TRUE(khy::readAseprite(knight(), f, error)) << error;
    EXPECT_EQ(f.width, 4);
    ASSERT_EQ(f.frames.size(), 3u);
    EXPECT_EQ(f.frames[1].ms, 50);
    EXPECT_EQ(f.layers.size(), 5u);
    // Frame 0: red body; blue at half opacity over the bottom-right quarter; no green, no yellow.
    const uint8_t* tl = pixel(f, 0, 0, 0);
    EXPECT_EQ(tl[0], 200);
    EXPECT_EQ(tl[1], 0);
    EXPECT_EQ(tl[3], 255);
    const uint8_t* br = pixel(f, 0, 3, 3);
    EXPECT_NEAR(br[0], 100, 1);
    EXPECT_NEAR(br[2], 100, 1);
    EXPECT_EQ(br[3], 255);
    // Frame 1: the linked body, and the glow (cel and layer at half: a quarter) only at the top-left.
    EXPECT_NEAR(pixel(f, 1, 0, 0)[2], 50, 1);
    EXPECT_EQ(pixel(f, 1, 2, 2)[2], 0);
    EXPECT_EQ(pixel(f, 1, 2, 2)[0], 200);
    // Frame 2: only a 2x2 square in the middle.
    EXPECT_EQ(pixel(f, 2, 0, 0)[3], 0);
    EXPECT_EQ(pixel(f, 2, 1, 1)[0], 10);
    // Tags and the order each plays.
    ASSERT_EQ(f.tags.size(), 3u);
    EXPECT_EQ(f.tags[0].sequence(), (std::vector<int>{ 0, 1, 2 }));
    EXPECT_EQ(f.tags[1].sequence(), (std::vector<int>{ 0, 1, 2, 1 }));
    EXPECT_EQ(f.tags[2].sequence(), (std::vector<int>{ 2, 1 }));
    // A sheet: the frames side by side.
    int w = 0, h = 0;
    const std::vector<uint8_t> sheet = khy::asepriteSheet(f, 2, w, h);
    EXPECT_EQ(w, 8);
    EXPECT_EQ(h, 8);
    EXPECT_EQ(sheet[size_t(((4 + 1) * 8 + 1) * 4)], 10); // frame 2, second row, its (1, 1)
}

TEST(AsepriteFile, IndexedAndGrayscaleSprites) {
    using W = AseWriter;
    khy::AsepriteFile f;
    std::string error;
    // Indexed: index 0 is see-through, 1 and 2 from the palette.
    const std::vector<uint8_t> indexed = W::file(2, 1, 8, { { 100, { W::palette({ { 0, 0, 0, 0 }, { 10, 20, 30, 255 }, { 40, 50, 60, 255 } }), W::layer("a", 1), W::rawCel(0, 0, 0, 2, 1, { 0, 2 }) } } });
    ASSERT_TRUE(khy::readAseprite(indexed, f, error)) << error;
    EXPECT_EQ(pixel(f, 0, 0, 0)[3], 0);
    EXPECT_EQ(pixel(f, 0, 1, 0)[0], 40);
    // Grayscale: value and alpha.
    const std::vector<uint8_t> gray = W::file(1, 1, 16, { { 100, { W::layer("a", 1), W::rawCel(0, 0, 0, 1, 1, { 90, 255 }) } } });
    ASSERT_TRUE(khy::readAseprite(gray, f, error)) << error;
    EXPECT_EQ(pixel(f, 0, 0, 0)[1], 90);
}

TEST(AsepriteFile, BrokenFilesAreRefusedNeverReadPast) {
    const std::vector<uint8_t> good = knight();
    khy::AsepriteFile f;
    std::string error;
    // Every cut short: refused (or, cut in the last frame's padding, read).
    for (size_t n = 0; n < good.size(); ++n) {
        const std::vector<uint8_t> cut(good.begin(), good.begin() + std::ptrdiff_t(n));
        EXPECT_FALSE(khy::readAseprite(cut, f, error)) << n;
    }
    // Random bytes changed: never a crash, and what it reads stays the declared size.
    std::mt19937 rng(7);
    for (int i = 0; i < 3000; ++i) {
        std::vector<uint8_t> bad = good;
        for (int k = 0; k < 1 + i % 4; ++k) bad[rng() % bad.size()] = uint8_t(rng());
        if (khy::readAseprite(bad, f, error)) {
            for (const auto& fr : f.frames) EXPECT_EQ(fr.rgba.size(), size_t(f.width) * size_t(f.height) * 4);
        }
    }
    // Not an Aseprite file at all, or too big for its own good.
    EXPECT_FALSE(khy::readAseprite(std::vector<uint8_t>(200, 0), f, error));
    EXPECT_NE(error.find("A5E0"), std::string::npos);
    std::vector<uint8_t> huge = good;
    huge[8] = 0xFF;
    huge[9] = 0xFF; // 65535 wide
    huge[10] = 0xFF;
    huge[11] = 0xFF; // and tall
    EXPECT_FALSE(khy::readAseprite(huge, f, error));
}

TEST(AsepriteFile, LuaLoadsASheetWithItsTagsForAnimate) {
    const std::filesystem::path dir = khy_test::tempRoot() / ("khy_ase_" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()));
    std::filesystem::create_directories(dir);
    {
        const std::vector<uint8_t> k = knight();
        std::ofstream(dir / "knight.aseprite", std::ios::binary).write(reinterpret_cast<const char*>(k.data()), std::streamsize(k.size()));
        std::ofstream(dir / "broken.aseprite", std::ios::binary) << "nope";
    }
    khy::ScriptVM vm;
    khy::ScriptTwoD td(nullptr);
    td.searchDirs = { dir };
    td.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        local k = assert(twod.aseprite("knight", "knight.aseprite"))
        assert(k.atlas == "knight" and k.frames == 3 and k.width == 4 and k.height == 4 and k.columns == 3)
        assert(math.abs(k.seconds[2] - 0.05) < 1e-6)
        local bob = k.tags.bob
        assert(#bob.frames == 4 and bob.frames[4] == 1 and bob.loop == true)
        assert(math.abs(bob.seconds[3] - 0.25) < 1e-6)
        hero = twod.sprite { atlas = "knight", pos = Vec(0, 0) }
        twod.animate(hero, bob)
        local none, why = twod.aseprite("x", "broken.aseprite")
        assert(none == nil and why:find("broken.aseprite"))
        none, why = twod.aseprite("x", "missing.aseprite")
        assert(none == nil and why:find("missing"))
        assert(not pcall(twod.aseprite, "x", "../knight.aseprite"))
        none, why = twod.aseprite("x", "knight.aseprite", { normal = "broken.aseprite" })
        assert(none == nil and why:find("broken.aseprite"))
    )", "game.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    // Per-frame timing: 0.1 s on frame 0, 0.05 on 1, 0.25 on 2, 0.05 on 1 again.
    std::vector<khy::ScriptTwoD::Quad> quads;
    auto frameUv = [&] {
        td.buildQuads(1.0f, quads);
        return quads.back().uv.x;
    };
    const float f0 = frameUv();
    td.update(0.12f);
    const float f1 = frameUv();
    td.update(0.1f);
    const float f2 = frameUv();
    EXPECT_LT(f0, f1);
    EXPECT_LT(f1, f2);
    td.update(0.2f); // 0.42 s: past frame 2's 0.25
    EXPECT_FLOAT_EQ(frameUv(), f1); // back to frame 1 (ping-pong)
    td.update(0.05f); // 0.47 s: the loop (0.45 s) starts again
    EXPECT_FLOAT_EQ(frameUv(), f0);
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}
