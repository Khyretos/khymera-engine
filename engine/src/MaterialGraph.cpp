// Material graph (task 220b, khy/MaterialGraph.h, docs/MATERIAL_GRAPH.md): node types, check, bake, files.
// Credit: see khy/MaterialGraph.h (Learned from: Perlin 2002, Worley 1996, Quilez, Jarzynski & Olano 2020, Sobel 1968).
#include "khy/Parse.h"
#include "khy/Isolation.h"
#include "khy/MaterialGraph.h"

#include <nlohmann/json.hpp>
#include <stb_image_write.h>

#include <utility>
#include <algorithm>
#include <array>
#include <system_error>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <sstream>

namespace khy::matgraph {

namespace {

constexpr const char* N = api_type::Number;
constexpr const char* C = api_type::Vec; // a colour: red green blue, 0..1
constexpr const char* T = api_type::Text;

NodeDef node(const char* type, const char* title, const char* category, const char* doc, std::vector<PinDef> in, std::vector<PinDef> out) {
    NodeDef d;
    d.type = type;
    d.title = title;
    d.category = category;
    d.doc = doc;
    d.kind = NodeDef::Kind::Value;
    d.inputs = std::move(in);
    d.outputs = std::move(out);
    return d;
}

// The texture coordinate pins every pattern has: unlinked (or "auto"), the texel's own (u, v).
PinDef uPin() { return { "u", N, "U", "auto" }; }
PinDef vPin() { return { "v", N, "V", "auto" }; }

std::vector<NodeDef> makeNodes() {
    std::vector<NodeDef> n;
    n.push_back(node("mat:output", "Material", "Material",
                     "What the surface is: its colour, how rough and how metal, its height (the normal map comes from its slope), "
                     "how strong that bump is, the light it gives off, and the 220 material it is made of (brick, steel, wood ...).",
                     { { "color", C, "Colour", "0.8 0.8 0.8" },
                       { "roughness", N, "Roughness", "0.8" },
                       { "metallic", N, "Metallic", "0" },
                       { "height", N, "Height", "0" },
                       { "bump", N, "Bump strength", "1" },
                       { "emission", C, "Glow", "0 0 0" },
                       { "physical", T, "Made of", "none" } },
                     {}));
    n.push_back(node("mat:color", "Colour", "Values", "One colour (red green blue, 0 to 1, or #rrggbb).", { { "value", C, "Colour", "1 1 1" } },
                     { { "color", C, "Colour", "" } }));
    n.push_back(node("mat:number", "Number", "Values", "One number.", { { "value", N, "Value", "0.5" } }, { { "value", N, "Value", "" } }));
    n.push_back(node("mat:uv", "Texture coordinates", "Values",
                     "Where the texel is on the image, 0 to 1 across, times the scale. Whole-number scales keep patterns tiling.",
                     { { "scaleU", N, "Scale U", "1" }, { "scaleV", N, "Scale V", "1" } }, { { "u", N, "U", "" }, { "v", N, "V", "" } }));
    n.push_back(node("mat:noise", "Noise", "Patterns",
                     "Smooth random hills and dips, 0 to 1 (gradient noise, Perlin 2002), with finer layers on top (octaves). "
                     "Scale is how many bumps across; it tiles.",
                     { { "scale", N, "Scale", "8" }, { "octaves", N, "Octaves", "4" }, { "seed", N, "Seed", "1" }, uPin(), vPin() },
                     { { "value", N, "Value", "" } }));
    n.push_back(node("mat:cells", "Cells", "Patterns",
                     "Cells round random points (Worley 1996): distance to the nearest point, a random number per cell, and how near "
                     "the border between two cells is. Stones, scales, cracks. Tiles.",
                     { { "scale", N, "Scale", "8" }, { "jitter", N, "Randomness", "1" }, { "seed", N, "Seed", "1" }, uPin(), vPin() },
                     { { "distance", N, "Distance", "" }, { "cell", N, "Cell", "" }, { "edge", N, "Edge", "" } }));
    n.push_back(node("mat:bricks", "Bricks", "Patterns",
                     "Rows of bricks: 1 on a brick and 0 in the mortar, a random number per brick, and a bevel that rises from the "
                     "mortar to the brick's face. Every other row shifts by Offset. Tiles.",
                     { { "rows", N, "Rows", "8" },
                       { "columns", N, "Columns", "4" },
                       { "mortar", N, "Mortar", "0.06" },
                       { "offset", N, "Offset", "0.5" },
                       uPin(),
                       vPin() },
                     { { "mask", N, "Brick", "" }, { "cell", N, "Brick number", "" }, { "bevel", N, "Bevel", "" } }));
    n.push_back(node("mat:checker", "Checker", "Patterns", "Squares, 1 and 0 in turn; Count across. Tiles.",
                     { { "count", N, "Count", "8" }, uPin(), vPin() }, { { "value", N, "Value", "" } }));
    n.push_back(node("mat:ramp", "Colour ramp", "Colour", "A colour between Low and High picked by a number 0 to 1.",
                     { { "t", N, "Position", "0.5" }, { "low", C, "Low", "0 0 0" }, { "high", C, "High", "1 1 1" } }, { { "color", C, "Colour", "" } }));
    n.push_back(node("mat:mix", "Mix colours", "Colour", "A and B mixed: 0 is all A, 1 all B.",
                     { { "a", C, "A", "0 0 0" }, { "b", C, "B", "1 1 1" }, { "t", N, "Mix", "0.5" } }, { { "color", C, "Colour", "" } }));
    n.push_back(node("mat:tint", "Brighten", "Colour", "A colour times a number (0.5 is half as bright).",
                     { { "color", C, "Colour", "1 1 1" }, { "factor", N, "Times", "1" } }, { { "color", C, "Colour", "" } }));
    n.push_back(node("mat:grey", "Grey", "Colour", "A number as a grey colour.", { { "value", N, "Value", "0.5" } },
                     { { "color", C, "Colour", "" } }));
    n.push_back(node("mat:math", "Maths", "Maths", "A and B: add, subtract, multiply, divide, min, max or power.",
                     { { "op", T, "Op", "multiply" }, { "a", N, "A", "1" }, { "b", N, "B", "1" } }, { { "value", N, "Value", "" } }));
    n.push_back(node("mat:remap", "Remap", "Maths",
                     "Low becomes 0 and High becomes 1, smoothly in between, clamped. Sharpens a pattern into areas.",
                     { { "value", N, "Value", "0.5" }, { "low", N, "Low", "0" }, { "high", N, "High", "1" } }, { { "value", N, "Value", "" } }));
    n.push_back(node("mat:invert", "Invert", "Maths", "1 minus the number.", { { "value", N, "Value", "0" } }, { { "value", N, "Value", "" } }));
    return n;
}

// ---------------------------------------------------------------- patterns

uint32_t pcg(uint32_t v) {
    const uint32_t state = v * 747796405u + 2891336453u;
    const uint32_t word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}
uint32_t hash3(int x, int y, uint32_t seed) { return pcg(uint32_t(x) + pcg(uint32_t(y) + pcg(seed))); }
float unit(uint32_t h) { return float(h) * (1.0f / 4294967296.0f); }
int wrap(int i, int period) { return ((i % period) + period) % period; }
int periodOf(float scale) { return std::max(1, int(std::lround(scale))); }

// Gradient noise on a lattice that wraps every `period` cells: -1..1 roughly.
float gradient(float x, float y, int period, uint32_t seed) {
    const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    const float fx = x - float(x0), fy = y - float(y0);
    auto dot = [&](int cx, int cy, float dx, float dy) {
        const float a = unit(hash3(wrap(cx, period), wrap(cy, period), seed)) * 6.2831853f;
        return std::cos(a) * dx + std::sin(a) * dy;
    };
    auto fade = [](float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }; // Perlin 2002
    const float u = fade(fx), v = fade(fy);
    const float a = dot(x0, y0, fx, fy), b = dot(x0 + 1, y0, fx - 1.0f, fy);
    const float c = dot(x0, y0 + 1, fx, fy - 1.0f), d = dot(x0 + 1, y0 + 1, fx - 1.0f, fy - 1.0f);
    return (a + (b - a) * u) + ((c + (d - c) * u) - (a + (b - a) * u)) * v;
}

float noise(float u, float v, float scale, float octaves, float seed) {
    const int period = periodOf(scale);
    const int layers = std::clamp(int(std::lround(octaves)), 1, 8);
    float sum = 0.0f, amp = 1.0f, total = 0.0f;
    for (int o = 0; o < layers; ++o) {
        const int p = period << o; // twice as fine, still a whole number of cells across: it tiles
        sum += gradient(u * float(p), v * float(p), p, uint32_t(seed) * 131u + uint32_t(o)) * amp;
        total += amp;
        amp *= 0.5f;
    }
    return std::clamp(sum / total * 0.75f + 0.5f, 0.0f, 1.0f);
}

std::array<float, 3> cells(float u, float v, float scale, float jitter, float seed) {
    const int period = periodOf(scale);
    const float x = u * float(period), y = v * float(period);
    const int cx = int(std::floor(x)), cy = int(std::floor(y));
    float f1 = 1e9f, f2 = 1e9f;
    uint32_t nearest = 0;
    const float j = std::clamp(jitter, 0.0f, 1.0f);
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            const int gx = cx + dx, gy = cy + dy;
            const uint32_t h = hash3(wrap(gx, period), wrap(gy, period), uint32_t(seed) * 977u + 7u);
            const float px = float(gx) + 0.5f + (unit(h) - 0.5f) * j, py = float(gy) + 0.5f + (unit(pcg(h)) - 0.5f) * j;
            const float d = std::sqrt((px - x) * (px - x) + (py - y) * (py - y));
            if (d < f1) {
                f2 = f1;
                f1 = d;
                nearest = h;
            } else if (d < f2) {
                f2 = d;
            }
        }
    return { std::clamp(f1, 0.0f, 1.0f), unit(pcg(nearest + 1u)), std::clamp(1.0f - (f2 - f1) * 4.0f, 0.0f, 1.0f) };
}

std::array<float, 3> bricks(float u, float v, float rows, float columns, float mortar, float offset) {
    const int r = periodOf(rows), c = periodOf(columns);
    const float y = v * float(r);
    const int row = int(std::floor(y));
    const float shift = (wrap(row, r) % 2 == 1) ? offset : 0.0f;
    const float x = u * float(c) + shift;
    const int col = int(std::floor(x));
    const float fx = x - float(col), fy = y - float(row);
    // Mortar in brick heights both ways, so the joints are equally wide: a brick is c/r times wider than tall.
    const float aspect = float(r) / float(c);
    const float edge = std::min(std::min(fx, 1.0f - fx) / std::max(aspect, 1e-4f), std::min(fy, 1.0f - fy));
    const float m = std::max(mortar, 1e-4f) * 0.5f;
    const float mask = edge > m ? 1.0f : 0.0f;
    const float bevel = std::clamp((edge - m) / (m * 1.5f), 0.0f, 1.0f);
    return { mask, unit(hash3(wrap(col, c), wrap(row, r), 4242u)), bevel };
}

// ---------------------------------------------------------------- compiled graph

using V = glm::vec3;

enum class Op : uint8_t { Output, Color, Number, Uv, Noise, Cells, Bricks, Checker, Ramp, Mix, Tint, Grey, Math, Remap, Invert };

struct Input {
    int reg = -1;   // a register, else
    V constant{ 0.0f };
    int texel = 0;  // 1: the texel's u, 2: its v (an unlinked u/v pin)
};

struct Step {
    Op op = Op::Output;
    std::vector<Input> in;
    int out = 0;     // first register it writes
    int mathOp = 0;  // Maths: which
};

struct Program {
    std::vector<Step> steps;
    int registers = 0;
    std::array<Input, 6> output{}; // colour, roughness, metallic, height, bump, emission
    std::string physical;
    std::vector<GraphIssue> issues;
    bool ok() const {
        for (const GraphIssue& i : issues)
            if (i.error) return false;
        return true;
    }
};

const std::map<std::string, Op>& ops() {
    static const std::map<std::string, Op> m = { { "mat:output", Op::Output }, { "mat:color", Op::Color },     { "mat:number", Op::Number },
                                                 { "mat:uv", Op::Uv },         { "mat:noise", Op::Noise },     { "mat:cells", Op::Cells },
                                                 { "mat:bricks", Op::Bricks }, { "mat:checker", Op::Checker }, { "mat:ramp", Op::Ramp },
                                                 { "mat:mix", Op::Mix },       { "mat:tint", Op::Tint },       { "mat:grey", Op::Grey },
                                                 { "mat:math", Op::Math },     { "mat:remap", Op::Remap },     { "mat:invert", Op::Invert } };
    return m;
}

const char* kMathOps[] = { "add", "subtract", "multiply", "divide", "min", "max", "power" };

bool parseNumber(const std::string& text, float& out) {
    std::istringstream s(text);
    double d = 0.0;
    if (!(s >> d)) return false;
    std::string rest;
    if (s >> rest) return false;
    if (!std::isfinite(d)) return false;
    out = float(d);
    return true;
}

bool parseColor(const std::string& text, V& out) {
    if (!text.empty() && text[0] == '#' && text.size() == 7) {
        int r = 0, g = 0, b = 0;
        if (!parseHexColor(text, r, g, b)) return false;
        out = V(float(r), float(g), float(b)) / 255.0f;
        return true;
    }
    std::string t = text;
    std::replace(t.begin(), t.end(), ',', ' ');
    std::istringstream s(t);
    float r = 0, g = 0, b = 0;
    if (!(s >> r)) return false;
    if (!(s >> g)) { // one number: a grey
        out = V(r);
        return std::isfinite(r);
    }
    if (!(s >> b)) return false;
    std::string rest;
    if (s >> rest) return false;
    out = V(r, g, b);
    return std::isfinite(r) && std::isfinite(g) && std::isfinite(b);
}

Program compile(const NodeGraph& graph) {
    Program p;
    const NodeLibrary& lib = library();
    auto issue = [&](int node, const std::string& pin, const std::string& code, const std::string& message, bool error = true) {
        GraphIssue i;
        i.node = node;
        i.pin = pin;
        i.code = code;
        i.message = message;
        i.error = error;
        p.issues.push_back(std::move(i));
    };
    const GraphNode* out = nullptr;
    for (const GraphNode& n : graph.nodes) {
        if (!lib.find(n.type)) {
            issue(n.id, "", "M002", "\"" + n.type + "\" is not a material node");
            continue;
        }
        if (n.type == "mat:output") {
            if (out) issue(n.id, "", "M003", "a material has one Material output; this is a second one");
            else out = &n;
        }
    }
    if (!out) {
        issue(0, "", "M001", "no Material output: add one and wire the colour into it");
        return p;
    }
    // Each node's registers, made on the way down from the output; a node met again while it is being made is a loop.
    std::map<int, int> made;   // node id -> first register
    std::set<int> making;
    std::function<int(const GraphNode&)> build = [&](const GraphNode& n) -> int {
        if (auto it = made.find(n.id); it != made.end()) return it->second;
        if (!making.insert(n.id).second) {
            issue(n.id, "", "M004", "this node feeds itself (a loop): a material graph flows one way");
            return -1;
        }
        const NodeDef* def = lib.find(n.type);
        Step s;
        s.op = ops().at(n.type);
        for (const PinDef& pin : def->inputs) {
            Input in;
            if (const GraphLink* l = graph.linkInto(n.id, pin.name)) {
                const GraphNode* from = graph.find(l->fromNode);
                const NodeDef* fromDef = from ? lib.find(from->type) : nullptr;
                int index = -1;
                if (fromDef)
                    for (size_t k = 0; k < fromDef->outputs.size(); ++k)
                        if (fromDef->outputs[k].name == l->fromPin) index = int(k);
                if (!from || index < 0) {
                    issue(n.id, pin.name, "M005", "wired from a pin that isn't there");
                } else {
                    const int base = build(*from);
                    if (base >= 0) in.reg = base + index;
                }
            } else {
                auto v = n.values.find(pin.name);
                const std::string text = v != n.values.end() && !v->second.empty() ? v->second : pin.fallback;
                if (pin.type == T) {
                    if (s.op == Op::Math) {
                        const auto it = std::find_if(std::begin(kMathOps), std::end(kMathOps), [&](const char* o) { return text == o; });
                        if (it == std::end(kMathOps)) issue(n.id, pin.name, "M007", "\"" + text + "\" is not an op: add, subtract, multiply, divide, min, max or power");
                        else s.mathOp = int(it - std::begin(kMathOps));
                    } else if (s.op == Op::Output && pin.name == "physical") {
                        p.physical = text == "none" ? std::string() : text;
                    }
                } else if ((text.empty() || text == "auto") && (pin.name == "u" || pin.name == "v")) {
                    in.texel = pin.name == "u" ? 1 : 2;
                } else if (pin.type == C) {
                    if (!parseColor(text, in.constant)) issue(n.id, pin.name, "M006", "\"" + text + "\" is not a colour (three numbers 0 to 1, or #rrggbb)");
                } else {
                    float f = 0.0f;
                    if (!parseNumber(text, f)) issue(n.id, pin.name, "M006", "\"" + text + "\" is not a number");
                    in.constant = V(f);
                }
            }
            s.in.push_back(in);
        }
        making.erase(n.id);
        s.out = p.registers;
        p.registers += std::max<int>(1, int(def->outputs.size()));
        made[n.id] = s.out;
        if (s.op != Op::Output) p.steps.push_back(std::move(s));
        else
            for (size_t k = 0; k < p.output.size() && k < s.in.size(); ++k) p.output[k] = s.in[k];
        return made[n.id];
    };
    build(*out);
    // Nodes nothing reaches: a hint, so a half-built graph still bakes.
    for (const GraphNode& n : graph.nodes)
        if (lib.find(n.type) && !made.count(n.id))
            issue(n.id, "", "M008", "not wired into the Material output: it changes nothing yet", false);
    return p;
}

struct Texel {
    V color{ 0.0f }, emission{ 0.0f };
    float roughness = 0.0f, metallic = 0.0f, height = 0.0f, bump = 1.0f;
};

Texel run(const Program& p, std::vector<V>& reg, float u, float v) {
    auto get = [&](const Input& in) -> V {
        if (in.reg >= 0) return reg[size_t(in.reg)];
        if (in.texel == 1) return V(u);
        if (in.texel == 2) return V(v);
        return in.constant;
    };
    for (const Step& s : p.steps) {
        V* o = &reg[size_t(s.out)];
        auto x = [&](size_t i) { return get(s.in[i]).x; };
        switch (s.op) {
        case Op::Color:
        case Op::Number: o[0] = get(s.in[0]); break;
        case Op::Uv:
            o[0] = V(u * x(0));
            o[1] = V(v * x(1));
            break;
        case Op::Noise: o[0] = V(noise(x(3), x(4), x(0), x(1), x(2))); break;
        case Op::Cells: {
            const auto c = cells(x(3), x(4), x(0), x(1), x(2));
            o[0] = V(c[0]);
            o[1] = V(c[1]);
            o[2] = V(c[2]);
            break;
        }
        case Op::Bricks: {
            const auto b = bricks(x(4), x(5), x(0), x(1), x(2), x(3));
            o[0] = V(b[0]);
            o[1] = V(b[1]);
            o[2] = V(b[2]);
            break;
        }
        case Op::Checker: {
            const int n = periodOf(x(0));
            const int cx = int(std::floor(x(1) * float(n))), cy = int(std::floor(x(2) * float(n)));
            o[0] = V(float((cx + cy) & 1));
            break;
        }
        case Op::Ramp: o[0] = glm::mix(get(s.in[1]), get(s.in[2]), std::clamp(x(0), 0.0f, 1.0f)); break;
        case Op::Mix: o[0] = glm::mix(get(s.in[0]), get(s.in[1]), std::clamp(x(2), 0.0f, 1.0f)); break;
        case Op::Tint: o[0] = get(s.in[0]) * x(1); break;
        case Op::Grey: o[0] = V(x(0)); break;
        case Op::Math: {
            const float a = x(1), b = x(2);
            float r = 0.0f;
            switch (s.mathOp) {
            case 0: r = a + b; break;
            case 1: r = a - b; break;
            case 2: r = a * b; break;
            case 3: r = std::abs(b) > 1e-6f ? a / b : 0.0f; break;
            case 4: r = std::min(a, b); break;
            case 5: r = std::max(a, b); break;
            default: r = std::pow(std::max(a, 0.0f), b); break;
            }
            o[0] = V(std::isfinite(r) ? r : 0.0f);
            break;
        }
        case Op::Remap: {
            const float lo = x(1), hi = x(2);
            const float t = std::clamp((x(0) - lo) / (std::abs(hi - lo) > 1e-6f ? hi - lo : 1e-6f), 0.0f, 1.0f);
            o[0] = V(t * t * (3.0f - 2.0f * t));
            break;
        }
        case Op::Invert: o[0] = V(1.0f - x(0)); break;
        case Op::Output: break;
        }
    }
    Texel t;
    t.color = glm::clamp(get(p.output[0]), V(0.0f), V(1.0f));
    t.roughness = std::clamp(get(p.output[1]).x, 0.0f, 1.0f);
    t.metallic = std::clamp(get(p.output[2]).x, 0.0f, 1.0f);
    t.height = get(p.output[3]).x;
    t.bump = get(p.output[4]).x;
    t.emission = glm::clamp(get(p.output[5]), V(0.0f), V(1.0f));
    return t;
}

uint8_t byte(float f) { return uint8_t(std::lround(std::clamp(f, 0.0f, 1.0f) * 255.0f)); }

} // namespace

const NodeLibrary& library() {
    static const NodeLibrary lib = NodeLibrary::fromNodes(makeNodes());
    return lib;
}

NodeGraph newGraph(const std::string& name) {
    NodeGraph g;
    g.name = name;
    const int noiseId = g.add("mat:noise", glm::vec2(0.0f, 0.0f));
    const int rampId = g.add("mat:ramp", glm::vec2(260.0f, -40.0f));
    const int outId = g.add("mat:output", glm::vec2(520.0f, 0.0f));
    g.find(rampId)->values["low"] = "0.25 0.2 0.16";
    g.find(rampId)->values["high"] = "0.62 0.55 0.45";
    const NodeLibrary& lib = library();
    g.connect(lib, { noiseId, "value", rampId, "t" });
    g.connect(lib, { rampId, "color", outId, "color" });
    g.connect(lib, { noiseId, "value", outId, "height" });
    return g;
}

bool fromParts(const std::string& name, const std::vector<Part>& parts, const std::vector<std::string>& wires, NodeGraph& out, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    const NodeLibrary& lib = library();
    NodeGraph g;
    g.name = name;
    std::map<std::string, int> ids;
    for (const Part& p : parts) {
        const std::string type = p.type.rfind("mat:", 0) == 0 ? p.type : "mat:" + p.type;
        const NodeDef* def = lib.find(type);
        if (!def) return fail("part '" + p.key + "': \"" + p.type + "\" is not a material node");
        if (ids.count(p.key)) return fail("two parts are called '" + p.key + "'");
        for (const auto& [pin, value] : p.values) {
            const bool known = std::any_of(def->inputs.begin(), def->inputs.end(), [&](const PinDef& d) { return d.name == pin; });
            if (!known) return fail("part '" + p.key + "': " + def->title + " has no pin '" + pin + "'");
        }
        const int id = g.add(type, glm::vec2(0.0f));
        g.find(id)->values = p.values;
        ids[p.key] = id;
    }
    for (const std::string& w : wires) {
        const size_t arrow = w.find("->");
        auto end = [&](std::string t, int& node, std::string& pin) {
            t.erase(0, t.find_first_not_of(" \t"));
            t.erase(t.find_last_not_of(" \t") + 1);
            const size_t dot = t.find('.');
            if (dot == std::string::npos) return false;
            auto it = ids.find(t.substr(0, dot));
            if (it == ids.end()) return false;
            node = it->second;
            pin = t.substr(dot + 1);
            return true;
        };
        GraphLink l;
        if (arrow == std::string::npos || !end(w.substr(0, arrow), l.fromNode, l.fromPin) || !end(w.substr(arrow + 2), l.toNode, l.toPin))
            return fail("wire \"" + w + "\": write it as \"part.pin -> part.pin\" with parts that are there");
        if (!g.connect(lib, l)) return fail("wire \"" + w + "\": those pins don't fit together (or the input is already wired)");
    }
    // Columns by the longest way to the output (the output rightmost), rows in the order given.
    std::map<int, int> depth;
    for (bool again = true; again;) {
        again = false;
        for (const GraphLink& l : g.links) {
            const int want = depth[l.toNode] + 1;
            if (depth[l.fromNode] < want && want < 64) {
                depth[l.fromNode] = want;
                again = true;
            }
        }
    }
    int deepest = 0;
    for (const auto& [id, d] : depth) deepest = std::max(deepest, d);
    std::map<int, int> rows;
    for (GraphNode& n : g.nodes) {
        const int d = depth[n.id];
        n.pos = glm::vec2(float(deepest - d) * 260.0f, float(rows[d]++) * 170.0f);
    }
    out = std::move(g);
    if (error) error->clear();
    return true;
}

bool isMaterialGraph(const std::string& json) {
    const nlohmann::json j = nlohmann::json::parse(json, nullptr, false);
    return j.is_object() && j.value("kind", std::string()) == "material";
}

std::string toJson(const NodeGraph& graph) {
    nlohmann::ordered_json j = nlohmann::ordered_json::parse(graph.toJson());
    nlohmann::ordered_json out;
    out["kind"] = "material";
    for (auto it = j.begin(); it != j.end(); ++it) out[it.key()] = it.value();
    return out.dump(2);
}

std::vector<GraphIssue> check(const NodeGraph& graph) { return compile(graph).issues; }

Sample sample(const NodeGraph& graph, float u, float v) {
    const Program p = compile(graph);
    Sample s;
    if (!p.ok()) return s;
    std::vector<V> reg(size_t(std::max(1, p.registers)), V(0.0f));
    const Texel t = run(p, reg, u, v);
    s.color = t.color;
    s.emission = t.emission;
    s.roughness = t.roughness;
    s.metallic = t.metallic;
    s.height = t.height;
    return s;
}

Maps bake(const NodeGraph& graph, int size, std::string* error) {
    Maps m;
    const Program p = compile(graph);
    if (!p.ok()) {
        if (error)
            for (const GraphIssue& i : p.issues)
                if (i.error) {
                    *error = i.message;
                    break;
                }
        return m;
    }
    size = std::clamp(size, 4, 4096);
    m.size = size;
    m.physical = p.physical;
    const size_t texels = size_t(size) * size_t(size);
    std::vector<float> height(texels), bump(texels);
    m.albedo.resize(texels * 4);
    m.normal.resize(texels * 4);
    m.roughness.resize(texels * 4);
    m.metallic.resize(texels * 4);
    m.emission.resize(texels * 4);
    std::vector<V> reg(size_t(std::max(1, p.registers)), V(0.0f));
    glm::dvec3 colorSum(0.0);
    double roughSum = 0.0, metalSum = 0.0;
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            // Row 0 is the top of the image: v = 1 there (texture coordinates start at the bottom left).
            const float u = (float(x) + 0.5f) / float(size), v = 1.0f - (float(y) + 0.5f) / float(size);
            const Texel t = run(p, reg, u, v);
            const size_t i = size_t(y) * size_t(size) + size_t(x);
            height[i] = t.height;
            bump[i] = t.bump;
            uint8_t* a = &m.albedo[i * 4];
            a[0] = byte(t.color.r); a[1] = byte(t.color.g); a[2] = byte(t.color.b); a[3] = 255;
            uint8_t* r = &m.roughness[i * 4];
            r[0] = r[1] = r[2] = byte(t.roughness); r[3] = 255;
            uint8_t* mt = &m.metallic[i * 4];
            mt[0] = mt[1] = mt[2] = byte(t.metallic); mt[3] = 255;
            uint8_t* e = &m.emission[i * 4];
            e[0] = byte(t.emission.r); e[1] = byte(t.emission.g); e[2] = byte(t.emission.b); e[3] = 255;
            if (e[0] || e[1] || e[2]) m.emits = true;
            colorSum += glm::dvec3(t.color);
            roughSum += double(t.roughness);
            metalSum += double(t.metallic);
        }
    // Normals from the height's slope (Sobel, wrapping at the edges so the map tiles). Height 0..1 over the whole image
    // makes a slope of `bump` across a texel at 128 texels; the same look at any size.
    const float k = float(size) / 128.0f;
    auto h = [&](int x, int y) { return height[size_t(wrap(y, size)) * size_t(size) + size_t(wrap(x, size))]; };
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            const float du = (h(x + 1, y - 1) + 2.0f * h(x + 1, y) + h(x + 1, y + 1) - h(x - 1, y - 1) - 2.0f * h(x - 1, y) - h(x - 1, y + 1)) * 0.125f;
            // v grows up the image: the row above (y - 1) is +v.
            const float dv = (h(x - 1, y - 1) + 2.0f * h(x, y - 1) + h(x + 1, y - 1) - h(x - 1, y + 1) - 2.0f * h(x, y + 1) - h(x + 1, y + 1)) * 0.125f;
            const size_t i = size_t(y) * size_t(size) + size_t(x);
            const float s = bump[i] * k * 8.0f;
            const glm::vec3 n = glm::normalize(glm::vec3(-du * s, -dv * s, 1.0f));
            uint8_t* o = &m.normal[i * 4];
            o[0] = byte(n.x * 0.5f + 0.5f); o[1] = byte(n.y * 0.5f + 0.5f); o[2] = byte(n.z * 0.5f + 0.5f); o[3] = 255;
        }
    m.averageColor = glm::vec3(colorSum / double(texels));
    m.averageRoughness = float(roughSum / double(texels));
    m.averageMetallic = float(metalSum / double(texels));
    return m;
}

namespace {

// A sphere (radius 0.5 at x = -0.7) and a 1 m cube (at x = +0.7), both standing on y = 0, with texture coordinates
// (the cube: each face the whole image), as one OBJ that uses the material.
std::string previewObj(const std::string& name) {
    std::ostringstream o;
    o << "# Material graph preview (task 220b): a sphere and a cube with texture coordinates.\n";
    o << "mtllib " << name << ".mtl\no preview\nusemtl " << name << "\n";
    int base = 1;
    const int seg = 48, rings = 24;
    for (int r = 0; r <= rings; ++r)
        for (int s = 0; s <= seg; ++s) {
            const float th = 3.14159265f * float(r) / float(rings), ph = 6.2831853f * float(s) / float(seg);
            const glm::vec3 n(std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph));
            const glm::vec3 p = n * 0.5f + glm::vec3(-0.7f, 0.5f, 0.0f);
            o << "v " << p.x << ' ' << p.y << ' ' << p.z << "\nvn " << n.x << ' ' << n.y << ' ' << n.z << "\nvt " << float(s) / float(seg) * 2.0f
              << ' ' << 1.0f - float(r) / float(rings) << "\n";
        }
    for (int r = 0; r < rings; ++r)
        for (int s = 0; s < seg; ++s) {
            const int a = base + r * (seg + 1) + s, b = a + seg + 1;
            o << "f " << a << '/' << a << '/' << a << ' ' << a + 1 << '/' << a + 1 << '/' << a + 1 << ' ' << b + 1 << '/' << b + 1 << '/' << b + 1
              << "\nf " << a << '/' << a << '/' << a << ' ' << b + 1 << '/' << b + 1 << '/' << b + 1 << ' ' << b << '/' << b << '/' << b << "\n";
        }
    base += (rings + 1) * (seg + 1);
    // Cube faces: normal, and the two in-face axes (u, v) so the image is upright on the sides.
    const glm::vec3 faces[6][3] = { { { 1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 } },  { { -1, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 } },
                                    { { 0, 1, 0 }, { 1, 0, 0 }, { 0, 0, -1 } }, { { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } },
                                    { { 0, 0, 1 }, { 1, 0, 0 }, { 0, 1, 0 } },  { { 0, 0, -1 }, { -1, 0, 0 }, { 0, 1, 0 } } };
    const glm::vec3 centre(0.7f, 0.5f, 0.0f);
    for (const auto& f : faces) {
        const glm::vec2 corners[4] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
        for (const glm::vec2& c : corners) {
            const glm::vec3 p = centre + f[0] * 0.5f + f[1] * (c.x - 0.5f) + f[2] * (c.y - 0.5f);
            o << "v " << p.x << ' ' << p.y << ' ' << p.z << "\nvn " << f[0].x << ' ' << f[0].y << ' ' << f[0].z << "\nvt " << c.x << ' ' << c.y << "\n";
        }
        auto vi = [&](int k) { return std::to_string(base + k) + '/' + std::to_string(base + k) + '/' + std::to_string(base + k); };
        o << "f " << vi(0) << ' ' << vi(1) << ' ' << vi(2) << "\nf " << vi(0) << ' ' << vi(2) << ' ' << vi(3) << "\n";
        base += 4;
    }
    return o.str();
}

bool writeText(const std::filesystem::path& file, const std::string& text, std::string* error) {
    khy::isolation::ofstream f(file, std::ios::binary);
    f << text;
    if (!f) {
        if (error) *error = "can't write " + file.generic_string();
        return false;
    }
    return true;
}

} // namespace

bool writeMaps(const Maps& maps, const std::filesystem::path& folder, const std::string& name, Files* files, std::string* error) {
    if (maps.size <= 0) {
        if (error) *error = "nothing baked";
        return false;
    }
    std::error_code ec;
    khy::isolation::makeFolders(folder, ec);
    Files f;
    f.albedo = folder / "albedo.png";
    f.normal = folder / "normal.png";
    f.roughness = folder / "roughness.png";
    f.metallic = folder / "metallic.png";
    f.emission = folder / "emission.png";
    f.mtl = folder / (name + ".mtl");
    f.preview = folder / "preview.obj";
    const int n = maps.size;
    const std::pair<const std::filesystem::path*, const std::vector<uint8_t>*> images[] = {
        { &f.albedo, &maps.albedo }, { &f.normal, &maps.normal }, { &f.roughness, &maps.roughness }, { &f.metallic, &maps.metallic }, { &f.emission, &maps.emission }
    };
    for (const auto& [path, pixels] : images)
        if (!khy::isolation::checkWrite(*path) || !stbi_write_png(path->string().c_str(), n, n, 4, pixels->data(), n * 4)) {
            if (error) *error = "can't write " + path->generic_string();
            return false;
        }
    // Wavefront MTL with the PBR extension keys (Pr/Pm/norm/map_Pr/map_Pm), which the model importer reads.
    std::ostringstream mtl;
    mtl << "# Baked from materials/" << name << ".matgraph.json (task 220b). Made of: " << (maps.physical.empty() ? "-" : maps.physical) << "\n";
    mtl << "newmtl " << name << "\nKd 1 1 1\nmap_Kd albedo.png\nnorm normal.png\nPr 1\nmap_Pr roughness.png\nPm 1\nmap_Pm metallic.png\n";
    if (maps.emits) mtl << "Ke 1 1 1\nmap_Ke emission.png\n";
    if (!writeText(f.mtl, mtl.str(), error) || !writeText(f.preview, previewObj(name), error)) return false;
    if (files) *files = std::move(f);
    return true;
}

} // namespace khy::matgraph
