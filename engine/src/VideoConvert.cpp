// Making any video into AV1 WebM with FFmpeg (khy/Video.h): the editor's import runs FFmpeg as a program of its own
// (an LGPL build; it is never linked and never shipped in a game) and follows its -progress file.

#include "khy/Parse.h"
#include "khy/DevTools.h"
#include "khy/Platform.h"
#include "khy/Video.h"

#include <cmath>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <random>
#include <sstream>
#include <system_error>
#include <thread>

namespace fs = std::filesystem;

namespace khy::video {

namespace {

#ifdef _WIN32
constexpr const char* kExe = "ffmpeg.exe";
constexpr char kPathSep = ';';
#else
constexpr const char* kExe = "ffmpeg";
constexpr char kPathSep = ':';
#endif

std::string readAll(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// Runs FFmpeg to the end (or until keepGoing says stop), what it prints going to `log`. Its exit code, -1 when it
// could not start or was stopped.
int runFfmpeg(const std::vector<std::string>& args, const fs::path& log, std::string* why, const std::function<bool()>& keepGoing = {}) {
    platform::ProcessSpec spec;
    spec.args = args;
    spec.outputFile = log.string();
    std::string error;
    auto proc = platform::Process::start(spec, &error);
    if (!proc) {
        if (why) *why = "FFmpeg could not start: " + error;
        return -1;
    }
    int code = -1;
    while (!proc->finished(&code)) {
        if (keepGoing && !keepGoing()) {
            proc->stop();
            while (!proc->finished(&code)) std::this_thread::sleep_for(std::chrono::milliseconds(20));
            if (why) *why = "stopped";
            return -1;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return code;
}

fs::path tempFile(const std::string& name) {
    std::error_code ec;
    fs::path dir = fs::temp_directory_path(ec);
    if (ec) dir = ".";
    static std::atomic<unsigned> serial{ 0 };
    static const unsigned run = std::random_device{}(); // determinism: ok (a temp file name, never game state)
    return dir / ("khy-ffmpeg-" + std::to_string(run) + "-" + std::to_string(++serial) + "-" + name);
}

// "Duration: 00:01:02.50" in FFmpeg's log, in seconds (0 when not there).
double durationIn(const std::string& log) {
    const size_t at = log.find("Duration: ");
    if (at == std::string::npos) return 0.0;
    int h = 0, m = 0;
    double s = 0.0;
    if (readNumbers(std::string_view(log).substr(at + 10), ':', h, m, s) != 3) return 0.0;
    return h * 3600.0 + m * 60.0 + s;
}

// The last "out_time_us=" in FFmpeg's -progress file, in seconds.
double progressIn(const std::string& text) {
    const size_t at = text.rfind("out_time_us=");
    if (at == std::string::npos) return 0.0;
    return khy::toDouble(text.c_str() + at + 12) * 1e-6;
}

// The last few lines FFmpeg printed: what went wrong.
std::string tailOf(const std::string& log) {
    std::vector<std::string> lines;
    std::istringstream in(log);
    for (std::string l; std::getline(in, l);)
        if (!l.empty() && l.find_first_not_of(" \r") != std::string::npos) lines.push_back(l);
    std::string out;
    for (size_t i = lines.size() > 3 ? lines.size() - 3 : 0; i < lines.size(); ++i) out += (out.empty() ? "" : " / ") + lines[i];
    return out;
}

struct Found {
    std::string program, encoder, audio;
    std::vector<std::string> encoders; // every one it has, best first (SVT-AV1 refuses pictures under 64 pixels: the next is tried)
};

Found findFfmpeg() {
    Found f;
    std::vector<fs::path> tries;
    if (const char* e = dev::env("KHY_FFMPEG"); e && *e) tries.emplace_back(e);
    const std::string here = platform::programFolder();
    if (!here.empty()) {
        tries.push_back(fs::path(here) / "tools" / "ffmpeg" / kExe);
        tries.push_back(fs::path(here) / kExe);
    }
    if (const char* path = std::getenv("PATH")) {
        std::string p = path;
        size_t start = 0;
        while (start <= p.size()) {
            const size_t end = std::min(p.find(kPathSep, start), p.size());
            if (end > start) tries.push_back(fs::path(p.substr(start, end - start)) / kExe);
            start = end + 1;
        }
    }
    for (const fs::path& t : tries) {
        std::error_code ec;
        if (!fs::is_regular_file(t, ec)) continue;
        const fs::path log = tempFile("encoders.txt");
        const int code = runFfmpeg({ t.string(), "-hide_banner", "-encoders" }, log, nullptr);
        const std::string text = readAll(log);
        fs::remove(log, ec);
        if (code != 0) continue;
        for (const char* enc : { "libsvtav1", "libaom-av1" })
            if (text.find(std::string(" ") + enc + " ") != std::string::npos) f.encoders.emplace_back(enc);
        if (f.encoders.empty() && text.find(" libvpx-vp9 ") != std::string::npos) f.encoders.emplace_back("libvpx-vp9"); // no AV1 at all
        if (f.encoders.empty()) continue;
        f.encoder = f.encoders.front();
        f.audio = text.find(" libopus ") != std::string::npos ? "libopus" : "opus";
        f.program = t.string();
        break;
    }
    return f;
}

const Found& found() {
    static std::once_flag once;
    static Found f;
    std::call_once(once, [] { f = findFfmpeg(); });
    return f;
}

} // namespace

Details describe(const fs::path& file) {
    Details d;
    std::error_code ec;
    const auto bytes = fs::file_size(file, ec);
    if (auto p = Player::open(file)) {
        const Info& in = p->info();
        d.plays = true;
        d.container = "webm";
        d.videoCodec = "av1";
        d.width = in.width;
        d.height = in.height;
        d.fps = in.fps;
        d.seconds = in.seconds;
        if (in.hasSound) d.sound = std::string("opus, 48000 Hz, ") + (in.soundChannels == 1 ? "mono" : "stereo");
        Frame first;
        if (p->next(first)) d.pixelFormat = p->info().bitDepth > 8 ? "YUV, " + std::to_string(p->info().bitDepth) + "-bit" : "YUV, 8-bit";
        if (!ec && in.seconds > 0.0) d.bitrateKbps = int(std::lround(double(bytes) * 8.0 / in.seconds / 1000.0));
        return d;
    }
    const std::string program = ffmpegProgram();
    if (!program.empty()) {
        const fs::path log = tempFile("probe.txt");
        runFfmpeg({ program, "-hide_banner", "-nostdin", "-i", file.string() }, log, nullptr); // no output named: it describes and stops
        const std::string text = readAll(log);
        fs::remove(log, ec);
        if (size_t at = text.find("Input #0, "); at != std::string::npos) {
            const size_t end = text.find(", from", at);
            if (end != std::string::npos) d.container = text.substr(at + 10, end - at - 10);
        }
        d.seconds = durationIn(text);
        if (size_t at = text.find("bitrate: "); at != std::string::npos) d.bitrateKbps = khy::toInt(text.c_str() + at + 9);
        std::istringstream lines(text);
        for (std::string l; std::getline(lines, l);) {
            if (const size_t v = l.find("Video: "); v != std::string::npos && d.videoCodec.empty()) {
                std::string rest = l.substr(v + 7);
                d.videoCodec = rest.substr(0, rest.find_first_of(" ,"));
                std::vector<std::string> parts; // split on ", " outside brackets
                int depth = 0;
                std::string cur;
                for (char c : rest) {
                    if (c == '(' || c == '[') ++depth;
                    if (c == ')' || c == ']') --depth;
                    if (c == ',' && depth == 0) {
                        parts.push_back(cur);
                        cur.clear();
                    } else {
                        cur += c;
                    }
                }
                parts.push_back(cur);
                for (std::string part : parts) {
                    part.erase(0, part.find_first_not_of(' '));
                    int w = 0, h = 0;
                    double f = 0.0;
                    if (d.width == 0 && readNumbers(part, 'x', w, h) == 2 && w > 0 && h > 0) {
                        d.width = w;
                        d.height = h;
                    } else if (part.find(" fps") != std::string::npos && readNumbers(part, ' ', f) == 1) {
                        d.fps = f;
                    }
                }
                if (parts.size() > 1) { // the pixel format comes right after the codec: "yuv420p(tv, bt709)"
                    std::string pf = parts[1];
                    pf.erase(0, pf.find_first_not_of(' '));
                    d.pixelFormat = pf.substr(0, pf.find_first_of(" ("));
                }
            } else if (const size_t a = l.find("Audio: "); a != std::string::npos && d.sound.empty()) {
                std::string s = l.substr(a + 7);
                // "aac (LC) (mp4a / 0x6134706D), 44100 Hz, stereo, fltp, 128 kb/s": codec, rate, channels
                std::string codec = s.substr(0, s.find(','));
                if (const size_t tag = codec.find(" / 0x"); tag != std::string::npos) // the "(mp4a / 0x6134706D)" tag: left out
                    if (const size_t open = codec.rfind(" (", tag); open != std::string::npos) codec = codec.substr(0, open);
                std::string out = codec;
                size_t from = s.find(',');
                for (int k = 0; k < 2 && from != std::string::npos; ++k) {
                    const size_t next = s.find(',', from + 1);
                    out += "," + s.substr(from + 1, next == std::string::npos ? std::string::npos : next - from - 1);
                    from = next;
                }
                d.sound = out;
            }
        }
    }
    if (d.bitrateKbps == 0 && !ec && d.seconds > 0.0) d.bitrateKbps = int(std::lround(double(bytes) * 8.0 / d.seconds / 1000.0));
    const std::string c = d.videoCodec;
    if (c.empty())
        d.why = program.empty() ? "the engine reads only AV1 WebM, and FFmpeg (which reads every video) was not found to look inside this one"
                                : "FFmpeg found no video in it";
    else if (c == "h264" || c == "hevc" || c == "aac")
        d.why = c + " is under patent pools, so the engine has no decoder for it: Encode to AV1 makes a copy the game plays";
    else
        d.why = c + " isn't a format the game plays (it plays AV1 in WebM): Encode to AV1 makes a copy that it does";
    return d;
}

std::string ffmpegProgram() { return found().program; }
std::string ffmpegVideoEncoder() { return found().encoder; }

bool convertToWebm(const fs::path& from, const fs::path& to, std::string* why, const ConvertProgress& progress) {
    const Found& f = found();
    if (f.program.empty()) {
        if (why) *why = "FFmpeg was not found (put ffmpeg in the editor's tools/ffmpeg folder or on PATH, or set KHY_FFMPEG)";
        return false;
    }
    std::error_code ec;
    if (!fs::is_regular_file(from, ec)) {
        if (why) *why = "no such file: " + from.string();
        return false;
    }
    fs::create_directories(to.parent_path(), ec);
    const fs::path part = to.string() + ".part.webm"; // the finished file appears only when it is whole
    std::string failed;
    double total = 0.0;
    int code = -1;
    for (const std::string& encoder : f.encoders) {
        const fs::path log = tempFile("log.txt"), prog = tempFile("progress.txt");
        std::vector<std::string> a = { f.program, "-hide_banner", "-nostdin", "-y", "-i", from.string(),
                                       "-map", "0:v:0", "-map", "0:a:0?", "-sn", "-dn",
                                       "-vf", "scale=trunc(iw/2)*2:trunc(ih/2)*2", "-pix_fmt", "yuv420p",
                                       "-c:v", encoder };
        if (encoder == "libsvtav1") a.insert(a.end(), { "-preset", "8", "-crf", "32" });
        else if (encoder == "libaom-av1") a.insert(a.end(), { "-cpu-used", "6", "-row-mt", "1", "-crf", "32", "-b:v", "0" });
        else a.insert(a.end(), { "-deadline", "good", "-cpu-used", "4", "-row-mt", "1", "-crf", "33", "-b:v", "0" });
        a.insert(a.end(), { "-c:a", f.audio, "-b:a", "128k", "-ar", "48000" });
        if (f.audio == "opus") a.insert(a.end(), { "-strict", "-2", "-ac", "2" }); // FFmpeg's own Opus encoder: stereo at most
        a.insert(a.end(), { "-progress", prog.string(), "-f", "webm", part.string() });
        failed.clear();
        code = runFfmpeg(a, log, &failed, [&] {
            if (!progress) return true;
            if (total <= 0.0) total = durationIn(readAll(log));
            return progress(progressIn(readAll(prog)), total);
        });
        const std::string printed = readAll(log);
        // G679: the length is read while FFmpeg runs, between waits; one that finished before a look found its "Duration:"
        // line (a short clip, a busy computer: the test suite) left it 0 and the last progress said 0 of 0. Read it once more.
        if (total <= 0.0) total = durationIn(printed);
        fs::remove(log, ec);
        fs::remove(prog, ec);
        if (code == 0) break;
        fs::remove(part, ec);
        if (failed == "stopped") break; // stopped by hand: no other encoder
        if (failed.empty()) failed = "FFmpeg could not convert it: " + tailOf(printed);
    }
    if (code != 0) {
        if (why) *why = failed;
        return false;
    }
    fs::rename(part, to, ec);
    if (ec) {
        fs::remove(to, ec);
        fs::rename(part, to, ec);
    }
    if (ec) {
        if (why) *why = "can't write " + to.string() + ": " + ec.message();
        fs::remove(part, ec);
        return false;
    }
    if (progress) progress(total, total);
    return true;
}

} // namespace khy::video
