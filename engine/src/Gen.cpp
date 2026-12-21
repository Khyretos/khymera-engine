// World generators as bricks of one shape (khy/Gen.h, docs/WORLD_GENERATORS.md, task 170).
#include "khy/Gen.h"
#include "khy/DungeonRules.h"

#include "khy/Hash.h"
#include "khy/Parse.h"
#include "khy/RuleBook.h"
#include "khy/SceneFile.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

namespace khy::gen {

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

const Param* Generator::param(const std::string& nameHere) const {
    for (const Param& p : params)
        if (p.name == nameHere) return &p;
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

void vec(std::string& o, glm::vec3 v) { o += "[" + number(double(v.x)) + ", " + number(double(v.y)) + ", " + number(double(v.z)) + "]"; }

} // namespace

std::string toJson(const Layout& l, bool withTimings) {
    std::string o;
    o.reserve(4096 + l.placements.size() * 96 + l.rows.size() * static_cast<size_t>(l.width + 8));
    o += "{\n  \"format\": \"khy.layout\", \"version\": 1,\n  \"generator\": ";
    jsonString(o, l.generator);
    o += ", \"generatorVersion\": " + number(l.version) + ", \"seed\": " + std::to_string(l.seed) + ",\n  \"params\": {";
    for (size_t i = 0; i < l.params.size(); ++i) {
        o += i ? ", " : "";
        jsonString(o, l.params[i].first);
        o += ": ";
        jsonString(o, l.params[i].second);
    }
    o += "},\n  \"grid\": { \"width\": " + number(l.width) + ", \"height\": " + number(l.height) + ", \"cell\": " + number(double(l.cell)) + ", \"legend\": ";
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
             ", \"keyLevel\": " + number(n.keyLevel) + ", \"intensity\": " + number(double(n.intensity)) + ", \"tags\": [";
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
        o += ", \"yaw\": " + number(double(m.yaw)) + ", \"node\": " + number(m.node);
        if (m.level != 0) o += ", \"level\": " + number(m.level);
        o += " }";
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
        o += ", \"yaw\": " + number(double(p.yaw)) + ", \"scale\": ";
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
        if (!l.colliders[i].gate.empty()) {
            o += ", \"gate\": ";
            jsonString(o, l.colliders[i].gate);
        }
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
        o += ", \"yaw\": " + number(double(l.spawnYaw)) + " }";
    } else {
        o += "null";
    }
    if (!l.rules.empty()) {
        o += ",\n  \"rules\": { \"book\": ";
        jsonString(o, l.rules);
        o += ", \"start\": [" + number(l.startCell.x) + ", " + number(l.startCell.y) + "], \"end\": [" + number(l.endCell.x) + ", " + number(l.endCell.y) + "], \"report\": ";
        jsonString(o, l.rulesReport);
        o += ", \"route\": [";
        for (size_t r = 0; r < l.route.size(); ++r) o += (r ? ", [" : "[") + number(l.route[r].x) + ", " + number(l.route[r].y) + "]";
        o += "] }";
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
    o += ']';
    if (withTimings) {
        o += ",\n  \"timings\": {";
        for (size_t t = 0; t < l.timings.size(); ++t) {
            o += t ? ", " : "";
            jsonString(o, l.timings[t].stage);
            o += ": " + number(l.timings[t].ms);
        }
        o += '}';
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
    s.description = "Made by ./khy gen " + l.generator + " (seed " + std::to_string(l.seed) + ", layout " + fingerprintHex(l) + ")" + (counts.empty() ? "" : "; markers: " + counts);
    s.packs = l.packs;
    s.worldSeed = static_cast<uint32_t>(l.seed & 0xffffffffu);
    if (l.hasSpawn) {
        s.spawn = l.spawn;
        s.spawnYaw = l.spawnYaw;
    }
    if (l.width > 0 && l.height > 0) {
        // A ground under the grid, a little below the placed pieces (khy/Ground.h).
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

uint64_t Context::seed() const {
    if (m_attempt == 0) return m_params.seed();
    return splitmix64(m_params.seed() ^ splitmix64(0x7472792dull + static_cast<uint64_t>(m_attempt))) & 0x7fffffffull;
}

Rng Context::rng(const std::string& stage, uint64_t salt) const {
    const uint64_t s = splitmix64(hash64(stage, seed()) ^ splitmix64(salt + 0x9e3779b97f4a7c15ull));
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
        const int attempts = g.param("attempts") ? std::max(1, params.integer("attempts")) : 1;
        std::vector<std::string> rejects;
        for (int attempt = 0;; ++attempt) {
        if (attempt > 0) {
            // Start over: a fresh layout, the next try's seed.
            Layout fresh;
            fresh.generator = r.layout.generator;
            fresh.version = r.layout.version;
            fresh.seed = r.layout.seed;
            fresh.params = r.layout.params;
            r.layout = std::move(fresh);
            ctx.scratch.reset();
            ctx.m_rejected.clear();
            ctx.m_attempt = attempt;
        }
        bool again = false;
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
            if (ctx.rejected()) {
                rejects.push_back("try " + std::to_string(attempt + 1) + " (seed " + std::to_string(ctx.seed()) + "): " + ctx.m_rejected);
                if (attempt + 1 >= attempts) {
                    r.error = g.name + " (" + stage.name + "): no layout keeps the rule book after " + std::to_string(attempts) + " tries; last: " + ctx.m_rejected;
                    return r;
                }
                again = true;
                break;
            }
            if (stage.name == options.stopAfter) break;
        }
        if (!again) {
            r.layout.stats["attempts"] = attempt + 1;
            if (attempt > 0) r.layout.stats["seed-used"] = static_cast<double>(ctx.seed());
            for (const std::string& why : rejects) r.layout.notes.push_back("made again: " + why);
            break;
        }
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
    std::string s = "./khy gen " + g.name;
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
    s += '\n';
    return s;
}

// ---------------------------------------------------------------- rule books (task 195)

void addRuleParams(Generator& g, const std::string& book) {
    std::vector<std::string> names;
    for (const rulebook::Book* b : rulebook::books()) names.push_back(b->name);
    g.params.push_back(Param::choice("rules", names, book, "the rule book: static (strict, never stuck), zelda (an outside item, always a way out), diggable (digging is the fallback), none"));
    g.params.push_back(Param::integer("keys", -1, -1, 9, "staged keys: a locked door at a narrow place on the way for each (-1: the book's, 3)"));
    g.params.push_back(Param::integer("cracked", -1, -1, 8, "cracked walls on the way to the end, opened with a bomb (-1: the book's)"));
    g.params.push_back(Param::integer("shortcuts", -1, -1, 8, "cracked walls that are only a shortcut (-1: the book's)"));
    g.params.push_back(Param::choice("fallback", { "book", "refill", "spares", "crawl" }, "book", "when a bomb was wasted: a bomb flower (refill), spare bombs, or a crawl hole round the wall"));
    g.params.push_back(Param::integer("attempts", 24, 1, 400, "tries with a new seed before it gives up, when a layout breaks the rule book"));
}

namespace {

void runRules(Context& ctx) {
    const Params& p = ctx.params();
    Layout& l = ctx.layout();
    const rulebook::Book* book = rulebook::findBook(p.text("rules"));
    if (!book) {
        ctx.fail("no rule book '" + p.text("rules") + "'");
        return;
    }
    l.rules = book->name;
    if (book->name == "none") return;
    rulebook::Grid grid;
    grid.rows = l.rows;
    grid.start = l.startCell;
    grid.end = l.endCell;
    rulebook::PlanOptions opt;
    opt.seed = ctx.seed();
    opt.keys = p.integer("keys");
    opt.cracked = p.integer("cracked");
    // Task 210: a tiered dungeon's key sections are the book's keys, its tier the cracked walls.
    if (const rules::Wanted w = rules::wanted(p); w.active) {
        if (opt.keys < 0) opt.keys = w.keys;
        if (opt.cracked < 0) opt.cracked = w.cracked;
    }
    opt.shortcuts = p.integer("shortcuts");
    if (p.text("fallback") != "book") opt.fallback = p.text("fallback");
    // Task 213c: a generator that planned its own locks (a link with a key level, a room tagged "key:N", as the mission
    // grammar does) has the doors and keys put where it said, then checked by the book instead of planned by it.
    bool planned = false;
    for (const Link& k : l.links) planned = planned || k.lock > 0;
    rulebook::PlanResult r;
    if (planned) {
        int placed = 0;
        std::string why;
        for (size_t i = 0; i < l.links.size() && why.empty(); ++i) {
            const Link& k = l.links[i];
            if (k.lock <= 0) continue;
            // The corridor was carved from room to room along an L (the dungeon's carve stage, same stream); the door goes on
            // the second cell out of the room that lies deeper, so it is not on the doorway and not inside a room.
            const Node& na = l.nodes[static_cast<size_t>(k.a)];
            const Node& nb = l.nodes[static_cast<size_t>(k.b)];
            const bool bDeeper = nb.depth >= na.depth;
            const glm::ivec2 a = na.cell + na.size / 2, b = nb.cell + nb.size / 2;
            Rng rng = ctx.rng("corridors", i); // the carve stage's own stream, so the same bend
            const bool xFirst = rng.chance(0.5f);
            const glm::ivec2 bend = xFirst ? glm::ivec2(b.x, a.y) : glm::ivec2(a.x, b.y);
            std::vector<glm::ivec2> path;
            for (glm::ivec2 c = a; c != bend; c += glm::sign(bend - c)) path.push_back(c);
            for (glm::ivec2 c = bend; c != b; c += glm::sign(b - c)) path.push_back(c);
            path.push_back(b);
            if (bDeeper) std::reverse(path.begin(), path.end()); // from the deeper room outwards
            auto inside = [&](const Node& n, glm::ivec2 c) { return c.x >= n.cell.x && c.y >= n.cell.y && c.x < n.cell.x + n.size.x && c.y < n.cell.y + n.size.y; };
            std::vector<glm::ivec2> outside;
            for (const glm::ivec2& c : path) {
                bool room = false;
                for (const Node& n : l.nodes) room = room || inside(n, c);
                if (!room) outside.push_back(c);
            }
            glm::ivec2 at(-1);
            // The second cell out first; the doorway cell when the corridor is short or the others are taken.
            for (size_t j = 0; j < outside.size() && at.x < 0; ++j) {
                const size_t jj = (j + 1) % outside.size();
                const char g = grid.at(outside[jj]);
                if (g == ',' || g == '+') at = outside[jj];
            }
            if (at.x < 0) { why = "the mission's lock " + std::to_string(k.lock) + " has no corridor cell for its door"; break; }
            grid.set(at, static_cast<char>('0' + std::min(9, k.lock)));
            ++placed;
        }
        for (const Node& n : l.nodes) {
            for (const std::string& t : n.tags) {
                if (t.rfind("key:", 0) != 0) continue;
                const int level = std::clamp(khy::toInt(t.c_str() + 4), 1, 9);
                glm::ivec2 best(-1);
                int bestD = 1 << 30;
                const glm::ivec2 mid = n.cell + n.size / 2;
                for (int y = n.cell.y; y < n.cell.y + n.size.y; ++y)
                    for (int x = n.cell.x; x < n.cell.x + n.size.x; ++x) {
                        const char g = grid.at({x, y});
                        if (g != '.' && g != ',') continue;
                        const int d = std::abs(x - mid.x) + std::abs(y - mid.y);
                        if (d < bestD) { bestD = d; best = {x, y}; }
                    }
                if (best.x < 0) { why = "no free cell in the room that holds a key"; break; }
                grid.set(best, grid.glyphs.key);
                grid.keys.push_back({best, level});
            }
        }
        if (!why.empty()) r.why = why;
        else {
            r = rulebook::checkGrid(grid, *book);
            r.keys = placed;
        }
    } else {
        r = rulebook::plan(grid, *book, opt);
    }
    l.stats["rule-states"] = static_cast<double>(r.report.states);
    if (!r.ok) {
        ctx.reject(r.why);
        return;
    }
    l.rows = grid.rows;
    l.route = r.route;
    l.rulesReport = r.report.text();
    for (const std::string& n : r.notes) ctx.note(n);
    // Markers a game dresses and plays with; a gate is a door, a cracked wall or an outside gate.
    for (int y = 0; y < l.height; ++y)
        for (int x = 0; x < l.width; ++x) {
            const char c = l.at(x, y);
            Marker m;
            m.pos = l.cellPos(x, y);
            m.yaw = (l.at(x - 1, y) != '#' && l.at(x + 1, y) != '#') ? 90.0f : 0.0f; // across the corridor
            if (c >= '1' && c <= '9') {
                m.kind = "locked-door";
                m.level = c - '0';
            } else if (c == grid.glyphs.cracked) {
                m.kind = "cracked-wall";
            } else if (c == grid.glyphs.outside) {
                m.kind = "outside-gate";
            } else if (c == grid.glyphs.key) {
                m.kind = "key";
                for (const rulebook::GridKey& k : grid.keys)
                    if (k.cell == glm::ivec2(x, y)) m.level = k.level;
            } else if (c == grid.glyphs.bomb) {
                m.kind = "bombs";
            } else if (c == grid.glyphs.flower) {
                m.kind = "bomb-flower";
            } else if (c == grid.glyphs.crawl) {
                m.kind = "crawl-hole";
            } else {
                continue;
            }
            l.markers.push_back(m);
        }
    // Each room's key level: the gates between the entrance and its first cell.
    std::vector<int> cellPlace;
    const rulebook::Map map = rulebook::mapOf(grid, *book, &cellPlace);
    std::vector<int> level(static_cast<size_t>(std::max(map.places, 1)), 0);
    for (const rulebook::Way& w : map.ways)
        if (w.lock > 0) level[static_cast<size_t>(w.b)] = std::max(level[static_cast<size_t>(w.b)], w.lock);
    for (Node& n : l.nodes) {
        const glm::ivec2 c = n.cell + n.size / 2;
        if (c.x < 0 || c.y < 0 || c.x >= l.width || c.y >= l.height) continue;
        const int pl = cellPlace[static_cast<size_t>(c.y) * static_cast<size_t>(l.width) + static_cast<size_t>(c.x)];
        if (pl >= 0) n.keyLevel = level[static_cast<size_t>(pl)];
    }
    l.stats["keys"] = r.keys;
    l.stats["cracked-walls"] = r.cracked;
    l.stats["shortcut-walls"] = r.shortcuts;
    l.stats["bomb-pickups"] = r.pickups;
    l.stats["bomb-flowers"] = r.flowers;
    l.stats["crawl-holes"] = r.crawls;
    l.stats["outside-gates"] = r.outside;
    l.stats["route-cells"] = static_cast<double>(r.route.size());
}

} // namespace

Stage rulesStage() {
    return { "rules", "the rule book: start, end, staged keys and doors, cracked walls with a fallback; checked, made again when it breaks", runRules };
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

} // namespace khy::gen
