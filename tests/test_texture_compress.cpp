#include "khy/Ktx2.h"
#include "khy/TextureCompress.h"
#include "khy/TextureMips.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstring>

namespace {

// A test card: colour gradients, a hard edge and a cutout hole, at a size
// that isn't a multiple of 4 (edge blocks).
std::vector<uint8_t> card(uint32_t w, uint32_t h) {
    std::vector<uint8_t> p(size_t(w) * h * 4);
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) {
            uint8_t* t = &p[(size_t(y) * w + x) * 4];
            t[0] = uint8_t(255 * x / (w - 1));
            t[1] = uint8_t(255 * y / (h - 1));
            t[2] = x < w / 2 ? 40 : 220;
            const float dx = float(x) - static_cast<float>(w) / 2.0f, dy = float(y) - static_cast<float>(h) / 2.0f;
            t[3] = dx * dx + dy * dy < float(w * w) / 16.0f ? 0 : 255;
        }
    return p;
}

double psnr(const uint8_t* a, const uint8_t* b, size_t texels, int channels) {
    double se = 0.0;
    for (size_t i = 0; i < texels; ++i)
        for (int c = 0; c < channels; ++c) {
            const double d = double(a[i * 4 + static_cast<size_t>(c)]) - double(b[i * 4 + static_cast<size_t>(c)]);
            se += d * d;
        }
    const double mse = se / double(texels * static_cast<size_t>(channels));
    return mse == 0.0 ? 99.0 : 10.0 * std::log10(255.0 * 255.0 / mse);
}

} // namespace

TEST(TextureCompress, Bc7RoundTripLooksLikeTheSource) {
    const uint32_t w = 70, h = 45;
    const std::vector<uint8_t> src = card(w, h);
    const std::vector<uint8_t> blocks = khy::encodeBc7(src.data(), w, h, true, 2);
    ASSERT_EQ(blocks.size(), khy::ktx2::levelSize(khy::ktx2::kBc7Srgb, w, h));
    EXPECT_EQ(blocks.size(), size_t(18) * 12 * 16);
    std::vector<uint8_t> back(src.size());
    khy::decodeBc7(blocks.data(), w, h, back.data());
    // BC7 on smooth gradients and a hard edge: well over 35 dB, and the
    // cutout hole stays a hole.
    EXPECT_GT(psnr(src.data(), back.data(), size_t(w) * h, 3), 35.0);
    EXPECT_GT(psnr(src.data(), back.data(), size_t(w) * h, 4), 35.0);
    EXPECT_LT(back[(size_t(h / 2) * w + w / 2) * 4 + 3], 16);
    EXPECT_GT(back[3], 240);
}

TEST(TextureCompress, ThreadCountDoesNotChangeTheResult) {
    const std::vector<uint8_t> src = card(64, 64);
    EXPECT_EQ(khy::encodeBc7(src.data(), 64, 64, true, 1), khy::encodeBc7(src.data(), 64, 64, true, 4));
}

TEST(TextureCompress, CookedImageHasTheSameMipsAsTheLoader) {
    const uint32_t w = 37, h = 20;
    const std::vector<uint8_t> src = card(w, h);
    const khy::ktx2::Image img = khy::cookBc7(src.data(), w, h, true, 2);
    std::vector<uint8_t> chain;
    const uint32_t levels = khy::buildMipChainRgba8(src.data(), w, h, true, chain);
    ASSERT_EQ(img.levels.size(), levels);
    EXPECT_EQ(levels, 6u); // 37 -> 18 -> 9 -> 4 -> 2 -> 1
    EXPECT_EQ(img.pixelFormat, khy::ktx2::kBc7Srgb);
    const std::vector<uint8_t> decoded = khy::toRgba8Chain(img);
    ASSERT_EQ(decoded.size(), chain.size());
    // Lower than level 0 alone: the 4x4 and smaller levels of a card this
    // sharp are mostly edge.
    EXPECT_GT(psnr(chain.data(), decoded.data(), chain.size() / 4, 4), 28.0);
    EXPECT_EQ(khy::cookBc7(src.data(), w, h, false, 1).pixelFormat, khy::ktx2::kBc7Unorm);
}

TEST(Ktx2, WritesAndReadsBackEveryLevel) {
    const std::vector<uint8_t> src = card(33, 17);
    const khy::ktx2::Image img = khy::cookBc7(src.data(), 33, 17, true, 1);
    const std::vector<uint8_t> file = khy::ktx2::write(img);
    ASSERT_TRUE(khy::ktx2::isKtx2(file.data(), file.size()));
    khy::ktx2::Image back;
    std::string why;
    ASSERT_TRUE(khy::ktx2::read(file.data(), file.size(), back, &why)) << why;
    EXPECT_EQ(back.pixelFormat, img.pixelFormat);
    EXPECT_EQ(back.width, 33u);
    EXPECT_EQ(back.height, 17u);
    EXPECT_EQ(back.levels, img.levels);
    // The layout the format asks for: levels stored smallest first, each
    // on a 16-byte boundary, and a data format descriptor saying BC7 sRGB.
    uint64_t off0, off1;
    std::memcpy(&off0, file.data() + 80, 8);
    std::memcpy(&off1, file.data() + 80 + 24, 8);
    EXPECT_GT(off0, off1);
    EXPECT_EQ(off0 % 16, 0u);
    uint32_t dfdOffset, word;
    std::memcpy(&dfdOffset, file.data() + 48, 4);
    std::memcpy(&word, file.data() + dfdOffset + 12, 4);
    EXPECT_EQ(word & 0xFF, 134u);          // KHR_DF_MODEL_BC7
    EXPECT_EQ((word >> 16) & 0xFF, 2u);    // sRGB
}

TEST(Ktx2, RefusesWhatItCannotRead) {
    khy::ktx2::Image img;
    img.pixelFormat = khy::ktx2::kRgba8Unorm;
    img.width = 2;
    img.height = 2;
    img.levels = { std::vector<uint8_t>(16, 7), std::vector<uint8_t>(4, 9) };
    std::vector<uint8_t> file = khy::ktx2::write(img);
    khy::ktx2::Image back;
    std::string why;
    ASSERT_TRUE(khy::ktx2::read(file.data(), file.size(), back, &why)) << why;
    EXPECT_EQ(khy::toRgba8Chain(back).size(), 20u);

    EXPECT_FALSE(khy::ktx2::read(file.data(), 40, back, &why)); // cut short
    std::vector<uint8_t> bad = file;
    bad[0] = 'x';
    EXPECT_FALSE(khy::ktx2::read(bad.data(), bad.size(), back, &why));
    bad = file;
    const uint32_t bc1 = 131; // VK_FORMAT_BC1_RGB_UNORM_BLOCK: not one of ours
    std::memcpy(bad.data() + 12, &bc1, 4);
    EXPECT_FALSE(khy::ktx2::read(bad.data(), bad.size(), back, &why));
    EXPECT_NE(why.find("131"), std::string::npos);
    bad = file;
    const uint32_t zstd = 2;
    std::memcpy(bad.data() + 44, &zstd, 4);
    EXPECT_FALSE(khy::ktx2::read(bad.data(), bad.size(), back, &why));
    bad = file;
    const uint64_t huge = 1ull << 40;
    std::memcpy(bad.data() + 80, &huge, 8);
    EXPECT_FALSE(khy::ktx2::read(bad.data(), bad.size(), back, &why)); // a level past the end
    file.resize(file.size() - 2);
    EXPECT_FALSE(khy::ktx2::read(file.data(), file.size(), back, &why));
}

TEST(TextureCompress, AstcRoundTripLooksLikeTheSource) {
    const uint32_t w = 70, h = 45;
    const std::vector<uint8_t> src = card(w, h);
    for (uint32_t block : { 4u, 6u }) {
        const uint32_t format = block == 4 ? khy::ktx2::kAstc4x4Unorm : khy::ktx2::kAstc6x6Unorm;
        const std::vector<uint8_t> blocks = khy::encodeAstc(src.data(), w, h, block, false, 60.0f, 2);
        ASSERT_EQ(blocks.size(), khy::ktx2::levelSize(format, w, h)) << block;
        std::vector<uint8_t> back(src.size());
        khy::decodeAstc(blocks.data(), w, h, block, false, back.data());
        // 4x4 is near BC7; 6x6 half the bits, softer but still a picture.
        EXPECT_GT(psnr(src.data(), back.data(), size_t(w) * h, 3), block == 4 ? 35.0 : 28.0) << block;
        EXPECT_LT(back[(size_t(h / 2) * w + w / 2) * 4 + 3], 24) << "the cutout hole stays a hole";
    }
}

TEST(TextureCompress, AstcCookedImageWritesAndReadsBack) {
    const uint32_t w = 64, h = 32;
    const std::vector<uint8_t> src = card(w, h);
    const khy::ktx2::Image image = khy::cookAstc(src.data(), w, h, true, 6, 10.0f, 2);
    EXPECT_EQ(image.pixelFormat, khy::ktx2::kAstc6x6Srgb);
    EXPECT_EQ(image.levels.size(), 7u) << "64x32 down to 1x1";
    const std::vector<uint8_t> file = khy::ktx2::write(image);
    khy::ktx2::Image back;
    std::string error;
    ASSERT_TRUE(khy::ktx2::read(file.data(), file.size(), back, &error)) << error;
    EXPECT_EQ(back.pixelFormat, image.pixelFormat);
    EXPECT_TRUE(khy::ktx2::isSrgb(back.pixelFormat));
    EXPECT_EQ(khy::ktx2::astcBlock(back.pixelFormat), 6u);
    EXPECT_EQ(back.levels, image.levels);
    const std::vector<uint8_t> chain = khy::toRgba8Chain(back);
    EXPECT_GT(psnr(src.data(), chain.data(), size_t(w) * h, 3), 28.0) << "the decode fallback gives the picture back";
}

// G461: the phone package cooks colour pictures at 6x6 and data and normal pictures (not sRGB) at 4x4 (khy_texcook --astc=auto);
// the 4x4 linear cook writes the 4x4 Unorm format, reads back and decodes.
TEST(TextureCompress, AstcFourByFourLinearCookIsTheFormatForDataAndNormals) {
    const uint32_t w = 64, h = 32;
    const std::vector<uint8_t> src = card(w, h);
    const khy::ktx2::Image image = khy::cookAstc(src.data(), w, h, false, 4, 10.0f, 2);
    EXPECT_EQ(image.pixelFormat, khy::ktx2::kAstc4x4Unorm);
    const std::vector<uint8_t> file = khy::ktx2::write(image);
    khy::ktx2::Image back;
    std::string error;
    ASSERT_TRUE(khy::ktx2::read(file.data(), file.size(), back, &error)) << error;
    EXPECT_FALSE(khy::ktx2::isSrgb(back.pixelFormat));
    EXPECT_EQ(khy::ktx2::astcBlock(back.pixelFormat), 4u);
    const std::vector<uint8_t> chain = khy::toRgba8Chain(back);
    EXPECT_GT(psnr(src.data(), chain.data(), size_t(w) * h, 3), 30.0);
}
