#pragma once

// Playing video files (support matrix, /mnt/project-files/import/support-matrix.md): AV1 video in a WebM file, the
// open video format of the web, with its Opus sound track. kke::video finds the file's frames and reads and
// decodes them one after another as RGBA pictures a texture can show, and its sound as 48 kHz samples the mixer can
// play. dav1d (VideoLAN, BSD-2) decodes the AV1, libwebm (WebM Project, BSD-3) reads the WebM; both stay inside
// engine/src/Video.cpp. Other videos (.mp4, .mov, .mkv with H.264...) are made into AV1 WebM by the editor's import.
// Pure CPU work, no GPU (tests/test_video.cpp).

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace kke::video {

// What a video file holds.
struct Info {
    int width = 0;          // pixels
    int height = 0;         // pixels
    double seconds = 0.0;   // how long it plays (0: the file does not say)
    double fps = 0.0;       // frames each second, from the file or else from its first frames (0: unknown)
    int bitDepth = 8;       // 8, or 10/12 for HDR video (pictures come out as 8-bit RGBA either way)
    int frames = 0;         // video frames in the file
    bool hasSound = false;  // an Opus sound track the engine reads
    int soundChannels = 0;  // 1 or 2
};

// One decoded picture: width*height RGBA, 8 bits each, top row first.
struct Frame {
    int width = 0;
    int height = 0;
    double seconds = 0.0;   // when it shows, from the start of the video
    std::vector<uint8_t> rgba;
};

// True when this build plays video (KKE_ENABLE_VIDEO).
bool available();

// An open video file. Not copyable; one per playing video.
class Player {
public:
    // Opens a .webm file (read as it plays, never in whole); null and *error set when it can't be read or holds no AV1
    // video.
    static std::unique_ptr<Player> open(const std::filesystem::path& file, std::string* error = nullptr);
    // The same from the file's bytes.
    static std::unique_ptr<Player> openMemory(std::vector<uint8_t> bytes, std::string* error = nullptr);
    virtual ~Player();

    // What the file holds (bitDepth is known once the first picture is decoded).
    const Info& info() const { return m_info; }
    // The next picture, in showing order; false at the end of the video or when a frame can't be decoded (lastError).
    virtual bool next(Frame& out) = 0;
    // Goes back to the start, or to the picture showing at `seconds` (the next next() returns it).
    virtual bool seek(double seconds) = 0;
    // The whole sound track as 48 kHz samples, interleaved by soundChannels (empty when there is none).
    virtual std::vector<float> sound() = 0;
    // Why the last next() failed (empty: it didn't).
    const std::string& lastError() const { return m_error; }

protected:
    Player() = default;
    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;
    Info m_info;
    std::string m_error;
};

// --- Making other videos into AV1 WebM (the editor's import; games never do it) ---------------------------------
// FFmpeg (LGPL build) is a separate program the editor runs, never linked and never in an exported game. It is found
// as KKE_FFMPEG (a path), else tools/ffmpeg/ffmpeg[.exe] or ffmpeg[.exe] beside the running program, else on PATH.

// The FFmpeg program to convert with ("" when there is none, or it can make neither AV1 nor VP9).
std::string ffmpegProgram();
// Which encoder it uses: "libsvtav1" (fast AV1), "libaom-av1" (AV1), "libvpx-vp9" (VP9, when it has no AV1), or "".
std::string ffmpegVideoEncoder();
// Called while converting: seconds of video made so far and in all (0: not known yet). Return false to stop.
using ConvertProgress = std::function<bool(double done, double total)>;
// Makes `from` (any video FFmpeg reads: .mp4 .mov .mkv .avi .wmv ...) into an AV1 WebM `to` with Opus sound, the
// picture size made even and kept otherwise. False with why (no FFmpeg, it failed: the last lines it printed).
bool convertToWebm(const std::filesystem::path& from, const std::filesystem::path& to, std::string* why = nullptr,
                   const ConvertProgress& progress = {});

} // namespace kke::video
