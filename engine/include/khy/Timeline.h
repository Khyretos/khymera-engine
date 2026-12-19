#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace khy {

// Timelines (ENG-F27, docs/TIMELINE.md): Unreal's Sequencer and Unity's
// Timeline as data. A timeline is tracks of keyframes that drive named
// properties of named targets (a door's position, a light's colour, a
// character's yaw), events at times, markers to jump to, spans that switch
// a target on and off, animation clips that start and stop on an actor, and
// whole timelines nested inside it. It plays once, loops or ping-pongs,
// forwards, backwards and at any speed, and it can be scrubbed to any time.
//
// The timeline knows nothing of the engine: it tells a TimelineSink what
// changed ("door.position is now (0, 1.5, 0)", "event 'door_opened'",
// "torch is on", "hero starts clip Walk 0.4 s in") and the game applies it.
// Every time is evaluated from scratch (the state at t is a function of
// t), so scrubbing, reversing and looping need no special cases.
// Unit-tested in tests/test_timeline.cpp.

// The curve of a segment between two keys: linear, step, smooth, ease in, ease out or ease in-out.
enum class Ease : uint8_t { Linear, Step, SmoothStep, EaseIn, EaseOut, EaseInOut };
// The ease's name.
const char* easeName(Ease e);
// Finds an ease from its name; false when unknown.
bool easeFromName(const std::string& name, Ease& out);
// The curve of a segment: 0..1 in, 0..1 out. Step holds 0 until the next key.
float applyEase(Ease e, float t);

// What a track holds: a number, a vector, a turn, a colour, ...
enum class ValueKind : uint8_t { Scalar, Vec3, Quat, Color };
// The kind's name.
const char* valueKindName(ValueKind k);
// Finds a kind from its name; false when unknown.
bool valueKindFromName(const std::string& name, ValueKind& out);
// How many numbers one value of this kind has.
int valueComponents(ValueKind k);

// What a timeline does at its end: play once, loop or ping-pong.
enum class WrapMode : uint8_t { Once, Loop, PingPong };
// The wrap mode's name.
const char* wrapModeName(WrapMode w);
// Finds a wrap mode from its name; false when unknown.
bool wrapModeFromName(const std::string& name, WrapMode& out);

// One keyframe: a time, a value and the curve to the next key.
struct TimelineKey {
    float time = 0.0f;
    glm::vec4 value{ 0.0f }; // a scalar in x, a vector in xyz, a rotation as x y z w, a colour as r g b a
    Ease ease = Ease::Linear; // the curve from this key to the next
};

// A track: the property of one target, and its keys over time.
struct TimelineTrack {
    std::string target, property;
    ValueKind kind = ValueKind::Scalar;
    // Added to what earlier tracks of the same target and property give
    // (a rotation is multiplied) instead of replacing it: a wobble on a path.
    bool additive = false;
    bool muted = false;
    std::vector<TimelineKey> keys; // by time
};

// A named event at a time, with data, that the game hears when the timeline passes it.
struct TimelineEvent {
    float time = 0.0f;
    std::string name, data;
};

// A named point in time to jump to.
struct TimelineMarker {
    float time = 0.0f;
    std::string name;
};

// A target that is on from `start` to `end` (end < 0: to the end of the timeline).
struct TimelineSpan {
    std::string target;
    float start = 0.0f, end = -1.0f;
};

// An animation clip played by an actor from `start` to `end`.
struct TimelineClip {
    std::string target, clip;
    float start = 0.0f, end = -1.0f;
    bool loop = false;
    float speed = 1.0f;
    float blend = 0.2f; // seconds to fade in
};

class Timeline;
// A timeline played inside another one, with its own start and speed.
struct TimelineSub {
    std::string name;
    float start = 0.0f;
    float speed = 1.0f; // above 0
    std::shared_ptr<Timeline> timeline;
};

// A clip start, stop or seek the timeline asks for.
struct ClipEvent {
    // Start a clip, stop it, or seek to a time in it.
    enum class Kind : uint8_t { Start, Stop, Seek } kind = Kind::Start;
    std::string target, clip;
    float localTime = 0.0f; // seconds into the clip (already times the clip's speed)
    bool loop = false;
    float speed = 1.0f;
    float blend = 0.2f;
};

// What a timeline tells its game. Every function does nothing unless overridden.
class TimelineSink {
public:
    virtual ~TimelineSink() = default;
    // A property's new value (only when it changed, or all of them after a seek).
    virtual void value(const std::string& target, const std::string& property, ValueKind kind, const glm::vec4& v) {
        (void)target, (void)property, (void)kind, (void)v;
    }
    // Playback crossed an event (once per crossing; scrubbing and reversing fire none).
    virtual void event(const TimelineEvent& e) { (void)e; }
    // Playback crossed a marker (as event).
    virtual void marker(const TimelineMarker& m) { (void)m; }
    // A target switched on or off by a span.
    virtual void active(const std::string& target, bool on) { (void)target, (void)on; }
    // A clip started, stopped or was sought (ClipEvent).
    virtual void clip(const ClipEvent& e) { (void)e; }
    // A timeline that plays once reached its end (or its start, reversed).
    virtual void finished() {}
    // A looping timeline went round again; count = the loops since play().
    virtual void looped(int count) { (void)count; }
};

// A timeline: tracks of keys, events, markers and clips, played over time.
class Timeline {
public:
    static constexpr size_t kMaxTracks = 4096, kMaxKeys = 200000, kMaxEvents = 100000, kMaxNesting = 8;

    // ---- authoring
    // Returns the track's index. The keys of one track are kept in time order.
    size_t addTrack(const std::string& target, const std::string& property, ValueKind kind = ValueKind::Scalar, bool additive = false);
    // A key at an existing time replaces it.
    void addKey(size_t track, float time, const glm::vec4& value, Ease ease = Ease::Linear);
    // addKey for a Scalar track.
    void addScalarKey(size_t track, float time, float v, Ease ease = Ease::Linear) { addKey(track, time, glm::vec4(v, 0, 0, 0), ease); }
    // addKey for a Vec3 track.
    void addVec3Key(size_t track, float time, const glm::vec3& v, Ease ease = Ease::Linear) { addKey(track, time, glm::vec4(v, 0), ease); }
    // addKey for a rotation track (x, y, z, w).
    void addQuatKey(size_t track, float time, const glm::quat& q, Ease ease = Ease::Linear) { addKey(track, time, glm::vec4(q.x, q.y, q.z, q.w), ease); }
    void addEvent(float time, const std::string& name, const std::string& data = {});
    // A named place to jump to (seekToMarker), kept in time order.
    void addMarker(float time, const std::string& name);
    // Switches `target` on from `start` to `end` (-1: to the end; sink.active).
    void addSpan(const std::string& target, float start, float end = -1.0f);
    // An animation clip an actor plays.
    void addClip(const TimelineClip& clip);
    // Nested timelines play inside this one from `start`, at `speed`.
    bool addSub(float start, std::shared_ptr<Timeline> timeline, float speed = 1.0f, const std::string& name = {});

    // ---- editing (the editor's timeline panel)
    // Takes a key, track, event, marker, span or clip away; false when there is no such one.
    bool removeKey(size_t track, size_t key);
    // Takes the track and its keys away; later tracks move up one.
    bool removeTrack(size_t track);
    // Takes event i away.
    bool removeEvent(size_t i);
    // Takes marker i away.
    bool removeMarker(size_t i);
    // Takes span i away.
    bool removeSpan(size_t i);
    // Takes clip i away.
    bool removeClip(size_t i);
    // Moves a key (to `time`, 0 or later) and returns where it sits now (the keys stay in time order; a key at
    // that time already is replaced). Returns the old index when the move is refused.
    size_t moveKey(size_t track, size_t key, float time);
    // Moves an event or marker to a new time (kept in time order); returns its new index.
    size_t moveEvent(size_t i, float time);
    // The same for a marker.
    size_t moveMarker(size_t i, float time);
    // One event, marker, span or clip to change in place, or null (an event or marker's time: use moveEvent / moveMarker).
    TimelineEvent* eventAt(size_t i) { return i < m_events.size() ? &m_events[i] : nullptr; }
    // Marker i, or null.
    TimelineMarker* markerAt(size_t i) { return i < m_markers.size() ? &m_markers[i] : nullptr; }
    // Span i, or null.
    TimelineSpan* spanAt(size_t i) { return i < m_spans.size() ? &m_spans[i] : nullptr; }
    // Clip i, or null.
    TimelineClip* clipAt(size_t i) { return i < m_clips.size() ? &m_clips[i] : nullptr; }
    // Copies everything an author makes (tracks, events, markers, spans, clips, nested timelines, length, wrap, speed)
    // from another timeline and leaves the playhead where it is: how undo puts a timeline back.
    void copyDataFrom(const Timeline& other);

    // The tracks.
    const std::vector<TimelineTrack>& tracks() const { return m_tracks; }
    // One track by number, or null.
    TimelineTrack* track(size_t i) { return i < m_tracks.size() ? &m_tracks[i] : nullptr; }
    // The events.
    const std::vector<TimelineEvent>& events() const { return m_events; }
    // The markers.
    const std::vector<TimelineMarker>& markers() const { return m_markers; }
    // The spans.
    const std::vector<TimelineSpan>& spans() const { return m_spans; }
    // The clips.
    const std::vector<TimelineClip>& clips() const { return m_clips; }
    // The timelines inside this one.
    const std::vector<TimelineSub>& subs() const { return m_subs; }

    // Seconds long: the length set, or where the last key, event, span, clip
    // or nested timeline ends.
    float duration() const;
    // Sets the length (0: from the content, as duration() says).
    void setDuration(float seconds) { m_duration = seconds > 0.0f ? seconds : 0.0f; }
    WrapMode wrap = WrapMode::Once;

    // ---- the values at a time, without playing
    struct State;
    // Calls sink.value for every property at `t` (and active / clip for the spans and clips there).
    void evaluate(float t, TimelineSink& sink) const;

    // ---- playback
    // Starts at `from` seconds (default: where it is; a timeline that has
    // played to its end starts over).
    void play(float from = -1.0f);
    // Stops moving the playhead; it stays where it is.
    void pause() { m_playing = false; }
    // Goes on from where it paused.
    void resume() { m_playing = true; }
    // Back to 0, nothing playing. With a sink, what is on at 0 is applied
    // now (spans that were on go off, clips stop); without, at the next update or seek.
    void stop(TimelineSink* sink = nullptr);
    // Moves the playhead. Everything is applied afresh (clips get Seek events). Events fire only when
    // `fireEvents` is set and the move is forwards.
    void seek(float t, TimelineSink& sink, bool fireEvents = false);
    // Jumps to a marker: false when there is none of that name.
    bool seekToMarker(const std::string& name, TimelineSink& sink, bool fireEvents = false);
    // Moves the playhead `dt` seconds (at its speed) and tells the sink what changed.
    void update(float dt, TimelineSink& sink);

    // True while it plays.
    bool playing() const { return m_playing; }
    // True once it has reached its end.
    bool finished() const { return m_finished; }
    // Where it is, in seconds.
    float time() const { return m_time; }
    // How many times it has looped.
    int loops() const { return m_loops; }
    // Negative plays backwards.
    float speed = 1.0f;

    // ---- data
    nlohmann::json toJson() const;
    // False with a path to the mistake ("tracks[1].keys[0]: needs t").
    [[nodiscard]] static bool fromJson(const nlohmann::json& j, Timeline& out, std::string* error = nullptr);

    Timeline();
    ~Timeline();
    Timeline(const Timeline&);
    Timeline& operator=(const Timeline&);
    Timeline(Timeline&&) noexcept;
    Timeline& operator=(Timeline&&) noexcept;

private:
    // valuesOnly: a nested timeline that has ended keeps its last values, but its spans, clips and events are over.
    void collect(float t, State& state, int depth, bool valuesOnly = false) const;
    // Events and markers in (from, to] ([from, to] with includeStart), nested timelines' too.
    void fireRange(float from, float to, bool includeStart, TimelineSink& sink, int depth) const;
    // What changed since the last apply goes to the sink (all of it with force); seeking: running clips get Seek.
    void apply(float t, TimelineSink& sink, bool force, bool seeking);

    std::vector<TimelineTrack> m_tracks;
    std::vector<TimelineEvent> m_events;
    std::vector<TimelineMarker> m_markers;
    std::vector<TimelineSpan> m_spans;
    std::vector<TimelineClip> m_clips;
    std::vector<TimelineSub> m_subs;
    float m_duration = 0.0f;

    float m_time = 0.0f;
    bool m_playing = false, m_finished = false;
    bool m_fireAtStart = true; // events at exactly the time playback starts from
    bool m_force = true;       // the next apply sends everything
    int m_dir = 1;             // ping-pong direction
    int m_loops = 0;
    std::unique_ptr<State> m_last;
};

} // namespace khy
