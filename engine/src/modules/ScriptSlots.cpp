// slots.*: places on a character's body where things are worn or carried (G135, Kees 2026-11-28: "this should not be
// an engine thing that is hard-coded, this is dynamic and it should also be possible through Lua").
//
// A slot is an interactions.json shape of kind "slot" on the character's model: a bone (canonicalBoneName spelling),
// a place and turn in that bone's space, and optional tags an item needs to fit. The editor's character viewer places
// them and saves through its Save interactions; slots.add and slots.remove change only the running game's copy
// (Kees's "nothing automatic": nothing is written to a file from Lua).
//
// Credit (idea only, nothing copied): Unreal's skeletal mesh sockets, a named frame on a bone that things attach to
// (https://dev.epicgames.com/documentation/en-us/unreal-engine/skeletal-mesh-sockets-in-unreal-engine), and Godot's
// BoneAttachment3D (https://docs.godotengine.org/en/stable/classes/class_boneattachment3d.html). Here the data lives
// with the asset's other interaction shapes so one editor and one file hold them.
#include "khy/modules/ScriptModule.h"

#include "khy/AnimRig.h"
#include "khy/Interactions.h"
#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"
#include "khy/modules/ModelModule.h"

#include <lua.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace khy {

namespace {

// The bone a slot rides on, by canonical name; -1 when the model has none such.
int slotBone(const ModelData& rig, const std::string& name) {
    if (const int exact = rig.findBone(name); exact >= 0) return exact;
    const std::string want = canonicalBoneName(name);
    for (size_t i = 0; i < rig.bones.size(); ++i)
        if (canonicalBoneName(rig.bones[i].name) == want) return static_cast<int>(i);
    return -1;
}

glm::vec3 unitOr(const glm::vec3& v, const glm::vec3& fallback) {
    const float l = glm::length(v);
    return l > 1e-6f ? v / l : fallback;
}

void pushSlot(lua_State* L, const interact::Shape& s) {
    lua_createtable(L, 0, 5);
    lua_pushstring(L, s.name.c_str());
    lua_setfield(L, -2, "name");
    lua_pushstring(L, s.bone.c_str());
    lua_setfield(L, -2, "bone");
    ScriptVM::pushVec3(L, s.position);
    lua_setfield(L, -2, "pos");
    ScriptVM::pushVec3(L, s.rotationDegrees);
    lua_setfield(L, -2, "rot");
    lua_createtable(L, int(s.fits.size()), 0);
    for (size_t i = 0; i < s.fits.size(); ++i) {
        lua_pushstring(L, s.fits[i].c_str());
        lua_rawseti(L, -2, lua_Integer(i) + 1);
    }
    lua_setfield(L, -2, "fits");
}

} // namespace

void ScriptModule::bindSlots() {
    auto* models = m_app->getModule<ModelModule>();
    if (!models) return;
    ScriptVM& vm = *m_vm;
    auto body = [models](lua_State* L, int at, const char* what) {
        const auto inst = ModelModule::InstanceId(luaL_checkinteger(L, at));
        if (!models->instanceModel(inst)) khy::luaError(L, "%s: %d is not a model instance", what, int(inst));
        return inst;
    };
    auto slotOf = [this](ModelModule::InstanceId inst, const std::string& name) -> const interact::Shape* {
        const interact::Entry* e = interactionsOf(inst);
        if (!e) return nullptr;
        const int i = e->find(name);
        return i >= 0 && e->shapes[size_t(i)].kind == interact::ShapeKind::Slot ? &e->shapes[size_t(i)] : nullptr;
    };
    auto rigOf = [models](ModelModule::InstanceId inst) { return models->model(models->instanceModel(inst)); };

    // slots.list(inst) -> { {name, bone, pos, rot, fits}, ... }: the character's slots (pos and rot in the bone's space).
    vm.registerFunction("slots", "list", [this, body](lua_State* L) {
        const auto inst = body(L, 1, "slots.list");
        const interact::Entry* e = interactionsOf(inst);
        lua_createtable(L, 0, 0);
        if (!e) return 1;
        int n = 0;
        for (const interact::Shape& s : e->shapes) {
            if (s.kind != interact::ShapeKind::Slot) continue;
            pushSlot(L, s);
            lua_rawseti(L, -2, ++n);
        }
        return 1;
    });
    // slots.where(inst, name) -> pos, forward, up (the world, now) or nil when it has no such slot or bone.
    vm.registerFunction("slots", "where", [models, body, slotOf, rigOf](lua_State* L) {
        const auto inst = body(L, 1, "slots.where");
        const interact::Shape* s = slotOf(inst, luaL_checkstring(L, 2));
        const ModelData* rig = rigOf(inst);
        const int b = s && rig ? slotBone(*rig, s->bone) : -1;
        const std::vector<glm::mat4> bones = models->boneWorld(inst);
        if (b < 0 || size_t(b) >= bones.size()) {
            lua_pushnil(L);
            return 1;
        }
        const glm::mat4 w = models->transform(inst) * bones[size_t(b)] * s->local();
        ScriptVM::pushVec3(L, glm::vec3(w[3]));
        ScriptVM::pushVec3(L, unitOr(glm::vec3(w[2]), { 0.0f, 0.0f, 1.0f }));
        ScriptVM::pushVec3(L, unitOr(glm::vec3(w[1]), { 0.0f, 1.0f, 0.0f }));
        return 3;
    });
    // slots.attach(inst, name, item [, scale]) -> ok [, why]: the item rides in that slot (ModelModule::attach) until
    // slots.detach. The slot's place replaces the item's own transform, so its spawn scale is lost: `scale` (a number or
    // a Vec, per axis) sizes it in the slot (Chaos Buddies' helmets fitted to the mannequin's head).
    vm.registerFunction("slots", "attach", [this, models, body, slotOf, rigOf](lua_State* L) {
        const auto inst = body(L, 1, "slots.attach");
        const std::string name = luaL_checkstring(L, 2);
        const auto item = body(L, 3, "slots.attach");
        const interact::Shape* s = slotOf(inst, name);
        const ModelData* rig = rigOf(inst);
        std::string why;
        int b = -1;
        if (!s) why = "the character has no slot '" + name + "' (slots.list shows them)";
        else if (!rig || (b = slotBone(*rig, s->bone)) < 0) why = "the character has no bone '" + s->bone + "' for slot '" + name + "'";
        else if (!s->fits.empty()) {
            const std::vector<std::string> tags = tagsOf(item);
            const bool fits = std::any_of(s->fits.begin(), s->fits.end(), [&](const std::string& f) { return std::find(tags.begin(), tags.end(), f) != tags.end(); });
            if (!fits) why = "the item carries none of the slot's tags (fits)";
        }
        if (!why.empty()) {
            lua_pushboolean(L, 0);
            lua_pushstring(L, why.c_str());
            return 2;
        }
        glm::vec3 k(1.0f);
        if (lua_isnumber(L, 4)) k = glm::vec3(static_cast<float>(lua_tonumber(L, 4)));
        else if (!lua_isnoneornil(L, 4)) k = ScriptVM::toVec3(L, 4, glm::vec3(1.0f));
        glm::mat4 local = s->local();
        local[0] *= k.x;
        local[1] *= k.y;
        local[2] *= k.z;
        models->attach(item, inst, b, local);
        lua_pushboolean(L, 1);
        return 1;
    });
    // slots.detach(item): lets go of an item a slot holds (it stays where it was).
    vm.registerFunction("slots", "detach", [models, body](lua_State* L) {
        models->detach(body(L, 1, "slots.detach"));
        return 0;
    });
    // slots.add(inst, {name, bone, pos, rot, fits}) -> ok [, why]: a new slot (or the same name changed) for every copy of
    // the character's asset, in the running game only; the editor's Save interactions keeps it.
    vm.registerFunction("slots", "add", [this, body, rigOf](lua_State* L) {
        const auto inst = body(L, 1, "slots.add");
        luaL_checktype(L, 2, LUA_TTABLE);
        interact::Shape s;
        s.kind = interact::ShapeKind::Slot;
        s.halfSize = glm::vec3(0.05f);
        lua_getfield(L, 2, "name");
        s.name = lua_isstring(L, -1) ? lua_tostring(L, -1) : "";
        lua_pop(L, 1);
        lua_getfield(L, 2, "bone");
        s.bone = lua_isstring(L, -1) ? lua_tostring(L, -1) : "";
        lua_pop(L, 1);
        lua_getfield(L, 2, "pos");
        s.position = ScriptVM::toVec3(L, -1, glm::vec3(0.0f));
        lua_pop(L, 1);
        lua_getfield(L, 2, "rot");
        s.rotationDegrees = ScriptVM::toVec3(L, -1, glm::vec3(0.0f));
        lua_pop(L, 1);
        lua_getfield(L, 2, "fits");
        if (lua_istable(L, -1))
            for (lua_Integer i = 1;; ++i) {
                lua_rawgeti(L, -1, i);
                if (!lua_isstring(L, -1)) {
                    lua_pop(L, 1);
                    break;
                }
                s.fits.emplace_back(lua_tostring(L, -1));
                lua_pop(L, 1);
            }
        lua_pop(L, 1);
        std::string why;
        const ModelData* rig = rigOf(inst);
        if (s.name.empty()) why = "give the slot a name";
        else if (s.bone.empty()) why = "give the slot a bone (\"pelvis\", \"spine_03\", ...)";
        else if (!rig || slotBone(*rig, s.bone) < 0) why = "the character has no bone '" + s.bone + "'";
        std::string key;
        const interact::Entry* now = why.empty() ? interactionsOf(inst, &key) : nullptr;
        if (why.empty() && key.empty()) why = "this model is not an asset interactions.json can file (load it with models.load)";
        if (!why.empty()) {
            lua_pushboolean(L, 0);
            lua_pushstring(L, why.c_str());
            return 2;
        }
        interact::Entry e = now ? *now : interact::Entry{};
        if (const int i = e.find(s.name); i >= 0) e.shapes[size_t(i)] = s;
        else e.shapes.push_back(s);
        interactions().put(key, e);
        lua_pushboolean(L, 1);
        return 1;
    });
    // slots.remove(inst, name) -> true when there was one: in the running game only, as slots.add.
    vm.registerFunction("slots", "remove", [this, body](lua_State* L) {
        const auto inst = body(L, 1, "slots.remove");
        const std::string name = luaL_checkstring(L, 2);
        std::string key;
        const interact::Entry* now = interactionsOf(inst, &key);
        const int i = now ? now->find(name) : -1;
        if (i < 0 || now->shapes[size_t(i)].kind != interact::ShapeKind::Slot) {
            lua_pushboolean(L, 0);
            return 1;
        }
        interact::Entry e = *now;
        e.shapes.erase(e.shapes.begin() + i);
        interactions().put(key, e);
        lua_pushboolean(L, 1);
        return 1;
    });
}

} // namespace khy
