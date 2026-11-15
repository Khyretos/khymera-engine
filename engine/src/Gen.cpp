// World generators as bricks of one shape (kke/Gen.h, docs/WORLD_GENERATORS.md, task 170).
#include "kke/Gen.h"

#include "kke/Hash.h"
#include "kke/SceneFile.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

namespace kke::gen {

// ---------------------------------------------------------------- parameters

const char* paramTypeName(ParamType type) {
    switch (type) {
    case ParamType::Int: return "int";
    case ParamType::Float: return "float";
    case ParamType::Bool: return "bool";
    case ParamType::Text: return "text";
    case ParamType::Choice: return "choice";
    }
    return "?";
}

Param Param::integer(std::string name, int def, int lo, int hi, std::string tip) {
    Param p;
    p.name = std::move(name);
    p.type = ParamType::Int;
    p.def = def;
    p.lo = lo;
    p.hi = hi;
    p.tip = std::move(tip);
    return p;
}

Param Param::real(std::string name, double def, double lo, double hi, std::string tip) {
    Param p;
    p.name = std::move(name);
    p.type = ParamType::Float;
    p.def = def;
    p.lo = lo;
    p.hi = hi;
    p.tip = std::move(tip);
    return p;
}

Param Param::flag(std::string name, bool def, std::string tip) {
    Param p;
    p.name = std::move(name);
    p.type = ParamType::Bool;
    p.def = def ? 1.0 : 0.0;
    p.tip = std::move(tip);
    return p;
}

Param Param::text(std::string name, std::string def, std::string tip) {
    Param p;
    p.name = std::move(name);
    p.type = ParamType::Text;
    p.defText = std::move(def);
    p.tip = std::move(tip);
    return p;
}

Param Param::choice(std::string name, std::vector<std::string> choices, std::string def, std::string tip) {
    Param p;
    p.name = std::move(name);
    p.type = ParamType::Choice;
    p.choices = std::move(choices);
    p.defText = std::move(def);
    p.tip = std::move(tip);
    return p;
}

namespace {

// Numbers as text the same way on every platform: integers without a point, others with up to
// 4 decimals and no trailing zeros.
std::string number(double v) {
    if (!std::isfinite(v)) return "0";
    if (std::fabs(v - std::round(v)) < 1e-9 && std::fabs(v) < 9.0e15) {
        char buf[32];
        std::snprintf(buf, sizeof buf, "%lld", static_cast<long long>(std::llround(v)));
        return buf;
    }
    char buf[48];
    std::snprintf(buf, sizeof buf, "%.4f", v);
    std::string s = buf;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    if (s == "-0") s = "0";
    return s;
}

bool parseNumber(const std::string& text, bool integer, double& out) {
    if (text.empty()) return false;
    char* end = nullptr;
    if (integer) {
        const long long v = std::strtoll(text.c_str(), &end, 10);
        if (*end != '\0') return false;
        out = static_cast<double>(v);
        return true;
    }
    const double v = std::strtod(text.c_str(), &end);
    if (*end != '\0' || !std::isfinite(v)) return false;
    out = v;
    return true;
}

bool parseBool(const std::string& text, bool& out) {
    if (text == "1" || text == "true" || text == "yes" || text == "on") {
        out = true;
        return true;
    }
    if (text == "0" || text == "false" || text == "no" || text == "off") {
        out = false;
        return true;
    }
    return false;
}

// Levenshtein distance, for "did you mean".
size_t distance(const std::string& a, const std::string& b) {
    std::vector<size_t> row(b.size() + 1);
    for (size_t j = 0; j <= b.size(); ++j) row[j] = j;
    for (size_t i = 1; i <= a.size(); ++i) {
        size_t prev = row[0];
        row[0] = i;
        for (size_t j = 1; j <= b.size(); ++j) {
            const size_t cur = row[j];
            row[j] = std::min({ row[j] + 1, row[j - 1] + 1, prev + (a[i - 1] == b[j - 1] ? 0u : 1u) });
            prev = cur;
        }
    }
    return row[b.size()];
}

std::string joined(const std::vector<std::string>& list, const char* sep = ", ") {
    std::string s;
    for (const auto& x : list) {
        if (!s.empty()) s += sep;
        s += x;
    }
    return s;
}

} // namespace

std::string Param::defaultText() const {
    switch (type) {
    case ParamType::Int:
    case ParamType::Float: return number(def);
    case ParamType::Bool: return def != 0.0 ? "true" : "false";
    case ParamType::Text:
    case ParamType::Choice: return defText;
    }
    return "";
}

int Params::integer(const std::string& name) const {
    auto it = m_values.find(name);
    if (it == m_values.end()) throw std::out_of_range("gen: no parameter '" + name + "'");
    return static_cast<int>(it->second.number);
}

double Params::real(const std::string& name) const {
    auto it = m_values.find(name);
    if (it == m_values.end()) throw std::out_of_range("gen: no parameter '" + name + "'");
    return it->second.number;
}

bool Params::flag(const std::string& name) const { return real(name) != 0.0; }

const std::string& Params::text(const std::string& name) const {
    auto it = m_values.find(name);
    if (it == m_values.end()) throw std::out_of_range("gen: no parameter '" + name + "'");
    return it->second.text;
}

const Param* Generator::param(const std::string& name) const {
    for (const Param& p : params)
        if (p.name == name) return &p;
    return nullptr;
}

bool resolve(const Generator& g, const std::map<std::string, std::string>& given, Params& out, std::string& error) {
    out = Params{};
    for (const auto& [name, value] : given) {
        (void)value;
        if (g.param(name)) continue;
        std::vector<std::string> names;
        std::string best;
        size_t bestD = 3;
        for (const Param& p : g.params) {
            names.push_back(p.name);
            const size_t d = distance(name, p.name);
            if (d < bestD) {
                bestD = d;
                best = p.name;
            }
        }
        error = g.name + ": no parameter '" + name + "'" + (best.empty() ? "" : " (did you mean '" + best + "'?)") + "; it has " + joined(names);
        return false;
    }
    for (const Param& p : g.params) {
        auto it = given.find(p.name);
        const bool has = it != given.end();
        const std::string text = has ? it->second : p.defaultText();
        Params::Value v;
        switch (p.type) {
        case ParamType::Int:
        case ParamType::Float: {
            if (!parseNumber(text, p.type == ParamType::Int, v.number)) {
                error = g.name + ": " + p.name + " should be " + (p.type == ParamType::Int ? "a whole number" : "a number") + ", not '" + text + "'";
                return false;
            }
            if (p.lo < p.hi && (v.number < p.lo || v.number > p.hi)) {
                error = g.name + ": " + p.name + " " + number(v.number) + " is outside " + number(p.lo) + ".." + number(p.hi);
                return false;
            }
            v.text = number(v.number);
            break;
        }
        case ParamType::Bool: {
            bool b = false;
            if (!parseBool(text, b)) {
                error = g.name + ": " + p.name + " should be true or false, not '" + text + "'";
                return false;
            }
            v.number = b ? 1.0 : 0.0;
            v.text = b ? "true" : "false";
            break;
        }
        case ParamType::Text: v.text = text; break;
        case ParamType::Choice:
            if (std::find(p.choices.begin(), p.choices.end(), text) == p.choices.end()) {
                error = g.name + ": " + p.name + " '" + text + "' is not one of " + joined(p.choices);
                return false;
            }
            v.text = text;
            break;
        }
        out.m_written.emplace_back(p.name, v.text);
        out.m_values[p.name] = std::move(v);
    }
    return true;
}

// ---------------------------------------------------------------- the layout

char Layout::at(int x, int y) const {
    if (x < 0 || y < 0 || y >= height || x >= width) return '#';
    const std::string& r = rows[static_cast<size_t>(y)];
    return x < static_cast<int>(r.size()) ? r[static_cast<size_t>(x)] : '#';
}

void Layout::fill(int w, int h, char c) {
    width = std::max(0, w);
    height = std::max(0, h);
    rows.assign(static_cast<size_t>(height), std::string(static_cast<size_t>(width), c));
}

void Layout::set(int x, int y, char c) {
    if (x < 0 || y < 0 || y >= height || x >= width) return;
    rows[static_cast<size_t>(y)][static_cast<size_t>(x)] = c;
}

glm::vec3 Layout::cellPos(int x, int y, float yUp) const {
    return { (static_cast<float>(x) - static_cast<float>(width - 1) * 0.5f) * cell, yUp, (static_cast<float>(y) - static_cast<float>(height - 1) * 0.5f) * cell };
}

size_t Layout::count(const std::string& kind) const {
    return static_cast<size_t>(std::count_if(markers.begin(), markers.end(), [&](const Marker& m) { return m.kind == kind; }));
}

int Layout::nodeAt(int x, int y) const {
    for (size_t i = 0; i < nodes.size(); ++i) {
        const Node& n = nodes[i];
        if (x >= n.cell.x && y >= n.cell.y && x < n.cell.x + n.size.x && y < n.cell.y + n.size.y) return static_cast<int>(i);
    }
    return -1;
}

std::string Layout::sourceAt(int x, int y) const {
    if (x < 0 || y < 0 || x >= width || y >= height) return {};
    const size_t i = static_cast<size_t>(x) + static_cast<size_t>(y) * static_cast<size_t>(width);
    return i < cellSource.size() ? cellSource[i] : std::string();
}

namespace {

void jsonString(std::string& o, const std::string& s) {
    o += '"';
    for (char c : s) {
        switch (c) {
        case '"': o += "\\\""; break;
        case '\\': o += "\\\\"; break;
        case '\n': o += "\\n"; break;
        case '\t': o += "\\t"; break;
        case '\r': o += "\\r"; break;
        default:
            if (static_cast<unsigned char>(c) < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof buf, "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(c)));
                o += buf;
            } else {
                o += c;
            }
        }
    }
    o += '"';
}

void vec(std::string& o, glm::vec3 v) { o += "[" + number(v.x) + ", " + number(v.y) + ", " + number(v.z) + "]"; }

} // namespace

std::string toJson(const Layout& l, bool withTimings) {
    std::string o;
    o.reserve(4096 + l.placements.size() * 96 + l.rows.size() * static_cast<size_t>(l.width + 8));
    o += "{\n  \"format\": \"kke.layout\", \"version\": 1,\n  \"generator\": ";
    jsonString(o, l.generator);
    o += ", \"generatorVersion\": " + number(l.version) + ", \"seed\": " + std::to_string(l.seed) + ",\n  \"params\": {";
    for (size_t i = 0; i < l.params.size(); ++i) {
        o += i ? ", " : "";
        jsonString(o, l.params[i].first);
        o += ": ";
        jsonString(o, l.params[i].second);
    }
    o += "},\n  \"grid\": { \"width\": " + number(l.width) + ", \"height\": " + number(l.height) + ", \"cell\": " + number(l.cell) + ", \"legend\": ";
    jsonString(o, l.legend);
    o += ", \"rows\": [";
    for (size_t i = 0; i < l.rows.size(); ++i) {
        o += i ? ",\n    " : "\n    ";
        jsonString(o, l.rows[i]);
    }
    o += l.rows.empty() ? "] },\n" : "\n  ] },\n";
    o += "  \"nodes\": [";
    for (size_t i = 0; i < l.nodes.size(); ++i) {
        const Node& n = l.nodes[i];
        o += i ? ",\n    " : "\n    ";
        o += "{ \"kind\": ";
        jsonString(o, n.kind);
        o += ", \"cell\": [" + number(n.cell.x) + ", " + number(n.cell.y) + "], \"size\": [" + number(n.size.x) + ", " + number(n.size.y) + "], \"depth\": " + number(n.depth) +
             ", \"keyLevel\": " + number(n.keyLevel) + ", \"intensity\": " + number(n.intensity) + ", \"tags\": [";
        for (size_t t = 0; t < n.tags.size(); ++t) {
            o += t ? ", " : "";
            jsonString(o, n.tags[t]);
        }
        o += "] }";
    }
    o += l.nodes.empty() ? "],\n" : "\n  ],\n";
    o += "  \"links\": [";
    for (size_t i = 0; i < l.links.size(); ++i) {
        const Link& k = l.links[i];
        o += i ? ",\n    " : "\n    ";
        o += "{ \"a\": " + number(k.a) + ", \"b\": " + number(k.b) + ", \"lock\": " + number(k.lock) + ", \"oneWay\": " + (k.oneWay ? "true" : "false") +
             ", \"loop\": " + (k.loop ? "true" : "false") + " }";
    }
    o += l.links.empty() ? "],\n" : "\n  ],\n";
    o += "  \"markers\": [";
    for (size_t i = 0; i < l.markers.size(); ++i) {
        const Marker& m = l.markers[i];
        o += i ? ",\n    " : "\n    ";
        o += "{ \"kind\": ";
        jsonString(o, m.kind);
        o += ", \"pos\": ";
        vec(o, m.pos);
        o += ", \"yaw\": " + number(m.yaw) + ", \"node\": " + number(m.node) + " }";
    }
    o += l.markers.empty() ? "],\n" : "\n  ],\n";
    o += "  \"placements\": [";
    for (size_t i = 0; i < l.placements.size(); ++i) {
        const Placement& p = l.placements[i];
        o += i ? ",\n    " : "\n    ";
        o += "{ \"asset\": ";
        jsonString(o, p.asset);
        if (!p.pack.empty()) {
            o += ", \"pack\": ";
            jsonString(o, p.pack);
        }
        o += ", \"pos\": ";
        vec(o, p.pos);
        o += ", \"yaw\": " + number(p.yaw) + ", \"scale\": ";
        vec(o, p.scale);
        o += std::string(", \"collide\": ") + (p.collide ? "true" : "false") + " }";
    }
    o += l.placements.empty() ? "],\n" : "\n  ],\n";
    o += "  \"colliders\": [";
    for (size_t i = 0; i < l.colliders.size(); ++i) {
        o += i ? ",\n    " : "\n    ";
        o += "{ \"centre\": ";
        vec(o, l.colliders[i].centre);
        o += ", \"half\": ";
        vec(o, l.colliders[i].half);
        o += " }";
    }
    o += l.colliders.empty() ? "],\n" : "\n  ],\n";
    o += "  \"packs\": [";
    for (size_t i = 0; i < l.packs.size(); ++i) {
        o += i ? ", " : "";
        jsonString(o, l.packs[i]);
    }
    o += "],\n  \"spawn\": ";
    if (l.hasSpawn) {
        o += "{ \"pos\": ";
        vec(o, l.spawn);
        o += ", \"yaw\": " + number(l.spawnYaw) + " }";
    } else {
        o += "null";
    }
    o += ",\n  \"stats\": {";
    size_t i = 0;
    for (const auto& [k, v] : l.stats) {
        o += i++ ? ", " : "";
        jsonString(o, k);
        o += ": " + number(v);
    }
    o += "},\n  \"notes\": [";
    for (size_t n = 0; n < l.notes.size(); ++n) {
        o += n ? ", " : "";
        jsonString(o, l.notes[n]);
    }
    o += "]";
    if (withTimings) {
        o += ",\n  \"timings\": {";
        for (size_t t = 0; t < l.timings.size(); ++t) {
            o += t ? ", " : "";
            jsonString(o, l.timings[t].stage);
            o += ": " + number(l.timings[t].ms);
        }
        o += "}";
    }
    o += "\n}\n";
    return o;
}

uint64_t fingerprint(const Layout& layout) { return hash64(toJson(layout, false), 0x6b6b652d67656eull); }

std::string fingerprintHex(const Layout& layout) {
    char buf[24];
    std::snprintf(buf, sizeof buf, "%016llx", static_cast<unsigned long long>(fingerprint(layout)));
    return buf;
}

SceneFile toScene(const Layout& l) {
    SceneFile s;
    s.name = l.generator + " " + std::to_string(l.seed);
    std::string counts;
    std::map<std::string, int> kinds;
    for (const Marker& m : l.markers) ++kinds[m.kind];
    for (const auto& [k, n] : kinds) counts += (counts.empty() ? "" : ", ") + std::to_string(n) + " " + k;
    s.description = "Made by ./kke gen " + l.generator + " (seed " + std::to_string(l.seed) + ", layout " + fingerprintHex(l) + ")" + (counts.empty() ? "" : "; markers: " + counts);
    s.packs = l.packs;
    s.worldSeed = static_cast<uint32_t>(l.seed & 0xffffffffu);
    if (l.hasSpawn) {
        s.spawn = l.spawn;
        s.spawnYaw = l.spawnYaw;
    }
    if (l.width > 0 && l.height > 0) {
        // A ground under the grid, a little below the placed pieces (kke/Ground.h).
        s.groundSize = { static_cast<float>(l.width) * l.cell + 2.0f * l.cell, static_cast<float>(l.height) * l.cell + 2.0f * l.cell };
        s.groundColor = { 0.22f, 0.21f, 0.2f };
    }
    s.objects.reserve(l.placements.size());
    for (const Placement& p : l.placements) {
        SceneObject o;
        o.asset = p.asset;
        o.pack = p.pack;
        o.position = p.pos;
        o.yaw = p.yaw;
        o.scale = p.scale;
        o.collision = p.collide ? SceneObject::Collision::Box : SceneObject::Collision::None;
        s.objects.push_back(std::move(o));
    }
    return s;
}

// ---------------------------------------------------------------- running

Rng Context::rng(const std::string& stage, uint64_t salt) const {
    const uint64_t s = splitmix64(hash64(stage, m_params.seed()) ^ splitmix64(salt + 0x9e3779b97f4a7c15ull));
    return Rng(s, hash64(m_layout.generator, salt));
}

struct Runner {
    static Result go(const Generator& g, const Params& params, const RunOptions& options) {
        using clock = std::chrono::steady_clock;
        Result r;
        r.layout.generator = g.name;
        r.layout.version = g.version;
        r.layout.seed = params.seed();
        r.layout.params = params.written();
        Context ctx(params, r.layout);
        if (!options.stopAfter.empty() &&
            std::none_of(g.stages.begin(), g.stages.end(), [&](const Stage& s) { return s.name == options.stopAfter; })) {
            std::vector<std::string> names;
            names.reserve(g.stages.size());
            for (const Stage& s : g.stages) names.push_back(s.name);
            r.error = g.name + ": no stage '" + options.stopAfter + "'; it has " + joined(names);
            return r;
        }
        const auto all = clock::now();
        for (const Stage& stage : g.stages) {
            if (options.cancel && options.cancel->load(std::memory_order_acquire)) {
                r.error = "cancelled";
                return r;
            }
            ctx.m_stage = stage.name;
            const auto t0 = clock::now();
            try {
                stage.run(ctx);
            } catch (const std::exception& e) {
                ctx.fail(e.what());
            }
            r.layout.timings.push_back({ stage.name, std::chrono::duration<double, std::milli>(clock::now() - t0).count() });
            if (ctx.failed()) {
                r.error = g.name + " (" + stage.name + "): " + ctx.failure();
                return r;
            }
            if (stage.name == options.stopAfter) break;
        }
        r.ms = std::chrono::duration<double, std::milli>(clock::now() - all).count();
        r.ok = true;
        return r;
    }
};

Result run(const Generator& generator, const Params& params, const RunOptions& options) { return Runner::go(generator, params, options); }

Result run(const Generator& generator, const std::map<std::string, std::string>& given, const RunOptions& options) {
    Params p;
    Result r;
    if (!resolve(generator, given, p, r.error)) return r;
    return run(generator, p, options);
}

std::string toCommand(const Generator& g, const Params& params) {
    std::string s = "./kke gen " + g.name;
    for (const auto& [name, value] : params.written()) {
        const Param* p = g.param(name);
        if (name != "seed" && p && value == p->defaultText()) continue;
        const bool quote = value.empty() || value.find_first_of(" \t'\"$\\") != std::string::npos;
        s += " --" + name + " " + (quote ? "'" + value + "'" : value);
    }
    return s;
}

std::string toLua(const Generator& g, const Params& params) {
    std::string s = "gen.run(\"" + g.name + "\", { ";
    bool first = true;
    for (const auto& [name, value] : params.written()) {
        const Param* p = g.param(name);
        if (name != "seed" && p && value == p->defaultText()) continue;
        s += first ? "" : ", ";
        first = false;
        s += name + " = ";
        if (p && (p->type == ParamType::Text || p->type == ParamType::Choice)) {
            jsonString(s, value);
        } else {
            s += value;
        }
    }
    s += " })";
    return s;
}

std::string describe(const Generator& g) {
    std::string s = g.name + ": " + g.title + " (version " + std::to_string(g.version) + ")\n  " + g.tip + "\n\n  parameters:\n";
    for (const Param& p : g.params) {
        std::string range;
        if ((p.type == ParamType::Int || p.type == ParamType::Float) && p.lo < p.hi) range = " " + number(p.lo) + ".." + number(p.hi);
        if (p.type == ParamType::Choice) range = " " + joined(p.choices, "|");
        char line[160];
        std::snprintf(line, sizeof line, "    --%-14s %-6s default %-8s%s\n", p.name.c_str(), paramTypeName(p.type), p.defaultText().c_str(), range.c_str());
        s += line;
        s += "        " + p.tip + "\n";
    }
    s += "\n  stages:";
    for (const Stage& st : g.stages) s += " " + st.name;
    s += "\n";
    return s;
}

// ---------------------------------------------------------------- the registry

void Registry::add(Generator g) {
    if (!g.param("seed")) g.params.insert(g.params.begin(), Param::integer("seed", 1, 0, 2147483647, "the same seed always makes the same world"));
    std::string name = g.name;
    m_generators[name] = std::move(g);
}

const Generator* Registry::find(const std::string& name) const {
    auto it = m_generators.find(name);
    return it == m_generators.end() ? nullptr : &it->second;
}

std::vector<const Generator*> Registry::all() const {
    std::vector<const Generator*> out;
    out.reserve(m_generators.size());
    for (const auto& [name, g] : m_generators) out.push_back(&g);
    return out;
}

std::string Registry::closest(const std::string& name) const {
    std::string best;
    size_t bestD = 4;
    for (const auto& [n, g] : m_generators) {
        const size_t d = distance(name, n);
        if (d < bestD) {
            bestD = d;
            best = n;
        }
    }
    return best;
}

void registerBuiltins(Registry& r) {
    r.add(dungeonGenerator());
    r.add(wfcDungeonGenerator());
}

Registry& registry() {
    static Registry r = [] {
        Registry made;
        registerBuiltins(made);
        return made;
    }();
    return r;
}

} // namespace kke::gen
