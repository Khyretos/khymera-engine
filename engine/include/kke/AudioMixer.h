#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace kke {

class Reverb;
struct EchoTap;

// Mono PCM, float -1..1. Every sound the mixer plays is one of these:
// synthesized impacts (kke::ImpactSynth) or decoded files (AudioModule).
struct SoundBuffer {
    std::vector<float> samples;
    int sampleRate = 48000;
    std::string name; // where it came from ("sounds/door.wav"), for the editor and logs; "" for made ones
    // How long the sound is, in seconds.
    float seconds() const { return sampleRate > 0 ? float(samples.size()) / float(sampleRate) : 0.0f; }
};
using SoundHandle = std::shared_ptr<const SoundBuffer>;

// A sound still being decoded on another thread (AudioModule decodes the sound
// library's recordings on a worker, task 162e: a long file decoded inside the
// frame cost 60 to 100 ms). The worker publishes the result once; the mixer
// reads it when ready() says so. A null result means it would not load.
class LoadingSound {
public:
    // Hands over the decoded sound (null: it would not load); call once, from the worker.
    void publish(SoundHandle sound) {
        m_sound = std::move(sound);
        m_ready.store(true, std::memory_order_release);
    }
    // True when the sound has finished loading.
    [[nodiscard]] bool ready() const { return m_ready.load(std::memory_order_acquire); }
    // The sound, once ready() (null before, and when it would not load).
    SoundHandle sound() const { return ready() ? m_sound : nullptr; }

private:
    SoundHandle m_sound;
    std::atomic<bool> m_ready{ false };
};
using LoadingHandle = std::shared_ptr<LoadingSound>;

// Sound that arrives while it plays (voice chat: kke::VoiceModule): the
// producer pushes mono samples at the mixer's rate, the mixer pulls them
// block by block. Runs dry: silence until more comes. Holds at most
// `capacity` samples (older ones are dropped: latency stays bounded).
// Thread-safe; a voice playing it ends once close() is called and it is empty.
class AudioStream {
public:
    // An empty stream holding at most `capacity` samples.
    explicit AudioStream(size_t capacity = 48000) : m_capacity(capacity) {}
    // Adds samples to the stream.
    void push(const float* samples, size_t count);
    size_t read(float* out, size_t count); // fills all `count`; returns how many were real samples
    // How many samples wait to be read.
    size_t buffered() const;
    // No more samples will come: a voice playing it ends once it is read empty.
    void close();
    bool finished() const; // closed and empty
    // How many reads ran dry before close() (more samples were wanted than had come).
    uint64_t underruns() const;

private:
    mutable std::mutex m_mutex;
    std::vector<float> m_ring;
    size_t m_head = 0, m_size = 0, m_capacity;
    bool m_closed = false;
    uint64_t m_underruns = 0;
};
using AudioStreamHandle = std::shared_ptr<AudioStream>;

// What a sound *is*, for the accessibility visualizer and captions, and
// for per-category volume. Every sound carries one (docs/AUDIO.md).
enum class SoundCategory : uint8_t { Impact, Footstep, Voice, Ambient, Ui, Music, Alert, Count };
// The category's name, for the editor and captions.
const char* soundCategoryName(SoundCategory c);

// How spatial sounds reach the two ears (docs/AUDIO.md "Binaural"):
// Stereo pans between the speakers (constant power); Binaural is for
// headphones: each ear hears the sound a little later and darker when it
// faces away (a spherical head: Woodworth's delay and Brown & Duda's head
// shadow), which gives real left/right and a better sense of front/back.
// Hrtf: a measured-HRTF backend (AudioMixer::setSpatializer, e.g.
// kke::SteamAudioSpatializer) places each sound, elevation included.
enum class SpatialMode : uint8_t { Stereo, Binaural, Hrtf };
// The mode's name, for the editor and settings.
const char* spatialModeName(SpatialMode m);

// The playback speeds a voice accepts (the editor's sound player goes up to 10 and takes typed values).
constexpr float kMinPitch = 0.05f;
constexpr float kMaxPitch = 16.0f;

// What to play: a sound, where, how loud, how fast and whether it loops.
struct VoiceDesc {
    SoundHandle sound;
    glm::vec3 position{0.0f};
    bool spatial = true;          // false: plays centered, no distance (UI, music)
    float gain = 1.0f;
    float minDistance = 1.0f;     // full volume inside this radius
    float maxDistance = 60.0f;    // silent (and culled) beyond this
    float priority = 1.0f;        // multiplies loudness when choosing a voice to steal
    bool loop = false;
    SoundCategory category = SoundCategory::Impact;
    uint32_t material = 0;        // game/audio material id, for captions and the visualizer
    float reverbSend = 1.0f;      // how much of it the room echoes (spatial sounds only), 0..1
    // Occlusion known when it starts (AudioModule works it out before
    // playing), so not even the first block is heard through the wall.
    float transmission = 1.0f;
    bool viaOpening = false;      // heard through `via` (see setVia)
    glm::vec3 via{0.0f};
    float viaPathLength = 0.0f;
    AudioStreamHandle stream;     // set: plays this live stream (at the mixer's rate) instead of `sound`
    float pitch = 1.0f;           // playback speed, kMinPitch..kMaxPitch (0.05..16; 2 = an octave up); streams play at 1
    float fadeIn = 0.0f;          // seconds from silence to `gain` (0: at once)
    float startSeconds = 0.0f;    // where in the sound it starts (a loop wraps; past the end of a one-shot it ends at once); streams ignore it
    // Set instead of `sound` while the sound is being decoded: the voice is
    // silent (and isPlaying) until it is ready, then plays it from the start.
    // A one-shot that waited longer than maxLoadWait seconds ends unheard (a
    // knock heard late is worse than one missed); a loop waits for it.
    LoadingHandle loading;
    float maxLoadWait = 0.15f;
};

// One category ducking another (docs/AUDIO.md "Buses, ducking and
// snapshots"): while `by` plays louder than `threshold`, `target` drops to
// `gain`, getting there in about `attack` seconds and coming back in about
// `release` seconds after `by` goes quiet. Dialogue over music is
// { Voice, Music, 0.35 }.
struct DuckRule {
    SoundCategory by = SoundCategory::Voice;
    SoundCategory target = SoundCategory::Music;
    float gain = 0.35f;
    float attack = 0.08f;
    float release = 0.6f;
    float threshold = 0.005f;
};

// The ears. forward/up need not be normalized.
struct Listener {
    glm::vec3 position{0.0f};
    glm::vec3 forward{0.0f, 0.0f, -1.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
};

// One sound that is playing right now, as the visualizer sees it.
struct ActiveSound {
    uint32_t id = 0;
    glm::vec3 position{0.0f};
    bool spatial = true;
    float loudness = 0.0f;        // peak of the last mixed block after distance/occlusion, 0..~1
    float azimuth = 0.0f;         // radians, 0 = straight ahead, +pi/2 = right
    float distance = 0.0f;
    float transmission = 1.0f;    // 1 = clear path, lower = behind something
    bool viaOpening = false;      // heard through a door/window (setVia), not straight through the wall
    SoundCategory category = SoundCategory::Impact;
    uint32_t material = 0;
    // What the editor's scene tree shows (docs/EDITOR.md "Sounds"): the
    // sound itself (its name, its length), how it was asked to play, and
    // how far into it the voice is.
    SoundHandle sound;
    float gain = 1.0f;
    bool loop = false;
    float minDistance = 1.0f, maxDistance = 60.0f;
    double seconds = 0.0; // played so far (a loop: within the loop)
};

// A backend that turns one voice's mono block into two ears (an HRTF),
// for SpatialMode::Hrtf. Called from the mixer's thread, under its lock:
// no allocation, no waiting. `voice` is the voice's id (per-voice filter
// state); `direction` is where the sound is, unit, in the listener's own
// space (+x right, +y up, -z ahead). Adds to `out` (interleaved stereo),
// the gain gliding from gainFrom to gainTo over the block.
class Spatializer {
public:
    virtual ~Spatializer() = default;
    // The spatializer's name.
    virtual const char* name() const = 0;
    // Spatializes one voice: takes mono samples and a direction and writes stereo.
    virtual void process(uint32_t voice, const float* mono, int frames, const glm::vec3& direction, float gainFrom, float gainTo,
                         float* out) = 0;
    // The voice has ended: its state may be reused.
    virtual void release(uint32_t voice) = 0;
};

// A small software mixer: N mono voices -> interleaved stereo float.
//
// Why our own and not miniaudio's engine/node graph: the mix is the part
// the accessibility layer, the occlusion rays and the benchmarks all need
// to look inside, and it has to run with no audio device at all (CI, the
// 1-core VM, servers) and give the same result every time for tests. It's
// ~200 lines of plain loops: per voice a constant-power pan, an inverse-
// distance gain, and a one-pole low-pass whose cutoff drops as the path to
// the listener gets blocked (walls muffle highs first) and as the sound
// moves behind the listener (a cheap front/back cue). Spatial voices also
// feed one room reverb (kke::Reverb, set from the ray-traced room probe),
// and in Binaural mode each ear gets its own delay and head shadow
// instead of the pan. miniaudio only
// supplies the output device (AudioModule).
//
// Budget (docs/OPTIMIZATION.md rule 5): at most maxVoices at once; a new sound
// steals the quietest voice (loudness x priority) or is dropped if it
// would be the quietest itself.
//
// Threading: play/stop/setListener/setTransmission are called from the
// game thread, mix() from the audio device's thread; one mutex guards the
// voice list. The lock is held for one block (~5 ms of audio) at a time;
// a lock-free command queue is the known next step if that ever shows up
// in a profile (docs/AUDIO.md).
class AudioMixer {
public:
    // A mixer at `sampleRate` Hz (8000 at least) with up to `maxVoices` voices (1 at least).
    explicit AudioMixer(int sampleRate = 48000, int maxVoices = 32);
    ~AudioMixer();

    // The sample rate, in Hz.
    int sampleRate() const { return m_sampleRate; }
    // How many sounds can play at once.
    int maxVoices() const { return m_maxVoices; }

    // 0 when the sound was dropped (budget, silent, out of range).
    uint32_t play(const VoiceDesc& desc);

    // Voices that start together at a musical moment (adaptive music, ENG-F39).
    // `descs` are all started at the same sample, when the voice `reference`
    // has played `atSeconds` of its own sound (looping: the next time round;
    // pitch counted). The moment is found inside the mixer, block by block, so
    // it is exact to the sample whatever the game's frame rate does. With no
    // reference (0), or one that is gone or already past it, they start
    // together at the next block. `fadeOut` voices begin fading to silence
    // then, over `fadeOutSeconds`, and end. Streamed voices are not delayed.
    // Returns an id per desc in order (0 for one that was dropped); a waiting
    // voice is isPlaying() and can be stopped before it starts.
    struct VoiceSchedule {
        uint32_t reference = 0;
        double atSeconds = 0.0;
        std::vector<uint32_t> fadeOut;
        float fadeOutSeconds = 0.05f;
    };
    // Starts several sounds at once, timed together; returns their voices.
    std::vector<uint32_t> playScheduled(const std::vector<VoiceDesc>& descs, const VoiceSchedule& when);
    // Where a voice is in its own sound, in seconds (a looping voice: within
    // the loop); 0 for a streamed or unknown voice.
    double voiceSeconds(uint32_t id) const;
    // The length of a voice's sound, in seconds; 0 for a streamed or unknown voice.
    double voiceLength(uint32_t id) const;
    // Ends the voice at once (no fade).
    void stop(uint32_t id);
    // Ends every voice at once.
    void stopAll();
    // Whether the voice still plays (or waits to start, or for its sound to load).
    bool isPlaying(uint32_t id) const;
    // Moves a spatial voice.
    void setPosition(uint32_t id, const glm::vec3& position);
    // The voice's own volume (its VoiceDesc::gain, 1 = the file as it is), at once; a fade multiplies it.
    void setGain(uint32_t id, float gain);
    // Glides the voice's gain to `gain` (its VoiceDesc::gain is 1x) over
    // `seconds`; with stopWhenSilent a fade to 0 ends it. 0 seconds: at once.
    void fade(uint32_t id, float gain, float seconds, bool stopWhenSilent = false);
    // 0..1: how much of the sound gets through to the listener (occlusion).
    void setTransmission(uint32_t id, float transmission);
    // The sound goes around a wall: it is heard from the direction of `via`
    // (a door, a window), as far away as the path `pathLength` through it.
    void setVia(uint32_t id, const glm::vec3& via, float pathLength);
    // Back to straight through the wall (see setVia).
    void clearVia(uint32_t id);

    // The room the listener is in (kke::probeRoom): the reverb every
    // spatial sound is sent to. wet 0 = outdoors, no reverb.
    void setRoom(float rt60, float damping, float wet, float preDelay);
    // Early reflections off the walls around the listener (kke::RoomTracker::
    // echoes): each a delayed copy of the room send, from the wall's side.
    // Up to kMaxEchoes; a changed echo fades out and back in at its new
    // delay (no clicks). An empty list fades them all out.
    void setEchoes(const std::vector<EchoTap>& taps);
    static constexpr int kMaxEchoes = 8;
    float echoLevel = 1.0f;
    // Distant sounds lose their highs in air (~22 kHz up close, ~5 kHz at 50 m).
    bool airAbsorption = true;
    // How much the air muffles a sound at a distance: the low-pass cutoff.
    static float airCutoff(float distance) { return 22000.0f / (1.0f + std::max(0.0f, distance) / 15.0f); }
    void setSpatialMode(SpatialMode m);   // Hrtf without a spatializer set plays Binaural
    // Which way spatial sounds reach the ears.
    SpatialMode spatialMode() const;
    // The measured-HRTF backend SpatialMode::Hrtf uses (null takes it off).
    void setSpatializer(std::shared_ptr<Spatializer> s);
    // Whether a spatializer is set.
    bool hasSpatializer() const;

    // Sets where the listener is.
    void setListener(const Listener& l);
    // Where the listener is.
    Listener listener() const;

    float masterGain = 1.0f;
    // The player's volumes (AudioModule::applyVolumes sets them).
    float categoryGain[size_t(SoundCategory::Count)] = {1, 1, 1, 1, 1, 1, 1};

    // Buses: the game's own gain per category, on top of the player's
    // volumes, gliding to a new value over `seconds` (no clicks). A snapshot
    // ("paused": music 0.4, effects 0) is several of these at once.
    void setBusGain(SoundCategory bus, float gain, float seconds = 0.0f);
    float busGain(SoundCategory bus) const;        // where it is now
    float busTarget(SoundCategory bus) const;      // where it is going
    // Ducking: rules apply from the next mixed block, one per (by, target)
    // pair (adding a pair again replaces it), up to 32. A target ducked by
    // two rules at once takes the lower gain.
    void addDuck(const DuckRule& rule);
    // Takes every ducking rule off.
    void clearDucks();
    // How many ducking rules there are.
    size_t duckCount() const;
    float duckGain(SoundCategory c) const;         // 1 = not ducked now

    // Writes `frames` stereo frames (2 floats each) to out, overwriting.
    void mix(float* out, int frames);

    // Keeps a copy of everything mix() writes from now on (a recording of
    // the output, for WAV files and tests). `reserveFrames` is allocated up
    // front so the audio thread rarely has to grow the buffer.
    void startCapture(size_t reserveFrames);
    // Stops capturing and hands over what was captured (interleaved stereo).
    std::vector<float> stopCapture();
    // Whether startCapture() is recording.
    bool capturing() const;
    // Everything mix() writes from now on, mono (left + right halved), is
    // pushed to `tap` too (null: none): what the speakers play, for voice
    // chat's echo canceller (kke::voice::VoiceCleaner).
    void setOutputTap(AudioStreamHandle tap);

    // The sounds playing now.
    std::vector<ActiveSound> activeSounds() const;
    // How many voices are in use.
    size_t voiceCount() const;
    // How many sounds were dropped for lack of voices.
    uint64_t droppedCount() const { return m_dropped; }
    // How many voices were taken from quieter sounds.
    uint64_t stolenCount() const { return m_stolen; }

    // The spatial part on its own (used by mix, the visualizer and tests):
    // gain from distance, pan -1 (left)..1 (right), azimuth, and whether
    // the source is behind the listener.
    struct Spatial { float gain = 1.0f, pan = 0.0f, azimuth = 0.0f, distance = 0.0f; bool behind = false; };
    // The spatial part of a voice at `pos` as `l` hears it (see above).
    static Spatial spatialize(const Listener& l, const glm::vec3& pos, float minDistance, float maxDistance);

    // Binaural pieces, public for tests. Interaural time difference
    // (Woodworth): how much later the far ear hears a source at `azimuth`.
    static float interauralDelay(float azimuth, float headRadius = kHeadRadius);
    // Head shadow (Brown & Duda 1998) for an ear `angle` radians away from
    // the source (0 = facing it, pi = opposite side): a one-pole shelf that
    // lifts highs up to +6 dB facing the sound and cuts them ~-20 dB behind
    // the head. y = b0 x + b1 x[-1] - a1 y[-1].
    struct Shelf { float b0 = 1.0f, b1 = 0.0f, a1 = 0.0f; };
    // The shelf for an ear `angle` radians from the source (see above).
    static Shelf headShadow(float angle, int sampleRate, float headRadius = kHeadRadius);
    static constexpr float kHeadRadius = 0.0875f;  // m, an average adult head
    static constexpr int kItdSamples = 64;         // delay line per voice: > 0.66 ms at 96 kHz (a power of two)
    static constexpr int kItdMask = kItdSamples - 1;

private:
    // One playing sound: what it plays, where it is in it, and its filter, pan, fade and wait state.
    struct Voice {
        uint32_t id = 0;
        VoiceDesc desc;
        uint64_t cursor = 0; // read position in 1/65536 samples (48.16 fixed point, exact resampling; 64 bits on 32-bit targets too: a size_t
                             // stopped every sound longer than 1.4 s at 65536 samples in a browser)
        float transmission = 1.0f;
        float lpState = 0.0f;
        float lastPeak = 0.0f;
        float prevGainL = 0.0f, prevGainR = 0.0f; // ramped per block: no clicks when a sound moves
        bool started = false;
        float estLoudness = 0.0f;                 // for stealing, before the first mix
        bool viaActive = false;
        glm::vec3 via{0.0f};
        float pathLength = 0.0f;
        float hist[kItdSamples] = {};             // binaural: recent samples, for the far ear's delay
        int histIdx = 0;
        float prevDelay[2] = {0.0f, 0.0f};        // binaural: per ear, in samples
        float shelfX[2] = {0.0f, 0.0f}, shelfY[2] = {0.0f, 0.0f};
        float fade = 1.0f, fadeTarget = 1.0f, fadeRate = 0.0f; // fadeRate: gain per second
        float loadWaited = 0.0f;                  // seconds mixed while desc.loading was not ready
        bool stopWhenSilent = false, faded = false;
        // playScheduled: not mixed until `waitRef` reaches `waitAt`; then it starts `delayFrames` into the block.
        bool waiting = false;
        uint32_t waitRef = 0;
        double waitAt = 0.0;
        std::vector<uint32_t> waitFade;
        float waitFadeSeconds = 0.05f;
        int delayFrames = 0;
    };
    // How loud a sound would be before it is mixed (gain, volumes, priority, distance): which voice to steal.
    float estimate(const VoiceDesc& d) const;
    void mixEchoes(float* out, int frames);    // under m_mutex, after the voices filled m_send
    glm::vec3 heardAt(const Voice& v) const;   // where the ears place it (the opening it comes through)

    int m_sampleRate;
    int m_maxVoices;
    mutable std::mutex m_mutex;
    std::vector<Voice> m_voices;
    Listener m_listener;
    uint32_t m_nextId = 1;
    uint64_t m_dropped = 0, m_stolen = 0;
    SpatialMode m_mode = SpatialMode::Stereo;
    std::unique_ptr<Reverb> m_reverb;
    std::vector<float> m_send;                    // this block's reverb send (mono)
    // One early reflection: its direction, delay and gain, gliding to new ones.
    struct Echo {
        glm::vec3 dir{0.0f};
        float delay = 0.0f, targetDelay = 0.0f; // samples
        float targetGain = 0.0f;
        float gainL = 0.0f, gainR = 0.0f;       // as of the end of the last block
    };
    Echo m_echoes[kMaxEchoes];
    std::vector<float> m_echoLine;                // the send, delayed
    size_t m_echoIdx = 0;
    bool m_capturing = false;
    std::vector<float> m_capture;
    AudioStreamHandle m_outputTap;
    std::vector<float> m_tapBlock;
    std::vector<float> m_streamBlock;             // this block of a streamed voice
    std::shared_ptr<Spatializer> m_spatializer;
    std::vector<float> m_hrtfBlock;               // one voice's filtered mono block, for the spatializer
    // One category's game gain, gliding to `target` at `rate` per second.
    struct Bus { float gain = 1.0f, target = 1.0f, rate = 0.0f; };
    Bus m_bus[size_t(SoundCategory::Count)];
    std::vector<DuckRule> m_ducks;
    float m_duck[size_t(SoundCategory::Count)] = {1, 1, 1, 1, 1, 1, 1};
    float m_categoryPeak[size_t(SoundCategory::Count)] = {};  // the last block's, per category
};

} // namespace kke
