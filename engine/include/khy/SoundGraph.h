#pragma once
// SoundGraph: a sound built from nodes, saved as data and played by the audio mixer (task 158-38, docs/SOUND_GRAPH.md).
// Oscillators, noise, envelopes, filters, delays and mixers joined by links, in the way of Unreal's MetaSounds, rendered
// to a mono khy::SoundBuffer the mixer plays like any other sound. The graph is a JSON file (usually sounds/<name>.sound.json):
//
//   { "name": "laser", "duration": 0.6,
//     "nodes": [
//       { "id": "sweep", "type": "env", "attack": 0.0, "decay": 0.5, "sustain": 0.0, "release": 0.05, "hold": 0.0 },
//       { "id": "pitch", "type": "scale", "in": "sweep", "mul": 1800, "add": 300 },
//       { "id": "tone",  "type": "osc", "wave": "saw", "freq": { "from": "pitch" }, "amp": 0.5 },
//       { "id": "amp",   "type": "gain", "in": "tone", "gain": { "from": "sweep" } },
//       { "id": "out",   "type": "output", "in": "amp", "gain": 0.8 } ] }
//
// Any number setting is either a number or { "from": "<node>" } (that node's signal, sample by sample), so an envelope
// can sweep a pitch or an oscillator can wobble a filter. Rendering is offline and deterministic (noise is seeded), so the
// same graph always makes the same sound. No ImGui and no audio device here: tested by itself (tests/test_sound_graph.cpp).
#include "khy/AudioMixer.h"

#include <nlohmann/json.hpp>

#include <span>
#include <string>
#include <vector>

namespace khy::sound {

// One setting of a node, for the editor: its key, what it means and its range.
struct NodeParam {
    const char* key;
    const char* tip;
    float fallback, min, max;
    bool signal;        // may be { "from": node } as well as a number
};
// One kind of node.
struct NodeType {
    const char* type;
    const char* label;
    const char* tip;
    std::span<const NodeParam> params;
    const char* inputs; // names of its signal inputs ("in", "in,gain", "mix: a list")
    const char* choice; // a word setting: "wave: sine,square,saw,triangle" ("" none)
};
// Every node a sound graph can hold.
std::span<const NodeType> nodeTypes();
// The node called `type`, or null.
const NodeType* nodeType(const std::string& type);

// "" when the graph is sound to render, else the first problem ("node 'tone': no node 'pitch'", "the links make a loop through
// 'a'", "no output node").
std::string check(const nlohmann::json& graph);

// Renders the graph at `sampleRate`. `duration` (seconds) overrides the graph's own when > 0. A graph that does not check gives
// an empty buffer and the reason in `error`. The result peaks at most 1 (a soft limit on the output node).
SoundBuffer render(const nlohmann::json& graph, int sampleRate = 48000, float duration = 0.0f, std::string* error = nullptr);

// A graph to start from: a short plucked tone.
nlohmann::json newGraph(const std::string& name);

} // namespace khy::sound
