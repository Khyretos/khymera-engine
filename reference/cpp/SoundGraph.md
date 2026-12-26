# khy/SoundGraph.h

SoundGraph: a sound built from nodes, saved as data and played by the audio mixer (task 158-38, docs/SOUND_GRAPH.md). Oscillators, noise, envelopes, filters, delays and mixers joined by links, in the way of Unreal's MetaSounds, rendered to a mono khy::SoundBuffer the mixer plays like any other sound. The graph is a JSON file (usually sounds/<name>.sound.json):

- `struct NodeParam`: One setting of a node, for the editor: its key, what it means and its range.
- `struct NodeType`: One kind of node.
- `std::span<const NodeType> nodeTypes()`: Every node a sound graph can hold.
- `const NodeType* nodeType(const std::string& type)`: The node called `type`, or null.
- `std::string check(const nlohmann::json& graph)`: "" when the graph is sound to render, else the first problem ("node 'tone': no node 'pitch'", "the links make a loop through 'a'", "no output node").
- `SoundBuffer render(const nlohmann::json& graph, int sampleRate = 48000, float duration = 0.0f, std::string* error = nullptr)`: Renders the graph at `sampleRate`. `duration` (seconds) overrides the graph's own when > 0. A graph that does not check gives an empty buffer and the reason in `error`. The result peaks at most 1 (a soft limit on the output node).
- `nlohmann::json newGraph(const std::string& name)`: A graph to start from: a short plucked tone.
