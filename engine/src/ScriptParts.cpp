#include "khy/ScriptParts.h"

#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"
#include "khy/ScriptZones.h"

#include <glm/gtc/matrix_transform.hpp>

#include <lua.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace khy {

using parts::Change;
using parts::FieldDesc;
using parts::FieldType;
using parts::KindDesc;
using parts::ThingId;
using parts::Value;

namespace {

double num(const parts::Store& s, ThingId id, const char* kind, const char* field, double fallback) {
    Value v;
    if (!s.getField(id, kind, field, v)) return fallback;
    if (const auto* d = std::get_if<double>(&v)) return *d;
    if (const auto* i = std::get_if<int64_t>(&v)) return double(*i);
    return fallback;
}
glm::vec3 vec(const parts::Store& s, ThingId id, const char* kind, const char* field, glm::vec3 fallback) {
    Value v;
    if (s.getField(id, kind, field, v))
        if (const auto* g = std::get_if<glm::vec3>(&v)) return *g;
    return fallback;
}
bool flag(const parts::Store& s, ThingId id, const char* kind, const char* field, bool fallback) {
    Value v;
    if (s.getField(id, kind, field, v))
        if (const auto* b = std::get_if<bool>(&v)) return *b;
    return fallback;
}
std::string word(const parts::Store& s, ThingId id, const char* kind, const char* field) {
    Value v;
    if (s.getField(id, kind, field, v))
        if (const auto* t = std::get_if<std::string>(&v)) return *t;
    return {};
}

void pushVec(lua_State* L, const glm::vec3& v) {
    lua_getglobal(L, "Vec");
    lua_pushnumber(L, double(v.x));
    lua_pushnumber(L, double(v.y));
    lua_pushnumber(L, double(v.z));
    lua_call(L, 3, 1);
}

void pushValue(lua_State* L, const Value& v) {
    if (const auto* b = std::get_if<bool>(&v)) lua_pushboolean(L, *b);
    else if (const auto* i = std::get_if<int64_t>(&v)) lua_pushinteger(L, lua_Integer(*i));
    else if (const auto* d = std::get_if<double>(&v)) lua_pushnumber(L, *d);
    else if (const auto* s = std::get_if<std::string>(&v)) lua_pushstring(L, s->c_str());
    else pushVec(L, std::get<glm::vec3>(v));
}

// A Lua value as a Value; false when it is none of them.
bool readValue(lua_State* L, int idx, Value& out) {
    switch (lua_type(L, idx)) {
    case LUA_TBOOLEAN: out = lua_toboolean(L, idx) != 0; return true;
    case LUA_TNUMBER: out = lua_tonumber(L, idx); return true;
    case LUA_TSTRING: out = std::string(lua_tostring(L, idx)); return true;
    case LUA_TTABLE: out = ScriptVM::toVec3(L, idx); return true;
    default: return false;
    }
}

// The table at `idx` as field values; raises the Lua error with `what` when one is not a value.
std::map<std::string, Value> readFields(lua_State* L, int idx, const char* what) {
    std::map<std::string, Value> out;
    idx = lua_absindex(L, idx);
    lua_pushnil(L);
    while (lua_next(L, idx)) {
        if (lua_type(L, -2) == LUA_TSTRING) {
            Value v;
            if (!readValue(L, -1, v)) khy::luaError(L, "%s: field \"%s\" is not a number, word, true/false or Vec", what, lua_tostring(L, -2));
            out[lua_tostring(L, -2)] = v;
        }
        lua_pop(L, 1);
    }
    return out;
}

FieldType typeFromName(const std::string& n, bool& ok) {
    ok = true;
    for (FieldType t : { FieldType::Bool, FieldType::Int, FieldType::Float, FieldType::String, FieldType::Vec3, FieldType::Colour, FieldType::Enum })
        if (n == parts::fieldTypeName(t)) return t;
    ok = false;
    return FieldType::Float;
}

} // namespace

ScriptParts::ScriptParts() {
    parts::registerBuiltinKinds(m_store);
    m_store.onChange = [this](ThingId id, const std::string&, Change change) {
        ++m_changes;
        if (change == Change::ThingRemoved) dropReal(id);
        else apply(id);
    };
}

uint32_t ScriptParts::bodyOf(ThingId id) const {
    const auto it = m_real.find(id);
    return it == m_real.end() ? 0 : it->second.body;
}

int ScriptParts::zoneOf(ThingId id) const {
    const auto it = m_real.find(id);
    return it == m_real.end() ? 0 : it->second.zone;
}

void ScriptParts::dropReal(ThingId id) {
    const auto it = m_real.find(id);
    if (it == m_real.end()) return;
    Real& r = it->second;
    if (r.zone && m_world.zones) {
        m_world.zones->removeOwnedZone(r.zone);
    }
    if (r.light >= 0 && m_world.removeLight) m_world.removeLight(r.light);
    if (r.model && m_world.removeModel) m_world.removeModel(r.model);
    if (r.body && m_world.removeBody) m_world.removeBody(r.body);
    m_real.erase(it);
    m_source.erase(id);
}

// Makes, moves or takes away the real zone, light and model of a thing so they match its parts.
void ScriptParts::apply(ThingId id) {
    const parts::Thing* t = m_store.get(id);
    if (!t) {
        dropReal(id);
        return;
    }
    const glm::vec3 pos = vec(m_store, id, "transform", "pos", glm::vec3(0.0f));
    const float yaw = float(num(m_store, id, "transform", "yaw", 0.0));
    const float scale = float(num(m_store, id, "transform", "scale", 1.0));
    Real& r = m_real[id];
    // zone
    if (m_store.hasPart(id, "zone") && m_world.zones) {
        ZoneDesc d;
        d.name = t->name;
        const std::string shape = word(m_store, id, "zone", "shape");
        zoneShapeFromName(shape.empty() ? "box" : shape, d.shape);
        d.position = pos;
        d.size = vec(m_store, id, "zone", "size", glm::vec3(2.0f)) * scale;
        d.radius = float(num(m_store, id, "zone", "radius", 1.0)) * scale;
        d.height = float(num(m_store, id, "zone", "height", 2.0)) * scale;
        d.yaw = glm::radians(yaw);
        d.who = word(m_store, id, "zone", "who");
        d.enabled = flag(m_store, id, "zone", "enabled", true);
        if (r.zone) m_world.zones->set().set(r.zone, d);
        else r.zone = m_world.zones->addOwnedZone(d, "things");
    } else if (r.zone && m_world.zones) {
        m_world.zones->removeOwnedZone(r.zone);
        r.zone = 0;
    }
    // light
    if (m_store.hasPart(id, "light")) {
        ScriptLights::Desc d;
        d.position = pos;
        d.color = vec(m_store, id, "light", "color", glm::vec3(1.0f));
        d.intensity = float(num(m_store, id, "light", "intensity", 2.0));
        d.range = float(num(m_store, id, "light", "range", 6.0));
        d.shadows = flag(m_store, id, "light", "shadows", false);
        if (r.light >= 0 && m_world.setLight) m_world.setLight(r.light, d);
        else if (r.light < 0 && m_world.addLight) r.light = m_world.addLight(d);
    } else if (r.light >= 0) {
        if (m_world.removeLight) m_world.removeLight(r.light);
        r.light = -1;
    }
    // model
    const std::string asset = m_store.hasPart(id, "model") ? word(m_store, id, "model", "asset") : std::string();
    glm::mat4 m = glm::translate(glm::mat4(1.0f), pos);
    m = glm::rotate(m, glm::radians(yaw), glm::vec3(0, 1, 0));
    m = glm::scale(m, glm::vec3(scale));
    if (r.model && (asset.empty() || asset != r.asset)) {
        if (m_world.removeModel) m_world.removeModel(r.model);
        r.model = 0;
        r.asset.clear();
    }
    if (!asset.empty() && m_world.spawnModel) {
        if (!r.model) {
            r.model = m_world.spawnModel(asset, m);
            r.asset = asset;
        }
        if (r.model && m_world.updateModel) m_world.updateModel(r.model, m, flag(m_store, id, "model", "visible", true), vec(m_store, id, "model", "tint", glm::vec3(1.0f)));
    }
    // body: made again when its shape, size, mass or static changes; only moved when just the place changed
    if (m_store.hasPart(id, "body") && m_world.addBody) {
        World::Body b;
        b.shape = word(m_store, id, "body", "shape");
        if (b.shape.empty()) b.shape = "box";
        b.size = vec(m_store, id, "body", "size", glm::vec3(1.0f)) * scale;
        b.mass = float(num(m_store, id, "body", "mass", 1.0));
        b.isStatic = flag(m_store, id, "body", "static", false) || b.mass <= 0.0f;
        b.pos = pos;
        b.yawDegrees = yaw;
        const World::Body& o = r.bodyDesc;
        const bool same = r.body && b.shape == o.shape && b.size == o.size && b.mass == o.mass && b.isStatic == o.isStatic;
        if (!same) {
            if (r.body && m_world.removeBody) m_world.removeBody(r.body);
            r.body = m_world.addBody(b);
        } else if ((b.pos != o.pos || b.yawDegrees != o.yawDegrees) && m_world.moveBody) {
            m_world.moveBody(r.body, b);
        }
        r.bodyDesc = std::move(b);
    } else if (r.body) {
        if (m_world.removeBody) m_world.removeBody(r.body);
        r.body = 0;
    }
    if (!r.zone && r.light < 0 && !r.model && !r.body) m_real.erase(id);
}

bool ScriptParts::load(const std::string& file, std::string* error) { return m_store.load(file, error); }

bool ScriptParts::reloadFile(const std::string& file, std::string* error) {
    // Read it into a store of its own first, so a broken file changes nothing.
    parts::Store scratch;
    for (const std::string& k : m_store.kindNames())
        if (!scratch.kind(k) && !scratch.registerKind(*m_store.kind(k))) {
            if (error) *error = "part kind \"" + k + "\": " + scratch.lastProblem;
            return false;
        }
    if (!scratch.load(file, error)) return false;
    std::vector<ThingId> mine;
    for (ThingId id : m_store.ids())
        if (!m_source.count(id) || m_source[id].empty()) mine.push_back(id);
    for (ThingId id : mine) m_store.destroy(id);
    for (ThingId id : scratch.ids()) {
        const parts::Thing* t = scratch.get(id);
        const ThingId made = m_store.create(t->name);
        for (const parts::Part& part : t->parts) m_store.addPart(made, part.kind, part.values);
    }
    return true;
}

void ScriptParts::release(const std::string& source) {
    if (source.empty()) return;
    std::vector<ThingId> mine;
    for (const auto& [id, s] : m_source)
        if (s == source) mine.push_back(id);
    for (ThingId id : mine) m_store.destroy(id);
}

void ScriptParts::bind(ScriptVM& vm) {
    m_vm = &vm;
    // thing.create{ name = "lamp", parts = { transform = { pos = Vec(0, 2, 0) }, light = { intensity = 3 } } } -> id
    vm.registerFunction("thing", "create", [this, &vm](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        const std::string name = ScriptVM::fieldString(L, 1, "name", "");
        std::vector<std::pair<std::string, std::map<std::string, Value>>> wanted;
        lua_getfield(L, 1, "parts");
        if (lua_istable(L, -1)) {
            lua_pushnil(L);
            while (lua_next(L, -2)) {
                if (lua_type(L, -2) == LUA_TSTRING) {
                    const std::string kind = lua_tostring(L, -2);
                    if (!m_store.kind(kind)) khy::luaError(L, "thing.create: no kind of part called \"%s\" (thing.kinds() lists them)", kind.c_str());
                    wanted.push_back({ kind, lua_istable(L, -1) ? readFields(L, -1, "thing.create") : std::map<std::string, Value>{} });
                }
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
        const ThingId id = m_store.create(name);
        m_source[id] = vm.currentSource();
        // transform first: the others read it when they are made
        std::stable_sort(wanted.begin(), wanted.end(), [](const auto& a, const auto& b) { return a.first == "transform" && b.first != "transform"; });
        for (const auto& [kind, values] : wanted)
            if (!m_store.addPart(id, kind, values)) {
                const std::string why = m_store.lastProblem;
                m_store.destroy(id);
                khy::luaError(L, "thing.create: %s", why.c_str());
            }
        lua_pushinteger(L, lua_Integer(id));
        return 1;
    });
    vm.registerFunction("thing", "destroy", [this](lua_State* L) {
        m_store.destroy(ThingId(luaL_checkinteger(L, 1)));
        return 0;
    });
    // thing.add(id, kind [, fields]) -> true | false, reason
    vm.registerFunction("thing", "add", [this](lua_State* L) {
        const ThingId id = ThingId(luaL_checkinteger(L, 1));
        const std::string kind = luaL_checkstring(L, 2);
        const auto values = lua_istable(L, 3) ? readFields(L, 3, "thing.add") : std::map<std::string, Value>{};
        if (m_store.addPart(id, kind, values)) {
            lua_pushboolean(L, 1);
            return 1;
        }
        lua_pushboolean(L, 0);
        lua_pushstring(L, m_store.lastProblem.c_str());
        return 2;
    });
    vm.registerFunction("thing", "remove", [this](lua_State* L) {
        lua_pushboolean(L, m_store.removePart(ThingId(luaL_checkinteger(L, 1)), luaL_checkstring(L, 2)));
        return 1;
    });
    vm.registerFunction("thing", "has", [this](lua_State* L) {
        lua_pushboolean(L, m_store.hasPart(ThingId(luaL_checkinteger(L, 1)), luaL_checkstring(L, 2)));
        return 1;
    });
    // thing.get(id, kind [, field]) -> a value, or a table of every field
    vm.registerFunction("thing", "get", [this](lua_State* L) {
        const ThingId id = ThingId(luaL_checkinteger(L, 1));
        const std::string kind = luaL_checkstring(L, 2);
        const parts::Thing* t = m_store.get(id);
        const parts::Part* p = t ? t->find(kind) : nullptr;
        if (!p) {
            lua_pushnil(L);
            return 1;
        }
        if (lua_isstring(L, 3)) {
            const auto v = p->values.find(lua_tostring(L, 3));
            if (v == p->values.end()) lua_pushnil(L);
            else pushValue(L, v->second);
            return 1;
        }
        lua_createtable(L, 0, int(p->values.size()));
        for (const auto& [name, v] : p->values) {
            pushValue(L, v);
            lua_setfield(L, -2, name.c_str());
        }
        return 1;
    });
    // thing.set(id, kind, field, value) or thing.set(id, kind, { field = value })
    vm.registerFunction("thing", "set", [this](lua_State* L) {
        const ThingId id = ThingId(luaL_checkinteger(L, 1));
        const std::string kind = luaL_checkstring(L, 2);
        if (!m_store.hasPart(id, kind)) khy::luaError(L, "thing.set: thing %d has no \"%s\" part (thing.add makes one)", int(id), kind.c_str());
        std::map<std::string, Value> values;
        if (lua_type(L, 3) == LUA_TTABLE) values = readFields(L, 3, "thing.set");
        else {
            Value v;
            if (!readValue(L, 4, v)) khy::luaError(L, "thing.set: the value is not a number, word, true/false or Vec");
            values[luaL_checkstring(L, 3)] = v;
        }
        for (const auto& [field, v] : values)
            if (!m_store.setField(id, kind, field, v)) khy::luaError(L, "thing.set: %s", m_store.lastProblem.c_str());
        return 0;
    });
    vm.registerFunction("thing", "find", [this](lua_State* L) {
        const ThingId id = m_store.find(luaL_checkstring(L, 1));
        if (id) lua_pushinteger(L, lua_Integer(id));
        else lua_pushnil(L);
        return 1;
    });
    vm.registerFunction("thing", "query", [this](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        std::vector<std::string> kinds;
        for (int i = 1;; ++i) {
            lua_rawgeti(L, 1, i);
            if (!lua_isstring(L, -1)) {
                lua_pop(L, 1);
                break;
            }
            kinds.push_back(lua_tostring(L, -1));
            lua_pop(L, 1);
        }
        const std::vector<ThingId> ids = m_store.with(kinds);
        lua_createtable(L, int(ids.size()), 0);
        for (size_t i = 0; i < ids.size(); ++i) {
            lua_pushinteger(L, lua_Integer(ids[i]));
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
    // thing.kinds() -> { {name, tip, open, fields = { {name, type, default, min, max, tip, unit, options, sync} } } }
    vm.registerFunction("thing", "kinds", [this](lua_State* L) {
        const std::vector<std::string> names = m_store.kindNames();
        lua_createtable(L, int(names.size()), 0);
        for (size_t i = 0; i < names.size(); ++i) {
            const KindDesc& k = *m_store.kind(names[i]);
            lua_createtable(L, 0, 4);
            lua_pushstring(L, k.name.c_str());
            lua_setfield(L, -2, "name");
            lua_pushstring(L, k.tip.c_str());
            lua_setfield(L, -2, "tip");
            lua_pushboolean(L, k.open);
            lua_setfield(L, -2, "open");
            lua_createtable(L, int(k.fields.size()), 0);
            for (size_t f = 0; f < k.fields.size(); ++f) {
                const FieldDesc& fd = k.fields[f];
                lua_createtable(L, 0, 9);
                lua_pushstring(L, fd.name.c_str());
                lua_setfield(L, -2, "name");
                lua_pushstring(L, parts::fieldTypeName(fd.type));
                lua_setfield(L, -2, "type");
                pushValue(L, fd.def);
                lua_setfield(L, -2, "default");
                if (fd.max > fd.min) {
                    lua_pushnumber(L, fd.min);
                    lua_setfield(L, -2, "min");
                    lua_pushnumber(L, fd.max);
                    lua_setfield(L, -2, "max");
                }
                lua_pushstring(L, fd.tip.c_str());
                lua_setfield(L, -2, "tip");
                lua_pushstring(L, fd.unit.c_str());
                lua_setfield(L, -2, "unit");
                lua_pushinteger(L, fd.syncBits);
                lua_setfield(L, -2, "sync");
                if (!fd.options.empty()) {
                    lua_createtable(L, int(fd.options.size()), 0);
                    for (size_t o = 0; o < fd.options.size(); ++o) {
                        lua_pushstring(L, fd.options[o].c_str());
                        lua_rawseti(L, -2, lua_Integer(o) + 1);
                    }
                    lua_setfield(L, -2, "options");
                }
                lua_rawseti(L, -2, lua_Integer(f) + 1);
            }
            lua_setfield(L, -2, "fields");
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
    // thing.register{ name, tip, open, fields = { {name, type, default, min, max, tip, unit, options, sync} } }
    vm.registerFunction("thing", "register", [this](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        KindDesc k;
        k.name = ScriptVM::fieldString(L, 1, "name", "");
        k.tip = ScriptVM::fieldString(L, 1, "tip", "");
        k.open = ScriptVM::fieldBool(L, 1, "open", false);
        lua_getfield(L, 1, "fields");
        if (lua_istable(L, -1))
            for (int i = 1;; ++i) {
                lua_rawgeti(L, -1, i);
                if (!lua_istable(L, -1)) {
                    lua_pop(L, 1);
                    break;
                }
                FieldDesc f;
                f.name = ScriptVM::fieldString(L, -1, "name", "");
                bool ok = false;
                f.type = typeFromName(ScriptVM::fieldString(L, -1, "type", "float"), ok);
                if (!ok) khy::luaError(L, "thing.register: field \"%s\": type must be bool, int, float, string, vec3, colour or enum", f.name.c_str());
                f.min = double(ScriptVM::fieldNumber(L, -1, "min", 0.0f));
                f.max = double(ScriptVM::fieldNumber(L, -1, "max", 0.0f));
                f.tip = ScriptVM::fieldString(L, -1, "tip", "");
                f.unit = ScriptVM::fieldString(L, -1, "unit", "");
                f.syncBits = int(ScriptVM::fieldNumber(L, -1, "sync", 0.0f));
                lua_getfield(L, -1, "options");
                if (lua_istable(L, -1))
                    for (int o = 1;; ++o) {
                        lua_rawgeti(L, -1, o);
                        if (!lua_isstring(L, -1)) {
                            lua_pop(L, 1);
                            break;
                        }
                        f.options.push_back(lua_tostring(L, -1));
                        lua_pop(L, 1);
                    }
                lua_pop(L, 1);
                lua_getfield(L, -1, "default");
                if (!lua_isnil(L, -1)) {
                    Value v;
                    if (!readValue(L, -1, v)) khy::luaError(L, "thing.register: field \"%s\": the default is not a number, word, true/false or Vec", f.name.c_str());
                    f.def = v;
                }
                lua_pop(L, 1);
                k.fields.push_back(std::move(f));
                lua_pop(L, 1);
            }
        lua_pop(L, 1);
        if (!m_store.registerKind(std::move(k))) khy::luaError(L, "thing.register: %s", m_store.lastProblem.c_str());
        return 0;
    });
}

} // namespace khy
