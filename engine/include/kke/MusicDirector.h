#pragma once

#include "kke/AudioMixer.h"

#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace kke {

// Adaptive music (ENG-F39, docs/AUDIO.md "Adaptive music"): what Wwise and
// FMOD's music systems and Unreal's MetaSounds music do, as data.
//
//   segment     a piece of music with a tempo and a length in bars, made of
//               layers (stems) that play in sync and loop together; its
//               tempo and metre may change part way (a tempo map)
//   layers      each has a sound and a parameter band: "drums" come in as
//               intensity rises from 0.3 to 0.6, "strings" fade out above 0.9.
//               All layers always play, silent ones at gain 0, so one that
//               fades in is already in time
//   transitions rules for getting from one segment to another: at once, on
//               the next beat or bar, on a grid of bars, or when the segment
//               ends; with a fade out and in, optionally through a bridge
//               segment ("exploring" -> sting -> "combat")
//   stingers    one-shots on the next beat or bar, over the music
//
// The moment of a transition is found inside the mixer, to the sample
// (AudioMixer::playScheduled), from the playing segment's own position: it
// is on the beat whatever the game's frame rate does. The director only
// needs a MusicBackend, so everything here is tested without a sound device
// (tests/test_music.cpp).

// When a change in the music happens: at once, on the next beat, the next bar, on a grid, or at the end of the segment.
enum class MusicWhen : uint8_t { Immediate, NextBeat, NextBar, Grid, EndOfSegment };
// The name of a timing.
const char* musicWhenName(MusicWhen w);
// Finds a timing from its name; false when unknown.
bool musicWhenFromName(const std::string& name, MusicWhen& out);

// One layer of a segment: a sound, the parameter that fades it in and out, and its gain.
struct MusicLayerDef {
    std::string sound;
    std::string parameter = "intensity";
    // Gain by the parameter: 0 below `from`, rising to 1 at `full` (full <= from:
    // a switch at `from`), 1 up to `fadeFrom`, falling to 0 at `to`.
    float from = 0.0f, full = 0.0f;
    float fadeFrom = 1.0e9f, to = 1.0e9f;
    float gain = 1.0f;
    float fade = 1.0f; // seconds a change of gain takes
};

// A change of tempo or metre inside a segment, at the start of bar `bar`
// (0-based, 1 or later). The stems are recorded with it; this tells the
// director where the beats and bars fall so events, transitions and
// stingers stay on them. `ramp` glides the tempo there from the one before,
// evenly by the beat (an accelerando or ritardando), instead of a jump.
struct MusicTempoChange {
    int bar = 1;
    float bpm = 0.0f;     // 0: keeps the tempo
    int beatsPerBar = 0;  // 0: keeps the metre
    bool ramp = false;    // needs a bpm
};

// A piece of music: its tempo, bars, loop, what plays after it and its layers.
struct MusicSegmentDef {
    std::string name;
    float bpm = 120.0f;   // at its start
    int beatsPerBar = 4;  // at its start
    int bars = 0;        // its length; 0 takes the layers' sound length
    bool loop = true;
    float gain = 1.0f;
    std::string next;    // after a segment that does not loop ends
    std::vector<MusicLayerDef> layers;
    std::vector<MusicTempoChange> tempo; // by bar, in order
};

// Where the beats and bars of a segment fall in time, with its tempo changes.
// A ramp's tempo grows evenly per beat, so its time is a logarithm and its
// beat an exponential (both exact, nothing summed frame by frame).
class MusicTempoMap {
public:
    MusicTempoMap() : MusicTempoMap(MusicSegmentDef{}) {}
    // The map of `segment`'s bars, metre and tempo changes.
    explicit MusicTempoMap(const MusicSegmentDef& segment);
    // The seconds at a beat of the tempo map.
    double secondsAtBeat(double beat) const;
    double beatAt(double seconds) const;   // fractional beats from the start
    double beatOfBar(int bar) const;       // the beat a bar starts on
    // The seconds a bar (0-based) starts at.
    double secondsAtBar(int bar) const { return secondsAtBeat(beatOfBar(bar)); }
    // The bar a beat is in, and (optionally) the beat inside it, both 0-based.
    int barAt(double beat, double* beatInBar = nullptr) const;
    // The tempo at a beat.
    float bpmAt(double beat) const;
    // The beats in a bar at a beat.
    int beatsPerBarAt(double beat) const;

private:
    // A stretch of one metre and one tempo (or one ramp): where it starts in beats, seconds and bars, and how long it is.
    struct Section {
        double beat = 0.0, seconds = 0.0; // where it starts
        int bar = 0;
        int beatsPerBar = 4;
        double bpm0 = 120.0, bpm1 = 120.0; // at its start and end (the same unless it ramps)
        double beats = 0.0;                // its length; the last one never ends
    };
    // The section a beat falls in.
    const Section& sectionAtBeat(double beat) const;
    std::vector<Section> m_sections;
};

// How the music moves from one segment to another: when, and the fades.
struct MusicTransitionDef {
    std::string from = "*", to = "*"; // segment names; "*" any
    MusicWhen when = MusicWhen::NextBar;
    int gridBars = 4;                 // for Grid: every this many bars from the segment's start
    float fadeOut = 0.5f;             // the old segment, from the moment of the transition
    float fadeIn = 0.0f;              // the new one
    std::string via;                  // a bridge segment played in between (it should not loop)
};

// A short sound played on the beat over the music.
struct MusicStingerDef {
    std::string name, sound;
    float gain = 1.0f;
    MusicWhen when = MusicWhen::NextBar; // Immediate, NextBeat or NextBar
};

// What a music voice plays: a sound, its gain, loop and fade in.
struct MusicVoiceSpec {
    std::string sound;
    float gain = 1.0f;
    bool loop = true;
    float fadeIn = 0.0f;
    double startAt = 0.0; // seconds into the sound it starts from (0: the beginning)
};

// What the director plays through.
class MusicBackend {
public:
    virtual ~MusicBackend() = default;
    // Starts the voices together when `reference` (0: now) has played
    // `atSeconds` of its sound, and fades `fadeOut` out then. An id per voice
    // in order (0 for one that did not start).
    virtual std::vector<uint32_t> start(const std::vector<MusicVoiceSpec>& voices, uint32_t reference, double atSeconds,
                                        const std::vector<uint32_t>& fadeOut, float fadeOutSeconds) = 0;
    // Fades a voice to `gain` over `seconds`.
    virtual void setGain(uint32_t voice, float gain, float seconds) = 0;
    // Stops a voice, fading out over `fadeSeconds` (0: at once).
    virtual void stop(uint32_t voice, float fadeSeconds) = 0;
    virtual double position(uint32_t voice) const = 0; // seconds into its sound
    virtual double length(uint32_t voice) const = 0;   // the sound's length in seconds
    virtual bool playing(uint32_t voice) const = 0;    // false once it has ended (a voice waiting to start is playing)
};

// The mixer as a backend. `load` turns a name into a sound (AudioModule's
// cachedSound, usually); a sound it cannot load is a voice that does not start.
class MixerMusicBackend : public MusicBackend {
public:
    MixerMusicBackend(AudioMixer& mixer, std::function<SoundHandle(const std::string&)> load) : m_mixer(mixer), m_load(std::move(load)) {}
    std::vector<uint32_t> start(const std::vector<MusicVoiceSpec>& voices, uint32_t reference, double atSeconds, const std::vector<uint32_t>& fadeOut,
                                float fadeOutSeconds) override;
    // Fades the mixer voice to `gain`.
    void setGain(uint32_t voice, float gain, float seconds) override { m_mixer.fade(voice, gain, seconds); }
    // Fades the mixer voice out and stops it (0 seconds: stops at once).
    void stop(uint32_t voice, float fadeSeconds) override;
    // Seconds into the voice's sound.
    double position(uint32_t voice) const override { return m_mixer.voiceSeconds(voice); }
    // The voice's sound's length in seconds.
    double length(uint32_t voice) const override { return m_mixer.voiceLength(voice); }
    // True while the mixer still plays the voice.
    bool playing(uint32_t voice) const override { return m_mixer.isPlaying(voice); }

private:
    AudioMixer& m_mixer;
    std::function<SoundHandle(const std::string&)> m_load;
};

// Plays adaptive music: segments with layers that fade in and out with a parameter, and transitions on the beat.
class MusicDirector {
public:
    // A director that plays through `backend` (set one later with setBackend).
    explicit MusicDirector(MusicBackend* backend = nullptr) : m_backend(backend) {}
    // Sets what plays the sounds.
    void setBackend(MusicBackend* b) { m_backend = b; }

    static constexpr size_t kMaxSegments = 256, kMaxLayers = 16, kMaxTempoChanges = 256, kMaxTransitions = 1024, kMaxStingers = 256;
    // Seconds before a boundary that is too near to catch (the mixer works a block at a time).
    float minLead = 0.06f;

    // ---- definitions (false with a reason for a wrong one)
    bool defineSegment(const MusicSegmentDef& segment, std::string* error = nullptr);
    // Adds a transition rule (rules are tried in the order added).
    bool defineTransition(const MusicTransitionDef& transition, std::string* error = nullptr);
    // Adds a stinger by its name.
    bool defineStinger(const MusicStingerDef& stinger, std::string* error = nullptr);
    // { "segments": [...], "transitions": [...], "stingers": [...] }
    [[nodiscard]] bool fromJson(const nlohmann::json& j, std::string* error = nullptr);
    // True when a segment of this name is defined.
    bool hasSegment(const std::string& name) const { return m_segments.count(name) != 0; }
    // The segment of this name, or null.
    const MusicSegmentDef* segment(const std::string& name) const;
    void clear(); // stops everything and forgets every definition

    // ---- control
    // Goes to a segment by the first transition rule that fits (the next bar
    // by default). Nothing playing: it starts at once. The same segment again
    // does nothing. A request made while one is waiting replaces it.
    bool play(const std::string& segment, std::string* error = nullptr);
    // At once, whatever the rules say.
    bool playNow(const std::string& segment, float fadeIn = 0.0f, std::string* error = nullptr);
    // At once, part way in: `seconds` into the segment, or from a bar (0-based; the tempo map says where it is).
    // A loop wraps a number past its end.
    bool playFrom(const std::string& segment, double seconds, float fadeIn = 0.0f, std::string* error = nullptr);
    // The same, from a bar.
    bool playFromBar(const std::string& segment, int bar, float fadeIn = 0.0f, std::string* error = nullptr);
    // Stops the music, fading over `fade` seconds (a waiting transition is dropped).
    void stop(float fade = 1.0f);
    // A one-shot on the next beat or bar (by its definition).
    bool stinger(const std::string& name, std::string* error = nullptr);

    // Sets a named parameter that layers follow.
    void setParameter(const std::string& name, float value);
    // A named parameter's value.
    float parameter(const std::string& name) const;
    // Sets the intensity parameter, 0 to 1.
    void setIntensity(float v) { setParameter("intensity", v); }
    // The intensity.
    float intensity() const { return parameter("intensity"); }

    // Call every frame.
    void update(float dt);

    // ---- state
    const std::string& current() const { return m_current; }
    // The segment a transition is waiting to start ("" when none).
    std::string pending() const { return m_stages.empty() ? std::string() : m_stages.back().name; }
    // True while a segment plays.
    bool playing() const { return !m_current.empty(); }
    // Where the current segment is: the beat from its start (fractional), and the bar.
    float beat() const { return m_beat; }
    // The bar (0-based) of the current segment.
    int bar() const { return m_bar; }
    // The current tempo and metre (they change inside a segment with a tempo map).
    float bpm() const;
    // The beats in the current bar.
    int beatsPerBar() const;
    // A segment's beats and bars in time (nullptr for an unknown name).
    const MusicTempoMap* tempoMap(const std::string& segment) const;
    // Seconds into the current segment's loop.
    double position() const;
    // The gain layer `layer` of the current segment is heading for (0 past the last).
    float layerGain(size_t layer) const { return layer < m_layerGain.size() ? m_layerGain[layer] : 0.0f; }

    // Something the music did: a beat, a bar, a new segment, the end or a stinger.
    struct Event {
        // Beat, Bar, Segment, Ended or Stinger.
        enum class Kind : uint8_t { Beat, Bar, Segment, Ended, Stinger } kind = Kind::Beat;
        std::string name;   // the segment, or the stinger
        int beat = 0;       // 0-based beat in the bar
        int bar = 0;        // bars since the segment started
    };
    // What happened since the last call: beats, bars, segments that began or ended, stingers.
    std::vector<Event> takeEvents();

private:
    // A segment started for a transition but not playing yet: its name, voices and layer gains.
    struct Stage {
        std::string name;
        std::vector<uint32_t> ids;
        std::vector<float> gains;
    };
    // The first transition rule from `from` to `to` ("*" matches any), or null.
    const MusicTransitionDef* findTransition(const std::string& from, const std::string& to) const;
    // A voice per layer of `s`, fading in over `fadeIn`; `gains` gets each layer's gain.
    std::vector<MusicVoiceSpec> specsFor(const MusicSegmentDef& s, float fadeIn, std::vector<float>& gains) const;
    // The gain layer `l` should have now, from its parameter's value (rise, full, fade), times the layer's and segment's gain.
    float layerTarget(const MusicSegmentDef& s, const MusicLayerDef& l) const;
    // The next moment of `when` after `pos`, in seconds into the segment (skipping one too near to catch).
    double boundary(const MusicSegmentDef& s, MusicWhen when, int gridBars, double pos, double length) const;
    void adopt(const Stage& st);        // a stage has started: it is the current segment
    // Stops the voices of every waiting transition and forgets them.
    void cancelStages();
    // Queues an event for takeEvents (at most 4096).
    void push(Event e);
    // A segment's loop length: its bars by the tempo map, else its sound's length.
    double segmentLength(const MusicSegmentDef& s, uint32_t voice) const;

    MusicBackend* m_backend;
    std::map<std::string, MusicSegmentDef> m_segments;
    std::map<std::string, MusicTempoMap> m_tempo;
    std::vector<MusicTransitionDef> m_transitions;
    std::map<std::string, MusicStingerDef> m_stingers;
    std::map<std::string, float> m_params;

    std::string m_current;
    std::vector<uint32_t> m_voices;
    std::vector<float> m_layerGain, m_sentGain;
    std::vector<Stage> m_stages;
    std::vector<uint32_t> m_stingerVoices;
    int m_beatIndex = -1;
    float m_beat = 0.0f;
    int m_bar = 0;
    std::vector<Event> m_events;
};

} // namespace kke
