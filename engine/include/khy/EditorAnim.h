#pragma once
// EditorAnim: the editor's Animation panel without the drawing
// (docs/EDITOR.md "The Animation panel"). What a live AnimPlayer is doing,
// as rows to draw: its layers, their states, mixer children under their
// mixer, each with its weight, time and events; where a mixer's children
// and parameter sit on its axis or plane; the events it fired, newest last.
// No ImGui here, so it is tested by itself (tests/test_editor_anim.cpp).
#include "khy/AnimPlayer.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <deque>
#include <string>
#include <vector>

namespace khy::editor {

// One line of the panel's tree: a layer's state, or a mixer's child under it.
struct AnimRow {
    int state = -1;            // AnimState::id(), the key for picking it
    int layer = 0;
    int depth = 0;             // 0: the layer's own state; 1, 2...: inside a mixer
    int parent = -1;           // the mixer's state id (depth > 0)
    std::string label;         // the key, or the clip's name when it has no key
    std::string clip;          // its clip's name ("" for mixers and custom states)
    AnimState::Kind kind = AnimState::Kind::Clip;
    float weight = 0.0f;       // its own weight (top level: the layer's fade)
    float target = 0.0f;       // where that weight is going
    bool fading = false;
    float mix = 1.0f;          // inside a mixer: its share this update; top level: 1
    float shows = 0.0f;        // how much of it is in the pose: weight x mix x the mixers above x layer weight
    bool current = false;      // the layer's current state
    bool playing = false;
    bool loop = true;
    bool copy = false;         // a FromStart copy fading out
    bool finished = false;
    float time = 0.0f, normalized = 0.0f, length = 0.0f, speed = 1.0f;
    std::vector<float> events; // where its events sit, 0..1 of the clip
    std::vector<std::string> eventNames;
    float endTime = 1.0f;
    int children = 0;
    float threshold = 0.0f;    // inside a linear mixer: where it sits on the axis
    glm::vec2 at{ 0.0f };      // inside a 2D mixer: where it sits on the plane
    std::string parameter;     // mixers: the player parameter(s) it follows ("speed", "x, y")
};

// One row of the layers list: its index, weight and whether it adds on.
struct AnimLayerRow {
    int index = 0;
    float weight = 1.0f;
    bool additive = false;
    bool masked = false;       // a mask leaves bones out
    float speed = 1.0f;
    int current = -1;          // its current state's id (-1: none)
    size_t states = 0;
};

// Layer i's rows follow each other; a mixer's children come right under it
// (deepest last). layer() never makes layers here: only the ones there.
// Last, with layer -1, the states made but never played (what the game is
// ready to play: its jump, its fall...).
std::vector<AnimLayerRow> animLayers(AnimPlayer& player);
// The panel's tree rows in the same order: each layer's states with their mixers' children under them, then the
// states made but never played (layer -1).
std::vector<AnimRow> animRows(AnimPlayer& player);
// "Clip", "1D mixer", "2D mixer", "Manual mixer", "Custom".
const char* animKindName(AnimState::Kind kind);

// A 1D mixer's axis: every threshold and the parameter fit, with a little room each end.
struct AxisRange {
    float lo = 0.0f, hi = 1.0f;
    float at(float v) const { return hi > lo ? (v - lo) / (hi - lo) : 0.5f; } // 0..1 across
    float value(float t) const { return lo + t * (hi - lo); } // back from 0..1 across to the axis
};
// The range of a mixer's axis around a parameter.
AxisRange mixerAxis(const std::vector<float>& thresholds, float parameter);

// A 2D mixer's plane: a square around every point and the parameter (around 0 when polar).
struct PlaneRange {
    glm::vec2 lo{ -1.0f }, hi{ 1.0f };
    glm::vec2 at(glm::vec2 v) const;    // 0..1 across, 0..1 up
    glm::vec2 value(glm::vec2 t) const; // back from 0..1 across and up to the plane
};
// The range of a mixer's plane around a parameter.
PlaneRange mixerPlane(const std::vector<glm::vec2>& points, glm::vec2 parameter, bool polar);

// The clips of a set whose names have every word of `query` in them (any case), by name. The name is the part after a
// rig's "Armature|", as the lists show it.
std::vector<int> findClips(const AnimationSet& set, const std::string& query);

// The events players fired, newest last, at most `capacity`.
class AnimEventLog {
public:
    // One fired event: when, which state, its key and name.
    struct Entry {
        double time = 0.0;     // the log's own clock (seconds it was fed)
        int state = -1;
        std::string key, name;
        bool end = false;      // the state's end (onEnd), not a named event
    };
    // Keeps the newest `capacity` events.
    explicit AnimEventLog(size_t capacity = 200) : m_capacity(capacity) {}
    // Takes this update's events (call once a frame with that frame's dt).
    void feed(const std::vector<AnimPlayer::Fired>& fired, double dt);
    void clear() { m_entries.clear(); }                              // forgets the events (the clock runs on)
    const std::deque<Entry>& entries() const { return m_entries; }   // oldest first
    double now() const { return m_now; }                              // the log's clock: every dt fed so far

private:
    size_t m_capacity;
    double m_now = 0.0;
    std::deque<Entry> m_entries;
};

} // namespace khy::editor
