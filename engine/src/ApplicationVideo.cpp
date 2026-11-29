// Recording what the window shows to an AV1 WebM (Application::startVideoRecording; khy/Video.h Recorder): a picture
// each 1/fps of game time is read back from the renderer and handed to the encoder, and the mixer's output is kept
// for the sound. KHY_VIDEO_RECORD=<file.webm> records from the start (KHY_VIDEO_RECORD_SECONDS, _FPS, _QUALITY,
// _SPEED); Lua video.record and ./khy record drive the same.
#include "ApplicationParts.h"

#include "khy/modules/AudioModule.h"

#include <algorithm>
#include <cmath>

namespace khy {

bool Application::startVideoRecording(const std::string& path, int fps, int quality, int speed, std::string* error) {
    auto fail = [&](const std::string& e) {
        if (error) *error = e;
        log::get("Video")->warn("can't record {}: {}", path, e);
        return false;
    };
    if (m_videoRec) return fail("a recording is already going (" + m_videoRec->path + ")");
    if (!video::recordingAvailable()) return fail("this build records no video (KHY_ENABLE_VIDEO_RECORDING is off: phones and the web don't record)");
    if (m_glFrame || !m_renderer) return fail("recording needs the Vulkan renderer");
    if (path.empty()) return fail("no file named");
    m_videoRec = std::make_unique<VideoRecording>();
    m_videoRec->path = path;
    m_videoRec->fps = std::clamp(fps, 1, 240);
    m_videoRec->quality = std::clamp(quality, 0, 63);
    m_videoRec->speed = std::clamp(speed, 0, 13);
    renderer().enableCapture(); // readable from the next swapchain rebuild on (the sound starts with the first picture)
    log::get("Video")->info("Recording {} at {} frames a second", path, m_videoRec->fps);
    return true;
}

bool Application::videoRecording(double* seconds) const {
    if (seconds) *seconds = m_videoRec ? m_videoRec->clock : 0.0;
    return m_videoRec != nullptr;
}

void Application::setVideoRecordingLength(double seconds) {
    if (m_videoRec) m_videoRec->stopAt = seconds;
}

void Application::videoRecordTick(float dt) {
    if (!m_videoRec) return;
    VideoRecording& r = *m_videoRec;
    if (!renderer().canCapture()) {
        if (++r.waited == 60) log::get("Video")->warn("the window can't be read back yet: no pictures for {}", r.path);
        return; // the clock starts once pictures can be taken
    }
    // This frame is the picture for every 1/fps step the clock has passed (one picture: a slow frame is held, not repeated).
    if (r.clock + 1e-9 >= r.next) {
        if (r.serial == 0)
            if (auto* audio = getModule<AudioModule>(); audio && !audio->mixer().capturing()) { // the sound from this picture on
                audio->mixer().startCapture(size_t(audio->mixer().sampleRate()) * 60);
                r.sound = true;
            }
        const uint64_t tag = kVideoTag | ++r.serial;
        renderer().requestCapture(tag);
        r.asked.emplace_back(tag, r.next);
        const double step = 1.0 / double(r.fps);
        r.next += step * std::max(1.0, std::floor((r.clock - r.next) / step) + 1.0);
    }
    r.clock += double(std::max(0.0f, dt));
    if (r.stopAt >= 0.0 && r.clock >= r.stopAt) {
        std::string why;
        if (!stopVideoRecording(&why)) log::get("Video")->error("recording: {}", why);
    }
}

void Application::finishVideoFrame(Renderer::FrameCapture&& capture) {
    if (!m_videoRec) return;
    VideoRecording& r = *m_videoRec;
    const auto it = std::find_if(r.asked.begin(), r.asked.end(), [&](const auto& a) { return a.first == capture.tag; });
    if (it == r.asked.end()) return;
    const double seconds = it->second;
    r.asked.erase(it);
    if (!r.error.empty()) return;
    const int w = int(capture.width), h = int(capture.height);
    if (!r.recorder) {
        video::RecordOptions o;
        o.fps = r.fps;
        o.quality = r.quality;
        o.speed = r.speed;
        r.recorder = video::Recorder::start(r.path, w, h, o, &r.error);
        if (!r.recorder) {
            log::get("Video")->error("recording {}: {}", r.path, r.error);
            return;
        }
    }
    if (!r.recorder->add(capture.rgba.data(), w, h, seconds)) {
        r.error = r.recorder->error() + " (the window changed size?)";
        log::get("Video")->error("recording {}: {}", r.path, r.error);
    }
}

bool Application::stopVideoRecording(std::string* error) {
    if (!m_videoRec) {
        if (error) *error = "nothing is being recorded";
        return false;
    }
    std::unique_ptr<VideoRecording> r = std::move(m_videoRec);
    std::vector<float> sound;
    int rate = 48000;
    if (r->sound)
        if (auto* audio = getModule<AudioModule>()) {
            sound = audio->mixer().stopCapture();
            rate = audio->mixer().sampleRate();
        }
    auto fail = [&](const std::string& e) {
        if (error) *error = e;
        log::get("Video")->error("recording {}: {}", r->path, e);
        return false;
    };
    if (!r->error.empty()) return fail(r->error);
    if (!r->recorder) return fail("no picture was recorded (the window couldn't be read back)");
    if (!sound.empty()) {
        // The sound from the recording's first picture on, at 48 kHz, as long as the pictures.
        if (rate != 48000) {
            std::vector<float> out;
            const double ratio = double(rate) / 48000.0;
            const size_t frames = size_t(double(sound.size() / 2) / ratio);
            out.resize(frames * 2);
            for (size_t i = 0; i < frames; ++i) {
                const double at = double(i) * ratio;
                const size_t a = std::min(size_t(at), sound.size() / 2 - 1), b = std::min(a + 1, sound.size() / 2 - 1);
                const float t = float(at - double(a));
                for (int c = 0; c < 2; ++c) out[i * 2 + size_t(c)] = sound[a * 2 + size_t(c)] * (1.0f - t) + sound[b * 2 + size_t(c)] * t;
            }
            sound = std::move(out);
        }
        const size_t keep = size_t(std::ceil(r->clock * 48000.0)) * 2;
        if (sound.size() > keep) sound.resize(keep);
        r->recorder->setSound(std::move(sound));
    }
    const int frames = r->recorder->frames();
    std::string why;
    if (!r->recorder->finish(&why)) return fail(why);
    log::get("Video")->info("Saved {} ({} pictures, {:.1f} s, {}x{})", r->path, frames, r->clock, r->recorder->width(), r->recorder->height());
    return true;
}

} // namespace khy
