#include "khy/EditorGraph.h"
#include "khy/GameNodes.h"

#include "khy/EditorShell.h"
#include "khy/OrderScript.h"
#include "khy/PlayBlocks.h"
#include "khy/PlayScript.h"
#include "khy/RulesScript.h"
#include "khy/SceneFile.h"
#include "khy/ai/AiScript.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <set>
#include <sstream>
#include <stdexcept>

namespace khy::editor {

namespace {

bool endsWith(const std::string& s, const std::string& tail)
{
    return s.size() >= tail.size() && std::equal(tail.rbegin(), tail.rend(), s.rbegin(), [](char a, char b) {
               return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
           });
}

bool isSceneName(const std::string& name)
{
    return endsWith(name, ".scene.json") || endsWith(name, ".scene.yml") || endsWith(name, ".scene.yaml");
}

bool readText(const std::filesystem::path& path, std::string& out)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

} // namespace

// ---------------------------------------------------------------- where graphs come from

bool mayHoldGraphs(const std::filesystem::path& path)
{
    const std::string name = path.filename().string();
    if (endsWith(name, ".graph.json") || endsWith(name, ".matgraph.json") || isSceneName(name))
        return true;
    // Palette block files live in a game's blocks/ folder.
    const bool data = endsWith(name, ".json") || endsWith(name, ".yml") || endsWith(name, ".yaml");
    return data && path.parent_path().filename() == "blocks";
}

std::vector<GraphSource> graphsInFile(const std::filesystem::path& path, std::string* error)
{
    std::vector<GraphSource> out;
    const std::string name = path.filename().string();
    const std::string file = path.generic_string();
    auto fail = [&](const std::string& why) {
        if (error)
            *error = why;
        return std::vector<GraphSource>{};
    };
    try {
        if (endsWith(name, ".matgraph.json")) {
            // A material graph (task 220b, khy/MaterialGraph.h): the same format, its own node library.
            std::string text;
            if (!readText(path, text))
                return fail("Can't read " + file + ".");
            GraphSource s;
            s.graph = NodeGraph::fromJson(text, file);
            s.label = s.graph.name.empty() ? name.substr(0, name.size() - 14) : s.graph.name;
            s.file = file;
            s.ownFile = true;
            out.push_back(std::move(s));
        } else if (endsWith(name, ".graph.json")) {
            std::string text;
            if (!readText(path, text))
                return fail("Can't read " + file + ".");
            GraphSource s;
            s.graph = NodeGraph::fromJson(text, file);
            s.label = s.graph.name.empty() ? name.substr(0, name.size() - 11) : s.graph.name;
            s.file = file;
            s.ownFile = true;
            out.push_back(std::move(s));
        } else if (isSceneName(name)) {
            const SceneFile scene = SceneFile::load(file);
            if (!scene.graph.empty()) {
                GraphSource s;
                s.label = "Level";
                s.file = file;
                s.graph = scene.graph;
                out.push_back(std::move(s));
            }
            for (const auto& [id, graph] : scene.recipes) {
                GraphSource s;
                s.label = (graph.name.empty() ? id : graph.name) + " (recipe)";
                s.file = file;
                s.graph = graph;
                s.block = id;
                out.push_back(std::move(s));
            }
            for (size_t i = 0; i < scene.objects.size(); ++i) {
                const SceneObject& o = scene.objects[i];
                if (o.graph.empty())
                    continue;
                GraphSource s;
                s.label = "Thing " + std::to_string(i + 1) + ": " + o.asset;
                s.file = file;
                s.graph = o.graph;
                s.ownThing = true;
                out.push_back(std::move(s));
            }
            if (out.empty())
                return fail(name + " has no node graphs: no level graph, recipes or things with a graph of their own.");
        } else {
            std::string text;
            if (!readText(path, text))
                return fail("Can't read " + file + ".");
            std::vector<PlayBlock> blocks;
            std::string why;
            if (!playBlocksFromText(text, blocks, &why))
                return fail(why);
            for (const PlayBlock& b : blocks) {
                if (b.recipe.empty())
                    continue;
                GraphSource s;
                s.graph = NodeGraph::fromJson(b.recipe, file + " (" + b.id + ")");
                if (s.graph.name.empty())
                    s.graph.name = b.label;
                s.label = b.label + " (recipe)";
                s.file = file;
                s.block = b.id;
                s.toolBlock = b.kind == PlayBlockKind::Tool;
                out.push_back(std::move(s));
            }
            if (out.empty())
                return fail(name + " has no block with a recipe.");
        }
    } catch (const std::exception& e) {
        return fail(e.what());
    }
    if (error)
        error->clear();
    return out;
}

int GraphHomes::add(const GraphSource& source, bool material) {
    Home h{ source, material };
    h.source.graph = NodeGraph{};
    m_homes.push_back(std::move(h));
    return int(m_homes.size()) - 1;
}

void GraphHomes::saved(int id, const std::string& file) {
    GraphSource& s = m_homes.at(size_t(id)).source;
    s.file = file;
    s.ownFile = true;
}

bool GraphHomes::same(int a, int b) const {
    if (a == b) return true;
    const int n = int(m_homes.size());
    if (a < 0 || b < 0 || a >= n || b >= n) return false;
    const Home &x = m_homes[size_t(a)], &y = m_homes[size_t(b)];
    return !x.source.file.empty() && x.source.file == y.source.file && x.source.label == y.source.label && x.material == y.material;
}

std::vector<GraphSource> exampleGraphs()
{
    std::vector<GraphSource> out;
    for (const PlayBlock& b : defaultPlayBlocks()) {
        NodeGraph g = playBlockRecipe(b);
        if (g.empty())
            continue;
        if (g.name.empty())
            g.name = b.label;
        GraphSource s;
        s.label = "Example: " + b.label;
        s.graph = std::move(g);
        s.block = b.id;
        s.toolBlock = b.kind == PlayBlockKind::Tool;
        out.push_back(std::move(s));
    }
    return out;
}

NodeLibrary graphLibrary(const std::vector<ApiFunction>& running, const std::vector<ApiEvent>& runningEvents)
{
    std::vector<ApiFunction> functions = running;
    std::vector<ApiEvent> events = runningEvents;
    std::set<std::string> haveF, haveE;
    for (const ApiFunction& f : functions)
        haveF.insert(f.table + "." + f.name);
    for (const ApiEvent& e : events)
        haveE.insert(e.name);
    for (auto&& list : { playApiFunctions(), ai::aiApiFunctions(), rulesApiFunctions(), orderApiFunctions(), gameApiFunctions() })
        for (const ApiFunction& f : list)
            if (haveF.insert(f.table + "." + f.name).second)
                functions.push_back(f);
    for (auto&& list : { playApiEvents(), ai::aiApiEvents(), orderApiEvents(), gameApiEvents() })
        for (const ApiEvent& e : list)
            if (haveE.insert(e.name).second)
                events.push_back(e);
    return NodeLibrary::fromApi(functions, events);
}

// ---------------------------------------------------------------- the canvas

void GraphCanvas::zoomAround(float notches, const glm::vec2& screen, const glm::vec2& origin)
{
    const glm::vec2 under = toCanvas(screen, origin);
    zoom = std::clamp(zoom * std::pow(1.15f, notches), kMinZoom, kMaxZoom);
    pan = (screen - origin) / zoom - under;
}

void GraphCanvas::fit(const glm::vec2& lo, const glm::vec2& hi, const glm::vec2& size)
{
    const float margin = 40.0f;
    const glm::vec2 box = glm::max(hi - lo, glm::vec2(1.0f)) + glm::vec2(2.0f * margin);
    zoom = std::clamp(std::min(size.x / box.x, size.y / box.y), kMinZoom, 1.0f);
    pan = size / (2.0f * zoom) - (lo + hi) * 0.5f;
}

// ---------------------------------------------------------------- a node's layout

NodeLayout layoutNode(const NodeGraph& graph, const NodeLibrary& library, const GraphNode& node,
                      const std::function<float(const std::string&)>& textWidth, float line)
{
    NodeLayout l;
    l.node = node.id;
    l.pos = node.pos;
    const float pad = std::round(line * 0.6f);
    const float rowH = std::round(line * 1.45f);
    l.header = std::round(line * 1.6f);

    std::vector<PinDef> inputs, outputs;
    std::string title;
    if (const NodeDef* def = graph.nodeDef(library, node)) {
        inputs = def->inputs;
        outputs = def->outputs;
        title = def->title;
    } else {
        // Not in this build: keep the pins its links use, so the wires still show.
        l.known = false;
        title = node.type;
        std::set<std::string> in, out;
        for (const GraphLink& k : graph.links) {
            if (k.toNode == node.id && in.insert(k.toPin).second)
                inputs.push_back({ k.toPin, "any", k.toPin, "" });
            if (k.fromNode == node.id && out.insert(k.fromPin).second)
                outputs.push_back({ k.fromPin, "any", k.fromPin, "" });
        }
    }

    // Each row: an input on the left (its label, then what was typed when
    // nothing is linked), an output on the right.
    const float valueMin = std::round(line * 3.5f);
    const float pinSpace = std::round(line * 1.3f);
    // The title has its kind's icon before it and room for a finding's badge after it.
    float widest = textWidth(title) + 2.0f * pad + line * 2.9f;
    const size_t rows = std::max(inputs.size(), outputs.size());
    for (size_t r = 0; r < rows; ++r) {
        float w = 0.0f;
        if (r < inputs.size()) {
            const PinDef& p = inputs[r];
            const std::string label = p.flow() && (p.label.empty() || p.name == ">") ? std::string() : (p.label.empty() ? p.name : p.label);
            w += pinSpace + textWidth(label);
            if (!p.flow() && !graph.linkInto(node.id, p.name)) {
                // What the box shows when nothing was typed is the pin's own default (the same text the editor draws), so a long
                // default makes the node wide enough instead of running over the output pin beside it (G75); very long ones stop at a cap.
                const auto v = node.values.find(p.name);
                const std::string shown = v != node.values.end() && !v->second.empty() ? v->second : (!p.fallback.empty() ? p.fallback : std::string("?"));
                w += pad + std::min(std::max(valueMin, textWidth(shown) + pad), std::round(line * 16.0f));
            }
        }
        if (r < outputs.size()) {
            const PinDef& p = outputs[r];
            const std::string label = p.flow() && (p.label.empty() || p.name == ">") ? std::string() : (p.label.empty() ? p.name : p.label);
            w += 2.0f * pad + textWidth(label) + pinSpace;
        }
        widest = std::max(widest, w);
    }
    l.size.x = std::max(std::round(line * 9.0f), std::ceil(widest));
    l.size.y = l.header + rowH * static_cast<float>(std::max<size_t>(rows, 1)) + std::round(pad * 0.5f);

    for (size_t i = 0; i < inputs.size(); ++i) {
        PinLayout p;
        p.name = inputs[i].name;
        p.label = inputs[i].label.empty() ? inputs[i].name : inputs[i].label;
        p.type = inputs[i].type;
        p.input = true;
        p.at = l.pos + glm::vec2(0.0f, l.header + rowH * (static_cast<float>(i) + 0.5f));
        if (const auto v = node.values.find(p.name); v != node.values.end())
            p.value = v->second;
        l.pins.push_back(std::move(p));
    }
    for (size_t i = 0; i < outputs.size(); ++i) {
        PinLayout p;
        p.name = outputs[i].name;
        p.label = outputs[i].label.empty() ? outputs[i].name : outputs[i].label;
        p.type = outputs[i].type;
        p.input = false;
        p.at = l.pos + glm::vec2(l.size.x, l.header + rowH * (static_cast<float>(i) + 0.5f));
        l.pins.push_back(std::move(p));
    }
    return l;
}

const PinLayout* findPin(const NodeLayout& layout, const std::string& name, bool input)
{
    for (const PinLayout& p : layout.pins)
        if (p.input == input && p.name == name)
            return &p;
    return nullptr;
}

glm::vec2 wirePoint(const glm::vec2& a, const glm::vec2& b, float t)
{
    const float reach = std::max(std::abs(b.x - a.x) * 0.5f, 60.0f);
    const glm::vec2 c1 = a + glm::vec2(reach, 0.0f), c2 = b - glm::vec2(reach, 0.0f);
    const float u = 1.0f - t;
    return u * u * u * a + 3.0f * u * u * t * c1 + 3.0f * u * t * t * c2 + t * t * t * b;
}

float wireDistance(const glm::vec2& a, const glm::vec2& b, const glm::vec2& p)
{
    constexpr int kSteps = 32;
    float best = glm::length(p - a);
    glm::vec2 prev = a;
    for (int i = 1; i <= kSteps; ++i) {
        const glm::vec2 cur = wirePoint(a, b, static_cast<float>(i) / kSteps);
        const glm::vec2 seg = cur - prev;
        const float len2 = glm::dot(seg, seg);
        const float t = len2 > 0.0f ? std::clamp(glm::dot(p - prev, seg) / len2, 0.0f, 1.0f) : 0.0f;
        best = std::min(best, glm::length(p - (prev + seg * t)));
        prev = cur;
    }
    return best;
}

GraphHit hitTest(const std::vector<NodeLayout>& layouts, const NodeGraph& graph, const glm::vec2& canvas, float pinRadius)
{
    GraphHit hit;
    // Drawn in order, so the last one is on top.
    for (auto it = layouts.rbegin(); it != layouts.rend(); ++it) {
        for (const PinLayout& p : it->pins) {
            if (glm::length(canvas - p.at) <= pinRadius) {
                hit.what = GraphHit::What::Pin;
                hit.node = it->node;
                hit.pin = p.name;
                hit.input = p.input;
                return hit;
            }
        }
        const glm::vec2 lo = it->pos, hi = it->pos + it->size;
        if (canvas.x >= lo.x && canvas.y >= lo.y && canvas.x <= hi.x && canvas.y <= hi.y) {
            hit.what = GraphHit::What::Node;
            hit.node = it->node;
            return hit;
        }
    }
    auto layoutOf = [&](int id) -> const NodeLayout* {
        for (const NodeLayout& l : layouts)
            if (l.node == id)
                return &l;
        return nullptr;
    };
    float best = pinRadius;
    for (size_t i = 0; i < graph.links.size(); ++i) {
        const GraphLink& k = graph.links[i];
        const NodeLayout* from = layoutOf(k.fromNode);
        const NodeLayout* to = layoutOf(k.toNode);
        const PinLayout* a = from ? findPin(*from, k.fromPin, false) : nullptr;
        const PinLayout* b = to ? findPin(*to, k.toPin, true) : nullptr;
        if (!a || !b)
            continue;
        const float d = wireDistance(a->at, b->at, canvas);
        if (d <= best) {
            best = d;
            hit.what = GraphHit::What::Wire;
            hit.link = static_cast<int>(i);
        }
    }
    return hit;
}

bool graphBounds(const std::vector<NodeLayout>& layouts, glm::vec2& lo, glm::vec2& hi)
{
    if (layouts.empty())
        return false;
    lo = glm::vec2(1e30f);
    hi = glm::vec2(-1e30f);
    for (const NodeLayout& l : layouts) {
        lo = glm::min(lo, l.pos);
        hi = glm::max(hi, l.pos + l.size);
    }
    return true;
}

glm::vec2 freeSpot(const std::vector<NodeLayout>& layouts, const glm::vec2& want, const glm::vec2& size)
{
    constexpr float kGap = 24.0f;
    glm::vec2 at = want;
    for (int tries = 0; tries < 256; ++tries) {
        const NodeLayout* blocking = nullptr;
        for (const NodeLayout& l : layouts) {
            const bool apart = at.x + size.x + kGap <= l.pos.x || l.pos.x + l.size.x + kGap <= at.x ||
                               at.y + size.y + kGap <= l.pos.y || l.pos.y + l.size.y + kGap <= at.y;
            if (!apart) {
                blocking = &l;
                break;
            }
        }
        if (!blocking)
            return at;
        at.y = blocking->pos.y + blocking->size.y + kGap;
    }
    return at;
}

namespace {
bool iequals(const std::string& a, const std::string& b)
{
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y)); });
}
} // namespace

std::vector<const NodeDef*> searchNodes(const NodeLibrary& library, const std::vector<NodeDef>& extra, const std::string& query, size_t limit)
{
    std::vector<std::pair<int, const NodeDef*>> scored;
    auto consider = [&](const NodeDef& d) {
        int s = fuzzyScore(query, d.title);
        if (s >= 0)
            s += 1000; // the title matching beats the rest
        s = std::max({ s, fuzzyScore(query, d.category + " " + d.title), d.function.empty() ? -1 : fuzzyScore(query, d.function) });
        // The title typed in full wins over a longer title that merely starts with it ("Remember" before "Remembered", G74).
        if (s >= 0 && iequals(query, d.title))
            s += 100000;
        if (s >= 0)
            scored.emplace_back(s, &d);
    };
    for (const NodeDef& d : extra)
        consider(d);
    for (const NodeDef& d : library.nodes())
        consider(d);
    std::stable_sort(scored.begin(), scored.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<const NodeDef*> out;
    for (const auto& [score, d] : scored) {
        if (out.size() >= limit)
            break;
        out.push_back(d);
    }
    return out;
}

} // namespace khy::editor
