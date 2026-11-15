// Interactions at run time (task 158-6, kke/Interactions.h, docs/SCRIPTING.md "interact.*").
//
// One file per game, <game>/interactions.json: per asset, its tags and its
// grab, sit and use shapes in the model's own space. Scripts ask per
// instance (interact.points, interact.has, interact.inside, interact.near);
// the answer is the file's shapes put where the instance stands now. Dev
// builds read a changed file again twice a second.
#include "kke/modules/ScriptModule.h"

#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/LuaAux.h"
#include "kke/ScriptVM.h"
#include "kke/modules/ModelModule.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

namespace kke {

namespace {
constexpr size_t kMaxNear = 64; // results interact.near gives back

glm::vec3 unit(const glm::vec3& v, const glm::vec3& fallback) {
    const float l2 = glm::dot(v, v);
    return l2 > 1e-12f ? v / std::sqrt(l2) : fallback;
}
} // namespace

interact::Table& ScriptModule::interactions() {
    const std::string folder = gameFolder();
    m_interactions.setFile(folder.empty() ? std::filesystem::path() : std::filesystem::path(folder) / "interactions.json");
    if (m_interactions.all().empty() && m_interactions.problem().empty() && m_interactScan <= 0.0) {
        m_interactions.refresh();
        m_interactScan = 0.5;
    }
    return m_interactions;
}

const interact::Entry* ScriptModule::interactionsOf(ModelModule::InstanceId instance, std::string* key) {
    interact::Table& table = interactions();
    if (const std::string* p = prefabOf(instance)) {
        // A prefab copy: its own entry, else its model's (a torch prefab is held like the torch).
        const std::string own = "prefab:" + *p;
        if (key) *key = own;
        if (const interact::Entry* e = table.get(own)) return e;
        if (const prefab::Prefab* pf = prefabs().get(*p))
            if (const interact::Entry* e = table.get(pf->model)) {
                if (key) *key = pf->model;
                return e;
            }
        return nullptr;
    }
    const std::string asset = assetOf(instance);
    if (key) *key = asset;
    return asset.empty() ? nullptr : table.get(asset);
}

const interact::Entry* ScriptModule::interactionsOfModel(ModelModule::ModelId model) {
    const std::string asset = assetOfModel(model);
    return asset.empty() ? nullptr : interactions().get(asset);
}

std::string ScriptModule::copyKey(ModelModule::InstanceId instance) const {
    if (const GenOrigin* o = generatedBy(instance); o && !o->generator.empty() && o->index > 0)
        return "gen:" + o->generator + "/" + std::to_string(o->seed) + "#" + std::to_string(o->index);
    return placedKey(instance);
}

std::vector<std::string> ScriptModule::tagsOf(ModelModule::InstanceId instance, bool* own) {
    std::string asset;
    interactionsOf(instance, &asset); // a prefab copy's own entry, else its model's (the key it is filed under)
    return interact::tagsFor(interactions(), asset, copyKey(instance), own);
}

void ScriptModule::updateInteractions(float dt) {
    if (!dev::kEnabled || m_interactions.file().empty()) return;
    if ((m_interactScan -= double(dt)) > 0.0) return;
    m_interactScan = 0.5;
    m_interactions.refresh();
}

// ---------------------------------------------------------------- interact.* in Lua

void ScriptModule::bindInteractions() {
    auto* models = m_app->getModule<ModelModule>();
    if (!models) return;
    ScriptVM& vm = *m_vm;
    auto instanceArg = [models](lua_State* L, const char* what) {
        const auto inst = ModelModule::InstanceId(luaL_checkinteger(L, 1));
        if (!models->instanceModel(inst)) kke::luaError(L, "%s: %d is not a model instance", what, int(inst));
        return inst;
    };
    // interact.tags(inst) -> { "pickup", ... } (empty when it has none).
    vm.registerFunction("interact", "tags", [this, instanceArg](lua_State* L) {
        const std::vector<std::string> tags = tagsOf(instanceArg(L, "interact.tags")); // this copy's own, else its asset's
        lua_createtable(L, int(tags.size()), 0);
        for (size_t i = 0; i < tags.size(); ++i) {
            lua_pushstring(L, tags[i].c_str());
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
    // interact.has(inst, tag) -> boolean.
    vm.registerFunction("interact", "has", [this, instanceArg](lua_State* L) {
        const std::vector<std::string> tags = tagsOf(instanceArg(L, "interact.has"));
        lua_pushboolean(L, std::find(tags.begin(), tags.end(), std::string(luaL_checkstring(L, 2))) != tags.end());
        return 1;
    });
    // interact.points(inst [, kind]) -> { {name, kind, pos, forward, up, half, hand, hands}, ... } where they are now.
    vm.registerFunction("interact", "points", [this, models, instanceArg](lua_State* L) {
        const auto inst = instanceArg(L, "interact.points");
        interact::ShapeKind only = interact::ShapeKind::Count;
        if (!lua_isnoneornil(L, 2) && !interact::kindFromName(luaL_checkstring(L, 2), only))
            return luaL_error(L, "interact.points: kind must be grab, sit or use, not '%s'", lua_tostring(L, 2));
        const interact::Entry* e = interactionsOf(inst);
        const glm::mat4 at = models->transform(inst);
        lua_createtable(L, 0, 0);
        if (!e) return 1;
        int n = 0;
        for (const interact::Shape& s : e->shapes) {
            if (only != interact::ShapeKind::Count && s.kind != only) continue;
            const glm::mat4 w = interact::shapeWorld(at, s);
            lua_createtable(L, 0, 8);
            lua_pushstring(L, s.name.c_str());
            lua_setfield(L, -2, "name");
            lua_pushstring(L, interact::kindName(s.kind));
            lua_setfield(L, -2, "kind");
            ScriptVM::pushVec3(L, glm::vec3(w[3]));
            lua_setfield(L, -2, "pos");
            ScriptVM::pushVec3(L, unit(glm::vec3(w[2]), { 0.0f, 0.0f, 1.0f }));
            lua_setfield(L, -2, "forward");
            ScriptVM::pushVec3(L, unit(glm::vec3(w[1]), { 0.0f, 1.0f, 0.0f }));
            lua_setfield(L, -2, "up");
            ScriptVM::pushVec3(L, s.halfSize * glm::vec3(glm::length(glm::vec3(w[0])), glm::length(glm::vec3(w[1])), glm::length(glm::vec3(w[2]))));
            lua_setfield(L, -2, "half");
            if (s.kind == interact::ShapeKind::Grab) {
                lua_pushstring(L, interact::handName(s.hand));
                lua_setfield(L, -2, "hand");
            }
            lua_pushstring(L, interact::handsName(s.hands));
            lua_setfield(L, -2, "hands");
            lua_rawseti(L, -2, ++n);
        }
        return 1;
    });
    // interact.inside(inst, shape, pos) -> boolean: pos is in that sit area or use zone (or near that grab point).
    vm.registerFunction("interact", "inside", [this, models, instanceArg](lua_State* L) {
        const auto inst = instanceArg(L, "interact.inside");
        const std::string name = luaL_checkstring(L, 2);
        const glm::vec3 pos = ScriptVM::toVec3(L, 3, glm::vec3(NAN));
        if (!std::isfinite(pos.x + pos.y + pos.z)) return luaL_error(L, "interact.inside: pos must be a Vec");
        const interact::Entry* e = interactionsOf(inst);
        const int i = e ? e->find(name) : -1;
        if (i < 0) return luaL_error(L, "interact.inside: model %d has no shape '%s' (interact.points lists them)", int(inst), name.c_str());
        lua_pushboolean(L, interact::inside(models->transform(inst), e->shapes[size_t(i)], pos));
        return 1;
    });
    // interact.near(pos, radius [, tag]) -> { inst, ... } nearest first: the things with interactions (and that tag) close by.
    vm.registerFunction("interact", "near", [this, models](lua_State* L) {
        const glm::vec3 pos = ScriptVM::toVec3(L, 1, glm::vec3(NAN));
        const float radius = float(luaL_checknumber(L, 2));
        if (!std::isfinite(pos.x + pos.y + pos.z) || !std::isfinite(radius)) return luaL_error(L, "interact.near: pos must be a Vec and radius a number");
        const std::string tag = luaL_optstring(L, 3, "");
        if (interactions().all().empty()) {
            lua_createtable(L, 0, 0);
            return 1;
        }
        std::vector<std::pair<float, ModelModule::InstanceId>> found;
        const float r2 = radius * radius;
        for (ModelModule::InstanceId id : models->instanceIds()) {
            const glm::vec3 d = glm::vec3(models->transform(id)[3]) - pos;
            const float d2 = glm::dot(d, d);
            if (d2 > r2) continue;
            if (tag.empty()) {
                if (!interactionsOf(id) && !interactions().get("copy:" + copyKey(id))) continue;
            } else {
                const std::vector<std::string> tags = tagsOf(id);
                if (std::find(tags.begin(), tags.end(), tag) == tags.end()) continue;
            }
            found.emplace_back(d2, id);
        }
        std::sort(found.begin(), found.end());
        if (found.size() > kMaxNear) found.resize(kMaxNear);
        lua_createtable(L, int(found.size()), 0);
        for (size_t i = 0; i < found.size(); ++i) {
            lua_pushinteger(L, lua_Integer(found[i].second));
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
}

} // namespace kke
