#include "khy/modules/VoiceModule.h"
#include "khy/Parse.h"

#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/NetModule.h"
#include "khy/Profiler.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"

#include "khy/Gui.h"
#ifdef __EMSCRIPTEN__
#include "khy/modules/WebMicInput.h"
#else
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include <typeindex>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;

#ifdef __EMSCRIPTEN__
struct VoiceModule::Capture {
    WebMicInput mic; // the browser's microphone (WebMicInput.h)
};
#else
struct VoiceModule::Capture {
    std::unique_ptr<AudioInput> input; // the microphone, through the audio backend (khy/AudioBackend.h)
};
#endif

// The voice thread (PF2d): cleaning and coding the microphone costs about
// 0.3 ms of a cloud CPU core for every 20 ms of sound (RNNoise's network and
// the echo filter; the PF2b profile found it as ~20% of a cloud tennis
// frame, at 0.4 s of sound a frame). It runs
// here as the microphone delivers, so the game thread only swaps a plan in
// and the coded packets out, under one lock, once a frame. It sleeps while
// the plan says nobody can hear (and isn't started until somebody can).
struct VoiceModule::Worker {
    std::mutex mutex;
    std::condition_variable wake; // a new plan, or stop
    Plan plan;                    // the game thread's latest
    Pass out;                     // gathered since the game thread last took it
    bool stop = false;
    std::thread thread;
};

namespace {

constexpr double kSpeakingSeconds = 0.3;
constexpr size_t kMinCushion = size_t{2} * voice::kFrameSamples; // decoded audio kept ahead of the mixer, at least

} // namespace

VoiceModule::VoiceModule() = default;
VoiceModule::VoiceModule(const Settings& s) : settings(s) {}

VoiceModule::~VoiceModule() {
    stopWorker();
    stopCapture();
}

void VoiceModule::stopWorker() {
    if (!m_worker) return;
    {
        std::lock_guard<std::mutex> lock(m_worker->mutex);
        m_worker->stop = true;
    }
    m_worker->wake.notify_all();
    if (m_worker->thread.joinable()) m_worker->thread.join();
    m_worker.reset();
}

void VoiceModule::stopCapture() {
#ifndef __EMSCRIPTEN__
    if (m_capture && m_captureRunning) m_capture->input->stop();
#endif
    m_capture.reset(); // the browser's microphone stops with it
    m_captureRunning = false;
}

bool VoiceModule::startCapture() {
    m_capture = std::make_unique<Capture>();
#ifdef __EMSCRIPTEN__
    std::string error;
    m_captureRunning = m_capture->mic.start(voice::kSampleRate, &error);
    if (m_captureRunning) m_captureName = "the browser's (it asks the player first)";
    else log::get(name())->warn("No microphone: {}", error);
#else
    m_capture->input = makeAudioInput();
    AudioStream* stream = m_captured.get();
    std::string why;
    if (m_capture->input->start(voice::kSampleRate, [stream](const float* mono, int frames) { stream->push(mono, size_t(frames)); }, &why)) {
        m_captureRunning = true;
        m_captureName = m_capture->input->name();
    }
#endif
    if (!m_captureRunning) m_capture.reset();
    return m_captureRunning;
}

std::vector<ModuleDependency> VoiceModule::dependencies() const {
    return { { std::type_index(typeid(NetModule)), true, "sends and receives the voice" },
             { std::type_index(typeid(AudioModule)), false, "plays the others' voices" } };
}

void VoiceModule::init(Application& app) {
    m_app = &app;
    auto log = log::get(name());
    m_encoder = std::make_unique<voice::VoiceEncoder>();
    if (!m_encoder->ok()) log->error("Opus encoder: {}; voice chat can't send", m_encoder->error());
    m_encoder->setBitrate(settings.bitrate);

    if (const char* t = std::getenv("KHY_VOICE_TONE"); t && *t) {
        m_toneHz = std::clamp(static_cast<float>(khy::toDouble(t)), 0.0f, 8000.0f);
        if (m_toneHz > 0.0f) {
            settings.mode = TalkMode::Open;
            settings.openMicrophone = false; // the tone stands in for it
            log->info("Sending a {} Hz tone instead of the microphone (KHY_VOICE_TONE)", m_toneHz);
        }
    }
    auto envOff = [](const char* name) {
        const char* v = std::getenv(name);
        return v && (std::strcmp(v, "off") == 0 || std::strcmp(v, "0") == 0);
    };
    if (envOff("KHY_VOICE_NOISE")) settings.noiseSuppression = false;
    if (envOff("KHY_VOICE_ECHO")) settings.echoCancellation = false;
#ifdef __EMSCRIPTEN__
    settings.workerThread = false; // no threads in a plain web build (the gate still spares the work when nobody hears)
#endif
    if (envOff("KHY_VOICE_THREAD")) settings.workerThread = false;
    if (envOff("KHY_VOICE_GATE")) settings.onlyWhenHeard = false;
    const char* env = std::getenv("KHY_VOICE");
    const bool off = env && (std::strcmp(env, "off") == 0 || std::strcmp(env, "0") == 0);
    if (const char* a = std::getenv("KHY_AUDIO"); a && (std::strcmp(a, "off") == 0 || std::strcmp(a, "0") == 0)) settings.openMicrophone = false;
    if (settings.openMicrophone && !off && !startCapture()) log->warn("No microphone; voice chat listens only");
    if (m_captureRunning) {
        m_cleaner = std::make_unique<voice::VoiceCleaner>();
        // The echo canceller needs what the speakers play, sample for sample at our rate.
        if (auto* audio = app.getModule<AudioModule>(); audio && audio->mixer().sampleRate() == voice::kSampleRate) {
            m_played = std::make_shared<AudioStream>(8 * voice::kFrameSamples);
            audio->mixer().setOutputTap(m_played);
        } else if (settings.echoCancellation) {
            log->info("No echo cancellation: it needs the audio output at {} Hz", voice::kSampleRate);
            settings.echoCancellation = false;
        }
    }
    if (auto* net = app.getModule<NetModule>()) net->addVoiceListener([this](const net::VoiceMsg& m) { onVoice(m); });
    log->info("Voice chat ready: Opus {} kbit/s, microphone: {}{}{}", settings.bitrate / 1000, m_captureName,
              m_cleaner && settings.noiseSuppression ? ", noise suppression" : "", m_cleaner && settings.echoCancellation ? ", echo cancellation" : "");
    log->info("Voice: the microphone is cleaned and coded {}, {}", settings.onlyWhenHeard ? "only while someone can hear it" : "always (KHY_VOICE_GATE=0)",
              settings.workerThread ? "on its own thread" : "in update()");
}

void VoiceModule::shutdown() {
    for (const auto& [id, sp] : m_speakers) keepCounts(sp);
    const SpeakerCounts& c = m_goneCounts;
    const uint64_t late = c.late, skipped = c.skipped, underruns = c.underruns, received = c.received;
    // (every voice of the run: those still heard at quit and those that left or were cleared before it)
    log::get(name())->info("Voice chat: sent {} frames, received {}, played {}, concealed {}; late {}, skipped {}, playback underruns {}; cleaned {}",
                           m_framesSent, received, m_framesPlayed, m_framesConcealed, late, skipped, underruns, framesProcessed());
    stopWorker(); // before what it uses goes
    stopCapture();
    if (m_played)
        if (auto* audio = m_app ? m_app->getModule<AudioModule>() : nullptr) audio->mixer().setOutputTap(nullptr);
    m_played.reset();
    m_cleaner.reset();
    clearSpeakers();
}

void VoiceModule::setEnabled(bool on) {
    if (on == m_enabled) return;
    m_enabled = on;
    if (!on) clearSpeakers();
    log::get(name())->info("Voice chat {}", on ? "on" : "off");
}

void VoiceModule::feedCapture(const float* samples, size_t count) { m_captured->push(samples, count); }

bool VoiceModule::speaking(uint8_t playerId) const {
    auto it = m_speakers.find(playerId);
    return it != m_speakers.end() && m_time - it->second.lastHeard < kSpeakingSeconds;
}

void VoiceModule::mute(uint8_t playerId, bool on) {
    if (on) m_muted.insert(playerId);
    else m_muted.erase(playerId);
}

void VoiceModule::setVolume(uint8_t playerId, float gain) {
    m_volumes[playerId] = std::clamp(gain, 0.0f, 4.0f);
    if (auto it = m_speakers.find(playerId); it != m_speakers.end()) it->second.gain = m_volumes[playerId];
}

AudioStreamHandle VoiceModule::streamOf(uint8_t playerId) const {
    auto it = m_speakers.find(playerId);
    return it == m_speakers.end() ? nullptr : it->second.stream;
}

void VoiceModule::onVoice(const net::VoiceMsg& m) {
    if (m.speaker == kSelf || !m_enabled) return; // not a real player id / voice chat off
    if (!m_speakers.count(m.speaker)) log::get(name())->info("Hearing player {}", m.speaker);
    Speaker& s = m_speakers[m.speaker];
    if (auto v = m_volumes.find(m.speaker); v != m_volumes.end()) s.gain = v->second;
    s.channel = m.channel;
    s.lastHeard = m_time;
    ++s.received;
    s.jitter.push(m.seq, m.data);
}

void VoiceModule::keepCounts(const Speaker& s) {
    m_goneCounts.received += s.received;
    m_goneCounts.late += s.jitter.late();
    m_goneCounts.skipped += s.jitter.skipped();
    m_goneCounts.underruns += s.stream->underruns();
}

void VoiceModule::clearSpeakers() {
    auto* audio = m_app ? m_app->getModule<AudioModule>() : nullptr;
    for (auto& [id, s] : m_speakers) {
        keepCounts(s); // the quit line counts the whole run (G372 r3b pair: the host left first, the client said "received 0")
        s.stream->close();
        if (audio && s.mixerVoice) audio->mixer().stop(s.mixerVoice);
    }
    m_speakers.clear();
}

bool VoiceModule::someoneCanHear(bool held) const {
    if (hearMyself || !settings.onlyWhenHeard) return true;
    auto* net = m_app->getModule<NetModule>();
    if (!net || net->role() == NetModule::Role::Offline) return false;
    if (!net->remotePlayers().empty()) return true;
    // Online but alone: only while talking (so the "talking" marker still
    // shows, and the first words reach whoever joins).
    return settings.mode == TalkMode::Open || (settings.mode == TalkMode::PushToTalk && held) ||
           (settings.mode == TalkMode::VoiceActivated && m_meterVoiced);
}

void VoiceModule::dropCaptured() {
    // The level meter keeps moving (the Voice panel's bar); nothing else runs.
    float frame[voice::kFrameSamples];
    while (m_captured->buffered() >= size_t(voice::kFrameSamples)) {
        m_captured->read(frame, voice::kFrameSamples);
        m_meterVoiced = m_meter.process(frame, voice::kFrameSamples, voice::kFrameSeconds);
    }
    if (m_played && m_played->buffered() > 0) {
        std::vector<float> drop(m_played->buffered());
        m_played->read(drop.data(), drop.size());
    }
}

void VoiceModule::cleanAndCode(const Plan& plan, Pass& out) {
    KHY_PROFILE_SCOPE("Voice.cleanAndCode");
    float frame[voice::kFrameSamples], played[voice::kFrameSamples];
    // The speakers' output is read in step with the microphone; if it got
    // ahead (the game hitched), the oldest goes, so the echo canceller's
    // reference stays within its reach.
    if (m_played && m_played->buffered() > size_t(4 * voice::kFrameSamples) + m_captured->buffered()) {
        std::vector<float> drop(m_played->buffered() - size_t{2} * voice::kFrameSamples - m_captured->buffered());
        m_played->read(drop.data(), drop.size());
    }
    // Everything the microphone gave since last time, 20 ms at a time.
    while (m_captured->buffered() >= size_t(voice::kFrameSamples)) {
        m_captured->read(frame, voice::kFrameSamples);
        if (plan.inputGain != 1.0f)
            for (float& x : frame) x = std::clamp(x * plan.inputGain, -1.0f, 1.0f);
        const float* reference = nullptr;
        if (m_played && m_played->buffered() >= size_t(voice::kFrameSamples)) {
            m_played->read(played, voice::kFrameSamples);
            reference = played;
        }
        if (m_cleaner && m_toneHz <= 0.0f) { // (a test tone isn't noise to take out)
            m_cleaner->noiseSuppression = plan.noiseSuppression;
            m_cleaner->echoCancellation = plan.echoCancellation && m_played;
            m_cleaner->process(frame, reference);
            out.voiceProbability = m_cleaner->voiceProbability();
            out.echoReductionDb = m_cleaner->echoReductionDb();
        }
        const bool voiced = m_vad.process(frame, voice::kFrameSamples, voice::kFrameSeconds);
        out.levelDb = m_vad.levelDb();
        out.framed = true;
        m_framesProcessed.fetch_add(1, std::memory_order_relaxed);
        const bool send = plan.mode == TalkMode::Open || (plan.mode == TalkMode::PushToTalk && plan.held) ||
                          (plan.mode == TalkMode::VoiceActivated && voiced);
        out.talking = send && plan.transmit && m_encoder->ok();
        if (!out.talking) continue;
        std::vector<uint8_t> coded = m_encoder->encode(frame);
        if (coded.empty()) continue;
        out.packets.push_back({ m_seq++, std::move(coded) });
    }
}

void VoiceModule::sendCaptured() {
    auto* net = m_app->getModule<NetModule>();
    const bool online = net && net->role() != NetModule::Role::Offline;
    auto* input = m_app->getModule<InputModule>();
    Plan plan;
    plan.mode = settings.mode;
    plan.inputGain = settings.inputGain;
    plan.noiseSuppression = settings.noiseSuppression;
    plan.echoCancellation = settings.echoCancellation;
    plan.held = pushToTalk || (input && input->map(0).action("voice.talk") && input->map(0).held("voice.talk"));
    plan.transmit = online || hearMyself;
    plan.active = m_enabled && someoneCanHear(plan.held);
    if (plan.active && !m_processing) {
        // Somebody can hear again: what the microphone and the speakers
        // gave meanwhile is old (the rings keep the last second), drop it.
        dropCaptured();
    }
    if (!settings.workerThread && m_worker) stopWorker();
    if (settings.workerThread && plan.active && !m_worker) {
        m_worker = std::make_unique<Worker>();
        Worker* w = m_worker.get();
        w->plan = plan;
        w->thread = std::thread([this, w] {
            Profiler::get().nameThisThread("voice");
            std::unique_lock<std::mutex> lock(w->mutex);
            while (!w->stop) {
                if (!w->plan.active) {
                    w->wake.wait(lock, [w] { return w->stop || w->plan.active; });
                    continue;
                }
                const Plan p = w->plan;
                lock.unlock();
                Pass pass;
                cleanAndCode(p, pass);
                lock.lock();
                for (Packet& k : pass.packets) w->out.packets.push_back(std::move(k));
                if (pass.framed) {
                    w->out.framed = true;
                    w->out.talking = pass.talking;
                    w->out.levelDb = pass.levelDb;
                    w->out.voiceProbability = pass.voiceProbability;
                    w->out.echoReductionDb = pass.echoReductionDb;
                }
                // The microphone delivers every 10 ms; look again in 5.
                if (!pass.framed) w->wake.wait_for(lock, std::chrono::milliseconds(5), [w] { return w->stop; });
            }
        });
    }
    Pass pass;
    if (m_worker) {
        bool woke = false;
        {
            std::lock_guard<std::mutex> lock(m_worker->mutex);
            woke = plan.active && !m_worker->plan.active;
            m_worker->plan = plan;
            std::swap(pass, m_worker->out);
        }
        if (woke) m_worker->wake.notify_all();
    } else if (plan.active) {
        cleanAndCode(plan, pass);
    }
    if (!plan.active) dropCaptured();
    m_processing = plan.active;
    if (!plan.active) {
        m_talking = false;
        m_levelDb = m_meter.levelDb();
    } else if (pass.framed) {
        m_talking = pass.talking;
        m_levelDb = pass.levelDb;
        m_voiceProbability = pass.voiceProbability;
        m_echoReductionDb = pass.echoReductionDb;
    }
    // Send what was coded (on the game thread: NetModule isn't thread-safe).
    if (!m_enabled) return; // switched off meanwhile: nothing goes out
    for (Packet& k : pass.packets) {
        if (online) {
            net->sendVoice(settings.channel, k.seq, k.coded);
            ++m_framesSent;
        }
        if (hearMyself) {
            Speaker& me = m_speakers[kSelf];
            me.channel = net::VoiceChannel::All; // in your head, not from a place
            me.lastHeard = m_time;
            me.jitter.push(k.seq, k.coded);
        }
    }
}

bool VoiceModule::mouthOf(uint8_t id, glm::vec3& mouth) const {
    if (speakerPosition && speakerPosition(id, mouth)) return true;
    if (auto* net = m_app->getModule<NetModule>())
        for (const net::RemotePlayer& p : net->remotePlayers())
            if (p.id == id && p.hasState) {
                mouth = p.state.position + glm::vec3(0.0f, settings.mouthHeight, 0.0f); // the mouth, not the feet
                return true;
            }
    return false;
}

std::string VoiceModule::nameOf(uint8_t playerId) const {
    if (auto* net = m_app ? m_app->getModule<NetModule>() : nullptr)
        for (const net::RemotePlayer& p : net->remotePlayers())
            if (p.id == playerId) return p.name;
    return "Player " + std::to_string(int(playerId));
}

std::vector<VoiceModule::Talker> VoiceModule::talkers(float recentSeconds) const {
    std::vector<Talker> out;
    if (!m_app) return out;
    Listener ears;
    if (auto* audio = m_app->getModule<AudioModule>()) {
        ears = audio->mixer().listener();
    } else {
        const Camera& cam = m_app->lastShownCamera(); // what the player sees, as AudioModule's ears
        ears.position = cam.position;
        ears.forward = cam.target - cam.position;
        ears.up = cam.up;
    }
    glm::vec3 fwd = glm::dot(ears.forward, ears.forward) > 1e-12f ? glm::normalize(ears.forward) : glm::vec3(0, 0, -1);
    glm::vec3 right = glm::cross(fwd, ears.up);
    right = glm::dot(right, right) > 1e-12f ? glm::normalize(right) : glm::vec3(1, 0, 0);
    const glm::vec3 up = glm::cross(right, fwd);
    for (const auto& [id, s] : m_speakers) {
        if (id == kSelf || m_time - s.lastHeard > double(recentSeconds)) continue;
        Talker t;
        t.id = id;
        t.name = nameOf(id);
        t.quietFor = float(m_time - s.lastHeard);
        t.speaking = t.quietFor < float(kSpeakingSeconds);
        t.muted = muted(id);
        t.level = t.muted ? 0.0f : s.level;
        if (s.channel == net::VoiceChannel::Proximity && mouthOf(id, t.mouth)) {
            t.placed = true;
            const glm::vec3 d = t.mouth - ears.position;
            t.distance = glm::length(d);
            if (t.distance > 1e-4f) {
                const glm::vec3 dir = d / t.distance;
                t.azimuth = std::atan2(glm::dot(dir, right), glm::dot(dir, fwd));
                t.elevation = std::asin(std::clamp(glm::dot(dir, up), -1.0f, 1.0f));
            }
        }
        out.push_back(std::move(t));
    }
    std::sort(out.begin(), out.end(), [](const Talker& a, const Talker& b) {
        if (a.placed != b.placed) return a.placed;
        return a.distance < b.distance || (a.distance == b.distance && a.id < b.id);
    });
    return out;
}

namespace {
// A point to the metre, "(x, y, z)", for the not-heard lines (G372 run A r2: "57 m from the listener" with both surfers
// meant to stand 3 m apart on the sand: which of the two points is off).
std::string roundedPoint(const glm::vec3& p) {
    return "(" + std::to_string(int(std::lround(p.x))) + ", " + std::to_string(int(std::lround(p.y))) + ", " + std::to_string(int(std::lround(p.z))) + ")";
}
} // namespace

void VoiceModule::place(uint8_t id, Speaker& s) {
    auto* audio = m_app->getModule<AudioModule>();
    if (!audio) return;
    const bool spatial = id != kSelf && s.channel == net::VoiceChannel::Proximity;
    // G372 (run A on 6bf8a6347: "played 13" on the client and 14 on the host, whatever the length): say why a voice is not
    // started, once each time the reason changes.
    auto notHeard = [&](uint8_t why, const std::string& text) {
        if (why == s.notHeardWhy) return;
        s.notHeardWhy = why;
        if (why) log::get(name())->info("Voice: player {} is not heard: {}", int(id), text);
        else log::get(name())->info("Voice: player {} is heard now", int(id));
    };
    glm::vec3 pos(0.0f);
    if (spatial && !mouthOf(id, pos)) { // not placed yet: wait for their first state
        notHeard(1, "no position for them yet (no player state from them)");
        return;
    }
    AudioMixer& mixer = audio->mixer();
    if (s.mixerVoice && mixer.isPlaying(s.mixerVoice)) {
        if (spatial) mixer.setPosition(s.mixerVoice, pos);
        return;
    }
    if (s.stream->buffered() == 0) return;
    VoiceDesc d;
    d.stream = s.stream;
    d.spatial = spatial;
    d.position = pos;
    d.gain = 1.0f; // the volumes are applied as it's decoded, so changes are heard at once
    d.minDistance = 2.0f;
    d.maxDistance = settings.hearingRange;
    d.priority = 10.0f; // people over crates when voices run short
    d.category = SoundCategory::Voice;
    d.reverbSend = 0.4f;
    s.mixerVoice = mixer.play(d);
    const float away = spatial ? glm::length(pos - mixer.listener().position) : 0.0f; // from the ears (the camera)
    if (s.mixerVoice) notHeard(0, std::string());
    else if (spatial && away > settings.hearingRange)
        notHeard(2, "out of hearing range: " + std::to_string(int(away)) + " m from the listener, range " + std::to_string(int(settings.hearingRange)) +
                        " m (listener " + roundedPoint(mixer.listener().position) + ", their mouth " + roundedPoint(pos) + ")");
    else
        notHeard(3, "the mixer would not play it " + (spatial ? "(" + std::to_string(int(away)) + " m away, in range) " : std::string()) +
                        "with all " + std::to_string(mixer.maxVoices()) + " voices taken by louder sounds, or the voice volume at 0");
}

void VoiceModule::playOut(float dt) {
    // Enough decoded audio to last until the next frame, and then some: a
    // slow frame (a loading hitch, a weak GPU) mustn't starve the mixer.
    const size_t cushion = std::clamp(static_cast<size_t>(dt * 2.0f * voice::kSampleRate), kMinCushion, size_t(voice::kSampleRate / 4));
    float pcm[voice::kFrameSamples];
    for (auto& [id, s] : m_speakers) {
        if (m_muted.count(id)) {
            s.jitter.reset();
            continue;
        }
        while (s.stream->buffered() < cushion) {
            voice::JitterBuffer::Out o = s.jitter.pop();
            if (o.kind == voice::JitterBuffer::Kind::Nothing) break;
            if (o.kind == voice::JitterBuffer::Kind::Frame) {
                if (s.decoder->decode(o.data, pcm)) ++m_framesPlayed;
                else if (s.decoder->conceal(nullptr, pcm)) ++m_framesConcealed; // a frame that does not decode is played as a lost one
            } else {
                s.decoder->conceal(o.next, pcm);
                ++m_framesConcealed;
            }
            const float g = settings.outputGain * s.gain;
            if (g != 1.0f)
                for (float& x : pcm) x *= g;
            // How loud they are (what an indicator pulses with): -50 dB
            // RMS is nothing, -10 dB is shouting.
            float sum = 0.0f;
            for (float x : pcm) sum += x * x;
            const float db = 10.0f * std::log10(sum / float(voice::kFrameSamples) + 1e-10f);
            s.level = std::max(s.level, std::clamp((db + 50.0f) / 40.0f, 0.0f, 1.0f));
            s.stream->push(pcm, voice::kFrameSamples);
        }
        place(id, s);
    }
}

void VoiceModule::update(const UpdateContext& ctx) {
    m_time += static_cast<double>(ctx.dt);
#ifdef __EMSCRIPTEN__
    if (m_capture) m_capture->mic.drain([this](const float* x, size_t n) { m_captured->push(x, n); });
#endif
    auto* net = m_app->getModule<NetModule>();
    const int role = net ? static_cast<int>(net->role()) : 0;
    if (role != m_netRole) { // joined, hosted or left: nobody's voice carries over
        m_netRole = role;
        clearSpeakers();
    }
    if (m_toneHz > 0.0f) { // KHY_VOICE_TONE: a test tone, 1 s on, 1 s off, as if spoken
        // A slow frame must not send one huge burst (a real microphone never does):
        // what is more than kToneMaxBurst behind is dropped, like a full capture buffer.
        constexpr double kToneMaxBurst = 0.1; // seconds
        m_toneBacklog = std::min(m_toneBacklog + static_cast<double>(ctx.dt * voice::kSampleRate), kToneMaxBurst * voice::kSampleRate);
        std::vector<float> tone(static_cast<size_t>(m_toneBacklog));
        m_toneBacklog -= double(tone.size());
        const bool on = std::fmod(m_time, 2.0) < 1.0;
        for (float& x : tone) {
            x = on ? 0.3f * static_cast<float>(std::sin(m_tonePhase)) : 0.0f;
            m_tonePhase = std::fmod(m_tonePhase + 2.0 * 3.14159265358979 * static_cast<double>(m_toneHz) / voice::kSampleRate, 2.0 * 3.14159265358979);
        }
        m_captured->push(tone.data(), tone.size());
    }
    if (!m_enabled) {
        // Off: the microphone's sound goes nowhere (and doesn't pile up),
        // and the voice thread sleeps.
        sendCaptured();
        return;
    }
    // Hosting: nobody past the hearing range is even sent a proximity voice.
    if (net && net->role() == NetModule::Role::Host) net->voiceRules.proximityRange = settings.hearingRange;
    sendCaptured();
    const float decay = std::exp(-ctx.dt * 8.0f);
    for (auto& [id, sp] : m_speakers) sp.level *= decay;
    playOut(ctx.dt);
    // Players who left: their voice goes once they've been quiet a while.
    if (net)
        for (auto it = m_speakers.begin(); it != m_speakers.end();) {
            const bool present = it->first == kSelf || std::any_of(net->remotePlayers().begin(), net->remotePlayers().end(),
                                                                    [&](const net::RemotePlayer& p) { return p.id == it->first; });
            if (!present && m_time - it->second.lastHeard > 2.0) {
                keepCounts(it->second);
                it->second.stream->close();
                it = m_speakers.erase(it);
            } else {
                ++it;
            }
        }
}

void VoiceModule::renderUi() {
    const float sc = gui::fontSize() / 13.0f;
    gui::setNextWindowSize(glm::vec2(300 * sc, 0), gui::Cond::FirstUseEver);
    if (!gui::begin(ui::title(tb::Microphone, "Voice").c_str())) {
        gui::end();
        return;
    }
    gui::textWrapped("Microphone: %s", m_captureName.c_str());
    int mode = static_cast<int>(settings.mode);
    gui::combo("Talk", &mode, "Push to talk (B)\0Voice activated\0Open mic\0");
    ui::tip("When your microphone sends: while B is held, when you speak, or always.");
    settings.mode = static_cast<TalkMode>(mode);
    int channel = static_cast<int>(settings.channel);
    gui::combo("Channel", &channel, "Nearby\0Team\0Everyone\0");
    ui::tip("Who hears you: players near you, your team, or everyone.");
    settings.channel = static_cast<net::VoiceChannel>(channel);
    gui::sliderFloat("Mic volume", &settings.inputGain, 0.0f, 4.0f);
    ui::tip("How loud your microphone is sent.");
    gui::sliderFloat("Voices volume", &settings.outputGain, 0.0f, 2.0f);
    ui::tip("How loud other players' voices play.");
    gui::checkbox("Hear myself (mic test)", &hearMyself);
    ui::tip("Play your own microphone back to you, to test it.");
    if (m_cleaner) {
        gui::checkbox("Noise suppression", &settings.noiseSuppression);
        ui::tip("Take out steady background noise (fans, hum) from your microphone.");
        gui::beginDisabled(!m_played);
        gui::checkbox("Echo cancellation", &settings.echoCancellation);
        ui::tip("Take out the game's own sound coming back through your microphone.");
        gui::endDisabled();
        if (settings.echoCancellation && m_played) {
            gui::sameLine();
            gui::textDisabled("-%.0f dB", static_cast<double>(m_echoReductionDb));
        }
    }
    const float level = std::clamp((m_levelDb + 60.0f) / 60.0f, 0.0f, 1.0f);
    gui::progressBar(level, glm::vec2(-1, 0), m_talking ? "talking" : "");
    if (auto* net = m_app->getModule<NetModule>()) {
        for (const net::RemotePlayer& p : net->remotePlayers()) {
            gui::pushId(p.id);
            bool on = !muted(p.id);
            if (gui::checkbox("##hear", &on)) mute(p.id, !on);
            ui::tip("Hear this player. Off: muted for you only.");
            gui::sameLine();
            gui::text("%s%s", p.name.c_str(), speaking(p.id) ? "  (speaking)" : "");
            gui::popId();
        }
    }
    gui::text("sent %llu, played %llu, concealed %llu", static_cast<unsigned long long>(m_framesSent), static_cast<unsigned long long>(m_framesPlayed),
                static_cast<unsigned long long>(m_framesConcealed));
    gui::sameLine();
    ui::info("Voice chat pieces (20 ms each): sent from this microphone, played from others, and concealed (lost on the way and filled in so it doesn't crackle).");
    gui::end();
}

} // namespace khy
