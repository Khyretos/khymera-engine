// A sound's and a picture's facts read from their headers (khy/MediaInfo.h), on small made-up files.
#include "khy/MediaInfo.h"

#include <gtest/gtest.h>

#include <cstring>

using namespace khy;

namespace {
using Bytes = std::vector<uint8_t>;
void put(Bytes& b, const char* s) { b.insert(b.end(), s, s + std::strlen(s)); }
// Grown first, then written by index: g++ 16 read push_back in these loops as a write past the vector's end
// (-Wstringop-overflow, a false alarm, G526; warnings must stay 0).
void le(Bytes& b, uint32_t v, int n) {
    const size_t at = b.size();
    b.resize(at + size_t(n));
    for (int k = 0; k < n; ++k) b[at + size_t(k)] = uint8_t(v >> (8 * k));
}
void be(Bytes& b, uint32_t v, int n) {
    const size_t at = b.size();
    b.resize(at + size_t(n));
    for (int k = 0; k < n; ++k) b[at + size_t(k)] = uint8_t(v >> (8 * (n - 1 - k)));
}
} // namespace

TEST(MediaInfo, WavGivesCodecRateChannelsBitRateAndLength) {
    Bytes b;
    put(b, "RIFF");
    le(b, 0, 4);
    put(b, "WAVE");
    put(b, "fmt ");
    le(b, 16, 4);
    le(b, 1, 2);          // PCM
    le(b, 2, 2);          // stereo
    le(b, 44100, 4);
    le(b, 44100 * 4, 4);  // bytes a second
    le(b, 4, 2);
    le(b, 16, 2);
    put(b, "data");
    le(b, 44100 * 4 * 3, 4); // three seconds (only the header is here)
    const SoundFileInfo s = readSoundInfo(b);
    ASSERT_TRUE(s.ok) << s.why;
    EXPECT_EQ(s.container, "WAV");
    EXPECT_EQ(s.codec, "PCM 16-bit");
    EXPECT_EQ(s.sampleRate, 44100);
    EXPECT_EQ(s.channels, 2);
    EXPECT_EQ(s.bitrateKbps, 1411);
    EXPECT_NEAR(s.seconds, 3.0, 1e-9);
}

TEST(MediaInfo, FlacOggAndMp3Headers) {
    // FLAC: STREAMINFO with 48000 Hz, 1 channel, 24 bits, 96000 samples (2 s).
    Bytes f;
    put(f, "fLaC");
    f.push_back(0x80); // last block, STREAMINFO
    be(f, 34, 3);
    for (int k = 0; k < 10; ++k) f.push_back(0);
    const uint64_t v = uint64_t(48000) << 44 | uint64_t(0) << 41 | uint64_t(23) << 36 | 96000;
    be(f, uint32_t(v >> 32), 4);
    be(f, uint32_t(v), 4);
    for (int k = 0; k < 16; ++k) f.push_back(0);
    const SoundFileInfo fl = readSoundInfo(f);
    ASSERT_TRUE(fl.ok) << fl.why;
    EXPECT_EQ(fl.sampleRate, 48000);
    EXPECT_EQ(fl.channels, 1);
    EXPECT_EQ(fl.bitsPerSample, 24);
    EXPECT_NEAR(fl.seconds, 2.0, 1e-9);

    // Ogg Vorbis: the first page's identification packet, then a last page at granule 22050 (half a second at 44.1 kHz).
    Bytes o;
    auto page = [&o](uint64_t granule, const Bytes& payload) {
        put(o, "OggS");
        o.push_back(0);
        o.push_back(0);
        le(o, uint32_t(granule), 4);
        le(o, uint32_t(granule >> 32), 4);
        le(o, 1, 4);
        le(o, 0, 4);
        le(o, 0, 4);
        o.push_back(1);
        o.push_back(uint8_t(payload.size()));
        o.insert(o.end(), payload.begin(), payload.end());
    };
    Bytes id;
    id.push_back(1);
    put(id, "vorbis");
    le(id, 0, 4);
    id.push_back(2);
    le(id, 44100, 4);
    le(id, 0, 4);
    le(id, 128000, 4);
    le(id, 0, 4);
    id.push_back(0xB8);
    id.push_back(1);
    page(0, id);
    page(22050, Bytes(10, 0));
    const SoundFileInfo og = readSoundInfo(o);
    ASSERT_TRUE(og.ok) << og.why;
    EXPECT_EQ(og.codec, "Vorbis");
    EXPECT_EQ(og.channels, 2);
    EXPECT_EQ(og.sampleRate, 44100);
    EXPECT_NEAR(og.seconds, 0.5, 1e-9);

    // MP3: an ID3 tag, then MPEG-1 Layer III, 128 kbit/s, 44.1 kHz, joint stereo; 16000 bytes of audio = 1 s.
    Bytes m;
    put(m, "ID3");
    m.insert(m.end(), { 3, 0, 0, 0, 0, 0, 10 });
    m.insert(m.end(), 10, 0);
    m.insert(m.end(), { 0xFF, 0xFB, 0x90, 0x40 });
    m.resize(m.size() + 16000 - 4, 0);
    const size_t second = 20 + 417; // 144 * 128000 / 44100: the next frame, which shows the first is a frame
    m[second] = 0xFF;
    m[second + 1] = 0xFB;
    m[second + 2] = 0x90;
    m[second + 3] = 0x40;
    const SoundFileInfo mp = readSoundInfo(m);
    ASSERT_TRUE(mp.ok) << mp.why;
    EXPECT_EQ(mp.codec, "MPEG-1 Layer III");
    EXPECT_EQ(mp.sampleRate, 44100);
    EXPECT_EQ(mp.channels, 2);
    EXPECT_EQ(mp.bitrateKbps, 128);
    EXPECT_NEAR(mp.seconds, 1.0, 1e-9);

    EXPECT_FALSE(readSoundInfo(Bytes(64, 7)).ok);
    Bytes lone(4000, 0); // one frame-like header and nothing after it: not MP3
    lone[100] = 0xFF;
    lone[101] = 0xFB;
    lone[102] = 0x90;
    lone[103] = 0x40;
    EXPECT_FALSE(readSoundInfo(lone).ok);
}

TEST(MediaInfo, PngJpegAndKtx2Headers) {
    Bytes p = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
    be(p, 13, 4);
    put(p, "IHDR");
    be(p, 640, 4);
    be(p, 480, 4);
    p.push_back(8);
    p.push_back(6); // RGBA
    p.insert(p.end(), { 0, 0, 0, 0, 0, 0, 0 });
    const ImageFileInfo png = readImageInfo(p);
    ASSERT_TRUE(png.ok) << png.why;
    EXPECT_EQ(png.width, 640);
    EXPECT_EQ(png.height, 480);
    EXPECT_TRUE(png.alpha);
    EXPECT_EQ(png.bitsPerChannel, 8);
    EXPECT_EQ(png.pixels, "RGBA, 8 bits a channel");
    EXPECT_EQ(png.mipLevels, 1);

    Bytes j = { 0xFF, 0xD8, 0xFF, 0xE0 };
    be(j, 4, 2);
    j.insert(j.end(), { 0, 0 });
    j.insert(j.end(), { 0xFF, 0xC0 });
    be(j, 17, 2);
    j.push_back(8);
    be(j, 200, 2); // height
    be(j, 300, 2); // width
    j.push_back(3);
    j.resize(j.size() + 12, 0);
    const ImageFileInfo jpg = readImageInfo(j);
    ASSERT_TRUE(jpg.ok) << jpg.why;
    EXPECT_EQ(jpg.width, 300);
    EXPECT_EQ(jpg.height, 200);
    EXPECT_FALSE(jpg.alpha);
    EXPECT_EQ(jpg.pixels, "RGB, 8 bits a channel");

    Bytes k = { 0xAB, 'K', 'T', 'X', ' ', '2', '0', 0xBB, '\r', '\n', 0x1A, '\n' };
    le(k, 145, 4); // BC7
    le(k, 1, 4);
    le(k, 1024, 4);
    le(k, 512, 4);
    le(k, 0, 4);
    le(k, 0, 4);
    le(k, 1, 4);
    le(k, 11, 4); // levels
    le(k, 0, 4);
    const ImageFileInfo ktx = readImageInfo(k);
    ASSERT_TRUE(ktx.ok) << ktx.why;
    EXPECT_EQ(ktx.width, 1024);
    EXPECT_EQ(ktx.height, 512);
    EXPECT_EQ(ktx.mipLevels, 11);
    EXPECT_TRUE(ktx.mipsInFile);
    EXPECT_TRUE(ktx.alpha);
    EXPECT_EQ(ktx.pixels, "BC7 (compressed)");

    EXPECT_FALSE(readImageInfo(Bytes(64, 7)).ok);
}
