#pragma once
// Credit: see kke/Inertialization.h.

#include "kke/AnimEvents.h"
#include "kke/Animator.h"
#include "kke/Inertialization.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace kke {

// AnimPlayer: animation played straight from code (docs/ANIMATION_PLAYER.md).
//
// The idea comes from Animancer (Kybernetik's Unity asset): no graph to
// build first. A game calls play("Jump", 0.1) when the jump starts, and
// the player fades the jump in and everything else on that layer out.
// The game's own logic (a state machine, a tree of rules, plain ifs)
// decides *what* plays; the player only does *how*: fades, layers, masks,
// mixers, events, root motion. Written from the design described in
// Animancer's public documentation; none of its code is used.
//
// Pure CPU and deterministic (no clocks, no randomness): same calls and
// same dt give the same poses on every machine, so it runs in replays,
// rollback and on the server. The result is a Pose for ModelModule
// (poseToLocals), exactly what kke::Animator produces, so procedural
// layers (kke/ProceduralAnim.h, kke/AnimRig.h) run after it unchanged.
//
// Words used below:
//   state   - something that makes a pose: a clip, a mixer of states, or
//             a custom source (a whole kke::Animator, a procedural pose).
//   weight  - how much a state counts on its layer, 0..1, fading over time.
//   layer   - a stack of states blended together; higher layers go on top
//             of lower ones, through a bone mask, overriding or adding.
//   normalized time - time / length: 0 at the start, 1 at the end, 2.5
//             halfway through the third loop.

class AnimPlayer;
class AnimLayer;

// How play() fades (Animancer's fade modes).
enum class FadeMode : uint8_t {
    FixedSpeed,          // weights move at 1/fade per second: a state already half in arrives in half the time (the default)
    FixedDuration,       // every weight arrives in exactly `fade` seconds, whatever it is now
    FromStart,           // FixedSpeed, but the state restarts at 0; if it is still showing (weight > 0.1) a copy
                         // of it keeps fading out from where it was, so the restart never pops
    NormalizedSpeed,     // FixedSpeed with `fade` as a fraction of the new state's length (0.25 = a quarter of the clip)
    NormalizedDuration,  // FixedDuration, same
    NormalizedFromStart, // FromStart, same
};
// The shape of a fade over its time t (0..1 -> 0..1).
enum class FadeCurve : uint8_t { Linear, Smooth /* smoothstep: eases in and out */, EaseIn, EaseOut };
// The curve's value at t (0..1 in, 0..1 out).
float fadeCurve(FadeCurve curve, float t);

// A weight moving from one value to another over time (states and layers).
struct AnimFade {
    float weight = 0.0f;
    float from = 0.0f, to = 0.0f;
    float elapsed = 0.0f, length = 0.0f; // length 0 = not fading
    FadeCurve curve = FadeCurve::Linear;
    // True while the fade is moving.
    bool active() const { return length > 0.0f; }
    // Starts fading to a target weight over some seconds.
    void start(float target, float seconds, FadeCurve c = FadeCurve::Linear);
    // Sets the weight at once.
    void set(float w) { weight = from = to = w; elapsed = length = 0.0f; }
    // Moves the fade forward by dt seconds.
    void advance(float dt);
};

// One thing that makes a pose. Made by the player (play(), clipState(),
// the mixer functions); a reference stays valid until the player destroys
// the state (destroy(), or a FromStart copy that has faded out).
class AnimState {
public:
    // What makes the pose: one clip, a mixer of child states (by one parameter, by two, or by weights set by hand), or a custom PoseSource.
    enum class Kind : uint8_t { Clip, LinearMixer, Mixer2D, ManualMixer, Custom };
    // A custom state's pose: called once per update with the state's own
    // dt (already times its speed) while the state has weight. A whole
    // kke::Animator fits here (Animancer's "controller state").
    using PoseSource = std::function<void(float dt, Pose& out)>;
    // A custom state's root motion: the travel its last pose update made, in model space (kke/MotionMatching.h's
    // matcher). Without one a custom state adds none.
    using TravelSource = std::function<glm::vec3()>;

    // The state's number.
    int id() const { return m_id; }
    // The state's kind.
    Kind kind() const { return m_kind; }
    // The state's key.
    const std::string& key() const { return m_key; }
    // True when the state mixes other states.
    bool isMixer() const { return m_kind == Kind::LinearMixer || m_kind == Kind::Mixer2D || m_kind == Kind::ManualMixer; }
    int clip() const { return m_clip; } // Clip states; -1 otherwise
    // The layer it plays on (a mixer child: its mixer's).
    AnimLayer* layer() const { return m_layer; }
    AnimState* parent() const { return m_parent; } // the mixer it belongs to, or null
    bool isCopy() const { return m_copyOf >= 0; }  // a FromStart copy (fading out, then destroyed)

    // ---- time
    // Seconds since the start, at speed 1 this is clip seconds. Unwrapped:
    // a looping state keeps counting up (normalizedTime 2.5 = halfway
    // through the third time round).
    float time() const;
    // time() as times through: 0 the start, 1 the end, 2.5 halfway through the third time.
    float normalizedTime() const;
    // Jump there. Events between are *not* fired (Animancer's Time);
    // moveTime fires the ones it passes going forward (MoveTime).
    void setTime(float seconds);
    // Jumps to a normalized time (events between are not fired).
    void setNormalizedTime(float t);
    // Moves to `seconds`, firing the events it passes going forward.
    void moveTime(float seconds);
    // Seconds one time through takes at speed 1 (a mixer: its weighted
    // children's lengths, the way blend spaces sync).
    float length() const;
    float speed = 1.0f;    // 0 = paused, negative plays backwards (events only fire going forward)
    bool loop = true;
    // True while it plays.
    bool isPlaying() const { return m_playing; }
    // Pauses it.
    void pause() { m_playing = false; }
    // Continues it.
    void resume() { m_playing = true; }
    // A non-looping state whose time has reached its end time.
    bool isFinished() const;

    // ---- weight on its layer (a mixer child: within the mixer)
    float weight() const { return m_fade.weight; }
    // The weight a fade is heading for (the weight itself when not fading).
    float targetWeight() const { return m_fade.to; }
    // True while a fade is under way.
    bool isFading() const { return m_fade.active(); }
    // Sets the weight at once (stops a fade).
    void setWeight(float w) { m_fade.set(w); }
    // Fades the weight to `w` over `seconds`, shaped by `curve`.
    void fadeTo(float w, float seconds, FadeCurve curve = FadeCurve::Linear) { m_fade.start(w, seconds, curve); }

    // ---- events: `name` when the normalized time passes `at` (0..1),
    // every loop for a looping state. Fired by the state the layer is
    // fading *in* (and ones at full weight); a state fading out stays quiet
    // unless AnimPlayer::eventsWhileFadingOut. Several per state, any order.
    void addEvent(float at, const std::string& name);
    // Removes every event addEvent put on this state.
    void clearEvents();
    // The events on this state (addEvent), as given.
    const std::vector<AnimEvent>& eventList() const { return m_events; }
    // The end event: fires once when the normalized time passes endTime
    // (default 1, the end; every loop for a looping state). Name "end".
    float endTime = 1.0f;
    // Callbacks (C++). Polled events (AnimPlayer::events()) work too, and
    // are what Lua gets.
    std::function<void(AnimState&, const std::string& name)> onEvent;
    std::function<void(AnimState&)> onEnd;

    // ---- mixers
    int childCount() const { return static_cast<int>(m_children.size()); }
    // A mixer's child i (null when out of range).
    AnimState* child(int i) const;
    float childWeight(int i) const; // this update's mixing weight
    // Linear: the value; 2D: the point. Changes the weights at once;
    // AnimPlayer::smoothParameter eases a bound parameter instead.
    void setParameter(float v) { m_param = v; }
    // The same for a 2D mixer's point.
    void setParameter2(glm::vec2 v) { m_param2 = v; }
    // A linear mixer's value now.
    float parameter() const { return m_param; }
    // A 2D mixer's point now.
    glm::vec2 parameter2() const { return m_param2; }
    // Follow a player parameter by name every update ("speed", "move").
    // A Mixer2D binds two: x and y.
    void bindParameter(const std::string& name, const std::string& nameY = std::string());
    // A manual mixer's child weight (others: computed from the parameter).
    // Tools (the editor's Animation panel): where each child sits on the
    // mixer's axis (LinearMixer, sorted like the children), on its plane
    // (Mixer2D), and the player parameter(s) bindParameter follows ("" = none).
    const std::vector<float>& thresholds() const { return m_thresholds; }
    // Each child's point on a 2D mixer's plane.
    const std::vector<glm::vec2>& points() const { return m_points; }
    // The player parameter the mixer follows ("" = none).
    const std::string& boundParameter() const { return m_bind; }
    // A 2D mixer's second (y) parameter ("" = none).
    const std::string& boundParameterY() const { return m_bindY; }
    // Sets a manual mixer's child weight.
    void setChildWeight(int i, float w);
    // Synchronised children (the default) run at the mixer's normalized
    // time, so a walk and a jog put their feet down together. Turn it off
    // for a child that keeps its own time (a breathing loop in a mixer).
    void setSynchronize(int i, bool sync);
    // A Mixer2D's layout: polar (default) compares direction and speed,
    // false compares x and y as they are (Animancer's Cartesian).
    bool polar = true;

private:
    friend class AnimPlayer;
    friend class AnimLayer;
    AnimState() = default;

    int m_id = -1;
    Kind m_kind = Kind::Clip;
    std::string m_key;
    int m_clip = -1;
    AnimLayer* m_layer = nullptr;
    AnimState* m_parent = nullptr;
    int m_copyOf = -1;
    float m_time = 0.0f;
    float m_lastNormalized = 0.0f; // this update's normalized time before advancing (events)
    bool m_playing = false;
    bool m_started = false; // played since the last update: events at 0 fire
    float m_phase = 0.0f;      // mixers: normalized time (see time())
    float m_movedFrom = 0.0f;  // moveTime: the normalized time it moved from (events next update)
    bool m_moved = false;
    AnimFade m_fade;
    std::vector<AnimEvent> m_events;
    PoseSource m_source;
    TravelSource m_travelSource;
    float m_length = 1.0f;  // Clip and Custom states: seconds one time through
    float m_lastDt = 0.0f;  // Custom states: this update's dt

    std::vector<AnimState*> m_children;
    std::vector<float> m_thresholds;      // LinearMixer, sorted
    std::vector<glm::vec2> m_points;      // Mixer2D
    std::vector<float> m_manual;          // ManualMixer
    std::vector<uint8_t> m_sync;          // per child
    std::vector<float> m_mix;             // per child, this update
    float m_param = 0.0f;
    glm::vec2 m_param2{0.0f};
    std::string m_bind, m_bindY;
};

// A layer: states blended together, put over the layers below.
class AnimLayer {
public:
    // The layer's number (0 is the base layer).
    int index() const { return m_index; }
    // The layer's own weight (fades like a state's). Playing on a layer
    // whose weight is 0 sets it to 1 (Animancer does the same).
    float weight() const { return m_fade.weight; }
    // Sets the layer's weight at once (stops a fade).
    void setWeight(float w) { m_fade.set(w); }
    // Fades the layer's weight to `w` over `seconds`, shaped by `curve`.
    void fadeTo(float w, float seconds, FadeCurve curve = FadeCurve::Linear) { m_fade.start(w, seconds, curve); }
    // Per-bone weights (kke::boneMask; empty = every bone). Layer 0 ignores it.
    std::vector<float> mask;
    // Additive: the layer's pose minus its reference is added on top
    // (a flinch, breathing, a lean) instead of replacing what's below.
    bool additive = false;
    // The additive reference: each state's own first frame (the usual
    // way additive clips are made), or the skeleton's rest pose.
    bool additiveFromRest = false;
    float speed = 1.0f;
    // The state the last play() on this layer chose (null until then).
    AnimState* current() const { return m_current; }
    // Every state on this layer.
    const std::vector<AnimState*>& states() const { return m_states; }
    // Fade every state on this layer out.
    void stop(float fade = 0.0f);

private:
    friend class AnimPlayer;
    int m_index = 0;
    AnimFade m_fade;
    std::vector<AnimState*> m_states; // top-level states on this layer
    AnimState* m_current = nullptr;
};

// What play() should do. Everything has a default.
struct AnimPlay {
    float fade = 0.25f;              // seconds (or a fraction of the length in the Normalized modes)
    FadeMode mode = FadeMode::FixedSpeed;
    FadeCurve curve = FadeCurve::Linear;
    int layer = 0;
    std::optional<float> speed;      // unset = keep the state's
    std::optional<bool> loop;
    std::optional<float> startTime;  // normalized; set = start there (FromStart behaviour)
    // Switch at once and let the old motion die out instead of
    // cross-fading (kke/Inertialization.h): `fade` is then ignored and the
    // player's inertialization.halfLife says how long the settle takes.
    // Unset = AnimPlayer::inertialization.byDefault.
    std::optional<bool> inertialize;
};

// A transition: play() options plus what to play, as data. Games author
// them in JSON (loadTransitions) so a designer tunes fades without code;
// the editor and Lua use the same thing.
struct AnimTransition {
    std::string name;   // what scripts call it ("jump"); the clip's name when empty
    std::string clip;   // clip name (AnimPlayer::findClip)
    AnimPlay play;
    std::vector<AnimEvent> events; // normalized
    float endTime = 1.0f;
};

// Per pair fades (Animancer's transition library): going from `from` to
// `to` uses this fade instead of the transition's own. "*" matches any.
struct AnimFadeRule {
    std::string from, to;
    float fade = 0.25f;
    std::optional<FadeMode> mode;
};

// Plays animation from code: clips, fades and mixes on a set of clips.
class AnimPlayer {
public:
    // A player for the clips in `set` (usually ModelModule::animPlayer makes it).
    explicit AnimPlayer(const AnimationSet& set);
    ~AnimPlayer();
    AnimPlayer(const AnimPlayer&) = delete;
    AnimPlayer& operator=(const AnimPlayer&) = delete;

    // The clips it plays from.
    const AnimationSet& set() const { return *m_set; }
    // A clip by name: the exact name first, then the name after a
    // "Armature|" style prefix, then the same ignoring case, then the first
    // that contains it ("Walk" finds "Walk_Loop"). -1 if none.
    int findClip(const std::string& name) const;

    // ---- playing
    // Play a clip (by index or by name: findClip, a part of the name is
    // enough). Makes its state on first use; later plays reuse it.
    // Returns null for a clip that doesn't exist.
    AnimState* play(int clip, const AnimPlay& how = {});
    AnimState* play(const std::string& clipOrKey, const AnimPlay& how = {});
    // Play any state (a mixer, a custom state, one from clipState()).
    AnimState* play(AnimState& state, const AnimPlay& how = {});
    // Play a transition by name (addTransition / loadTransitions), with
    // the fade rules applied.
    AnimState* playTransition(const std::string& name);
    // Shorthand for play with a fade: play("Run", 0.3f).
    AnimState* play(const std::string& clipOrKey, float fade) { AnimPlay p; p.fade = fade; return play(clipOrKey, p); }

    // Stop everything at once (rest pose), or fade a layer out.
    void stop();
    // Fades one layer's states out over `fade` seconds.
    void stop(int layer, float fade);

    // ---- states
    // The state for a clip, made if needed but not played. `key` names it
    // (default: the clip's name). Two states of one clip need two keys.
    AnimState* clipState(int clip, const std::string& key = std::string());
    // A state by its key; null when there is none.
    AnimState* find(const std::string& key) const;
    // A state by its id; null when there is none.
    AnimState* get(int id) const;
    // A mixer of clips along one parameter: {{"Idle", 0}, {"Walk", 1.4}, {"Run", 4}}.
    struct LinearChild { std::string clip; float threshold; };
    // Makes the linear mixer `key` (replacing one of that key); null when a clip name isn't found.
    AnimState* linearMixer(const std::string& key, const std::vector<LinearChild>& children);
    // A mixer over two parameters (x sideways, y forward is the usual).
    struct Child2D { std::string clip; glm::vec2 at; };
    // Makes the 2D mixer `key` (replacing one of that key); null when a clip name isn't found. polar: see AnimState::polar.
    AnimState* mixer2D(const std::string& key, const std::vector<Child2D>& children, bool polar = true);
    // A mixer whose weights the game sets (setChildWeight).
    AnimState* manualMixer(const std::string& key, const std::vector<std::string>& clips);
    // An empty mixer to fill with addClip / addChild (scripts and the
    // editor build mixers this way). `kind` must be one of the mixers.
    AnimState* mixer(AnimState::Kind kind, const std::string& key);
    // Adds a clip as a new child (a linear mixer's threshold, a 2D mixer's
    // point, a manual mixer's weight). Returns its index, -1 if it can't.
    int addClip(AnimState& mixer, int clip, float thresholdOrWeight = 0.0f, glm::vec2 at = glm::vec2(0.0f));
    // Mixers of mixers: any state can be a child. Takes over `child`
    // (it leaves its layer). Returns the child's index.
    int addChild(AnimState& mixer, AnimState& child, float thresholdOrWeight = 0.0f, glm::vec2 at = glm::vec2(0.0f));
    // A custom pose source (a whole kke::Animator, procedural motion).
    AnimState* customState(const std::string& key, AnimState::PoseSource source, float length = 1.0f,
                           AnimState::TravelSource travel = {});
    // Removes a state (and a mixer's children). Pointers to it die.
    void destroy(AnimState& state);
    // How many states the player has.
    size_t stateCount() const;
    // Clip states take their clip's length when made; after the set's clips
    // change length (a trim, kke/AnimEdits.h) this gives them the new one.
    void refreshClipLengths();

    // ---- layers (made on first use)
    AnimLayer& layer(int index);
    // How many layers exist so far.
    int layerCount() const { return static_cast<int>(m_layers.size()); }

    // ---- parameters: named numbers mixers bind to
    void setParameter(const std::string& name, float value);
    // A parameter's value now (0 when it was never set).
    float parameter(const std::string& name) const;
    // Ease toward `value`: moves `rate` of the way per second, exponential
    // (12 = about a fifth of a second to get there). Updates in update().
    void smoothParameter(const std::string& name, float value, float rate = 12.0f);

    // ---- transitions (data)
    // Tools (the editor's Animation panel): every named parameter and its
    // value now, the transitions and the fade rules, as loaded.
    const std::unordered_map<std::string, float>& parameters() const { return m_params; }
    // The transitions, as loaded or added.
    const std::vector<AnimTransition>& transitions() const { return m_transitions; }
    // The fade rules (from one state to another: this fade).
    const std::vector<AnimFadeRule>& fadeRules() const { return m_rules; }
    // Adds a transition, replacing one of the same name (its clip's name when unnamed).
    void addTransition(const AnimTransition& t);
    // A transition by name; null when there is none.
    const AnimTransition* transition(const std::string& name) const;
    // Adds a fade rule: going from one state to another uses this fade.
    void addFadeRule(const AnimFadeRule& rule);
    // JSON: {"transitions": [{"name": "jump", "clip": "Jump_Start", "fade": 0.1,
    //         "mode": "fromStart", "speed": 1.2, "layer": 0, "loop": false,
    //         "events": [{"at": 0.4, "name": "takeoff"}], "end": 0.9}],
    //        "fades": [{"from": "run", "to": "jump", "fade": 0.05}]}
    // Returns false (and says why in `error`) for text that doesn't parse;
    // unknown fields are errors too, so a typo shows.
    [[nodiscard]] bool loadTransitions(const std::string& json, std::string* error = nullptr);

    // ---- running
    float speed = 1.0f;                 // the whole player
    bool eventsWhileFadingOut = false;  // Animancer's RaiseEventsDuringFadeOut
    // Inertialized switches (AnimPlay::inertialize, task 121): every play()
    // that doesn't say otherwise inertializes when `byDefault` is on.
    struct Inertialization {
        bool byDefault = false;
        float halfLife = 0.1f; // seconds for the old motion's offset to halve
    } inertialization;
    // The offset still showing after an inertialized switch (tools, tests).
    const PoseInertializer& inertializer() const { return m_inertia; }
    // Forget a switch in progress (after a teleport): the next pose shows as it is.
    void resetInertialization() { m_inertia.reset(); }
    // Advance time, fades and events, then pose everything. Callbacks run
    // after the pose is made, so a callback that plays something takes
    // effect next update.
    void update(float dt);
    // The pose the last update() made.
    const Pose& pose() const { return m_pose; }
    // Model-space root travel during the last update(), blended from the
    // base layer's states: clips once AnimationSet::extractRootMotion has
    // run, and custom states that report travel (a motion matcher).
    glm::vec3 rootMotion() const { return m_rootDelta; }
    // What the last update() fired, in order (Lua gets these).
    struct Fired { int state; std::string key; std::string name; bool end; };
    // The events fired in the last update().
    const std::vector<Fired>& events() const { return m_fired; }
    // How many times update() ran: a tool reading events() once a frame takes them only when this moved.
    uint64_t updates() const { return m_updates; }

private:
    // A new state of `kind` (reusing a destroyed one's id); a non-empty `key` finds it later.
    AnimState* make(AnimState::Kind kind, const std::string& key);
    // A keyless copy of `s` and its children at the same time and weight: the FromStart copy that fades out, reporting no events.
    AnimState* copyOf(const AnimState& s);
    // Moves `s` onto layer `layer` (out of its old layer or mixer first).
    void attach(AnimState& s, int layer);
    // Takes `s` out of its layer or its mixer.
    void detach(AnimState& s);
    // Moves `s` (and its children) on by dt x its speed; fires the events it passes when `fireEvents`.
    void advance(AnimState& s, float dt, bool fireEvents);
    // A mixer's child weights from its parameter(s), read from the bound player parameters first.
    void computeMix(AnimState& s);
    // The pose of `s` into `out`; `reference` gives the pose an additive layer subtracts (frame 0, or the rest pose). `depth` picks the scratch poses.
    void evaluate(AnimState& s, Pose& out, int depth, bool reference);
    // The root motion `s` made in the last update: a clip's own, a custom state's TravelSource, a mixer's weighted sum.
    glm::vec3 travel(const AnimState& s) const;
    // Puts `s` and its synced children at normalized time `normalized`.
    void syncTo(AnimState& s, float normalized, bool fireEvents);
    // Records the events (and the end event of a top-level state) passed between normalized times `before` and `after`.
    void fireEvents(AnimState& s, float before, float after);
    // The fade time in seconds for playing `to`: `how.fade`, times the clip's length at its speed in a normalized mode.
    float fadeFor(const AnimState& to, const AnimPlay& how) const;
    // Working pose number `i` (made on first use).
    Pose& scratch(size_t i);

    const AnimationSet* m_set;
    std::vector<std::unique_ptr<AnimState>> m_states; // index = id; null = destroyed
    std::vector<int> m_free;
    std::unordered_map<std::string, int> m_keys;
    std::vector<std::unique_ptr<AnimLayer>> m_layers;
    std::unordered_map<std::string, float> m_params;
    // A parameter easing toward `target` (smoothParameter): a bigger `rate` gets there faster.
    struct Smooth { float target, rate; };
    std::unordered_map<std::string, Smooth> m_smooth;
    std::vector<AnimTransition> m_transitions;
    std::vector<AnimFadeRule> m_rules;
    std::vector<Fired> m_fired;
    std::vector<const AnimEvent*> m_passed;
    std::vector<int> m_doomed;
    Pose m_pose, m_layerPose, m_refPose;
    std::deque<Pose> m_scratch; // deque: references stay valid as it grows
    glm::vec3 m_rootDelta{0.0f};
    uint64_t m_updates = 0;
    PoseInertializer m_inertia;
    bool m_inertiaUsed = false; // an inertialized play() happened: the inertializer follows every pose from then on
};

} // namespace kke
