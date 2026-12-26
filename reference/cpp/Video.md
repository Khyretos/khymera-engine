# khy/Video.h

Playing video files (support matrix, docs/IMPORT_SUPPORT.md): AV1 video in a WebM file, the open video format of the web, with its Opus sound track. khy::video finds the file's frames and reads and decodes them one after another as RGBA pictures a texture can show, and its sound as 48 kHz samples the mixer can play. dav1d (VideoLAN, BSD-2) decodes the AV1, libwebm (WebM Project, BSD-3) reads the WebM; both stay inside engine/src/Video.cpp. Other videos (.mp4, .mov, .mkv with H.264...) can be made into AV1 WebM in the editor (the Inspector's Encode to AV1). Pure CPU work, no GPU (tests/test_video.cpp).

- `struct Info`: What a video file holds.
- `struct Frame`: One decoded picture: width*height RGBA, 8 bits each, top row first.
- `bool available()`: True when this build plays video (KHY_ENABLE_VIDEO).
- `class Player`: An open video file. Not copyable; one per playing video.
- `static std::unique_ptr<Player> open(const std::filesystem::path& file, std::string* error = nullptr)`: Opens a .webm file (read as it plays, never in whole); null and *error set when it can't be read or holds no AV1 video.
- `static std::unique_ptr<Player> openMemory(std::vector<uint8_t> bytes, std::string* error = nullptr)`: The same from the file's bytes.
- `const Info& info() const`: What the file holds (bitDepth is known once the first picture is decoded).
- `virtual bool next(Frame& out) = 0`: The next picture, in showing order; false at the end of the video or when a frame can't be decoded (lastError).
- `virtual bool seek(double seconds) = 0`: Goes back to the start, or to the picture showing at `seconds` (the next next() returns it).
- `virtual std::vector<float> sound() = 0`: The whole sound track as 48 kHz samples, interleaved by soundChannels (empty when there is none).
- `const std::string& lastError() const`: Why the last next() failed (empty: it didn't).
- `std::string ffmpegProgram()`: The FFmpeg program to convert with ("" when there is none, or it can make neither AV1 nor VP9).
- `std::string ffmpegVideoEncoder()`: Which encoder it uses: "libsvtav1" (fast AV1), "libaom-av1" (AV1), "libvpx-vp9" (VP9, when it has no AV1), or "".
- `struct Details`: What any video file holds, for the editor's Inspector: from the engine's own reader for AV1 WebM, else from what FFmpeg says of it (empty fields when neither can tell).
- `Details describe(const std::filesystem::path& file)`: Reads the details of a video file (FFmpeg is asked only when the engine can't read it itself).
- `bool convertToWebm(const std::filesystem::path& from, const std::filesystem::path& to, std::string* why = nullptr, const ConvertProgress& progress = {})`: Makes `from` (any video FFmpeg reads: .mp4 .mov .mkv .avi .wmv ...) into an AV1 WebM `to` with Opus sound, the picture size made even and kept otherwise. False with why (no FFmpeg, it failed: the last lines it printed).
- `bool recordingAvailable()`: True when this build records video.
- `struct RecordOptions`: How a recording is made.
- `class Recorder`: One recording: pictures go in as they are made, the file is written by finish(). Pictures are encoded on a thread of its own; add() waits only when it is several pictures behind.
- `static std::unique_ptr<Recorder> start(const std::filesystem::path& file, int width, int height, const RecordOptions& options = {}, std::string* error = nullptr)`: Starts one of width x height pictures (made even; at least 64 x 64) to be written to `file`. Null and *error when it can't (no encoder in this build, a size it refuses).
- `virtual bool add(const uint8_t* rgba, int width, int height, double seconds) = 0`: One picture (width*height RGBA, top row first; a bigger one is cut to the recording's size, a smaller one refused) shown at `seconds` from the start. False when it was refused or the encoder failed (error()).
- `virtual void setSound(std::vector<float> stereo48k) = 0`: The sound to go with it: 48 kHz interleaved stereo from the start of the recording (any time before finish()).
- `virtual bool finish(std::string* error = nullptr) = 0`: Encodes what is left and writes the file. False with why.
- `virtual int frames() const = 0`: Pictures added so far.
- `int width() const`: The recording's picture size (even, as made by start()).
- `int height() const`: (its height)
- `const std::string& error() const`: Why the last add() failed (empty: it didn't).
