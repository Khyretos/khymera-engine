// Credit: see khy/SteamAudioSpatializer.h.
#include "khy/Timers.h"
#include "khy/InputEvent.h"
#include "khy/Platform.h"
#include "khy/modules/AudioModule.h"
#include "khy/LateFiles.h"


#include "khy/Application.h"
#include "khy/AudioBackend.h"
#include "khy/AudioDiffraction.h"
#include "khy/CookedFile.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Log.h"
#include "khy/Mood.h"
#include "khy/RuntimeFolder.h"
#if KHY_ENABLE_STEAM_AUDIO
#include "khy/SteamAudioSpatializer.h"
#endif
#include "khy/WavFile.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/SoundVisualizerModule.h"
#if KHY_ENABLE_JOLT
#include "khy/modules/RigidBodyModule.h"
#include "khy/RigidBreakables.h"
#endif
#if KHY_ENABLE_FEMFX
#include "khy/modules/PhysicsModule.h"
#endif

#include <glm/gtc/constants.hpp>
#include "khy/Gui.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <system_error>
#include <utility>
#include <iterator>
#if defined(__linux__)
#include <dlfcn.h>
#include <cstdarg>
#include <cstdio>
#endif

namespace khy {

namespace tb = ui::icons::tb;


bool AudioModule::wantsDevice(bool openDevice, const char* audioEnv, const char* fixedDtEnv) {
    const auto is = [audioEnv](const char* v) { return audioEnv && std::strcmp(audioEnv, v) == 0; };
    if (!openDevice || is("off") || is("0")) return false;
    if (is("on") || is("1")) return true;
    return !(fixedDtEnv && *fixedDtEnv);
}

AudioModule::AudioModule() : AudioModule(Settings{}) {}
AudioModule::AudioModule(const Settings& s) : settings(s) {}
AudioModule::~AudioModule() {
    // Only the device, if shutdown() never ran: nothing else (logging) is safe this late.
    if (m_device && m_deviceRunning) m_device->stop();
}

void AudioModule::applyVolumes(AudioMixer& mixer, const EngineSettings::Audio& volumes, bool focused, bool gameSilenced) {
    auto gain = [](int percent) { return static_cast<float>(std::clamp(percent, 0, 100)) / 100.0f; };
    const bool muted = volumes.muteWhenUnfocused && !focused;
    mixer.masterGain = muted ? 0.0f : gain(volumes.master);
    const float effects = gain(volumes.effects);
    for (SoundCategory c : {SoundCategory::Impact, SoundCategory::Footstep, SoundCategory::Ambient}) mixer.categoryGain[size_t(c)] = effects;
    // Menus and alerts have their own slider (Settings > Sound), speech too.
    mixer.categoryGain[size_t(SoundCategory::Ui)] = gain(volumes.ui);
    mixer.categoryGain[size_t(SoundCategory::Alert)] = gain(volumes.ui);
    mixer.categoryGain[size_t(SoundCategory::Music)] = gain(volumes.music);
    mixer.categoryGain[size_t(SoundCategory::Voice)] = gain(volumes.voice);
    if (gameSilenced)
        for (size_t c = 0; c < size_t(SoundCategory::Count); ++c)
            if (c != size_t(SoundCategory::Ui)) mixer.categoryGain[c] = 0.0f;
}

void AudioModule::setGameSilenced(bool silenced) {
    if (silenced == m_gameSilenced) return;
    m_gameSilenced = silenced;
    // (Kees 15 Dec: "the music is not playing" in the editor while the tracks were found): say when the editor holds
    // the game's sound at 0 (its Sound button off, kept between runs, or the game paused) and the volumes in use.
    log::get(name())->info("game sound {} (editor: Sound button off or game paused); volumes master {} music {} effects {}",
                           silenced ? "held at 0" : "on", m_volumes.master, m_volumes.music, m_volumes.effects);
    if (m_mixer) applyVolumes(*m_mixer, m_volumes, m_focused, m_gameSilenced);
}

void AudioModule::onSettingsChanged(const EngineSettings& s) {
    m_volumes = s.audio;
    if (m_mixer) applyVolumes(*m_mixer, m_volumes, m_focused, m_gameSilenced);
}

void AudioModule::onInput(const InputEvent& event) {
    if (event.type != EventType::WindowFocusGained && event.type != EventType::WindowFocusLost) return;
    m_focused = event.type == EventType::WindowFocusGained;
    if (m_mixer && m_volumes.muteWhenUnfocused) applyVolumes(*m_mixer, m_volumes, m_focused, m_gameSilenced);
}

namespace {
constexpr double kDeviceStartSeconds = 4.0; // how long the output device may take to open before the game runs silent
} // namespace

void AudioModule::init(Application& app) {
    m_app = &app;
    m_mixer = std::make_unique<AudioMixer>(settings.sampleRate, settings.maxVoices);
    applyVolumes(*m_mixer, m_volumes, m_focused, m_gameSilenced);
    m_bank = std::make_unique<ImpactBank>(m_materials, settings.sampleRate);
    auto log = log::get(name());
    loadLibrary();
#if KHY_ENABLE_JOLT
    // Row 28: the breakables' crumble and shatter sounds (handleRigidBreaks).
    if (const char* o = std::getenv("KHY_OPTION_BREAK_SOUNDS"); o && *o) {
        forceDestructionOff(breakSoundsOption(o));
        if (m_forceDestructionOff == 2) log->info("KHY_OPTION_BREAK_SOUNDS=off: every destruction sound is off (break.*, impact.*, gun, explosion)");
        if (m_forceDestructionOff == 1) log->info("KHY_OPTION_BREAK_SOUNDS=breaks: the crumble and shatter sounds (break.*) are off");
    }
    RigidBreakables::collectBreaks(true); // always taken, played while breakSounds is on (a script may turn it on later)
#endif

    const char* fixedDt = dev::env("KHY_FIXED_DT");
    const bool wantDevice = wantsDevice(settings.openDevice, std::getenv("KHY_AUDIO"), fixedDt);
    if (settings.openDevice && !wantDevice && fixedDt && *fixedDt)
        log->info("Fixed frame time: no output device, sound follows the game clock (KHY_AUDIO=on to hear it anyway)");
    if (wantDevice) {
        AudioMixer* mixer = m_mixer.get();
        std::string why;
        // At most a few seconds: a sound server that hangs costs silence, never a game that won't start or quit.
        m_device = startAudioOutput(makeAudioOutput(), settings.sampleRate, [mixer](float* out, int frames) { mixer->mix(out, frames); },
                                    kDeviceStartSeconds, &why);
        if (m_device) {
            m_deviceRunning = true;
            m_deviceName = m_device->name();
        } else {
            log->warn("No audio output: {}", why);
        }
        if (!m_deviceRunning) {
            m_device.reset();
            log->warn("No audio output device; running silent (sounds are still mixed for the visualizer)");
        }
    }
    if (const char* t = std::getenv("KHY_AUDIO_TOUR"); t && *t && *t != '0') tour = true;
    if (const char* b = std::getenv("KHY_AUDIO_BINAURAL"); b && *b && *b != '0') settings.spatial = SpatialMode::Binaural;
    if (const char* h = std::getenv("KHY_AUDIO_HRTF"); h && *h && std::strcmp(h, "0") != 0) {
        settings.spatial = SpatialMode::Hrtf;
        if (std::strcmp(h, "1") != 0) settings.hrtfSofaFile = h; // a SOFA file
    }
    setSpatialMode(settings.spatial);
    if (const char* r = std::getenv("KHY_AUDIO_RECORD"); r && *r) startRecording(r);
    log->info("Audio ready: {} Hz, {} voices, output: {}", settings.sampleRate, settings.maxVoices, m_deviceName);

#if KHY_ENABLE_JOLT
    if (!occlusionQuery) {
        // Every wall between the two, each by its material and thickness
        // (materials' transmission is for ~30 cm): a thin wood partition
        // lets more through than a thick one, two walls less than one.
        // Two rays per wall: in, and back from the far side for the
        // thickness. Up to 4 walls; past that it is silent anyway.
        occlusionQuery = [this](const glm::vec3& from, const glm::vec3& to) -> float {
            auto* rb = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
            if (!rb) return 1.0f;
            const glm::vec3 d = to - from;
            const float dist = glm::length(d);
            if (dist < 0.5f) return 1.0f;
            const glm::vec3 dir = d / dist;
            const RigidWorld& world = rb->world();
            RigidWorld::BodyId seen[4];
            int nSeen = 0;
            const std::function<bool(RigidWorld::BodyId, RigidWorld::Motion)> notSeen = [&](RigidWorld::BodyId b, RigidWorld::Motion) {
                for (int i = 0; i < nSeen; ++i)
                    if (seen[i] == b) return false;
                return true;
            };
            float through = 1.0f, travelled = 0.0f;
            while (nSeen < 4 && through > 0.005f) {
                ++m_raysThisFrame;
                const RigidWorld::RayHit hit = world.raycast(from + dir * travelled, dir, dist - travelled, notSeen);
                // The sounding object itself is usually hit right at the end.
                if (!hit.hit || travelled + hit.distance > dist - 0.7f) break;
                const RigidWorld::BodyId wall = hit.body;
                const std::function<bool(RigidWorld::BodyId, RigidWorld::Motion)> only = [wall](RigidWorld::BodyId b, RigidWorld::Motion) {
                    return b == wall;
                };
                const float entry = travelled + hit.distance;
                ++m_raysThisFrame;
                const RigidWorld::RayHit back = world.raycast(to, -dir, dist - entry, only);
                const float thickness = back.hit ? std::max(0.01f, dist - back.distance - entry) : 0.3f;
                through *= std::pow(m_materials.get(hit.material).transmission, std::clamp(thickness / 0.3f, 0.5f, 3.0f));
                seen[nSeen++] = wall;
                travelled = entry + thickness;
            }
            return through;
        };
    }
    if (!blockQuery) {
        // The first thing between the two (not the sounding object itself, in its last 0.5 m).
        blockQuery = [this](const glm::vec3& from, const glm::vec3& to, glm::vec3& hitPoint) -> bool {
            auto* rb = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
            if (!rb) return false;
            const glm::vec3 d = to - from;
            const float dist = glm::length(d);
            if (dist < 0.5f) return false;
            ++m_raysThisFrame;
            const RigidWorld::RayHit hit = rb->world().raycast(from, d / dist, dist);
            if (!hit.hit || hit.distance > dist - 0.5f) return false;
            hitPoint = hit.point;
            return true;
        };
    }
    if (!roomRay) {
        roomRay = [this](const glm::vec3& from, const glm::vec3& dir, float maxDistance) -> AcousticRay {
            auto* rb = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
            if (!rb) return {};
            ++m_raysThisFrame;
            const RigidWorld::RayHit hit = rb->world().raycast(from, dir, maxDistance);
            return AcousticRay{hit.hit, hit.distance, hit.material, hit.normal};
        };
    }
#endif
}

bool AudioModule::hrtfAvailable() { return KHY_ENABLE_STEAM_AUDIO != 0; }

SpatialMode AudioModule::setSpatialMode(SpatialMode mode) {
    if (mode == SpatialMode::Hrtf && !m_mixer->hasSpatializer()) {
        std::string why = "this build has no HRTF backend (configure with -DKHY_ENABLE_STEAM_AUDIO=ON)";
#if KHY_ENABLE_STEAM_AUDIO
        if (!m_hrtfFailed) {
            SteamAudioSpatializer::Settings ss;
            ss.sampleRate = settings.sampleRate;
            ss.maxVoices = settings.maxVoices;
            ss.sofaFile = settings.hrtfSofaFile;
            if (auto sp = SteamAudioSpatializer::create(ss, &why)) {
                m_mixer->setSpatializer(sp);
                log::get(name())->info("Steam Audio HRTF ready ({}), {} voices, {}-sample frames",
                                       ss.sofaFile.empty() ? std::string("default HRTF") : ss.sofaFile, ss.maxVoices, ss.frameSize);
            }
        } else {
            why = "Steam Audio failed to start earlier";
        }
#endif
        if (!m_mixer->hasSpatializer()) {
            if (!m_hrtfFailed) log::get(name())->warn("HRTF unavailable, using Binaural: {}", why);
            m_hrtfFailed = true;
            mode = SpatialMode::Binaural;
        }
    }
    settings.spatial = mode;
    m_mixer->setSpatialMode(mode);
    return mode;
}

uint32_t AudioModule::playImpact(const glm::vec3& position, uint32_t material, float intensity, uint32_t seed, float gain, float pitch) {
    if (!m_mixer || intensity <= 0.0f || settings.impactVolume <= 0.0f) return 0;
    if (m_forceDestructionOff >= 2) { // row 28 round 2: the made knock too, not only a recording (eventVolume)
        ++m_forcedQuiet;
        return 0;
    }
    if (seed == 0) seed = m_seedCounter++;
    VoiceDesc d;
    const std::string event = "impact." + SoundLibrary::eventPart(m_materials.get(material).name);
    if (fromLibrary(event, intensity, seed, d, settings.generatedSounds)) {
        d.gain *= gain * (0.35f + 0.65f * std::clamp(intensity, 0.0f, 1.0f)); // a recording is one loudness: softer hits play it softer
    } else if (settings.generatedSounds) {
        d.sound = m_bank->get(material, intensity, seed);
        d.gain = gain * std::clamp(settings.impactVolume, 0.0f, 2.0f);
    } else {
        return 0;
    }
    d.pitch *= std::clamp(pitch, 0.25f, 4.0f);
    d.position = position;
    d.minDistance = 1.5f;
    d.maxDistance = 50.0f;
    d.category = SoundCategory::Impact;
    d.material = material;
    return playTracked(d);
}

uint32_t AudioModule::play(const VoiceDesc& desc) { return m_mixer ? playTracked(desc) : 0; }

uint32_t AudioModule::playTracked(VoiceDesc d) {
    if (d.spatial) {
        const SoundPath p = soundPath(m_mixer->listener().position, d.position);
        d.transmission = p.transmission;
        d.viaOpening = p.viaOpening;
        d.via = p.via;
        d.viaPathLength = p.pathLength;
    }
    const uint32_t id = m_mixer->play(d);
    if (id) m_tracked[id] = Tracked{0.1f}; // just worked out: the next check is a recheck
    return id;
}

uint32_t AudioModule::playFootstep(const glm::vec3& position, uint32_t material, float intensity, uint32_t seed, float gain) {
    if (!m_mixer || intensity <= 0.0f) return 0;
    if (seed == 0) seed = m_seedCounter++;
    VoiceDesc d;
    const std::string event = "footstep." + SoundLibrary::eventPart(m_materials.get(material).name);
    if (fromLibrary(event, intensity, seed, d, settings.generatedSounds)) {
        d.gain *= gain * (0.5f + 0.5f * std::clamp(intensity, 0.0f, 1.0f));
    } else if (settings.generatedSounds) {
        d.sound = m_bank->getFootstep(material, intensity, seed);
        d.gain = gain;
    } else {
        return 0;
    }
    d.position = position;
    d.minDistance = 1.0f;
    d.maxDistance = 25.0f;
    d.priority = 0.6f; // an impact nearby matters more than a step
    d.category = SoundCategory::Footstep;
    d.material = material;
    const uint32_t id = playTracked(d);
    if (id) ++m_footsteps;
    return id;
}

uint32_t AudioModule::playEarcon(Earcon e, float gain) {
    if (!settings.earcons) return 0;
    return earconVoice(e, gain, settings.generatedSounds);
}

uint32_t AudioModule::playChime(Earcon e, float gain) { return earconVoice(e, gain, true); }

uint32_t AudioModule::earconVoice(Earcon e, float gain, bool generated) {
    if (!m_mixer || e >= Earcon::Count) return 0;
    VoiceDesc d;
    if (fromLibrary("ui." + SoundLibrary::eventPart(earconName(e)), 0.5f, 0, d, generated)) {
        d.gain *= gain;
    } else if (generated) {
        SoundHandle& h = m_earcons[size_t(e)];
        if (!h) h = std::make_shared<SoundBuffer>(synthesizeEarcon(e, settings.sampleRate));
        d.sound = h;
        d.gain = gain;
    } else {
        return 0;
    }
    d.spatial = false;
    d.priority = 2.0f; // the menu must always answer
    d.category = SoundCategory::Ui;
    d.reverbSend = 0.0f;
    return m_mixer->play(d);
}

float AudioModule::eventVolume(std::string_view event) const {
    // A whole dot-separated part of the name: "cb.gun.handgun" has "gun", "gunpowder.keg" does not.
    auto has = [event](std::string_view word) {
        for (size_t at = 0; at <= event.size();) {
            const size_t end = std::min(event.find('.', at), event.size());
            if (event.substr(at, end - at) == word) return true;
            at = end + 1;
        }
        return false;
    };
    const bool impact = event.substr(0, event.find('.')) == "impact";
    // row 28 round 2: KHY_OPTION_BREAK_SOUNDS, whatever the volumes say now
    if ((m_forceDestructionOff >= 1 && has("break")) || (m_forceDestructionOff >= 2 && (impact || has("gun") || has("explosion")))) {
        ++m_forcedQuiet;
        return 0.0f;
    }
    float v = 1.0f;
    if (impact) v = settings.impactVolume;
    else if (has("break")) v = has("glass") ? settings.glassVolume : settings.crumbleVolume;
    else if (has("gun")) v = settings.gunfireVolume;
    else if (has("explosion")) v = settings.explosionVolume;
    return std::clamp(v, 0.0f, 2.0f);
}

AudioModule::MissingSound AudioModule::missingSoundLine(std::string_view event, bool noLibrary, bool generatedPlays) {
    MissingSound m;
    m.line = fmt::format("No sound for '{}'{}: {}", event, noLibrary ? " (no sound library)" : " in the sound library",
                         generatedPlays ? "the generated one plays" : "silent");
    m.warning = !noLibrary && !generatedPlays;
    return m;
}

bool AudioModule::fromLibrary(std::string_view event, float intensity, uint32_t seed, VoiceDesc& d, bool generatedInstead) {
    const float volume = eventVolume(event); // row 28
    if (volume <= 0.0f) return false;     // turned off: silent, and nothing is missing
    const SoundLibrary::Pick p = m_library.pick(event, intensity, seed);
    if (!p.path.empty() && onItsWay(p.path)) return false; // asked again once the web export's sounds have landed
    SoundHandle sound;
    if (!p.path.empty() && !m_badFiles.count(p.path)) {
        if (auto it = m_soundCache.find(p.path); it != m_soundCache.end()) {
            sound = it->second;
        } else if (loadsOnWorker()) {
            // Not decoded yet: on the worker, the voice silent until it is (task 162e).
            d.loading = loadOnWorker(p.path);
            d.gain = p.gain * volume;
            d.pitch = p.pitch;
            return true;
        } else {
            sound = cachedSound(p.path); // a file that won't load is logged there, once
            if (!sound) m_badFiles.insert(p.path);
        }
    }
    if (!sound) {
        if (m_missingEvents.insert(std::string(event)).second) {
            // G707 (row 158 audit: the showcase listed "No sound for footstep.default / impact.*" in Problems): with no
            // library at all, loadLibrary already said so once (info); each event then says it only in the log. A library
            // that lacks the event is a real gap and stays a warning, unless a generated sound plays in its place. Only the
            // caller knows whether one does (G953: a chime plays whatever generatedSounds says; gun.* has none).
            if (p.path.empty()) {
                const MissingSound m = missingSoundLine(event, m_library.empty(), generatedInstead);
                if (m.warning) log::get(name())->warn("{}", m.line);
                else log::get(name())->info("{}", m.line);
            }
        }
        return false;
    }
    d.sound = std::move(sound);
    d.gain = p.gain * volume;
    d.pitch = p.pitch;
    return true;
}

namespace {
// The open project's assets/sounds/sound_events.* ("" when there is no project or it has none).
std::string projectSoundLibrary() {
    const std::filesystem::path project = currentProjectFolder();
    if (project.empty()) return {};
    for (const char* name : { "sound_events.yaml", "sound_events.yml", "sound_events.json" }) {
        std::error_code ec;
        const std::filesystem::path f = project / "assets" / "sounds" / name;
        if (std::filesystem::is_regular_file(f, ec)) return f.string();
    }
    return {};
}
} // namespace

void AudioModule::loadLibrary() {
    auto log = log::get(name());
    if (const char* g = std::getenv("KHY_GENERATED_SOUNDS"); g && *g) settings.generatedSounds = std::string(g) != "0";
    if (const char* dir = std::getenv("KHY_SOUNDS_DIR"); dir && (std::string(dir) == "off" || std::string(dir) == "0")) {
        log->info("KHY_SOUNDS_DIR={}: no sound library", dir);
        return;
    }
    // The open project's own library first (G138: the editor looked only next to the program, so an editor opened on
    // KD had no sounds unless KHY_SOUNDS_DIR named them), as an isolated game already does; KHY_SOUNDS_DIR still wins.
    std::string file = settings.soundLibrary;
    if (const char* named = std::getenv("KHY_SOUNDS_DIR"); file.empty() && !(named && *named)) file = projectSoundLibrary();
    if (file.empty()) file = SoundLibrary::findMappingFile(platform::programFolder());
    if (file.empty()) {
        // Info, not a warning: a fresh project has no sounds and nothing is wrong yet (158-40m: Problems (1) on a new
        // project). The first sound the game asks for and can't get warns ("No sound for ... (there is none)").
        log->info("No sound library (assets/sounds/sound_events.yaml or KHY_SOUNDS_DIR): impacts, footsteps and menus are {}. "
                  "docs/AUDIO.md \"Sound library\" says how to set it up.",
                  settings.generatedSounds ? "the generated ones" : "silent");
        return;
    }
    std::string why;
    if (!m_library.loadFile(file, &why)) {
        log->error("The sound library {} could not be read: {}", file, why);
        return;
    }
    log->info("Sound library: {} events from {}", m_library.events().size(), file);
}

uint32_t AudioModule::playEvent(std::string_view event, const glm::vec3& position, float gain, float intensity, float range,
                                SoundCategory category, uint32_t seed) {
    if (!m_mixer) return 0;
    VoiceDesc d;
    if (!fromLibrary(event, intensity, seed, d)) return 0;
    d.gain *= gain;
    d.position = position;
    d.minDistance = std::min(4.0f, range * 0.1f);
    d.maxDistance = range;
    d.category = category;
    return playTracked(d);
}

uint32_t AudioModule::playEvent2D(std::string_view event, float gain, SoundCategory category, uint32_t seed) {
    if (!m_mixer) return 0;
    VoiceDesc d;
    if (!fromLibrary(event, 0.5f, seed, d)) return 0;
    d.gain *= gain;
    d.spatial = false;
    d.priority = 2.0f;
    d.category = category;
    d.reverbSend = 0.0f;
    return m_mixer->play(d);
}

void AudioModule::ping() {
    if (!m_mixer) return;
    const Listener l = m_mixer->listener();
    glm::vec3 fwd(l.forward.x, 0.0f, l.forward.z);
    if (glm::dot(fwd, fwd) < 1e-8f) fwd = glm::vec3(0, 0, -1);
    fwd = glm::normalize(fwd);
    const glm::vec3 right = glm::normalize(glm::cross(fwd, glm::vec3(0, 1, 0)));
    const int n = std::max(1, settings.pingRays);
    const float range = std::max(1.0f, settings.pingRange);
    m_pings.clear();
    for (int i = 0; i < n; ++i) {
        const float az = glm::two_pi<float>() * float(i) / float(n);
        const glm::vec3 dir = fwd * std::cos(az) + right * std::sin(az);
        const AcousticRay r = roomRay ? roomRay(l.position, dir, range) : AcousticRay{};
        const bool open = !r.hit || r.distance >= range;
        const float dist = open ? range : r.distance;
        auto sound = std::make_shared<SoundBuffer>(synthesizePing(dist, range, open, m_materials.get(r.material), settings.sampleRate));
        // The ping sits where the wall is (open: a few metres out), no
        // closer than 1 m so the direction stays clear.
        m_pings.push_back({0.07f * float(i), l.position + dir * std::clamp(open ? 4.0f : dist, 1.0f, 6.0f), std::move(sound)});
    }
}

void AudioModule::updatePings(float dt) {
    for (auto it = m_pings.begin(); it != m_pings.end();) {
        it->in -= dt;
        if (it->in > 0.0f) { ++it; continue; }
        VoiceDesc d;
        d.sound = it->sound;
        d.position = it->position;
        d.minDistance = 8.0f; // a cue, not a sound in the world: no falloff
        d.maxDistance = 60.0f;
        d.priority = 2.0f;
        d.category = SoundCategory::Alert;
        d.reverbSend = 0.3f;
        m_mixer->play(d);
        it = m_pings.erase(it);
    }
}

void AudioModule::applyReverb() {
    ReverbParams room{ m_room.rt60, m_room.damping, m_room.wet, m_room.preDelay };
    if (!settings.reverb) room = ReverbParams{ 0.3f, 0.5f, 0.0f, 0.0f };
    const ReverbParams now = m_zones.apply(m_mixer->listener().position, room, &m_zoneNow);
    if (now.rt60 == m_reverbNow.rt60 && now.damping == m_reverbNow.damping && now.wet == m_reverbNow.wet && now.preDelay == m_reverbNow.preDelay) return;
    m_reverbNow = now;
    m_mixer->setRoom(now.rt60, now.damping, now.wet, now.preDelay);
}

void AudioModule::updateRoom(float dt) {
    if (!settings.reverb) {
        m_room = RoomAcoustics{};
        m_mixer->setEchoes({});
        applyReverb(); // authored zones still sound
        return;
    }
    const glm::vec3 at = m_mixer->listener().position;
    // Somewhere new (a teleport, a respawn, the first frame): probe now,
    // four times round, so the room is right before the first sound.
    const bool moved = m_probeCount == 0 || glm::length(at - m_lastProbeAt) > m_tracker.settings.snapDistance;
    if (!tickDown(m_roomProbeIn, dt) && !moved) return;
    m_roomProbeIn = settings.roomProbeInterval;
    if (!roomRay) return;
    m_lastProbeAt = at;
    // Each probe turned by the golden angle from the last: over a few
    // probes the rays cover every direction, so doors narrower than the
    // gap between two rays are found, for the cost of one probe.
    for (int i = 0; i < (moved ? 4 : 1); ++i) {
        RoomProbeSettings ps;
        ps.rotation = float(m_probeCount++) * 2.39996323f;
        m_tracker.update(at, probeRoom(at, roomRay, m_materials, ps), m_materials);
    }
    m_room = m_tracker.room();
    m_mixer->setEchoes(settings.echoes ? m_tracker.echoes(AudioMixer::kMaxEchoes, m_materials) : std::vector<EchoTap>{});
}

bool AudioModule::findOpening(const glm::vec3& listener, const glm::vec3& source, glm::vec3& via, float& pathLength) {
    if (m_room.openings.empty() || !occlusionQuery) return false;
    glm::vec3 toSource = source - listener;
    toSource.y = 0.0f;
    const float flat = glm::length(toSource);
    if (flat < 1e-3f) return false;
    toSource /= flat;
    // The openings most in the sound's direction first; 3 of them, 2
    // points each (just past the gap, and further out): at most 12
    // occlusion queries per occluded sound per recheck.
    std::vector<RoomOpening> ways = m_room.openings;
    std::sort(ways.begin(), ways.end(), [&](const RoomOpening& a, const RoomOpening& b) { return glm::dot(a.dir, toSource) > glm::dot(b.dir, toSource); });
    bool found = false;
    float best = 0.0f;
    size_t tried = 0;
    for (size_t i = 0; i < ways.size() && tried < 3; ++i) {
        const RoomOpening& o = ways[i];
        if (glm::dot(o.dir, toSource) < -0.2f) break; // behind you: not the way the sound comes
        if (i > 0 && glm::dot(o.dir, ways[i - 1].dir) > 0.98f) continue; // the same way, remembered twice
        ++tried;
        const float limit = std::max(0.5f, o.reach - 0.3f);
        const float ks[2] = {o.through > 0.0f ? o.through + 0.8f : 3.0f, o.through > 0.0f ? o.through + 3.0f : 6.0f};
        for (float k : ks) {
            k = std::min(k, limit);
            const glm::vec3 p = listener + o.dir * k;
            if (occlusionQuery(listener, p) < 0.99f) continue; // the way isn't free that far
            if (occlusionQuery(p, source) < 0.99f) continue;
            const float len = k + glm::length(source - p);
            if (!found || len < best) {
                found = true;
                best = len;
                via = p;
            }
        }
    }
    pathLength = best;
    return found;
}

AudioModule::SoundPath AudioModule::soundPath(const glm::vec3& listener, const glm::vec3& source) {
    SoundPath p;
    p.transmission = settings.occlusion && occlusionQuery ? occlusionQuery(listener, source) : 1.0f;
    if (p.transmission < 0.99f && settings.openings && findOpening(listener, source, p.via, p.pathLength)) {
        // Round the wall through the opening: from its direction, duller
        // the sharper it had to bend (diffraction loses the highs first),
        // and never quieter than straight through the wall.
        const glm::vec3 a = p.via - listener, b = source - p.via;
        const float la = glm::length(a), lb = glm::length(b);
        const float bend = la > 1e-3f && lb > 1e-3f ? std::acos(std::clamp(glm::dot(a, b) / (la * lb), -1.0f, 1.0f)) : 0.0f;
        p.transmission = std::max(p.transmission, std::clamp(0.95f - 0.45f * bend / glm::half_pi<float>(), 0.4f, 0.95f));
        p.viaOpening = true;
    }
    // No door that way: round the nearest edge of what is in between, a
    // pillar, a car, a low wall (ENG-F41, Maekawa), when that is louder than
    // straight through it.
    if (p.transmission < 0.99f && !p.viaOpening && settings.diffraction && blockQuery) {
        const DiffractionPath edge = findDiffractionEdge(listener, source, blockQuery);
        if (edge.found && edge.transmission > p.transmission) {
            p.transmission = edge.transmission;
            p.via = edge.via;
            p.pathLength = edge.pathLength;
            p.viaOpening = true;
        }
    }
    return p;
}

void AudioModule::handleContacts() {
#if KHY_ENABLE_JOLT
    auto* rb = m_app->getModule<RigidBodyModule>();
    if (!rb) return;
    const auto& contacts = rb->frameContacts();
    if (contacts.empty()) return;
    // Strongest first, capped: a pile landing reports hundreds of contacts
    // in one frame, and only the loudest few are audible anyway.
    std::vector<const RigidWorld::Contact*> sorted;
    sorted.reserve(contacts.size());
    for (const auto& c : contacts)
        if (c.speed > settings.impactThreshold) sorted.push_back(&c);
    std::sort(sorted.begin(), sorted.end(), [](auto* a, auto* b) { return a->speed > b->speed; });
    // By energy (impactByEnergy): the loudest blows first, so a heap's few sounds are its heaviest pieces.
    const RigidWorld& world = rb->world();
    struct Blow {
        const RigidWorld::Contact* c;
        float intensity, mass;
    };
    std::vector<Blow> blows;
    blows.reserve(sorted.size());
    for (const RigidWorld::Contact* c : sorted) {
        const float ma = world.exists(c->a) ? world.mass(c->a) : 0.0f, mb = world.exists(c->b) ? world.mass(c->b) : 0.0f;
        const float reduced = ma > 0.0f && mb > 0.0f ? ma * mb / (ma + mb) : std::max(ma, mb);
        const float heavier = std::max(ma, mb);
        float intensity = impactIntensity(c->speed, settings.impactThreshold, settings.impactFullSpeed);
        if (settings.impactByEnergy && reduced > 0.0f)
            intensity = impactEnergyIntensity(0.5f * reduced * c->speed * c->speed, settings.impactQuietJoules, settings.impactFullJoules);
        if (intensity > 0.0f) blows.push_back({ c, intensity, ma > 0.0f && mb > 0.0f ? std::min(ma, mb) : heavier });
    }
    std::stable_sort(blows.begin(), blows.end(), [](const Blow& a, const Blow& b) { return a.intensity > b.intensity; });
    auto materialFull = [&](uint32_t mat) {
        std::vector<double>& t = m_materialSounds[mat];
        t.erase(std::remove_if(t.begin(), t.end(), [&](double at) { return m_time - at > 0.1; }), t.end());
        return settings.impactsPerMaterial > 0 && int(t.size()) >= settings.impactsPerMaterial;
    };
    auto bodyResting = [&](uint32_t body) {
        auto b = m_bodyLastSound.find(body);
        return b != m_bodyLastSound.end() && m_time - b->second < double(settings.bodyCooldown);
    };
    int played = 0;
    for (const Blow& blow : blows) {
        const RigidWorld::Contact* c = blow.c;
        const uint64_t lo = std::min(c->a, c->b), hi = std::max(c->a, c->b);
        const uint64_t key = (hi << 32) | lo;
        auto it = m_pairLastSound.find(key);
        // The moving one of the two (the lighter: the ground has no mass) is the one that rattles.
        const float massA = world.exists(c->a) ? world.mass(c->a) : 0.0f, massB = world.exists(c->b) ? world.mass(c->b) : 0.0f;
        const RigidWorld::BodyId mover = massA > 0.0f && (massB <= 0.0f || massA <= massB) ? c->a : c->b;
        if (played >= settings.maxImpactsPerFrame || (it != m_pairLastSound.end() && m_time - it->second < static_cast<double>(settings.pairCooldown)) ||
            bodyResting(mover) || materialFull(c->materialA)) {
            ++m_impactsSkipped;
            continue;
        }
        m_pairLastSound[key] = m_time;
        m_bodyLastSound[mover] = m_time;
        m_materialSounds[c->materialA].push_back(m_time);
        const float pitch = settings.impactByEnergy && blow.mass > 0.0f
                                ? std::clamp(std::pow(blow.mass / std::max(settings.impactPitchMass, 1e-3f), -1.0f / 6.0f), settings.impactPitchLow, settings.impactPitchHigh)
                                : 1.0f;
        const uint32_t seed = uint32_t(key * 0x9E3779B97F4A7C15ull >> 40) ^ m_seedCounter++;
        // Both objects ring: wood crate on stone = a knock and a thud.
        playImpact(c->point, c->materialA, blow.intensity, seed, 0.7f, pitch);
        if (c->materialB != c->materialA && !materialFull(c->materialB)) {
            m_materialSounds[c->materialB].push_back(m_time);
            playImpact(c->point, c->materialB, blow.intensity, seed + 1, 0.7f, pitch);
        }
        ++m_impactsPlayed;
        ++played;
    }
    if (m_bodyLastSound.size() > 4096) {
        for (auto i = m_bodyLastSound.begin(); i != m_bodyLastSound.end();)
            i = (m_time - i->second > 1.0) ? m_bodyLastSound.erase(i) : std::next(i);
    }
    if (m_pairLastSound.size() > 4096) {
        for (auto i = m_pairLastSound.begin(); i != m_pairLastSound.end();)
            i = (m_time - i->second > 1.0) ? m_pairLastSound.erase(i) : std::next(i);
    }
#endif
}

void AudioModule::handleSoftImpacts() {
#if KHY_ENABLE_FEMFX
    auto* phys = m_app->getModule<PhysicsModule>();
    if (!phys) return;
    std::vector<const PhysicsModule::ImpactEvent*> sorted;
    for (const PhysicsModule::ImpactEvent& e : phys->frameImpacts())
        if (e.speed > settings.impactThreshold) sorted.push_back(&e);
    if (sorted.empty()) return;
    std::sort(sorted.begin(), sorted.end(), [](auto* a, auto* b) { return a->speed > b->speed; });
    int played = 0;
    for (const PhysicsModule::ImpactEvent* e : sorted) {
        // Soft-body pairs have their own key space (bit 63) next to Jolt's.
        const uint64_t key = e->pair | (1ull << 63);
        auto it = m_pairLastSound.find(key);
        if (played >= settings.maxImpactsPerFrame || (it != m_pairLastSound.end() && m_time - it->second < static_cast<double>(settings.pairCooldown))) {
            ++m_impactsSkipped;
            continue;
        }
        m_pairLastSound[key] = m_time;
        const float intensity = impactIntensity(e->speed, settings.impactThreshold, settings.impactFullSpeed);
        const uint32_t seed = uint32_t(key * 0x9E3779B97F4A7C15ull >> 40) ^ m_seedCounter++;
        const uint32_t a = audioMaterialFor(e->materialA);
        // FEMFX's floor is a plain plane: it sounds like stone.
        const uint32_t b = e->ground ? uint32_t(AudioMaterialTable::Stone) : audioMaterialFor(e->materialB);
        playImpact(e->position, a, intensity, seed, 0.7f);
        if (b != a) playImpact(e->position, b, intensity, seed + 1, 0.7f);
        ++m_impactsPlayed;
        ++played;
    }
#endif
}

void AudioModule::handleBreaks() {
#if KHY_ENABLE_FEMFX
    auto* phys = m_app->getModule<PhysicsModule>();
    if (!phys) return;
    int n = 0;
    for (const PhysicsModule::BreakEvent& e : phys->frameBreaks()) {
        if (n++ >= settings.maxImpactsPerFrame) break;
        // A break is a crack: a hard hit of the material, plus a few quick
        // smaller ones for the pieces coming apart (more pieces, more).
        const uint32_t mat = audioMaterialFor(e.material);
        const uint32_t seed = m_seedCounter++;
        // A recorded break of the material when the library has one (break.glass, break.wood), else the hit.
        const std::string breakEvent = "break." + SoundLibrary::eventPart(m_materials.get(mat).name);
        if (m_library.find(breakEvent)) {
            playEvent(breakEvent, e.position, 1.0f, 1.0f, 60.0f, SoundCategory::Impact, seed);
            ++m_breaksPlayed;
            continue;
        }
        playImpact(e.position, mat, 1.0f, seed, 1.0f);
        const int extra = int(std::min<uint32_t>(e.newPieces, 3));
        for (int k = 0; k < extra; ++k) {
            const glm::vec3 off(float(int((seed + static_cast<uint32_t>(k * 7)) % 5)) * 0.05f - 0.1f, 0.0f, float(int((seed + static_cast<uint32_t>(k * 3)) % 5)) * 0.05f - 0.1f);
            playImpact(e.position + off * std::max(0.2f, e.size), mat, 0.45f, seed + 11 + static_cast<uint32_t>(k), 0.6f);
        }
        ++m_breaksPlayed;
    }
#endif
}

// Row 28: which break sound a material makes, from its name (a fracture material's "brick", "safety_glass", or an
// audio material's "Wood"): glass shatters, wood splinters, metal tears, plastic cracks; the rest crumbles like stone.
std::string AudioModule::breakKind(std::string name) {
    for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
    auto any = [&name](std::initializer_list<const char*> words) {
        for (const char* w : words)
            if (name.find(w) != std::string::npos) return true;
        return false;
    };
    if (any({ "glass", "window", "mirror" })) return "glass"; // not "pane": a wood_panel is no window
    if (any({ "wood", "timber", "plank", "plywood", "osb", "lumber" })) return "wood";
    if (any({ "steel", "metal", "iron", "rebar", "alumin", "copper" })) return "metal";
    if (any({ "plastic", "pvc", "vinyl", "foam", "cardboard", "rubber" })) return "plastic";
    return "stone";
}

std::vector<AudioModule::BreakSound> AudioModule::planBreakSounds(const std::vector<BreakHeard>& breaks) const {
    std::vector<BreakSound> sounds;
    for (const BreakHeard& b : breaks) {
        const std::string event = "break." + breakKind(b.material.empty() ? m_materials.get(b.audioMaterial).name : b.material);
        auto same = std::find_if(sounds.begin(), sounds.end(), [&](const BreakSound& s) { return s.event == event && glm::length(s.at - b.at) < settings.breakMerge; });
        if (same != sounds.end()) {
            same->mass += b.mass; // one wall coming down in many bodies is one crumble, as loud as all of it
            continue;
        }
        sounds.push_back({ event, b.at, b.mass, b.audioMaterial, 0.0f });
    }
    std::stable_sort(sounds.begin(), sounds.end(), [](const BreakSound& a, const BreakSound& b) { return a.mass > b.mass; });
    const float quiet = std::max(settings.breakQuietKg, 1e-4f);
    const float span = std::log(std::max(settings.breakFullKg / quiet, 1.001f));
    std::vector<BreakSound> out;
    for (BreakSound& s : sounds) {
        if (int(out.size()) >= settings.maxBreaksPerFrame) break;
        if (!(s.mass > quiet)) continue; // a chip: its landing knock (handleContacts) is enough
        s.intensity = std::clamp(std::log(s.mass / quiet) / span, 0.0f, 1.0f);
        out.push_back(std::move(s));
    }
    return out;
}

void AudioModule::handleRigidBreaks() {
#if KHY_ENABLE_JOLT
    std::vector<RigidBreakables::Break> breaks = RigidBreakables::takeBreaks();
    if (breaks.empty() || !m_mixer) return;
    if (!settings.breakSounds || m_forceDestructionOff >= 1) { // row 28 round 2: a script's breakSounds = true doesn't undo the option
        if (m_forceDestructionOff >= 1) m_forcedQuiet += breaks.size();
        return;
    }
    std::vector<BreakHeard> heard;
    heard.reserve(breaks.size());
    for (const RigidBreakables::Break& b : breaks) heard.push_back({ b.point, b.material, b.audioMaterial, b.mass });
    for (const BreakSound& s : planBreakSounds(heard)) {
        const uint32_t seed = m_seedCounter++;
        if (m_library.find(s.event)) {
            playEvent(s.event, s.at, 0.5f + 0.5f * s.intensity, s.intensity, 80.0f, SoundCategory::Impact, seed);
        } else {
            playImpact(s.at, s.audioMaterial, s.intensity, seed, 1.0f); // no recording of it: a hard hit of the material
        }
        ++m_breaksPlayed;
    }
#endif
}

void AudioModule::updateOcclusion(float dt) {
    const Listener l = m_mixer->listener();
    std::vector<ActiveSound> active = m_mixer->activeSounds();
    std::unordered_map<uint32_t, Tracked> still;
    // Most overdue first, while the frame's ray budget lasts; the rest keep
    // their last value until a later frame has room.
    std::vector<std::pair<float, const ActiveSound*>> due;
    for (const ActiveSound& s : active) {
        Tracked t = m_tracked.count(s.id) ? m_tracked[s.id] : Tracked{};
        t.recheckIn -= dt;
        if (s.spatial && t.recheckIn <= 0.0f) due.push_back({t.recheckIn, &s});
        still[s.id] = t;
    }
    std::sort(due.begin(), due.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [late, s] : due) {
        (void)late;
        if (m_raysThisFrame >= settings.maxRaysPerFrame) break;
        const SoundPath p = soundPath(l.position, s->position);
        if (p.viaOpening) m_mixer->setVia(s->id, p.via, p.pathLength);
        else m_mixer->clearVia(s->id);
        m_mixer->setTransmission(s->id, p.transmission);
        still[s->id].recheckIn = 0.1f;
    }
    m_tracked.swap(still);
}

void AudioModule::update(const UpdateContext& ctx) {
    m_time += static_cast<double>(ctx.dt);
    pickUpLoads();
    m_raysLastFrame = std::exchange(m_raysThisFrame, 0);
    Listener l;
    if (listenerOverride) {
        l = listenerOverride();
    } else {
        // The ears are where the last frame was drawn from: a script's held or directed shot when one ran (camera.hold,
        // camera.path). During updates camera() is gameplay's own camera, which a game that only holds shots never moves
        // (G372 run A r2: surf voice "57 m from the listener" on both PCs with the surfers 3 m apart: the ears sat on
        // the scene's start camera while the chase camera was held).
        const Camera& cam = m_app->lastShownCamera();
        l.position = cam.position;
        l.forward = cam.target - cam.position;
        l.up = cam.up;
    }
    m_mixer->setListener(l);
    handleContacts();
    handleSoftImpacts();
    handleBreaks();
    handleRigidBreaks();
    if (auto* input = m_app->getModule<InputModule>(); input && input->map(0).action("audio.ping") && input->map(0).pressed("audio.ping"))
        ping();
    if (tour && tickDown(m_tourTimer, ctx.dt)) {
        m_tourTimer = 0.6f;
        const glm::vec3 fwd = glm::normalize(l.forward);
        const glm::vec3 right = glm::normalize(glm::cross(fwd, l.up));
        const float az = glm::half_pi<float>() * float(m_tourStep % 4);
        auto it = std::next(m_materials.all().begin(), m_tourStep % int(m_materials.all().size()));
        playImpact(l.position + (fwd * std::cos(az) + right * std::sin(az)) * 4.0f, it->first, 0.8f);
        ++m_tourStep;
    }
    updateRoom(ctx.dt);
    applyReverb(); // every frame: walking into a zone glides
    updatePings(ctx.dt);
    updateOcclusion(ctx.dt);
    updateAmbience();

    if (!m_deviceRunning) {
        // Silent mode: consume audio at real-time speed so sounds end and
        // the visualizer sees the same loudness it would with a device.
        m_silentBacklog = std::min(m_silentBacklog + double(ctx.dt) * settings.sampleRate, double(settings.sampleRate) * 0.25);
        const int frames = int(m_silentBacklog);
        if (frames > 0) {
            m_scratch.resize(size_t(frames) * 2);
            m_mixer->mix(m_scratch.data(), frames);
            m_silentBacklog -= frames;
        }
    }
}

// A web export brings its recorded sounds after the start (khy/LateFiles.h): a file not here yet is only on its way, so it
// is neither marked as bad nor warned about.
bool AudioModule::onItsWay(const std::string& path) {
    std::error_code ec;
    return lateFilesPending() && !std::filesystem::exists(path, ec);
}

void AudioModule::updateAmbience() {
    // A batch of late files landed while a mood's recording was still on its way: pick the loop again.
    if (m_ambienceWaiting && lateFilesArrived() != m_lateFiles) {
        m_ambienceWaiting = false;
        m_ambienceName.clear();
        m_ambienceFailed = false;
    }
    const std::string& want = ambienceGain > 0.0f ? m_app->mood().ambience : std::string();
    // Same mood: nothing to do while its loop plays. When something stopped
    // it (a game calling mixer().stopAll() between scenes), start it again.
    if (want == m_ambienceName && (want.empty() || m_ambienceFailed || (m_ambienceVoice && m_mixer->isPlaying(m_ambienceVoice))))
        return;
    m_ambienceName = want;
    m_ambienceFailed = false;
    if (m_ambienceVoice) m_mixer->stop(m_ambienceVoice);
    m_ambienceVoice = 0;
    if (want.empty()) return;
    m_ambienceFailed = true; // until the loop is playing
    // assets/ambience/<name>.flac (or .wav, .mp3): the engine's CC0 loops,
    // or a game's own of the same name.
    // The sound library's ambience.<name> first (Kees's recordings), then
    // assets/ambience/<name>.
    std::string path = m_library.pick("ambience." + SoundLibrary::eventPart(want), 0.5f, 1).path;
    std::error_code ec;
    m_lateFiles = lateFilesArrived();
    m_ambienceWaiting = !path.empty() && onItsWay(path); // meanwhile the engine's own loop, when it has one
    if (!path.empty() && !std::filesystem::is_regular_file(path, ec)) path.clear();
    for (const char* ext : { ".flac", ".wav", ".mp3" }) {
        if (!path.empty()) break;
        const std::string p = "assets/ambience/" + want + ext;
        if (std::filesystem::is_regular_file(p, ec)) {
            path = p;
            break;
        }
    }
    if (path.empty() && m_ambienceWaiting) return;
    if (path.empty()) {
        log::get(name())->warn("mood '{}' asks for ambience '{}', but there's no assets/ambience/{}.flac (.wav, .mp3)", m_app->mood().name, want, want);
        return;
    }
    if (m_badFiles.count(path)) return; // the worker could not load it (logged then): m_ambienceFailed stays
    VoiceDesc d;
    if (auto it = m_soundCache.find(path); it != m_soundCache.end()) {
        d.sound = it->second;
    } else if (loadsOnWorker()) {
        d.loading = loadOnWorker(path); // a long loop: decoded on the worker, it starts when ready
    } else {
        d.sound = loadSound(path); // logs when it can't
        if (!d.sound) return;
    }
    d.spatial = false;    // all around: the air of the place, not a thing in it
    d.loop = true;
    d.gain = ambienceGain;
    d.priority = 8.0f;    // never the voice stolen for a bump
    d.category = SoundCategory::Ambient;
    d.reverbSend = 0.0f;  // already recorded in its own space
    m_ambienceVoice = m_mixer->play(d);
    m_ambienceFailed = m_ambienceVoice == 0;
}

void AudioModule::startRecording(const std::string& path) {
    if (!m_mixer || path.empty()) return;
    // A minute up front; the audio thread grows it (rarely) after that.
    m_mixer->startCapture(size_t(settings.sampleRate) * 60);
    m_recordPath = path;
    log::get(name())->info("Recording the audio output to {}", path);
}

bool AudioModule::stopRecording() {
    auto log = log::get(name());
    if (!m_mixer || m_recordPath.empty()) {
        log->warn("stopRecording: nothing is being recorded");
        return false;
    }
    const std::string path = std::exchange(m_recordPath, {});
    const std::vector<float> samples = m_mixer->stopCapture();
    std::string error;
    if (!writeWav(path, samples.data(), samples.size(), 2, settings.sampleRate, &error)) {
        log->error("Could not save the recording: {}", error);
        return false;
    }
    const size_t frames = samples.size() / 2; // stereo
    log->info("Saved {:.1f} s of audio to {}", static_cast<double>(frames) / settings.sampleRate, path);
    return true;
}

SoundHandle AudioModule::decodeSound(const std::string& path, int sampleRate, std::string* why) {
    // Through the asset reader, like art: a release ships the sound packs
    // cooked (their licences allow them inside a game, never as files
    // anyone can lift out: docs/AUDIO.md "Licences and credits"), and
    // KHY_ASSET_TRACE lists the sounds a run used.
    std::vector<uint8_t> bytes;
    std::string readWhy;
    if (!cooked::readAssetFile(path, bytes, &readWhy)) {
        if (why) *why = "could not read it: " + readWhy;
        return nullptr;
    }
    std::vector<float> mono;
    if (!decodeAudio(bytes.data(), bytes.size(), sampleRate, mono, why)) return nullptr;
    auto buf = std::make_shared<SoundBuffer>();
    buf->sampleRate = sampleRate;
    buf->samples = std::move(mono);
    buf->name = path; // what the editor's scene tree calls it
    return buf;
}

SoundHandle AudioModule::loadSound(const std::string& path) {
    std::string why;
    SoundHandle s = decodeSound(path, settings.sampleRate, &why);
    if (!s) log::get(name())->warn("Sound '{}': {}", path, why);
    return s;
}

bool AudioModule::loadsOnWorker() const {
#ifdef __EMSCRIPTEN__
    return false; // no worker threads in the browser build
#else
    return decodesOnWorker(settings.decodeOnWorker && m_mixer != nullptr, m_deviceRunning, dev::env("KHY_FIXED_DT"));
#endif
}

bool AudioModule::decodesOnWorker(bool wanted, bool deviceRunning, const char* fixedDtEnv) {
    // A capture run (fixed time step) decodes in the frame that asks, so a sound starts on
    // the same frame every run; a worker finishes whenever it finishes (task 102d).
    return wanted && deviceRunning && !(fixedDtEnv && *fixedDtEnv);
}

LoadingHandle AudioModule::loadOnWorker(const std::string& path) {
    if (auto it = m_loading.find(path); it != m_loading.end()) return it->second.sound;
    if (!m_loader) m_loader = std::make_unique<BackgroundJobs>(1);
    auto handle = std::make_shared<LoadingSound>();
    const int rate = settings.sampleRate;
    auto ticket = m_loader->submit([handle, path, rate]() -> std::string {
        std::string why;
        handle->publish(decodeSound(path, rate, &why));
        return why;
    });
    m_loading.emplace(path, Loading{ handle, ticket });
    return handle;
}

void AudioModule::pickUpLoads() {
    for (auto it = m_loading.begin(); it != m_loading.end();) {
        if (!it->second.ticket->done()) {
            ++it;
            continue;
        }
        if (SoundHandle s = it->second.sound->sound()) {
            if (m_soundCache.size() >= kMaxCachedSounds) m_soundCache.clear();
            m_soundCache.emplace(it->first, std::move(s));
        } else {
            m_badFiles.insert(it->first); // not tried again
            log::get(name())->warn("Sound '{}': {}", it->first, it->second.ticket->take());
        }
        it = m_loading.erase(it);
    }
}

bool AudioModule::preloadSound(const std::string& path) {
    if (m_soundCache.count(path) || m_loading.count(path)) return true;
    if (m_badFiles.count(path) || !loadsOnWorker()) return false;
    loadOnWorker(path);
    return true;
}

SoundHandle AudioModule::cachedSound(const std::string& path) {
    if (auto it = m_soundCache.find(path); it != m_soundCache.end()) return it->second;
    SoundHandle s = loadSound(path);
    if (!s) return nullptr;
    if (m_soundCache.size() >= kMaxCachedSounds) m_soundCache.clear();
    m_soundCache.emplace(path, s);
    return s;
}

uint32_t AudioModule::playMusic(SoundHandle track, float fade, float gain) {
    if (!m_mixer) return 0;
    fade = std::isfinite(fade) ? std::max(0.0f, fade) : 0.0f;
    gain = std::isfinite(gain) ? std::clamp(gain, 0.0f, 2.0f) : 0.8f;
    // The track's loudness is its fade gain (VoiceDesc::gain stays 1), so a
    // new gain for the same track is one more glide.
    if (track && track == m_musicTrack && m_musicVoice && m_mixer->isPlaying(m_musicVoice)) {
        m_mixer->fade(m_musicVoice, gain, fade);
        return m_musicVoice;
    }
    stopMusic(fade);
    if (!track) return 0;
    VoiceDesc d;
    d.sound = track;
    d.spatial = false;
    d.loop = true;
    d.category = SoundCategory::Music;
    d.priority = 8.0f; // never the voice a burst of impacts steals
    d.reverbSend = 0.0f;
    d.fadeIn = fade;
    m_musicVoice = m_mixer->play(d);
    if (m_musicVoice) m_mixer->fade(m_musicVoice, gain, fade);
    m_musicTrack = m_musicVoice ? std::move(track) : nullptr;
    return m_musicVoice;
}

void AudioModule::stopMusic(float fade) {
    if (m_mixer && m_musicVoice) m_mixer->fade(m_musicVoice, 0.0f, fade, true);
    m_musicVoice = 0;
    m_musicTrack = nullptr;
}

void AudioModule::renderUi() {
    const float s = gui::fontSize() / 13.0f;
    gui::setNextWindowSize(glm::vec2(300 * s, 0), gui::Cond::FirstUseEver);
    if (!gui::begin(ui::title(tb::Volume, "Audio").c_str())) { gui::end(); return; }
    gui::textWrapped("Output: %s", m_deviceName.c_str());
    gui::text("Voices: %zu / %d  (dropped %llu, stolen %llu)", m_mixer->voiceCount(), m_mixer->maxVoices(),
                static_cast<unsigned long long>(m_mixer->droppedCount()), static_cast<unsigned long long>(m_mixer->stolenCount()));
    gui::sameLine();
    ui::info("Voices: sounds playing at once, and the most that may. Dropped: sounds that never started because all voices were busy. Stolen: quiet sounds stopped early for louder ones.", "Raise the limit in the game's audio settings, or play fewer sounds at once.");
    gui::text("Impacts: %llu played, %llu skipped; breaks: %llu", static_cast<unsigned long long>(m_impactsPlayed),
                static_cast<unsigned long long>(m_impactsSkipped), static_cast<unsigned long long>(m_breaksPlayed));
    gui::sameLine();
    ui::info("Impacts: hit sounds played since the start; skipped ones were too soft or too many in one moment. Breaks: sounds of things breaking.");
    gui::text("Impact cache: %zu sounds, %.1f KB", m_bank->cachedCount(), double(m_bank->cachedBytes()) / 1024.0);
    gui::sameLine();
    ui::info("Hit sounds kept in memory so they start without a delay, and how much memory (KB, kilobytes) they take.");
    if (m_library.empty())
        gui::textWrapped("Sound library: none (assets/sounds/sound_events.yaml). Impacts, steps and menus are %s.",
                           settings.generatedSounds ? "generated" : "silent");
    else
        gui::textWrapped("Sound library: %zu events, %zu loaded files, %zu events with no file", m_library.events().size(),
                           m_soundCache.size(), m_missingEvents.size());
    gui::checkbox("Generated sounds where the library has none", &settings.generatedSounds);
    gui::sliderFloat("Master", &m_mixer->masterGain, 0.0f, 2.0f);
    ui::tip("Loudness of everything the game plays. 1 is as mixed.");
    if (ui::treeNode(tb::AdjustmentsAlt, "Categories", false, "Loudness per kind of sound.")) { // a section, not a tree list
        for (int c = 0; c < int(SoundCategory::Count); ++c) {
            gui::sliderFloat(soundCategoryName(SoundCategory(c)), &m_mixer->categoryGain[c], 0.0f, 2.0f);
            ui::tip("Loudness of this kind of sound. 1 is as mixed.");
        }
        gui::treePop();
    }
    gui::checkbox("Occlusion (walls muffle)", &settings.occlusion);
    ui::tip("Walls between you and a sound muffle it.");
    gui::checkbox("Room reverb (ray traced)", &settings.reverb);
    ui::tip("Rooms ring by their size and materials, found by tracing rays.");
    gui::sameLine();
    gui::checkbox("Openings", &settings.openings);
    ui::tip("Sound comes around through doors and windows instead of through walls.");
    gui::sameLine();
    gui::checkbox("Echoes", &settings.echoes);
    ui::tip("Separate echoes from far walls and cliffs.");
    gui::checkbox("Air absorption", &m_mixer->airAbsorption);
    ui::tip("Far sounds lose their high notes, as in real air.");
    gui::text("Room: %.0f%% enclosed, RT60 %.2f s, wet %.2f, %zu openings", double(m_room.enclosure * 100.0f), double(m_room.rt60),
                double(m_room.wet), m_room.openings.size());
    gui::sameLine();
    ui::info("The room around the listener as the sound hears it: how closed in it is, RT60 (seconds an echo takes to fade away), wet (how much echo is mixed in, 0 to 1) and how many openings lead out.", "Walls and roofs change it; it is measured with rays, so it follows the level by itself.");
    gui::text("Rays last frame: %d (budget %d)", m_raysLastFrame, settings.maxRaysPerFrame);
    gui::sameLine();
    ui::info("Rays: lines sent out last frame to measure the room and what blocks sounds, and the most allowed per frame.", "A higher budget measures rooms more exactly and costs more time.");
    int mode = int(settings.spatial);
    const char* modes[] = {spatialModeName(SpatialMode::Stereo), spatialModeName(SpatialMode::Binaural), spatialModeName(SpatialMode::Hrtf)};
    if (gui::combo("Spatial", &mode, modes, hrtfAvailable() ? 3 : 2)) setSpatialMode(SpatialMode(mode));
    ui::tip("How sounds are placed around you: panning, surround, or HRTF for headphones.");
    gui::checkbox("UI sounds", &settings.earcons);
    ui::tip("Short sounds for UI actions (earcons), also for players who cannot see the screen.");
    gui::sameLine();
    if (ui::button(tb::Broadcast, "Ping surroundings", "Play a ping that echoes off what is around you, to hear the space.")) ping();
    gui::text("Footsteps: %llu", static_cast<unsigned long long>(m_footsteps));
    gui::sameLine();
    ui::info("Footstep sounds played since the start.");
    gui::checkbox("Sound tour (materials around you)", &tour);
    ui::tip("Sounds what each nearby surface is made of, one after another.");
    if (auto* vis = m_app->getModule<SoundVisualizerModule>()) {
        gui::checkbox("Show sounds on screen", &vis->settings.enabled);
        ui::tip("Draw where sounds come from on screen, for players who cannot hear them.");
        gui::sameLine();
        if (ui::button(tb::Palette, "Customize...", "Open the sound visualizer settings: colours, sizes, captions.")) vis->showPanel = true;
    }
    gui::sliderFloat("Impact threshold (m/s)", &settings.impactThreshold, 0.1f, 5.0f);
    ui::tip("How hard things must hit, in metres per second, before they make a sound.");
    gui::separator();
    gui::textUnformatted("Hear each material (2 m ahead):");
    const Listener l = m_mixer->listener();
    const glm::vec3 ahead = l.position + glm::normalize(l.forward) * 2.0f;
    int n = 0;
    for (const auto& [id, mat] : m_materials.all()) {
        if (n++ % 4) gui::sameLine();
        if (ui::button(tb::Hammer, mat.name.c_str(), "Play this material's impact sound in front of you.")) playImpact(ahead, id, 0.7f);
    }
    gui::end();
}

void AudioModule::shutdown() {
    if (m_shutDown) return;
    m_shutDown = true; // the destructor calls this again, after logging is gone
    if (m_mixer && (m_impactsPlayed || m_impactsSkipped || m_breaksPlayed || m_footsteps))
        log::get(name())->info("Audio: {} impacts played, {} skipped (cooldown/cap), {} breaks, {} footsteps, voices dropped {} stolen {}; room RT60 {:.2f} s wet {:.2f}",
                               m_impactsPlayed, m_impactsSkipped, m_breaksPlayed, m_footsteps, m_mixer->droppedCount(), m_mixer->stolenCount(),
                               m_room.rt60, m_room.wet);
    // row 28 round 2: what KHY_OPTION_BREAK_SOUNDS kept quiet (the "impacts played" above count the blows heard, sound or not)
    if (m_forceDestructionOff)
        log::get(name())->info("Audio: KHY_OPTION_BREAK_SOUNDS kept {} destruction sounds quiet", m_forcedQuiet);
    if (m_device) {
        if (m_deviceRunning) {
            if (const uint32_t gaps = m_device->underruns()) log::get(name())->info("Audio: the output ran dry {} time(s)", gaps);
            m_device->stop();
        }
        m_device.reset();
        m_deviceRunning = false;
    }
    m_deviceRunning = false;
#if KHY_ENABLE_JOLT
    RigidBreakables::collectBreaks(false); // row 28: nobody plays them now
#endif
    if (recording()) stopRecording(); // after the device: nothing mixes any more
}

} // namespace khy
