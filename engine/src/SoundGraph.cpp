#include "khy/SoundGraph.h"
#include "khy/Text.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>

namespace khy::sound {

using json = nlohmann::json;

namespace {

constexpr float kPi = 3.14159265358979f;

// ---- the node table ------------------------------------------------------------------------------------------------
constexpr NodeParam kConst[] = { { "value", "The number it gives out, all the time.", 1.0f, -100000.0f, 100000.0f, false } };
constexpr NodeParam kOsc[] = {
    { "freq", "Pitch in Hz (440 is the A above middle C). A link makes the pitch move.", 440.0f, 0.0f, 20000.0f, true },
    { "amp", "Loudness, 0 to 1.", 1.0f, 0.0f, 4.0f, true },
    { "phase", "Where in the wave it starts, 0 to 1.", 0.0f, 0.0f, 1.0f, false },
};
constexpr NodeParam kNoise[] = {
    { "amp", "Loudness, 0 to 1.", 1.0f, 0.0f, 4.0f, true },
    { "seed", "The same seed always gives the same noise.", 1.0f, 1.0f, 100000.0f, false },
};
constexpr NodeParam kEnv[] = {
    { "attack", "Seconds to rise from silence to full.", 0.01f, 0.0f, 10.0f, false },
    { "decay", "Seconds to fall from full to the sustain level.", 0.1f, 0.0f, 10.0f, false },
    { "sustain", "The level it holds at, 0 to 1.", 0.7f, 0.0f, 1.0f, false },
    { "hold", "Seconds it holds the sustain level.", 0.2f, 0.0f, 10.0f, false },
    { "release", "Seconds to fall from the sustain level to silence.", 0.2f, 0.0f, 10.0f, false },
};
constexpr NodeParam kScale[] = {
    { "mul", "Times: what comes in is multiplied by this.", 1.0f, -100000.0f, 100000.0f, true },
    { "add", "Plus: then this is added (an envelope 0..1 with mul 1800, add 300 sweeps 300 to 2100 Hz).", 0.0f, -100000.0f, 100000.0f, true },
};
constexpr NodeParam kGain[] = { { "gain", "Times how loud. A link makes it swell and fade.", 1.0f, 0.0f, 16.0f, true } };
constexpr std::span<const NodeParam> kMix{};
constexpr NodeParam kFilter[] = {
    { "cutoff", "The frequency it cuts at, Hz. A link makes it sweep.", 1000.0f, 20.0f, 20000.0f, true },
    { "q", "How sharp the cut is (0.7 is plain, higher rings).", 0.707f, 0.1f, 20.0f, false },
};
constexpr NodeParam kDelay[] = {
    { "time", "Seconds before the echo.", 0.25f, 0.001f, 4.0f, false },
    { "feedback", "How much of each echo comes back round (0 to 0.95).", 0.4f, 0.0f, 0.95f, false },
    { "mix", "How much echo is added, 0 to 1.", 0.5f, 0.0f, 1.0f, false },
};
constexpr NodeParam kDistort[] = { { "drive", "How hard it is pushed: higher is dirtier.", 4.0f, 0.1f, 100.0f, false } };
constexpr NodeParam kOutput[] = { { "gain", "The master volume.", 1.0f, 0.0f, 4.0f, false } };

const NodeType kTypes[] = {
    { "const", "Number", "A steady number.", kConst, "", "" },
    { "osc", "Oscillator", "A tone: a sine, square, saw or triangle wave.", kOsc, "", "wave: sine,square,saw,triangle" },
    { "noise", "Noise", "Hiss: white (bright), pink (even) or brown (rumble).", kNoise, "", "color: white,pink,brown" },
    { "env", "Envelope", "A shape over time: rise, fall, hold, release. Use it as a gain, or to sweep a pitch or a filter.", kEnv, "", "" },
    { "scale", "Scale", "Multiplies and shifts a signal: turns an envelope 0 to 1 into a range of pitches.", kScale, "in", "" },
    { "gain", "Gain", "Makes a signal louder or quieter.", kGain, "in", "" },
    { "mix", "Mixer", "Adds signals together.", kMix, "in: a list of nodes", "" },
    { "filter", "Filter", "Cuts the highs (lowpass), the lows (highpass) or all but a band.", kFilter, "in", "mode: lowpass,highpass,bandpass" },
    { "delay", "Echo", "Repeats the sound after a time, fading.", kDelay, "in", "" },
    { "distort", "Distortion", "Pushes the sound until it clips softly.", kDistort, "in", "" },
    { "output", "Output", "What you hear. One per graph.", kOutput, "in", "" },
};

const NodeParam* paramOf(const NodeType& t, const std::string& key) {
    for (const NodeParam& p : t.params)
        if (key == p.key) return &p;
    return nullptr;
}

std::string choiceKey(const NodeType& t) {
    const std::string c = t.choice;
    return c.empty() ? std::string() : c.substr(0, c.find(':'));
}

std::vector<std::string> choiceValues(const NodeType& t) {
    std::vector<std::string> out;
    const std::string c = t.choice;
    size_t at = c.find(':');
    if (at == std::string::npos) return out;
    std::string rest = c.substr(at + 1);
    size_t pos = 0;
    while (pos <= rest.size()) {
        const size_t comma = rest.find(',', pos);
        std::string w = rest.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
        while (!w.empty() && w.front() == ' ') w.erase(w.begin());
        if (!w.empty()) out.push_back(w);
        if (comma == std::string::npos) break;
        pos = comma + 1;
    }
    return out;
}

bool wants(const NodeType& t, const std::string& input) {
    const std::string in = t.inputs;
    return in == input || in.rfind(input + ",", 0) == 0 || in.find("," + input) != std::string::npos;
}

bool isList(const NodeType& t) { return std::string(t.inputs).find("list") != std::string::npos; }

// ---- rendering ------------------------------------------------------------------------------------------------------
struct Sig {
    float c = 0.0f;
    const std::vector<float>* v = nullptr;
    float at(size_t i) const { return v ? (*v)[i] : c; }
};

struct Renderer {
    const json& g;
    int sr;
    size_t n;
    std::map<std::string, const json*> nodes;
    std::map<std::string, std::vector<float>> done;

    Renderer(const json& graph, int rate, size_t samples) : g(graph), sr(rate), n(samples) {
        for (const json& node : g["nodes"]) nodes[node["id"].get<std::string>()] = &node;
    }

    const std::vector<float>& signal(const std::string& id) {
        auto it = done.find(id);
        if (it != done.end()) return it->second;
        std::vector<float> out = make(*nodes.at(id));
        return done.emplace(id, std::move(out)).first->second;
    }

    Sig param(const json& node, const char* key, float fallback) {
        Sig s;
        s.c = fallback;
        if (!node.contains(key)) return s;
        const json& v = node[key];
        if (v.is_number()) s.c = v.get<float>();
        else if (v.is_object() && v.contains("from")) s.v = &signal(v["from"].get<std::string>());
        return s;
    }

    Sig input(const json& node, const char* key) {
        Sig s;
        if (node.contains(key) && node[key].is_string()) s.v = &signal(node[key].get<std::string>());
        return s;
    }

    static uint32_t hash(const std::string& s) {
        uint32_t h = 2166136261u;
        for (char ch : s) h = (h ^ uint8_t(ch)) * 16777619u;
        return h;
    }

    std::vector<float> make(const json& node) {
        const std::string type = node["type"].get<std::string>();
        const std::string id = node["id"].get<std::string>();
        std::vector<float> out(n, 0.0f);
        const float dt = 1.0f / float(sr);
        if (type == "const") {
            std::fill(out.begin(), out.end(), node.value("value", 1.0f));
        } else if (type == "osc") {
            const Sig freq = param(node, "freq", 440.0f), amp = param(node, "amp", 1.0f);
            const std::string wave = node.value("wave", std::string("sine"));
            float ph = node.value("phase", 0.0f);
            for (size_t i = 0; i < n; ++i) {
                float s;
                if (wave == "square") s = ph < 0.5f ? 1.0f : -1.0f;
                else if (wave == "saw") s = 2.0f * ph - 1.0f;
                else if (wave == "triangle") s = 4.0f * std::fabs(ph - 0.5f) - 1.0f;
                else s = std::sin(2.0f * kPi * ph);
                out[i] = s * amp.at(i);
                ph += std::max(0.0f, freq.at(i)) * dt;
                ph -= std::floor(ph);
            }
        } else if (type == "noise") {
            const Sig amp = param(node, "amp", 1.0f);
            const std::string color = node.value("color", std::string("white"));
            uint32_t x = hash(id) ^ (uint32_t(node.value("seed", 1)) * 2654435761u);
            if (x == 0) x = 1;
            float b0 = 0, b1 = 0, b2 = 0, brown = 0;
            for (size_t i = 0; i < n; ++i) {
                x ^= x << 13;
                x ^= x >> 17;
                x ^= x << 5;
                const float white = float(x) / 2147483648.0f - 1.0f;
                float s = white;
                if (color == "pink") { // Paul Kellet's economy filter
                    b0 = 0.99765f * b0 + white * 0.0990460f;
                    b1 = 0.96300f * b1 + white * 0.2965164f;
                    b2 = 0.57000f * b2 + white * 1.0526913f;
                    s = (b0 + b1 + b2 + white * 0.1848f) * 0.25f;
                } else if (color == "brown") {
                    brown = (brown + 0.02f * white) / 1.02f;
                    s = brown * 3.5f;
                }
                out[i] = s * amp.at(i);
            }
        } else if (type == "env") {
            const float a = node.value("attack", 0.01f), d = node.value("decay", 0.1f), s = node.value("sustain", 0.7f), h = node.value("hold", 0.2f),
                        r = node.value("release", 0.2f);
            for (size_t i = 0; i < n; ++i) {
                const float t = float(i) * dt;
                float v;
                if (t < a) v = t / a;
                else if (t < a + d) v = 1.0f - (1.0f - s) * ((t - a) / d);
                else if (t < a + d + h) v = s;
                else if (t < a + d + h + r) v = s * (1.0f - (t - a - d - h) / r);
                else v = 0.0f;
                out[i] = v;
            }
        } else if (type == "scale" || type == "gain" || type == "distort" || type == "output") {
            const Sig in = input(node, "in");
            const Sig mul = param(node, type == "scale" ? "mul" : type == "gain" ? "gain" : "gain", 1.0f), add = param(node, "add", 0.0f);
            const float drive = node.value("drive", 4.0f);
            for (size_t i = 0; i < n; ++i) {
                const float x = in.at(i);
                if (type == "scale") out[i] = x * mul.at(i) + add.at(i);
                else if (type == "distort") out[i] = std::tanh(x * drive);
                else out[i] = x * mul.at(i);
            }
        } else if (type == "mix") {
            const json* ins = node.contains("in") ? &node["in"] : nullptr;
            if (ins && ins->is_array()) {
                for (size_t k = 0; k < ins->size(); ++k) {
                    const std::vector<float>& s = signal((*ins)[k].get<std::string>());
                    const float gain = node.contains("gains") && node["gains"].is_array() && k < node["gains"].size() ? node["gains"][k].get<float>() : 1.0f;
                    for (size_t i = 0; i < n; ++i) out[i] += s[i] * gain;
                }
            }
        } else if (type == "filter") {
            const Sig in = input(node, "in"), cutoff = param(node, "cutoff", 1000.0f);
            const float q = std::max(0.1f, node.value("q", 0.707f));
            const std::string mode = node.value("mode", std::string("lowpass"));
            float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
            for (size_t i = 0; i < n; ++i) {
                const float fc = std::clamp(cutoff.at(i), 20.0f, float(sr) * 0.45f);
                const float w = 2.0f * kPi * fc / float(sr), cw = std::cos(w), alpha = std::sin(w) / (2.0f * q);
                float b0, b1, b2;
                if (mode == "highpass") {
                    b0 = (1 + cw) / 2;
                    b1 = -(1 + cw);
                    b2 = (1 + cw) / 2;
                } else if (mode == "bandpass") {
                    b0 = alpha;
                    b1 = 0;
                    b2 = -alpha;
                } else {
                    b0 = (1 - cw) / 2;
                    b1 = 1 - cw;
                    b2 = (1 - cw) / 2;
                }
                const float a0 = 1 + alpha, a1 = -2 * cw, a2 = 1 - alpha;
                const float x0 = in.at(i);
                const float y0 = (b0 * x0 + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2) / a0;
                x2 = x1;
                x1 = x0;
                y2 = y1;
                y1 = y0;
                out[i] = y0;
            }
        } else if (type == "delay") {
            const Sig in = input(node, "in");
            const size_t len = std::max<size_t>(1, size_t(node.value("time", 0.25f) * float(sr)));
            const float feedback = std::clamp(node.value("feedback", 0.4f), 0.0f, 0.95f), wetMix = std::clamp(node.value("mix", 0.5f), 0.0f, 1.0f);
            std::vector<float> line(len, 0.0f);
            size_t head = 0;
            for (size_t i = 0; i < n; ++i) {
                const float delayed = line[head];
                line[head] = in.at(i) + delayed * feedback;
                head = (head + 1) % len;
                out[i] = in.at(i) + delayed * wetMix;
            }
        }
        return out;
    }
};

std::string findOutput(const json& graph) {
    for (const json& node : graph["nodes"])
        if (node.value("type", std::string()) == "output") return node["id"].get<std::string>();
    return std::string();
}

} // namespace

std::span<const NodeType> nodeTypes() { return kTypes; }

const NodeType* nodeType(const std::string& type) {
    for (const NodeType& t : kTypes)
        if (type == t.type) return &t;
    return nullptr;
}

std::string check(const json& graph) {
    if (!graph.is_object()) return "a sound graph is an object with \"nodes\"";
    for (auto it = graph.begin(); it != graph.end(); ++it)
        if (it.key() != "name" && it.key() != "duration" && it.key() != "nodes") return "unknown key '" + it.key() + "' (name, duration, nodes)";
    if (graph.contains("duration") && (!graph["duration"].is_number() || graph["duration"].get<float>() <= 0.0f || graph["duration"].get<float>() > 60.0f))
        return "duration is 0 to 60 seconds";
    if (!graph.contains("nodes") || !graph["nodes"].is_array() || graph["nodes"].empty()) return "\"nodes\" is a list with at least one node";
    std::map<std::string, const json*> byId;
    int outputs = 0;
    for (const json& node : graph["nodes"]) {
        if (!node.is_object() || !node.contains("id") || !node["id"].is_string() || node["id"].get<std::string>().empty()) return "every node needs an \"id\"";
        const std::string id = node["id"].get<std::string>();
        if (byId.count(id)) return "node '" + id + "' is there twice";
        byId[id] = &node;
        if (!node.contains("type") || !node["type"].is_string()) return "node '" + id + "': needs a \"type\"";
        const NodeType* t = nodeType(node["type"].get<std::string>());
        if (!t) return "node '" + id + "': unknown type '" + node["type"].get<std::string>() + "'";
        if (node["type"] == "output") ++outputs;
        for (auto it = node.begin(); it != node.end(); ++it) {
            const std::string& k = it.key();
            if (k == "id" || k == "type" || k == "x" || k == "y") continue; // x and y: where the editor drew it
            if (const NodeParam* p = paramOf(*t, k)) {
                const json& v = it.value();
                if (v.is_number()) {
                    if (v.get<float>() < p->min || v.get<float>() > p->max) return "node '" + id + "': " + k + " is " + khy::floatText(double(p->min)) + " to " + khy::floatText(double(p->max));
                } else if (p->signal && v.is_object() && v.size() == 1 && v.contains("from") && v["from"].is_string()) {
                    // a link: checked below
                } else {
                    return "node '" + id + "': " + k + (p->signal ? " is a number or { \"from\": node }" : " is a number");
                }
                continue;
            }
            if (wants(*t, k)) continue;
            if (k == choiceKey(*t) && !choiceKey(*t).empty()) {
                const std::vector<std::string> values = choiceValues(*t);
                if (!it.value().is_string() || std::find(values.begin(), values.end(), it.value().get<std::string>()) == values.end()) return "node '" + id + "': " + k + " is one of " + std::string(t->choice).substr(std::string(t->choice).find(':') + 2);
                continue;
            }
            if (k == "gains" && std::string(t->type) == "mix") continue;
            if (std::string(t->type) == "mix" && k == "in") continue;
            return "node '" + id + "': unknown setting '" + k + "'";
        }
    }
    if (outputs == 0) return "no output node (add an Output)";
    if (outputs > 1) return "more than one output node";
    // links
    std::map<std::string, std::vector<std::string>> edges;
    for (const json& node : graph["nodes"]) {
        const std::string id = node["id"].get<std::string>();
        const NodeType& t = *nodeType(node["type"].get<std::string>());
        auto add = [&](const std::string& from, const char* what) -> std::string {
            if (!byId.count(from)) return "node '" + id + "': " + what + " links to '" + from + "', which is not a node";
            if (std::string(byId[from]->at("type")) == "output") return "node '" + id + "': " + what + " links to the output";
            edges[id].push_back(from);
            return std::string();
        };
        for (auto it = node.begin(); it != node.end(); ++it) {
            if (it.value().is_object() && it.value().contains("from"))
                if (std::string e = add(it.value()["from"].get<std::string>(), it.key().c_str()); !e.empty()) return e;
            if (it.key() == "in") {
                if (isList(t)) {
                    if (!it.value().is_array()) return "node '" + id + "': in is a list of node ids";
                    for (const json& s : it.value()) {
                        if (!s.is_string()) return "node '" + id + "': in is a list of node ids";
                        if (std::string e = add(s.get<std::string>(), "in"); !e.empty()) return e;
                    }
                } else {
                    if (!it.value().is_string()) return "node '" + id + "': in is a node id";
                    if (std::string e = add(it.value().get<std::string>(), "in"); !e.empty()) return e;
                }
            }
        }
        if (std::string(t.type) != "const" && std::string(t.type) != "osc" && std::string(t.type) != "noise" && std::string(t.type) != "env" && !isList(t) &&
            !node.contains("in"))
            return "node '" + id + "': needs an input (\"in\")";
    }
    std::map<std::string, int> state; // 1 visiting, 2 done
    std::function<std::string(const std::string&)> visit = [&](const std::string& id) -> std::string {
        state[id] = 1;
        for (const std::string& next : edges[id]) {
            if (state[next] == 1) return "the links make a loop through '" + next + "'";
            if (state[next] == 0)
                if (std::string e = visit(next); !e.empty()) return e;
        }
        state[id] = 2;
        return std::string();
    };
    for (const auto& [id, node] : byId)
        if (state[id] == 0)
            if (std::string e = visit(id); !e.empty()) return e;
    return std::string();
}

SoundBuffer render(const json& graph, int sampleRate, float duration, std::string* error) {
    SoundBuffer out;
    out.sampleRate = sampleRate;
    if (std::string e = check(graph); !e.empty()) {
        if (error) *error = e;
        return out;
    }
    const float seconds = duration > 0.0f ? duration : graph.value("duration", 1.0f);
    const size_t n = size_t(seconds * float(sampleRate));
    Renderer r(graph, sampleRate, n);
    const std::vector<float>& s = r.signal(findOutput(graph));
    out.samples = s;
    // A soft limit: untouched up to 0.8, then curving to 1.
    for (float& x : out.samples) {
        const float a = std::fabs(x);
        if (a > 0.8f) x = (x < 0 ? -1.0f : 1.0f) * (0.8f + 0.2f * std::tanh((a - 0.8f) / 0.2f));
    }
    out.name = graph.value("name", std::string());
    return out;
}

json newGraph(const std::string& name) {
    return json{ { "name", name },
                 { "duration", 0.6 },
                 { "nodes", json::array({ { { "id", "tone" }, { "type", "osc" }, { "wave", "triangle" }, { "freq", 330 }, { "amp", 0.6 } },
                                          { { "id", "shape" }, { "type", "env" }, { "attack", 0.005 }, { "decay", 0.3 }, { "sustain", 0.0 }, { "hold", 0.0 }, { "release", 0.1 } },
                                          { { "id", "amp" }, { "type", "gain" }, { "in", "tone" }, { "gain", { { "from", "shape" } } } },
                                          { { "id", "out" }, { "type", "output" }, { "in", "amp" }, { "gain", 0.8 } } }) } };
}

} // namespace khy::sound
