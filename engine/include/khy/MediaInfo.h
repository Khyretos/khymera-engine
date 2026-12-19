#pragma once
// What a sound or picture file is, read from its header alone (nothing decoded): the editor's Inspector tables for a
// sound (codec, sample rate, channels, bit rate, length, file type) and a picture (format, size, bit depth, alpha,
// mip levels), E4 of Kees's b68 editor review.
//
//   std::vector<uint8_t> bytes = ...;               // the file (the header is enough for all but MP3 and Ogg length)
//   khy::SoundFileInfo s = khy::readSoundInfo(bytes);
//   if (s.ok) printf("%s, %d Hz, %d ch, %.1f s\n", s.codec.c_str(), s.sampleRate, s.channels, s.seconds);
//
// Learned from (ideas only, no code copied): the file formats' own specifications: RIFF/WAVE (Microsoft Multimedia
// Programming Interface and Data Specifications 1.0), FLAC (https://xiph.org/flac/format.html), Ogg
// (RFC 3533), Vorbis I (https://xiph.org/vorbis/doc/Vorbis_I_spec.html), Ogg Opus (RFC 7845), MPEG audio frame
// headers and the Xing/Info tag (http://www.mp3-tech.org/programmer/frame_header.html), PNG (W3C PNG 3rd ed.), JPEG
// (ITU-T T.81), BMP (Microsoft BITMAPINFOHEADER), TGA (Truevision TGA 2.0), GIF89a, WebP container
// (https://developers.google.com/speed/webp/docs/riff_container), Radiance HDR, KTX 2.0
// (https://registry.khronos.org/KTX/specs/2.0/ktxspec.v2.html), DDS (Microsoft DDS_HEADER), PSD (Adobe Photoshop File
// Formats Specification), TIFF 6.0 and OpenEXR (https://openexr.com/en/latest/OpenEXRFileLayout.html); and Unity's and
// Godot's import inspectors, which show the same facts beside the preview.
#include <cstdint>
#include <string>
#include <vector>

namespace khy {

// What a sound file holds, read from its header (the Inspector's file facts): format, rate, channels, length.
struct SoundFileInfo {
    bool ok = false;
    std::string why;          // when not ok
    std::string container;    // "WAV", "FLAC", "Ogg", "MP3", "AIFF"
    std::string codec;        // "PCM 16-bit", "Vorbis", "Opus", "MPEG-1 Layer III", ...
    int sampleRate = 0;       // Hz
    int channels = 0;
    int bitsPerSample = 0;    // 0 for compressed codecs
    int bitrateKbps = 0;      // average over the file; 0 unknown
    double seconds = 0.0;     // 0 unknown
    bool variableBitrate = false;
};

// What a picture file holds, read from its header (the Inspector's file facts): format, size, channels.
struct ImageFileInfo {
    bool ok = false;
    std::string why;
    std::string format;       // "PNG", "JPEG", "KTX2", ...
    std::string pixels;       // how a pixel is stored: "RGBA, 8 bits a channel", "BC7 (compressed)", ...
    int width = 0, height = 0;
    int bitsPerChannel = 0;   // 0 unknown (compressed GPU formats)
    int channels = 0;         // 0 unknown
    bool alpha = false;       // has a transparency channel (or a transparent palette colour)
    int mipLevels = 1;        // levels in the file; 1 for formats without mips (the engine makes the rest when it loads)
    bool mipsInFile = false;  // true for KTX2 and DDS: the levels above come from the file
};

// From the file's bytes (the whole file or at least its start; Ogg and MP3 need the end or the whole file for length).
SoundFileInfo readSoundInfo(const std::vector<uint8_t>& bytes);
ImageFileInfo readImageInfo(const std::vector<uint8_t>& bytes); // the same for a picture

} // namespace khy
