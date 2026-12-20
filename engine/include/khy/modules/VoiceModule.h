#pragma once

// Voice chat (docs/NETWORKING.md "Voice"): the microphone, coded with
// Opus, sent through NetModule, played back where each speaker stands.
//
//   Talk:     push-to-talk (the "voice.talk" action, B by default), voice
//             activated (a gate that opens when you speak), or open mic.
//   Channels: Proximity (people near you hear you, from where you are),
//             Team, All (heard as a radio, not from a place). The server
//             decides who hears what (net::VoiceRules on the host).
//   Hearing:  each speaker gets a jitter buffer (late and lost packets
//             concealed; Opus FEC rebuilds a single lost one) and a live
//             AudioStream voice in the mixer, so it's occluded and
//             reverberated like any other sound (category Voice).
//   You:      mute anyone locally, set their volume, see who's speaking
//             (speaking(id), and the panel). "Hear myself" tests the mic.
//             talkers() says who spoke lately, how loud, how far and from
//             which direction: khy::VoiceHudModule draws it (a marker over
//             each talker's head, an arrow at the screen's edge for one
//             out of view, and a list of nearby talkers to mute).
//   Clean:    before coding, the microphone goes through echo
//             cancellation (what the speakers play is taken out, so
//             nobody hears themselves back when you don't wear
//             headphones) and noise suppression (RNNoise takes out fans,
//             keys, traffic); khy/voice/VoiceCleaner.h.
//   Cost:     the cleaning and coding (about 0.3 ms of a cloud CPU core for
//             every 20 ms of microphone) only runs while someone could hear it: online with
//             another player, or "Hear myself" on (online alone: only while
//             talking). Offline, or with voice chat off, the microphone's
//             sound is dropped and only a level meter runs (a few
//             microseconds). While it runs, it
//             runs on its own thread, as the microphone delivers, and the game
//             thread only sends the coded packets (PF2d).
//
// KHY_VOICE=off leaves the microphone closed. KHY_VOICE_THREAD=0 cleans and
// codes on the game thread in update() instead (Settings::workerThread);
// KHY_VOICE_GATE=0 cleans even when nobody can hear (Settings::onlyWhenHeard).
// Both: the way it was before PF2d, for A/B timing. KHY_VOICE_NOISE=off and
// KHY_VOICE_ECHO=off switch the cleaning off (both on by default). KHY_VOICE_TONE=440 sends a
// tone of that pitch instead of the microphone, open mic (check a
// connection without anyone talking). No microphone (a server, CI):
// it still plays others; feedCapture() stands in for one in tests.

#include "khy/AudioMixer.h"
#include "khy/Module.h"
#include "khy/net/Protocol.h"
#include "khy/voice/JitterBuffer.h"
#include "khy/voice/VoiceCleaner.h"
#include "khy/voice/VoiceCodec.h"

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace khy {

// Voice chat: the microphone is coded with Opus and sent through the net.
class VoiceModule : public Module {
// When the microphone is on: push to talk, by voice, or always.
public:
    enum class TalkMode : uint8_t { PushToTalk, VoiceActivated, Open };
    // The voice settings: mode, channel and volumes.
    struct Settings {
        TalkMode mode = TalkMode::PushToTalk;
        net::VoiceChannel channel = net::VoiceChannel::Proximity;
        int bitrate = 24000;          // bits/s
        float inputGain = 1.0f;
        float outputGain = 1.0f;
        float hearingRange = 40.0f;   // m: proximity voices fade out to here (hosting, the server's
                                      // VoiceRules::proximityRange follows it, so nobody far is even sent)
        float mouthHeight = 1.6f;     // m above a player's state position (their feet) a voice comes from
        bool openMicrophone = true;   // false: listen only
        bool noiseSuppression = true; // RNNoise on the microphone
        bool echoCancellation = true; // take out what the speakers play (needs the audio output at 48 kHz)
        bool workerThread = true;     // clean and code on the voice thread; false: in update() (tests; web builds)
        bool onlyWhenHeard = true;    // clean and code only while someone can hear; false: always (the old way)
    };

    // With the default settings.
    VoiceModule();
    // With `s`.
    explicit VoiceModule(const Settings& s);
    // Stops the voice thread and the microphone.
    ~VoiceModule() override;

    // "Voice".
    const char* name() const override { return "Voice"; }
    bool drawsOnGlTier() const override { return true; } // sound and the network; its panel is ImGui (task 205)
    // Network (required: sends and receives the voice) and audio (plays the others).
    std::vector<ModuleDependency> dependencies() const override;
    // Makes the Opus encoder, opens the microphone (unless listen-only) and listens for voices on the network.
    void init(Application& app) override;
    // Sends what the microphone gave (cleaned and coded when someone can hear), decodes and places the others' voices, drops those who left.
    void update(const UpdateContext& ctx) override;
    // The Voice panel: microphone, talk mode, levels and the people heard.
    void renderUi() override;
    // Logs the counts and stops the voice thread and the microphone.
    void shutdown() override;

    Settings settings;
    bool pushToTalk = false; // the game may hold this itself (a touch button); the action works too
    bool hearMyself = false; // loop the microphone back through the codec

    // True when the microphone is open.
    bool microphoneOpen() const { return m_captureRunning; }
    // The name of the microphone.
    const std::string& microphoneName() const { return m_captureName; }
    bool talking() const { return m_talking; }         // sending this frame
    bool speaking(uint8_t playerId) const;             // heard in the last 0.3 s
    // Mutes or unmutes one player for you.
    void mute(uint8_t playerId, bool muted);
    // Voice chat off for this player: nothing is sent (the microphone's
    // sound is dropped) and nobody is heard, until it's turned back on.
    void setEnabled(bool on);
    // Whether voice chat is on for this player.
    bool enabled() const { return m_enabled; }
    // Whether you muted a player.
    bool muted(uint8_t playerId) const { return m_muted.count(playerId) != 0; }
    // A player's voice volume for you (0..4).
    void setVolume(uint8_t playerId, float gain);
    // The microphone's level now (dB).
    float inputLevelDb() const { return m_levelDb; }
    // The cleaner's view of the last microphone frame: speech probability
    // (-1: noise suppression off) and how much echo it took out (dB).
    float voiceProbability() const { return m_voiceProbability; }
    // That echo reduction (dB).
    float echoReductionDb() const { return m_echoReductionDb; }
    // True while the microphone is cleaned and coded: voice chat on and
    // someone to hear it (online with another player, or "Hear myself"),
    // or online alone while talking.
    bool processing() const { return m_processing; }
    // Microphone frames (20 ms) cleaned and coded so far, on whichever thread.
    uint64_t framesProcessed() const { return m_framesProcessed.load(std::memory_order_relaxed); }

    // Tests and tools: microphone samples (mono, 48 kHz) as if captured.
    void feedCapture(const float* samples, size_t count);
    // What was sent / played so far.
    uint64_t framesSent() const { return m_framesSent; }
    // Frames decoded and played so far.
    uint64_t framesPlayed() const { return m_framesPlayed; }
    // Frames made up for lost packets so far.
    uint64_t framesConcealed() const { return m_framesConcealed; }
    // A speaker's stream (tests read what would be heard).
    AudioStreamHandle streamOf(uint8_t playerId) const;

    // Where a speaker's voice comes from, when the game knows better than
    // the player's network state + mouthHeight (a bean's head, a seat).
    // Return false to fall back to the state.
    std::function<bool(uint8_t playerId, glm::vec3& mouth)> speakerPosition;

    // Someone heard lately, as a speaking indicator or a mute list sees
    // them. Direction and distance are from the listener (the audio
    // module's ears, else the camera): azimuth 0 = straight ahead, +pi/2 =
    // right, +-pi = behind.
    struct Talker {
        uint8_t id = 0;
        std::string name;
        bool speaking = false;   // heard in the last 0.3 s
        float quietFor = 0.0f;   // s since last heard
        bool muted = false;      // by you (their voice still arrives, so you can see them talk and unmute)
        bool placed = false;     // heard from a place (proximity, position known)
        glm::vec3 mouth{0.0f};
        float distance = 0.0f;   // m (placed only)
        float azimuth = 0.0f;    // radians (placed only)
        float elevation = 0.0f;  // radians, + above (placed only)
        float level = 0.0f;      // 0..1, how loud their voice is right now (before distance)
    };
    // Everyone heard in the last `recentSeconds`, nearest first (voices
    // with no place last).
    std::vector<Talker> talkers(float recentSeconds = 5.0f) const;
    // A player's name (or "Player N" when they're not in the list any more).
    std::string nameOf(uint8_t playerId) const;

private:
    struct Capture;
    struct Worker; // the voice thread and what it shares with the game thread
    // What the game thread decides each frame, for the cleaning and coding.
    struct Plan {
        bool active = false; // someone can hear it: clean and code
        TalkMode mode = TalkMode::PushToTalk;
        float inputGain = 1.0f;
        bool noiseSuppression = true, echoCancellation = true;
        bool held = false;   // push-to-talk held
        bool transmit = false; // online or "Hear myself": a frame meant to be heard is coded
    };
    // One frame coded for sending.
    struct Packet {
        uint16_t seq = 0;
        std::vector<uint8_t> coded;
    };
    // What one pass of cleanAndCode() found.
    struct Pass {
        std::vector<Packet> packets;
        bool framed = false;  // at least one whole frame was handled
        bool talking = false; // the last frame was sent
        float levelDb = -100.0f, voiceProbability = -1.0f, echoReductionDb = 0.0f;
    };
    // One voice heard: its jitter buffer, decoder, the stream the mixer plays, channel, gain and level.
    struct Speaker {
        voice::JitterBuffer jitter;
        std::unique_ptr<voice::VoiceDecoder> decoder = std::make_unique<voice::VoiceDecoder>();
        AudioStreamHandle stream = std::make_shared<AudioStream>(voice::kSampleRate / 2);
        uint32_t mixerVoice = 0;
        net::VoiceChannel channel = net::VoiceChannel::Proximity;
        double lastHeard = -1e9;
        float gain = 1.0f;
        float level = 0.0f; // 0..1, smoothed
        // G372: why place() last could not start their voice (0: it could; 1: no position for them yet; 2: out of hearing
        // range of the listener; 3: the mixer would not play it), so the log says it once each time it changes (a voice
        // never played left no trace in the log).
        uint8_t notHeardWhy = 0;
        // G372: voice frames that came from them (the quit line's "received": what reached this side, against their "sent")
        uint64_t received = 0;
    };
    // A voice frame from the network into its speaker's jitter buffer (not while voice chat is off).
    void onVoice(const net::VoiceMsg& m);
    [[nodiscard]] bool startCapture(); // the microphone (miniaudio; the browser's own in a web build)
    // Closes the microphone.
    void stopCapture();
    // The game thread's part: decide (Plan), hand over or run the pass,
    // send what was coded.
    void sendCaptured();
    // Every whole frame the microphone gave: clean, detect speech, code.
    // Runs on the voice thread (or inline without it); only one at a time.
    void cleanAndCode(const Plan& plan, Pass& out);
    // Nobody to hear: drop the microphone's sound, keep only the meter.
    void dropCaptured();
    // Whether anyone can hear the microphone now (online with others, hear myself, or alone while talking).
    bool someoneCanHear(bool held) const;
    // Stops and joins the voice thread.
    void stopWorker();
    // Decodes each speaker's frames until their stream holds enough for the next frame and then some.
    void playOut(float dt);
    // Starts the speaker's voice in the mixer, or moves it to their mouth (proximity voices only).
    void place(uint8_t id, Speaker& s);
    // Where a player's voice comes from: speakerPosition, else their state plus mouthHeight; false when unknown.
    bool mouthOf(uint8_t id, glm::vec3& mouth) const;
    // Ends every speaker's stream and mixer voice and forgets them.
    void clearSpeakers();
    // Adds a speaker's counts (received, late, skipped, underruns) to m_goneCounts before it goes.
    void keepCounts(const Speaker& s);
    static constexpr uint8_t kSelf = 255; // "hear myself"

    Application* m_app = nullptr;
    std::unique_ptr<Capture> m_capture;
    bool m_captureRunning = false;
    std::string m_captureName = "none";
    bool m_enabled = true;
    AudioStreamHandle m_captured = std::make_shared<AudioStream>(voice::kSampleRate); // mic -> game thread
    std::unique_ptr<voice::VoiceEncoder> m_encoder;
    std::unique_ptr<voice::VoiceCleaner> m_cleaner;
    AudioStreamHandle m_played; // what the speakers play (AudioMixer's output tap): the echo reference
    voice::VoiceActivity m_vad;   // speech detection on the cleaned frames (the cleaning thread's)
    voice::VoiceActivity m_meter; // the level meter while nothing is cleaned (game thread)
    std::unique_ptr<Worker> m_worker;
    bool m_processing = false;
    bool m_meterVoiced = false;
    float m_levelDb = -100.0f, m_voiceProbability = -1.0f, m_echoReductionDb = 0.0f;
    std::atomic<uint64_t> m_framesProcessed{0};
    std::map<uint8_t, Speaker> m_speakers;
    std::map<uint8_t, float> m_volumes;
    std::set<uint8_t> m_muted;
    int m_netRole = 0;
    uint16_t m_seq = 0;
    bool m_talking = false;
    double m_time = 0.0;
    float m_toneHz = 0.0f;
    double m_tonePhase = 0.0, m_toneBacklog = 0.0;
    uint64_t m_framesSent = 0, m_framesPlayed = 0, m_framesConcealed = 0;
    // Per-speaker counts summed over the whole run, for the quit line.
    struct SpeakerCounts {
        uint64_t received = 0, late = 0, skipped = 0, underruns = 0;
    };
    // The counts of speakers that are gone (left, cleared at a join or leave, and at quit all of them).
    SpeakerCounts m_goneCounts;
};

} // namespace khy
