#include "kke/ScriptBreakables.h"

#include "kke/FracturePattern.h"
#include "kke/RigidFracture.h"
#include "kke/ScriptVM.h"
#include "kke/VoronoiFracture.h"
#include "kke/VoxelTets.h"

#include <lauxlib.h>
#include <lua.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace kke {

namespace {

struct Look {
    const char* name;
    float density;
    float strength;      // N s per m^2 of bond
    FracturePattern pattern;
    float chunk;         // piece size, m
    glm::vec3 color;     // sRGB
    bool glass;
};
// The same materials as the FEMFX breakable.box (stone first: the default).
constexpr Look kLooks[] = {
    { "stone", 2500.0f, 1500.0f, FracturePattern::Voronoi, 0.3f, { 0.55f, 0.53f, 0.5f }, false },
    { "glass", 2500.0f, 120.0f, FracturePattern::Radial, 0.45f, { 0.75f, 0.9f, 0.95f }, true },
    { "wood", 600.0f, 400.0f, FracturePattern::Splinters, 0.35f, { 0.55f, 0.38f, 0.22f }, false },
    { "ice", 920.0f, 200.0f, FracturePattern::Shards, 0.2f, { 0.8f, 0.92f, 1.0f }, true },
    { "iron", 7800.0f, 1e12f, FracturePattern::Solid, 1.0f, { 0.35f, 0.35f, 0.37f }, false },
};

// What a structure's pieces look like, by material (sRGB).
glm::vec3 structureColor(const std::string& name) {
    if (name == "concrete") return { 0.62f, 0.61f, 0.58f };
    if (name == "brick") return { 0.58f, 0.3f, 0.22f };
    if (name == "wood") return { 0.55f, 0.38f, 0.22f };
    if (name == "steel") return { 0.3f, 0.33f, 0.38f };
    if (name == "glass") return { 0.75f, 0.9f, 0.95f };
    return { 0.55f, 0.53f, 0.5f };
}

const Look& lookArg(lua_State* L, int table, const char* what) {
    const std::string want = ScriptVM::fieldString(L, table, "material", "stone");
    for (const Look& l : kLooks)
        if (want == l.name) return l;
    luaL_error(L, "%s: unknown material '%s' (glass, stone, wood, ice, iron)", what, want.c_str());
    return kLooks[0];
}

// A box's tets: about one cell per 12 cm along its longest side, at least 3 cm.
TetMeshData boxTets(const glm::vec3& size) {
    std::vector<glm::vec3> p;
    for (int i = 0; i < 8; ++i) p.push_back(glm::vec3(i & 1, (i >> 1) & 1, (i >> 2) & 1) * size - size * 0.5f);
    const std::vector<uint32_t> idx = { 0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5 };
    const float longest = std::max({ size.x, size.y, size.z });
    return voxelizeToTets(p, idx, std::max(0.03f, std::min(0.12f, longest / 6.0f)), 2500).mesh;
}

void appendFaces(const std::vector<glm::vec3>& faces, const glm::mat4& m, const glm::vec3& color, std::vector<Vertex>& v, std::vector<uint32_t>& idx) {
    const glm::mat3 r(m);
    for (size_t i = 0; i + 2 < faces.size(); i += 3) {
        const glm::vec3 n = glm::normalize(r * glm::cross(faces[i + 1] - faces[i], faces[i + 2] - faces[i]));
        const uint32_t base = uint32_t(v.size());
        for (int k = 0; k < 3; ++k) {
            Vertex x{};
            x.position = glm::vec3(m * glm::vec4(faces[i + size_t(k)], 1.0f));
            x.color = color;
            x.normal = n;
            x.uv = glm::vec2(0.0f);
            v.push_back(x);
        }
        idx.insert(idx.end(), { base, base + 1, base + 2 });
    }
}

} // namespace

ScriptBreakables::ScriptBreakables(RigidWorld& world) : m_rigid(world) {}

ScriptBreakables::~ScriptBreakables() = default;

void ScriptBreakables::bind(ScriptVM& vm) {
    // breakable.box{pos, size, material = "stone", pattern, chunk, arm = 3, velocity, strength} -> id
    vm.registerFunction("breakable", "box", [this, &vm](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        const std::string src = vm.currentSource(); // NOLINT(performance-unnecessary-copy-initialization): it changes when Lua calls back
        size_t mine = 0;
        for (const Item& i : m_items) mine += i.source == src;
        if (mine >= maxPerScript) return luaL_error(L, "breakable.box: this script already has %d breakables", int(maxPerScript));
        const Look& look = lookArg(L, 1, "breakable.box");
        script_net::RigidBoxSpawn d;
        d.look = uint8_t(&look - kLooks);
        d.size = glm::clamp(ScriptVM::fieldVec3(L, 1, "size", glm::vec3(1.0f)), glm::vec3(0.02f), glm::vec3(20.0f));
        d.pattern = int(look.pattern);
        const std::string pat = ScriptVM::fieldString(L, 1, "pattern", "");
        if (!pat.empty()) {
            const std::pair<const char*, FracturePattern> names[] = { { "shards", FracturePattern::Shards }, { "voronoi", FracturePattern::Voronoi },
                                                                      { "splinters", FracturePattern::Splinters }, { "radial", FracturePattern::Radial },
                                                                      { "solid", FracturePattern::Solid } };
            bool found = false;
            for (const auto& [n, f] : names)
                if (pat == n) {
                    d.pattern = int(f);
                    found = true;
                }
            if (!found) return luaL_error(L, "breakable.box: unknown pattern '%s' (shards, voronoi, splinters, radial, solid)", pat.c_str());
        }
        d.chunk = std::clamp(ScriptVM::fieldNumber(L, 1, "chunk", look.chunk), 0.05f, 20.0f);
        d.seed = uint32_t(ScriptVM::fieldNumber(L, 1, "seed", 1.0f));
        d.strength = std::max(1.0f, ScriptVM::fieldNumber(L, 1, "strength", look.strength));
        d.armSeconds = std::clamp(ScriptVM::fieldNumber(L, 1, "arm", 3.0f), 0.0f, 600.0f);
        d.position = ScriptVM::fieldVec3(L, 1, "pos", glm::vec3(0, 1, 0));
        d.velocity = ScriptVM::fieldVec3(L, 1, "velocity", glm::vec3(0.0f));
        const uint32_t id = make(d, src);
        if (!id) {
            lua_pushnil(L);
            lua_pushstring(L, "the physics world is full");
            return 2;
        }
        lua_pushinteger(L, lua_Integer(id));
        return 1;
    });
    auto owned = [this](lua_State* L, int idx, const char* what) -> Item& {
        const auto id = uint32_t(luaL_checkinteger(L, idx));
        for (Item& i : m_items)
            if (i.id == id) return i;
        luaL_error(L, "%s: %d is not a breakable made by a script", what, int(id));
        return m_items.front();
    };
    vm.registerFunction("breakable", "remove", [this, owned](lua_State* L) {
        remove(owned(L, 1, "breakable.remove").id);
        return 0;
    });
    vm.registerFunction("breakable", "broken", [this, owned](lua_State* L) {
        lua_pushboolean(L, m_rigid.bodyCount(owned(L, 1, "breakable.broken").id) > 1);
        return 1;
    });
    vm.registerFunction("breakable", "pieces", [this, owned](lua_State* L) {
        lua_pushinteger(L, lua_Integer(m_rigid.bodyCount(owned(L, 1, "breakable.pieces").id)));
        return 1;
    });
    vm.registerFunction("breakable", "count", [this](lua_State* L) {
        lua_pushinteger(L, lua_Integer(m_items.size()));
        return 1;
    });
    // breakable.structure{pos, parts = {{pos, size, material, chunk, anchor, seed}...}, ground = true, arm = 1, sturdiness = 1, grip = 1.5} -> id
    vm.registerFunction("breakable", "structure", [this, &vm](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        const std::string src = vm.currentSource();
        size_t mine = 0;
        for (const Item& i : m_items) mine += i.source == src;
        if (mine >= maxPerScript) return luaL_error(L, "breakable.structure: this script already has %d breakables", int(maxPerScript));
        lua_getfield(L, 1, "parts");
        if (!lua_istable(L, -1)) return luaL_error(L, "breakable.structure: parts must be a list of boxes");
        const int partsAt = lua_gettop(L);
        const lua_Integer n = luaL_len(L, partsAt);
        if (n < 1 || n > 256) return luaL_error(L, "breakable.structure: 1 to 256 parts");
        // Materials in the order the parts first name them.
        std::vector<RigidFracture::Material> materials;
        std::vector<StructurePart> parts;
        for (lua_Integer i = 1; i <= n; ++i) {
            lua_rawgeti(L, partsAt, i);
            if (!lua_istable(L, -1)) return luaL_error(L, "breakable.structure: part %d is not a table", int(i));
            const int t = lua_gettop(L);
            StructurePart part;
            part.centre = ScriptVM::fieldVec3(L, t, "pos", glm::vec3(0.0f));
            part.size = glm::clamp(ScriptVM::fieldVec3(L, t, "size", glm::vec3(1.0f)), glm::vec3(0.05f), glm::vec3(40.0f));
            const std::string name = ScriptVM::fieldString(L, t, "material", "stone");
            size_t m = 0;
            while (m < materials.size() && materials[m].name != name) ++m;
            if (m == materials.size()) {
                RigidFracture::Material mat;
                if (!structureMaterial(name, mat))
                    return luaL_error(L, "breakable.structure: unknown material '%s' (stone, concrete, brick, wood, steel, glass)", name.c_str());
                materials.push_back(mat);
            }
            part.material = uint8_t(m);
            part.chunk = std::clamp(ScriptVM::fieldNumber(L, t, "chunk", 0.0f), 0.0f, 20.0f);
            if (part.chunk > 0.0f) part.chunk = std::max(part.chunk, 0.1f);
            part.anchor = ScriptVM::fieldBool(L, t, "anchor", false);
            part.seed = uint32_t(ScriptVM::fieldNumber(L, t, "seed", float(i)));
            parts.push_back(part);
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        if (materials.size() > 255) return luaL_error(L, "breakable.structure: too many materials");
        StructureOptions so;
        so.cell = std::clamp(ScriptVM::fieldNumber(L, 1, "cell", 0.1f), 0.03f, 0.5f);
        so.maxPiecesPerPart = 64;
        RigidBreakables::Options ro;
        ro.structural = true;
        ro.anchorBottom = ScriptVM::fieldBool(L, 1, "ground", true) ? 0.05f : -1.0f;
        ro.armAfterSeconds = std::clamp(ScriptVM::fieldNumber(L, 1, "arm", 1.0f), 0.0f, 600.0f);
        ro.strengthScale = std::clamp(ScriptVM::fieldNumber(L, 1, "sturdiness", 1.0f), 1e-3f, 1e3f);
        ro.mixedGrip = std::clamp(ScriptVM::fieldNumber(L, 1, "grip", 1.5f), 0.1f, 100.0f);
        std::vector<glm::vec3> colors;
        RigidFracture f = kke::makeStructure(parts, materials, so);
        for (const RigidFracture::Chunk& c : f.chunks) colors.push_back(structureColor(f.materials[c.material].name));
        const uint32_t id = makeStructure(std::move(f), ScriptVM::fieldVec3(L, 1, "pos", glm::vec3(0.0f)), ro, std::move(colors), src);
        if (!id) {
            lua_pushnil(L);
            lua_pushstring(L, "the physics world is full");
            return 2;
        }
        lua_pushinteger(L, lua_Integer(id));
        return 1;
    });
    // breakable.sturdiness(id, x): x its weight limits (a fire weakening it, a game's knob)
    vm.registerFunction("breakable", "sturdiness", [this, owned](lua_State* L) {
        const uint32_t id = owned(L, 1, "breakable.sturdiness").id;
        const float x = float(luaL_checknumber(L, 2));
        if (!(x > 0.0f)) return luaL_error(L, "breakable.sturdiness: must be above 0");
        m_rigid.setStrengthScale(id, std::min(x, 1000.0f));
        return 0;
    });
    // breakable.stress(id) -> how close its worst joint is to giving under weight (1 = gives)
    vm.registerFunction("breakable", "stress", [this, owned](lua_State* L) {
        const std::vector<float> s = m_rigid.chunkStress(owned(L, 1, "breakable.stress").id);
        lua_pushnumber(L, s.empty() ? 0.0 : double(*std::max_element(s.begin(), s.end())));
        return 1;
    });
    // breakable.blast(pos, radius [, impulse = 400 [, push = 0]]) -> bonds broken; push (m/s) throws the loose pieces away
    vm.registerFunction("breakable", "blast", [this](lua_State* L) {
        const glm::vec3 at = ScriptVM::toVec3(L, 1);
        const float radius = float(luaL_checknumber(L, 2));
        if (!(radius > 0.0f) || radius > 100.0f) return luaL_error(L, "breakable.blast: radius must be above 0 (metres)");
        const float push = std::clamp(float(luaL_optnumber(L, 4, 0.0)), 0.0f, 100.0f);
        lua_pushinteger(L, lua_Integer(m_rigid.blast(at, float(luaL_optnumber(L, 3, 400.0)), radius, push)));
        return 1;
    });
}

uint32_t ScriptBreakables::make(const script_net::RigidBoxSpawn& d, const std::string& source, bool standing) {
    const Look& look = kLooks[std::min<size_t>(d.look, std::size(kLooks) - 1)];
    const auto pattern = FracturePattern(std::min(d.pattern, int(FracturePattern::Solid)));
    const TetMeshData tets = boxTets(d.size);
    RigidFracture fracture;
    if (pattern == FracturePattern::Solid) {
        fracture = makeRigidFracture(tets, std::vector<uint32_t>(tets.tets.size(), 0u), look.strength);
    } else {
        FractureSeedOptions o;
        o.pattern = pattern;
        o.chunkSize = d.chunk;
        o.seed = d.seed;
        const BakedFracture baked = bakeFracture(tets, o);
        fracture = makeRigidFracture(baked.cut.mesh, baked.cut.chunkOfTet, look.strength);
    }
    RigidBreakables::Options ro;
    ro.density = look.density;
    ro.strength = d.strength;
    ro.armAfterSeconds = d.armSeconds;
    ro.restitution = look.glass ? 0.2f : 0.1f;
    if (standing) {
        ro.structural = true;
        ro.anchorBottom = 0.05f;
        ro.breakThrough = 0.7f; // what breaks a pane or a plank wall goes on through it
        RigidFracture::Material m;
        if (structureMaterial(look.name, m)) ro.limits = m.limits; // ice and iron keep the defaults
    }
    const uint32_t id = m_rigid.add(std::move(fracture), d.position, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ro, standing ? glm::vec3(0.0f) : d.velocity);
    if (!id) return 0;
    // A standing one isn't offered to the network (the description doesn't carry it).
    m_items.push_back({ id, source, look.color, look.glass, false, standing ? std::vector<uint8_t>{} : script_net::encode(d), 0, {} });
    offer(m_items.back());
    return id;
}

uint32_t ScriptBreakables::makeStructure(RigidFracture fracture, const glm::vec3& position, const RigidBreakables::Options& options,
                                         std::vector<glm::vec3> chunkColors, const std::string& source) {
    const uint32_t id = m_rigid.add(std::move(fracture), position, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), options);
    if (!id) return 0;
    Item item;
    item.id = id;
    item.source = source;
    item.color = chunkColors.empty() ? glm::vec3(0.55f) : chunkColors.front();
    item.chunkColors = std::move(chunkColors);
    m_items.push_back(std::move(item)); // no network description: not offered
    return id;
}

void ScriptBreakables::offer(Item& item) {
    if (item.netDesc.empty()) return; // a structure: local for now
    if (!item.netId && onMade) item.netId = onMade(item.id, item.source, item.netDesc);
}

void ScriptBreakables::remove(uint32_t id) {
    for (const Item& i : m_items)
        if (i.id == id) {
            if (i.netId && onGone) onGone(i.netId);
            if (onRemoved) onRemoved(id);
        }
    m_rigid.remove(id);
    std::erase_if(m_items, [id](const Item& i) { return i.id == id; });
}

uint32_t ScriptBreakables::idOfNet(uint16_t netId) const {
    for (const Item& i : m_items)
        if (netId && i.netId == netId) return i.id;
    return 0;
}

void ScriptBreakables::replicateAll() {
    for (Item& i : m_items) offer(i);
}

void ScriptBreakables::forgetNetIds() {
    for (Item& i : m_items) i.netId = 0;
}

void ScriptBreakables::setNetId(uint32_t id, uint16_t netId) {
    for (Item& i : m_items)
        if (i.id == id) i.netId = netId;
}

const std::vector<uint8_t>* ScriptBreakables::descOf(uint32_t id) const {
    for (const Item& i : m_items)
        if (i.id == id) return i.netDesc.empty() ? nullptr : &i.netDesc; // a structure has none (local)
    return nullptr;
}

std::string ScriptBreakables::sourceOf(uint32_t id) const {
    for (const Item& i : m_items)
        if (i.id == id) return i.source;
    return {};
}

void ScriptBreakables::setBroken(uint32_t id) {
    for (Item& i : m_items)
        if (i.id == id) i.broken = true;
}

std::vector<std::pair<uint32_t, uint16_t>> ScriptBreakables::netIds() const {
    std::vector<std::pair<uint32_t, uint16_t>> out;
    for (const Item& i : m_items)
        if (i.netId) out.emplace_back(i.id, i.netId);
    return out;
}

std::vector<uint32_t> ScriptBreakables::update(float dt, const std::vector<RigidWorld::Contact>& contacts) {
    m_rigid.step(dt, contacts);
    std::vector<uint32_t> broke;
    for (Item& i : m_items)
        if (!i.broken && m_rigid.bodyCount(i.id) > 1) {
            i.broken = true;
            broke.push_back(i.id);
        }
    return broke;
}

void ScriptBreakables::appendMeshes(std::vector<Vertex>& v, std::vector<uint32_t>& idx, std::vector<Vertex>& gv, std::vector<uint32_t>& gidx) const {
    for (const Item& item : m_items) {
        const RigidFracture* f = m_rigid.fracture(item.id);
        if (!f) continue;
        std::vector<Vertex>& vv = item.glass ? gv : v;
        std::vector<uint32_t>& ii = item.glass ? gidx : idx;
        const size_t first = vv.size();
        for (uint32_t c = 0; c < f->chunks.size(); ++c) {
            if (!m_rigid.chunkPresent(item.id, c)) continue;
            const glm::vec3 color = c < item.chunkColors.size() ? item.chunkColors[c] : item.color;
            // Insides a little deeper than the outside, like a broken stone or plank.
            const glm::vec3 inside = color * 0.78f;
            const glm::mat4 m = m_rigid.chunkTransform(item.id, c);
            appendFaces(f->chunks[c].outerFaces, m, color, vv, ii);
            // Crack faces only once they're open (between two bodies): inside one body they're hidden anyway.
            const std::vector<glm::vec3>& cf = f->chunks[c].crackFaces;
            const RigidWorld::BodyId mine = m_rigid.bodyOf(item.id, c);
            std::vector<glm::vec3> open;
            for (size_t t = 0; t < f->chunks[c].crackFaceNeighbour.size(); ++t)
                if (m_rigid.bodyOf(item.id, f->chunks[c].crackFaceNeighbour[t]) != mine) open.insert(open.end(), cf.begin() + std::ptrdiff_t(t * 3), cf.begin() + std::ptrdiff_t(t * 3 + 3));
            appendFaces(open, m, inside, vv, ii);
        }
        // drawTranslucent: uv.x = how strongly the colour filters, uv.y = milkiness.
        if (item.glass)
            for (size_t i = first; i < vv.size(); ++i) vv[i].uv = glm::vec2(0.4f, 0.05f);
    }
}

void ScriptBreakables::release(const std::string& source) {
    for (const Item& i : m_items)
        if (i.source == source) {
            if (i.netId && onGone) onGone(i.netId);
            if (onRemoved) onRemoved(i.id);
            m_rigid.remove(i.id);
        }
    m_items.erase(std::remove_if(m_items.begin(), m_items.end(), [&](const Item& i) { return i.source == source; }), m_items.end());
}

void ScriptBreakables::clear() {
    if (onRemoved)
        for (const Item& i : m_items) onRemoved(i.id);
    m_rigid.clear();
    m_items.clear();
}

} // namespace kke
