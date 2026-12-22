// Credit: see khy/MediaInfo.h.
#include "khy/Parse.h"
#include "khy/MediaInfo.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace khy {

namespace {

using Bytes = std::vector<uint8_t>;

bool has(const Bytes& b, size_t at, size_t n) { return at <= b.size() && n <= b.size() - at; }
uint32_t le16(const Bytes& b, size_t at) { return has(b, at, 2) ? uint32_t(b[at]) | uint32_t(b[at + 1]) << 8 : 0; }
uint32_t le32(const Bytes& b, size_t at) { return has(b, at, 4) ? le16(b, at) | le16(b, at + 2) << 16 : 0; }
uint64_t le64(const Bytes& b, size_t at) { return has(b, at, 8) ? uint64_t(le32(b, at)) | uint64_t(le32(b, at + 4)) << 32 : 0; }
uint32_t be16(const Bytes& b, size_t at) { return has(b, at, 2) ? uint32_t(b[at]) << 8 | uint32_t(b[at + 1]) : 0; }
uint32_t be32(const Bytes& b, size_t at) { return has(b, at, 4) ? be16(b, at) << 16 | be16(b, at + 2) : 0; }
bool tag(const Bytes& b, size_t at, const char* t) {
    const size_t n = std::strlen(t);
    return has(b, at, n) && std::memcmp(b.data() + at, t, n) == 0;
}

SoundFileInfo soundFail(const std::string& why) {
    SoundFileInfo s;
    s.why = why;
    return s;
}

std::string wavCodec(uint32_t format, int bits) {
    switch (format) {
    case 1: return "PCM " + std::to_string(bits) + "-bit";
    case 2: return "Microsoft ADPCM";
    case 3: return "Float " + std::to_string(bits) + "-bit";
    case 6: return "A-law";
    case 7: return "mu-law";
    case 0x11: return "IMA ADPCM";
    case 0x55: return "MP3";
    default: return "format " + std::to_string(format);
    }
}

SoundFileInfo readWav(const Bytes& b) {
    SoundFileInfo s;
    s.container = "WAV";
    uint32_t format = 0, byteRate = 0;
    uint64_t dataBytes = 0;
    bool fmt = false;
    for (size_t at = 12; has(b, at, 8);) {
        const uint32_t size = le32(b, at + 4);
        if (tag(b, at, "fmt ") && size >= 16) {
            format = le16(b, at + 8);
            s.channels = int(le16(b, at + 10));
            s.sampleRate = int(le32(b, at + 12));
            byteRate = le32(b, at + 16);
            s.bitsPerSample = int(le16(b, at + 22));
            if (format == 0xFFFE && size >= 26) format = le16(b, at + 32); // WAVE_FORMAT_EXTENSIBLE: the sub-format's first two bytes
            fmt = true;
        } else if (tag(b, at, "data")) {
            dataBytes = size; // the header's size, so only the file's start need be read
            break;
        }
        at += 8 + size + (size & 1);
    }
    if (!fmt) return soundFail("a WAV file without its format chunk");
    s.codec = wavCodec(format, s.bitsPerSample);
    if (format != 1 && format != 3) s.bitsPerSample = 0;
    if (byteRate > 0) {
        s.seconds = double(dataBytes) / double(byteRate);
        s.bitrateKbps = int(std::lround(double(byteRate) * 8.0 / 1000.0));
    }
    s.ok = s.sampleRate > 0 && s.channels > 0;
    if (!s.ok) s.why = "a WAV file with no sample rate or channels";
    return s;
}

// An 80-bit IEEE extended float (AIFF's sample rate).
double extended80(const Bytes& b, size_t at) {
    if (!has(b, at, 10)) return 0.0;
    const int exponent = int(be16(b, at) & 0x7FFF) - 16383 - 63;
    const uint64_t mantissa = uint64_t(be32(b, at + 2)) << 32 | be32(b, at + 6);
    return std::ldexp(double(mantissa), exponent);
}

SoundFileInfo readAiff(const Bytes& b) {
    SoundFileInfo s;
    s.container = tag(b, 8, "AIFC") ? "AIFF-C" : "AIFF";
    for (size_t at = 12; has(b, at, 8);) {
        const uint32_t size = be32(b, at + 4);
        if (tag(b, at, "COMM") && size >= 18) {
            s.channels = int(be16(b, at + 8));
            const uint32_t frames = be32(b, at + 10);
            s.bitsPerSample = int(be16(b, at + 14));
            s.sampleRate = int(std::lround(extended80(b, at + 16)));
            s.codec = "PCM " + std::to_string(s.bitsPerSample) + "-bit";
            if (s.container == "AIFF-C" && has(b, at + 26, 4)) s.codec = std::string(reinterpret_cast<const char*>(b.data() + at + 26), 4);
            if (s.sampleRate > 0) s.seconds = double(frames) / s.sampleRate;
            s.bitrateKbps = int(std::lround(double(s.sampleRate) * s.channels * s.bitsPerSample / 1000.0));
            s.ok = s.sampleRate > 0 && s.channels > 0;
            return s;
        }
        at += 8 + size + (size & 1);
    }
    return soundFail("an AIFF file without its COMM chunk");
}

size_t skipId3(const Bytes& b) {
    if (!tag(b, 0, "ID3") || !has(b, 0, 10)) return 0;
    const size_t size = size_t(b[6] & 0x7F) << 21 | size_t(b[7] & 0x7F) << 14 | size_t(b[8] & 0x7F) << 7 | size_t(b[9] & 0x7F);
    return 10 + size + ((b[5] & 0x10) ? 10 : 0);
}

SoundFileInfo readFlac(const Bytes& b, size_t at) {
    SoundFileInfo s;
    s.container = "FLAC";
    s.codec = "FLAC (lossless)";
    // The first metadata block is STREAMINFO: 18 bytes in, 20 bits rate, 3 bits channels-1, 5 bits bits-1, 36 bits samples.
    const size_t info = at + 4 + 4;
    if ((b[at + 4] & 0x7F) != 0 || !has(b, info, 34)) return soundFail("a FLAC file without its STREAMINFO block");
    const uint64_t v = uint64_t(be32(b, info + 10)) << 32 | be32(b, info + 14);
    s.sampleRate = int(v >> 44);
    s.channels = int((v >> 41) & 7) + 1;
    s.bitsPerSample = int((v >> 36) & 31) + 1;
    const uint64_t samples = v & 0xFFFFFFFFFull;
    if (s.sampleRate > 0 && samples > 0) {
        s.seconds = double(samples) / s.sampleRate;
        s.bitrateKbps = int(std::lround(double(b.size()) * 8.0 / s.seconds / 1000.0));
    }
    s.ok = s.sampleRate > 0;
    return s;
}

SoundFileInfo readOgg(const Bytes& b) {
    SoundFileInfo s;
    s.container = "Ogg";
    const size_t segs = has(b, 26, 1) ? b[26] : 0;
    const size_t p = 27 + segs; // the first packet
    int preSkip = 0;
    bool opus = false;
    if (b.size() > p + 30 && b[p] == 1 && tag(b, p + 1, "vorbis")) {
        s.codec = "Vorbis";
        s.channels = b[p + 11];
        s.sampleRate = int(le32(b, p + 12));
        s.bitrateKbps = int(le32(b, p + 20) / 1000); // nominal; the file's average below wins when the length is known
    } else if (tag(b, p, "OpusHead") && has(b, p + 16, 1)) {
        opus = true;
        s.codec = "Opus";
        s.channels = b[p + 9];
        preSkip = int(le16(b, p + 10));
        s.sampleRate = 48000; // Opus always decodes at 48 kHz (the header's rate is the original's, for information)
    } else if (tag(b, p, "\x7f" "FLAC")) {
        s.codec = "FLAC (lossless)";
        if (tag(b, p + 9, "fLaC")) {
            SoundFileInfo f = readFlac(b, p + 9);
            s.sampleRate = f.sampleRate;
            s.channels = f.channels;
            s.bitsPerSample = f.bitsPerSample;
        }
    } else {
        return soundFail("an Ogg file whose first stream is not Vorbis, Opus or FLAC");
    }
    // Length: the granule position of the last page.
    for (size_t at = b.size() >= 27 ? b.size() - 27 : 0;; --at) {
        if (tag(b, at, "OggS") && has(b, at, 14)) {
            const uint64_t granule = le64(b, at + 6);
            if (granule != ~0ull && s.sampleRate > 0)
                s.seconds = std::max(0.0, (double(granule) - (opus ? preSkip : 0)) / s.sampleRate);
            break;
        }
        if (at == 0 || b.size() - at > 70000) break; // a page is at most 65307 bytes
    }
    if (s.seconds > 0.0) s.bitrateKbps = int(std::lround(double(b.size()) * 8.0 / s.seconds / 1000.0));
    s.variableBitrate = true;
    s.ok = s.sampleRate > 0 && s.channels > 0;
    return s;
}

SoundFileInfo readMp3(const Bytes& b, size_t start) {
    static const int kRate[3][15] = {
        { 0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448 }, // MPEG-1 Layer I
        { 0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384 },    // MPEG-1 Layer II
        { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 },     // MPEG-1 Layer III
    };
    static const int kRate2[2][15] = {
        { 0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256 }, // MPEG-2/2.5 Layer I
        { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160 },      // MPEG-2/2.5 Layer II and III
    };
    static const int kSampleRate[3] = { 44100, 48000, 32000 };
    for (size_t at = start; has(b, at, 4) && at < start + 65536; ++at) {
        if (b[at] != 0xFF || (b[at + 1] & 0xE0) != 0xE0) continue;
        const uint32_t h = be32(b, at);
        const int version = int(h >> 19) & 3; // 0 MPEG-2.5, 2 MPEG-2, 3 MPEG-1
        const int layer = 4 - (int(h >> 17) & 3); // 1, 2 or 3
        const int rateIndex = int(h >> 12) & 15;
        const int srIndex = int(h >> 10) & 3;
        if (version == 1 || layer == 4 || rateIndex == 0 || rateIndex == 15 || srIndex == 3) continue;
        const bool mpeg1 = version == 3;
        {
            // A real frame is followed by another of the same kind (any 11 set bits in a picture's data are not a frame).
            const int k = mpeg1 ? kRate[layer - 1][rateIndex] : kRate2[layer == 1 ? 0 : 1][rateIndex];
            const int sr = kSampleRate[srIndex] / (mpeg1 ? 1 : version == 2 ? 2 : 4);
            const int pad = int(h >> 9) & 1;
            const size_t len = layer == 1 ? size_t((12 * k * 1000 / sr + pad) * 4)
                                          : size_t((layer == 3 && !mpeg1 ? 72 : 144) * k * 1000 / sr + pad);
            const uint32_t n = be32(b, at + len);
            if (len < 4 || !has(b, at + len, 4) || (n & 0xFFFE0C00u) != (h & 0xFFFE0C00u)) continue;
        }
        SoundFileInfo s;
        s.container = "MP3";
        s.codec = std::string(mpeg1 ? "MPEG-1" : version == 2 ? "MPEG-2" : "MPEG-2.5") + " Layer " + (layer == 1 ? "I" : layer == 2 ? "II" : "III");
        s.sampleRate = kSampleRate[srIndex] / (mpeg1 ? 1 : version == 2 ? 2 : 4);
        const bool mono = ((h >> 6) & 3) == 3;
        s.channels = mono ? 1 : 2;
        const int kbps = mpeg1 ? kRate[layer - 1][rateIndex] : kRate2[layer == 1 ? 0 : 1][rateIndex];
        const int perFrame = layer == 1 ? 384 : (layer == 3 && !mpeg1) ? 576 : 1152;
        const size_t audioBytes = b.size() - at;
        // A Xing/Info (or VBRI) tag in the first frame counts the frames: exact length, and a VBR file's true average.
        const size_t side = mpeg1 ? (mono ? 17 : 32) : (mono ? 9 : 17);
        uint32_t frames = 0;
        if (tag(b, at + 4 + side, "Xing") || tag(b, at + 4 + side, "Info")) {
            s.variableBitrate = tag(b, at + 4 + side, "Xing");
            if (be32(b, at + 8 + side) & 1) frames = be32(b, at + 12 + side);
        } else if (tag(b, at + 36, "VBRI")) {
            s.variableBitrate = true;
            frames = be32(b, at + 36 + 14);
        }
        if (frames > 0) s.seconds = double(frames) * perFrame / s.sampleRate;
        else if (kbps > 0) s.seconds = double(audioBytes) * 8.0 / (kbps * 1000.0);
        s.bitrateKbps = s.variableBitrate && s.seconds > 0.0 ? int(std::lround(double(audioBytes) * 8.0 / s.seconds / 1000.0)) : kbps;
        s.ok = true;
        return s;
    }
    return soundFail("no MPEG audio frame found");
}

ImageFileInfo imageFail(const std::string& why) {
    ImageFileInfo i;
    i.why = why;
    return i;
}

std::string channelWords(int channels, bool alpha) {
    switch (channels) {
    case 1: return "grey";
    case 2: return alpha ? "grey + alpha" : "two channels";
    case 3: return "RGB";
    case 4: return alpha ? "RGBA" : "four channels";
    default: return std::to_string(channels) + " channels";
    }
}

void describePlain(ImageFileInfo& i) {
    i.pixels = channelWords(i.channels, i.alpha) + ", " + std::to_string(i.bitsPerChannel) + (i.bitsPerChannel == 1 ? " bit" : " bits") + " a channel";
}

ImageFileInfo readPng(const Bytes& b) {
    ImageFileInfo i;
    i.format = "PNG";
    if (!tag(b, 12, "IHDR")) return imageFail("a PNG file without its IHDR chunk");
    i.width = int(be32(b, 16));
    i.height = int(be32(b, 20));
    i.bitsPerChannel = b.size() > 24 ? b[24] : 0;
    const int colourType = b.size() > 25 ? b[25] : 0;
    i.channels = colourType == 0 ? 1 : colourType == 2 ? 3 : colourType == 3 ? 3 : colourType == 4 ? 2 : 4;
    i.alpha = colourType == 4 || colourType == 6;
    for (size_t at = 8; has(b, at, 8);) { // a tRNS chunk before the pixels: a transparent colour (or palette alphas)
        const uint32_t size = be32(b, at);
        if (tag(b, at + 4, "tRNS")) i.alpha = true;
        if (tag(b, at + 4, "IDAT") || tag(b, at + 4, "IEND")) break;
        at += 12 + size;
    }
    if (colourType == 3) {
        i.pixels = std::string("palette, ") + std::to_string(i.bitsPerChannel) + " bits a pixel" + (i.alpha ? ", with transparent colours" : "");
        i.bitsPerChannel = 8;
    } else {
        describePlain(i);
    }
    i.ok = i.width > 0 && i.height > 0;
    return i;
}

ImageFileInfo readJpeg(const Bytes& b) {
    ImageFileInfo i;
    i.format = "JPEG";
    for (size_t at = 2; has(b, at, 4);) {
        if (b[at] != 0xFF) return imageFail("a JPEG file with a broken marker");
        const uint8_t m = b[at + 1];
        if (m == 0xFF) {
            ++at;
            continue;
        }
        const uint32_t size = be16(b, at + 2);
        if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) {
            i.bitsPerChannel = has(b, at + 4, 1) ? b[at + 4] : 0;
            i.height = int(be16(b, at + 5));
            i.width = int(be16(b, at + 7));
            i.channels = has(b, at + 9, 1) ? b[at + 9] : 0;
            describePlain(i);
            if (m == 0xC2) i.pixels += ", progressive";
            i.ok = i.width > 0 && i.height > 0;
            return i;
        }
        at += 2 + size;
    }
    return imageFail("a JPEG file without its frame header");
}

std::string ktx2FormatName(uint32_t f, bool& alpha, int& bits, int& channels) {
    alpha = false;
    bits = 0;
    channels = 0;
    switch (f) {
    case 0: return "chosen when it loads (Basis Universal)";
    case 9: case 15: bits = 8; channels = 1; return "R8";
    case 16: case 22: bits = 8; channels = 2; return "RG8";
    case 23: case 29: bits = 8; channels = 3; return "RGB8";
    case 37: bits = 8; channels = 4; alpha = true; return "RGBA8";
    case 43: bits = 8; channels = 4; alpha = true; return "RGBA8 sRGB";
    case 44: bits = 8; channels = 4; alpha = true; return "BGRA8";
    case 50: bits = 8; channels = 4; alpha = true; return "BGRA8 sRGB";
    case 76: bits = 16; channels = 1; return "R16 float";
    case 83: bits = 16; channels = 2; return "RG16 float";
    case 97: bits = 16; channels = 4; alpha = true; return "RGBA16 float";
    case 100: bits = 32; channels = 1; return "R32 float";
    case 109: bits = 32; channels = 4; alpha = true; return "RGBA32 float";
    case 122: bits = 0; channels = 3; return "B10G11R11 float";
    case 131: return "BC1 RGB (compressed)";
    case 132: return "BC1 RGB sRGB (compressed)";
    case 133: alpha = true; return "BC1 RGBA (compressed)";
    case 134: alpha = true; return "BC1 RGBA sRGB (compressed)";
    case 135: alpha = true; return "BC2 (compressed)";
    case 136: alpha = true; return "BC2 sRGB (compressed)";
    case 137: alpha = true; return "BC3 (compressed)";
    case 138: alpha = true; return "BC3 sRGB (compressed)";
    case 139: return "BC4 (compressed)";
    case 140: return "BC4 signed (compressed)";
    case 141: return "BC5 (compressed, normal maps)";
    case 142: return "BC5 signed (compressed)";
    case 143: return "BC6H (compressed HDR)";
    case 144: return "BC6H signed (compressed HDR)";
    case 145: alpha = true; return "BC7 (compressed)";
    case 146: alpha = true; return "BC7 sRGB (compressed)";
    case 147: case 148: return "ETC2 RGB (compressed)";
    case 151: case 152: alpha = true; return "ETC2 RGBA (compressed)";
    case 157: case 158: alpha = true; return "ASTC 4x4 (compressed)";
    default: return "GPU format " + std::to_string(f);
    }
}

ImageFileInfo readKtx2(const Bytes& b) {
    ImageFileInfo i;
    i.format = "KTX2";
    const uint32_t vk = le32(b, 12);
    i.width = int(le32(b, 20));
    i.height = int(le32(b, 24));
    i.mipLevels = std::max(1, int(le32(b, 40)));
    i.mipsInFile = true;
    const uint32_t super = le32(b, 44);
    i.pixels = ktx2FormatName(vk, i.alpha, i.bitsPerChannel, i.channels);
    if (super == 1) i.pixels += ", BasisLZ";
    else if (super == 2) i.pixels += ", Zstandard";
    else if (super == 3) i.pixels += ", zlib";
    if (le32(b, 36) == 6) i.pixels += ", cube map";
    i.ok = i.width > 0;
    return i;
}

ImageFileInfo readDds(const Bytes& b) {
    ImageFileInfo i;
    i.format = "DDS";
    i.height = int(le32(b, 12));
    i.width = int(le32(b, 16));
    i.mipLevels = std::max(1, int(le32(b, 28)));
    i.mipsInFile = true;
    const uint32_t flags = le32(b, 80);
    if (flags & 4) { // a four-character code
        const std::string four = has(b, 84, 4) ? std::string(reinterpret_cast<const char*>(b.data() + 84), 4) : "";
        if (four == "DX10") {
            const uint32_t dxgi = le32(b, 128);
            static const struct { uint32_t f; const char* name; bool alpha; } kDxgi[] = {
                { 71, "BC1 (compressed)", true }, { 72, "BC1 sRGB (compressed)", true }, { 74, "BC2 (compressed)", true },
                { 77, "BC3 (compressed)", true }, { 78, "BC3 sRGB (compressed)", true }, { 80, "BC4 (compressed)", false },
                { 83, "BC5 (compressed, normal maps)", false }, { 95, "BC6H (compressed HDR)", false },
                { 98, "BC7 (compressed)", true }, { 99, "BC7 sRGB (compressed)", true }, { 28, "RGBA8", true },
                { 29, "RGBA8 sRGB", true }, { 10, "RGBA16 float", true }, { 2, "RGBA32 float", true },
            };
            i.pixels = "DXGI format " + std::to_string(dxgi);
            for (const auto& d : kDxgi)
                if (d.f == dxgi) {
                    i.pixels = d.name;
                    i.alpha = d.alpha;
                }
        } else {
            i.pixels = four == "DXT1" ? "BC1 (compressed)" : four == "DXT3" ? "BC2 (compressed)" : four == "DXT5" ? "BC3 (compressed)"
                     : four == "ATI1" || four == "BC4U" ? "BC4 (compressed)" : four == "ATI2" || four == "BC5U" ? "BC5 (compressed, normal maps)"
                                                                                                         : four + " (compressed)";
            i.alpha = four == "DXT3" || four == "DXT5";
        }
    } else {
        const int bitCount = int(le32(b, 88));
        i.alpha = (flags & 1) && le32(b, 104) != 0;
        i.channels = bitCount >= 32 || i.alpha ? 4 : bitCount >= 24 ? 3 : 1;
        i.bitsPerChannel = 8;
        describePlain(i);
    }
    i.ok = i.width > 0 && i.height > 0;
    return i;
}

ImageFileInfo readHdr(const Bytes& b) {
    ImageFileInfo i;
    i.format = "Radiance HDR";
    // Text lines up to an empty one, then "-Y <height> +X <width>".
    size_t at = 0, lineStart = 0;
    bool blank = false;
    for (; at < b.size() && at < 8192; ++at) {
        if (b[at] != '\n') continue;
        if (at == lineStart) {
            blank = true;
            lineStart = at + 1;
            break;
        }
        lineStart = at + 1;
    }
    if (!blank) return imageFail("a Radiance HDR file without its size line");
    std::string line;
    for (size_t k = lineStart; k < b.size() && b[k] != '\n' && line.size() < 64; ++k) line.push_back(char(b[k]));
    int h = 0, w = 0;
    const size_t across = line.find_last_of("+-"); // "-Y 512 +X 1024"
    if (across == std::string::npos || across < 3 || line.size() < across + 3 || readNumbers(std::string_view(line).substr(2), ' ', h) != 1 ||
        readNumbers(std::string_view(line).substr(across + 2), ' ', w) != 1)
        return imageFail("a Radiance HDR file with an odd size line");
    i.width = w;
    i.height = h;
    i.channels = 3;
    i.bitsPerChannel = 32;
    i.pixels = "RGB, shared exponent (RGBE), high dynamic range";
    i.ok = w > 0 && h > 0;
    return i;
}

ImageFileInfo readWebp(const Bytes& b) {
    ImageFileInfo i;
    i.format = "WebP";
    i.bitsPerChannel = 8;
    if (tag(b, 12, "VP8 ")) {
        i.width = int(le16(b, 26) & 0x3FFF);
        i.height = int(le16(b, 28) & 0x3FFF);
        i.channels = 3;
        i.pixels = "RGB, 8 bits a channel, lossy";
    } else if (tag(b, 12, "VP8L")) {
        const uint32_t v = le32(b, 21);
        i.width = int(v & 0x3FFF) + 1;
        i.height = int((v >> 14) & 0x3FFF) + 1;
        i.alpha = (v >> 28) & 1;
        i.channels = i.alpha ? 4 : 3;
        i.pixels = channelWords(i.channels, i.alpha) + ", 8 bits a channel, lossless";
    } else if (tag(b, 12, "VP8X")) {
        i.alpha = (b.size() > 20 && (b[20] & 0x10));
        i.width = int(le32(b, 24) & 0xFFFFFF) + 1;
        i.height = int(le32(b, 27) & 0xFFFFFF) + 1;
        i.channels = i.alpha ? 4 : 3;
        i.pixels = channelWords(i.channels, i.alpha) + ", 8 bits a channel" + ((b.size() > 20 && (b[20] & 0x02)) ? ", animated" : "");
    } else {
        return imageFail("a WebP file of an unknown kind");
    }
    i.ok = i.width > 0 && i.height > 0;
    return i;
}

ImageFileInfo readTiff(const Bytes& b) {
    ImageFileInfo i;
    i.format = "TIFF";
    const bool little = b[0] == 'I';
    auto u16 = [&](size_t at) { return little ? le16(b, at) : be16(b, at); };
    auto u32 = [&](size_t at) { return little ? le32(b, at) : be32(b, at); };
    const size_t ifd = u32(4);
    const uint32_t count = u16(ifd);
    int extra = 0;
    i.channels = 1;
    i.bitsPerChannel = 1;
    for (uint32_t k = 0; k < count && k < 512; ++k) {
        const size_t e = ifd + 2 + k * 12;
        if (!has(b, e, 12)) break;
        const uint32_t id = u16(e), type = u16(e + 2);
        const uint32_t value = type == 3 ? u16(e + 8) : u32(e + 8);
        if (id == 256) i.width = int(value);
        else if (id == 257) i.height = int(value);
        else if (id == 258) i.bitsPerChannel = int(u32(e + 4) == 1 ? value : u16(u32(e + 8))); // more than one: an offset to the list
        else if (id == 277) i.channels = int(value);
        else if (id == 338) extra = int(value) != 0 ? 1 : 0;
    }
    i.alpha = extra > 0 || i.channels == 4;
    describePlain(i);
    i.ok = i.width > 0 && i.height > 0;
    return i;
}

ImageFileInfo readExr(const Bytes& b) {
    ImageFileInfo i;
    i.format = "OpenEXR";
    // Attributes: name\0 type\0 size(4) value, until an empty name.
    size_t at = 8;
    int pixelType = -1;
    while (has(b, at, 1) && b[at] != 0 && at < 65536) {
        auto readString = [&](size_t& p) {
            std::string s;
            while (p < b.size() && b[p] != 0 && s.size() < 256) s.push_back(char(b[p++]));
            ++p;
            return s;
        };
        const std::string name = readString(at);
        const std::string type = readString(at);
        const uint32_t size = le32(b, at);
        at += 4;
        if (name == "dataWindow" && type == "box2i" && size >= 16) {
            i.width = int(int32_t(le32(b, at + 8)) - int32_t(le32(b, at)) + 1);
            i.height = int(int32_t(le32(b, at + 12)) - int32_t(le32(b, at + 4)) + 1);
        } else if (name == "channels" && type == "chlist") {
            size_t p = at;
            while (p < at + size && has(b, p, 1) && b[p] != 0) {
                const std::string ch = readString(p);
                pixelType = int(le32(b, p));
                p += 16;
                ++i.channels;
                if (ch == "A" || (ch.size() > 2 && ch.substr(ch.size() - 2) == ".A")) i.alpha = true;
            }
        }
        at += size;
    }
    i.bitsPerChannel = pixelType == 1 ? 16 : 32;
    i.pixels = channelWords(i.channels, i.alpha) + ", " + (pixelType == 0 ? "32-bit whole numbers" : pixelType == 1 ? "16-bit float (half)" : "32-bit float") +
               ", high dynamic range";
    i.ok = i.width > 0 && i.height > 0;
    return i;
}

} // namespace

SoundFileInfo readSoundInfo(const std::vector<uint8_t>& b) {
    if (b.size() < 12) return soundFail("too short for a sound file");
    if (tag(b, 0, "RIFF") && tag(b, 8, "WAVE")) return readWav(b);
    if (tag(b, 0, "FORM") && (tag(b, 8, "AIFF") || tag(b, 8, "AIFC"))) return readAiff(b);
    if (tag(b, 0, "OggS")) return readOgg(b);
    const size_t start = skipId3(b);
    if (tag(b, start, "fLaC")) return readFlac(b, start);
    return readMp3(b, start);
}

ImageFileInfo readImageInfo(const std::vector<uint8_t>& b) {
    if (b.size() < 18) return imageFail("too short for a picture");
    static const uint8_t kPng[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
    static const uint8_t kKtx2[12] = { 0xAB, 'K', 'T', 'X', ' ', '2', '0', 0xBB, '\r', '\n', 0x1A, '\n' };
    if (std::memcmp(b.data(), kPng, 8) == 0) return readPng(b);
    if (b[0] == 0xFF && b[1] == 0xD8) return readJpeg(b);
    if (std::memcmp(b.data(), kKtx2, 12) == 0) return readKtx2(b);
    if (tag(b, 0, "DDS ")) return readDds(b);
    if (tag(b, 0, "#?RADIANCE") || tag(b, 0, "#?RGBE")) return readHdr(b);
    if (tag(b, 0, "RIFF") && tag(b, 8, "WEBP")) return readWebp(b);
    if ((b[0] == 'I' && b[1] == 'I' && b[2] == 42 && b[3] == 0) || (b[0] == 'M' && b[1] == 'M' && b[2] == 0 && b[3] == 42)) return readTiff(b);
    if (b[0] == 0x76 && b[1] == 0x2F && b[2] == 0x31 && b[3] == 0x01) return readExr(b);
    ImageFileInfo i;
    if (tag(b, 0, "BM")) {
        i.format = "BMP";
        i.width = int(int32_t(le32(b, 18)));
        i.height = std::abs(int(int32_t(le32(b, 22))));
        const int bpp = int(le16(b, 28));
        i.alpha = bpp == 32;
        i.channels = bpp >= 24 ? (i.alpha ? 4 : 3) : 3;
        i.bitsPerChannel = bpp >= 24 ? 8 : bpp;
        if (bpp <= 8) i.pixels = "palette, " + std::to_string(bpp) + " bits a pixel";
        else describePlain(i);
    } else if (tag(b, 0, "GIF8")) {
        i.format = "GIF";
        i.width = int(le16(b, 6));
        i.height = int(le16(b, 8));
        i.channels = 3;
        i.bitsPerChannel = 8;
        i.pixels = "palette, up to 256 colours (one can be transparent)";
    } else if (tag(b, 0, "8BPS")) {
        i.format = "Photoshop PSD";
        i.channels = int(be16(b, 12));
        i.height = int(be32(b, 14));
        i.width = int(be32(b, 18));
        i.bitsPerChannel = int(be16(b, 22));
        i.alpha = i.channels >= 4;
        describePlain(i);
    } else if (b[1] <= 1 && (b[2] == 2 || b[2] == 3 || b[2] == 10 || b[2] == 11 || b[2] == 1 || b[2] == 9) && (b[16] == 8 || b[16] == 16 || b[16] == 24 || b[16] == 32)) {
        i.format = "TGA";
        i.width = int(le16(b, 12));
        i.height = int(le16(b, 14));
        const int bpp = b[16];
        i.alpha = (b[17] & 0x0F) != 0 || bpp == 32;
        i.channels = (b[2] == 3 || b[2] == 11) ? 1 : (i.alpha ? 4 : 3);
        i.bitsPerChannel = bpp == 16 ? 5 : 8;
        describePlain(i);
        if (b[2] >= 9) i.pixels += ", run-length packed";
    } else {
        std::string head(reinterpret_cast<const char*>(b.data()), std::min<size_t>(b.size(), 512));
        if (head.find("<svg") != std::string::npos || head.find("<?xml") != std::string::npos) {
            i.format = "SVG";
            i.pixels = "drawn from shapes (vector): any size";
            i.ok = true;
            return i;
        }
        return imageFail("not a picture format the editor knows");
    }
    i.ok = i.width > 0 && i.height > 0;
    return i;
}

} // namespace khy
