#pragma once

// Playing video files (support matrix, /mnt/project-files/import/support-matrix.md): AV1 video in a WebM file, the
// open video format of the web, with its Opus sound track. khy::video finds the file's frames and reads and
// decodes them one after another as RGBA pictures a texture can show, and its sound as 48 kHz samples the mixer can
// play. dav1d (VideoLAN, BSD-2) decodes the AV1, libwebm (WebM Project, BSD-3) reads the WebM; both stay inside
// engine/src/Video.cpp. Other videos (.mp4, .mov, .mkv with H.264...) can be made into AV1 WebM in the editor
// (the Inspector's Encode to AV1).
// Pure CPU work, no GPU (tests/test_video.cpp).

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace khy::video {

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

// True when this build plays video (KHY_ENABLE_VIDEO).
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

// --- Making other videos into AV1 WebM (the editor's Encode to AV1, only when pressed; games never do it) ---------------------------------
// FFmpeg (LGPL build) is a separate program the editor runs, never linked and never in an exported game. It is found
// as KHY_FFMPEG (a path), else tools/ffmpeg/ffmpeg[.exe] or ffmpeg[.exe] beside the running program, else on PATH.

// The FFmpeg program to convert with ("" when there is none, or it can make neither AV1 nor VP9).
std::string ffmpegProgram();
// Which encoder it uses: "libsvtav1" (fast AV1), "libaom-av1" (AV1), "libvpx-vp9" (VP9, when it has no AV1), or "".
std::string ffmpegVideoEncoder();
// What any video file holds, for the editor's Inspector: from the engine's own reader for AV1 WebM, else from what
// FFmpeg says of it (empty fields when neither can tell).
struct Details {
    bool plays = false;         // the game plays it as it is (AV1 in WebM)
    std::string container;      // "webm", "mov,mp4,m4a,3gp,3g2,mj2", ...
    std::string videoCodec;     // "av1", "h264", "hevc", "vp9", "mpeg4", ...
    int width = 0, height = 0;
    double fps = 0.0, seconds = 0.0;
    int bitrateKbps = 0;        // the whole file's
    std::string pixelFormat;    // "yuv420p", "yuv420p10le", ...
    std::string sound;          // "opus, 48000 Hz, stereo", "aac (LC), 44100 Hz, stereo", or "" for none
    std::string why;            // why it doesn't play (plays false): the codec and what to do
};
// Reads the details of a video file (FFmpeg is asked only when the engine can't read it itself).
Details describe(const std::filesystem::path& file);

// Called while converting: seconds of video made so far and in all (0: not known yet). Return false to stop.
using ConvertProgress = std::function<bool(double done, double total)>;
// Makes `from` (any video FFmpeg reads: .mp4 .mov .mkv .avi .wmv ...) into an AV1 WebM `to` with Opus sound, the
// picture size made even and kept otherwise. False with why (no FFmpeg, it failed: the last lines it printed).
bool convertToWebm(const std::filesystem::path& from, const std::filesystem::path& to, std::string* why = nullptr,
                   const ConvertProgress& progress = {});

// --- Recording AV1 WebM (trailers, cutscenes; Application::startVideoRecording drives it from the game's frames) -----
// SVT-AV1 encodes the pictures, Opus the sound, libwebm writes the file. Desktop builds (KHY_ENABLE_VIDEO_RECORDING).

// True when this build records video.
bool recordingAvailable();

// How a recording is made.
struct RecordOptions {
    int fps = 30;       // frames a second the encoder plans for (the file keeps each frame's own time)
    int quality = 30;   // SVT-AV1's CRF: 0 best and biggest .. 63 smallest; 24-35 suits trailers
    int speed = 8;      // SVT-AV1's preset: 0 slowest and best .. 13 fastest; 8 keeps up with a game on most PCs
};

// One recording: pictures go in as they are made, the file is written by finish(). Pictures are encoded on a thread
// of its own; add() waits only when it is several pictures behind.
class Recorder {
public:
    // Starts one of width x height pictures (made even; at least 64 x 64) to be written to `file`. Null and *error when
    // it can't (no encoder in this build, a size it refuses).
    static std::unique_ptr<Recorder> start(const std::filesystem::path& file, int width, int height, const RecordOptions& options = {},
                                           std::string* error = nullptr);
    virtual ~Recorder();
    // One picture (width*height RGBA, top row first; a bigger one is cut to the recording's size, a smaller one refused)
    // shown at `seconds` from the start. False when it was refused or the encoder failed (error()).
    virtual bool add(const uint8_t* rgba, int width, int height, double seconds) = 0;
    // The sound to go with it: 48 kHz interleaved stereo from the start of the recording (any time before finish()).
    virtual void setSound(std::vector<float> stereo48k) = 0;
    // Encodes what is left and writes the file. False with why.
    virtual bool finish(std::string* error = nullptr) = 0;
    // Pictures added so far.
    virtual int frames() const = 0;
    // The recording's picture size (even, as made by start()).
    int width() const { return m_width; }
    int height() const { return m_height; } // (its height)
    // Why the last add() failed (empty: it didn't).
    const std::string& error() const { return m_error; }

protected:
    Recorder() = default;
    Recorder(const Recorder&) = delete;
    Recorder& operator=(const Recorder&) = delete;
    int m_width = 0, m_height = 0;
    std::string m_error;
};

} // namespace khy::video
