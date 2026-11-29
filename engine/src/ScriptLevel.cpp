#include "kke/ScriptLevel.h"
#include "kke/Isolation.h"

#include "kke/Hlod.h"
#include "kke/Level.h"
#include "kke/ModelAsset.h"
#include "kke/LuaAux.h"
#include "kke/ScriptVM.h"

#include <lua.h>

#include <nlohmann/json.hpp>

#include <filesystem>
#include <map>
#include <fstream>
#include <sstream>
#include <utility>

namespace kke {

std::string levelFile(const std::string& gameFolder, const std::string& n) {
    namespace fs = std::filesystem;
    if (n.find('/') == std::string::npos && n.find('.') == std::string::npos) return (fs::path(gameFolder) / "levels" / (n + ".level.json")).string();
    const fs::path p(n);
    return p.is_absolute() ? n : (fs::path(gameFolder) / p).string();
}

namespace {

// Levels a script made in memory (blockout.define): read, boxes, problems, bake and instances find them by name first.
std::map<std::string, Level>& definedLevels() {
    static std::map<std::string, Level> levels;
    return levels;
}

void pushVec(lua_State* L, const glm::vec3& v, const char* key) {
    lua_getglobal(L, "Vec");
    lua_pushnumber(L, double(v.x));
    lua_pushnumber(L, double(v.y));
    lua_pushnumber(L, double(v.z));
    lua_call(L, 3, 1);
    lua_setfield(L, -2, key);
}

} // namespace

void bindLevelLua(ScriptVM& vm, const std::function<std::string()>& gameFolder, const std::function<void(const std::string&)>& read) {
    // The file a script asks for, told to `read` (the Scripts module watches it).
    auto fileOf = [read](const std::string& folder, const std::string& name) {
        if (definedLevels().count(name)) return name; // made in memory (blockout.define)
        std::string file = levelFile(folder, name);
        if (read) read(file);
        return file;
    };
    // A level with its instances (func_instance) expanded; each placed file is watched too.
    auto loadLevel = [gameFolder, fileOf](const std::string& file, Level& level, std::string* why) {
        const auto made = definedLevels().find(file);
        if (made != definedLevels().end()) level = made->second;
        else if (!level.load(file, why)) return false;
        const std::string folder = gameFolder();
        return expandLevelInstances(level, [&](const std::string& name, Level& inner, std::string* e) {
            const auto m = definedLevels().find(name);
            if (m != definedLevels().end()) {
                inner = m->second;
                return true;
            }
            return inner.load(fileOf(folder, name), e);
        }, why);
    };
    // blockout.define(name, level): a level made by a script (a generated map), kept in memory under `name`; nil forgets it.
    vm.registerFunction("blockout", "define", [](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        if (lua_isnoneornil(L, 2)) {
            definedLevels().erase(name);
            return 0;
        }
        luaL_checktype(L, 2, LUA_TTABLE);
        nlohmann::json j = ScriptVM::toJson(L, 2);
        if (!j.is_object()) kke::luaError(L, "blockout.define: the level must be a table");
        for (const char* list : { "brushes", "entities" })
            if (j.contains(list) && j[list].is_object() && j[list].empty()) j[list] = nlohmann::json::array(); // {} from Lua
        if (j.contains("brushes") && j["brushes"].is_array())
            for (auto& b : j["brushes"])
                if (b.is_object() && b.value("cut", false)) b["op"] = "subtract";
        Level level;
        std::string why;
        if (!level.fromJson(j.dump(), &why)) kke::luaError(L, "blockout.define: %s", why.c_str());
        definedLevels()[name] = std::move(level);
        return 0;
    });
    // blockout.read(name) -> { grid, brushes = { {name, shape, pos, size, yaw, material} }, entities = { {class, pos, yaw, props} } }
    vm.registerFunction("blockout", "read", [gameFolder, fileOf, loadLevel](lua_State* L) {
        const std::string file = fileOf(gameFolder(), luaL_checkstring(L, 1));
        Level level;
        std::string why;
        if (!loadLevel(file, level, &why)) kke::luaError(L, "blockout.read: %s", why.c_str());
        lua_createtable(L, 0, 3);
        lua_pushnumber(L, double(level.grid));
        lua_setfield(L, -2, "grid");
        lua_createtable(L, int(level.brushes.size()), 0);
        for (size_t i = 0; i < level.brushes.size(); ++i) {
            const LevelBrush& b = level.brushes[i];
            lua_createtable(L, 0, 6);
            lua_pushstring(L, b.name.c_str());
            lua_setfield(L, -2, "name");
            lua_pushstring(L, levelShapeName(b.shape));
            lua_setfield(L, -2, "shape");
            pushVec(L, b.position, "pos");
            pushVec(L, b.size, "size");
            lua_pushnumber(L, double(b.yaw));
            lua_setfield(L, -2, "yaw");
            lua_pushstring(L, b.material.c_str());
            lua_setfield(L, -2, "material");
            lua_pushboolean(L, b.subtract ? 1 : 0);
            lua_setfield(L, -2, "cut");
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        lua_setfield(L, -2, "brushes");
        lua_createtable(L, int(level.entities.size()), 0);
        for (size_t i = 0; i < level.entities.size(); ++i) {
            const LevelEntity& e = level.entities[i];
            lua_createtable(L, 0, 4);
            lua_pushstring(L, e.classname.c_str());
            lua_setfield(L, -2, "class");
            pushVec(L, e.position, "pos");
            lua_pushnumber(L, double(e.yaw));
            lua_setfield(L, -2, "yaw");
            lua_createtable(L, 0, int(e.props.size()));
            for (const auto& [k, v] : e.props) {
                lua_pushstring(L, v.c_str());
                lua_setfield(L, -2, k.c_str());
            }
            lua_setfield(L, -2, "props");
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        lua_setfield(L, -2, "entities");
        return 1;
    });
    // blockout.problems(name) -> { {kind = "error"|"warning"|"info", text, brush}, ... }
    vm.registerFunction("blockout", "problems", [gameFolder, fileOf, loadLevel](lua_State* L) {
        const std::string file = fileOf(gameFolder(), luaL_checkstring(L, 1));
        Level level;
        std::string why;
        if (!loadLevel(file, level, &why)) kke::luaError(L, "blockout.problems: %s", why.c_str());
        const auto problems = levelProblems(level);
        lua_createtable(L, int(problems.size()), 0);
        for (size_t i = 0; i < problems.size(); ++i) {
            lua_createtable(L, 0, 3);
            const char* kind = problems[i].kind == LevelProblem::Kind::Error ? "error" : problems[i].kind == LevelProblem::Kind::Warning ? "warning" : "info";
            lua_pushstring(L, kind);
            lua_setfield(L, -2, "kind");
            lua_pushstring(L, problems[i].text.c_str());
            lua_setfield(L, -2, "text");
            if (problems[i].brush >= 0) {
                lua_pushinteger(L, problems[i].brush + 1);
                lua_setfield(L, -2, "brush");
            }
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
    // blockout.boxes(name) -> {{pos, size, yaw, brush, material, shape, points, layers, collidesWith}, ...}: boxes for physics.box, with the cuts taken out
    vm.registerFunction("blockout", "boxes", [gameFolder, fileOf, loadLevel](lua_State* L) {
        const std::string file = fileOf(gameFolder(), luaL_checkstring(L, 1));
        Level level;
        std::string why;
        if (!loadLevel(file, level, &why)) kke::luaError(L, "blockout.boxes: %s", why.c_str());
        const std::vector<LevelBox> boxes = levelCollisionBoxes(level);
        lua_createtable(L, int(boxes.size()), 0);
        for (size_t i = 0; i < boxes.size(); ++i) {
            lua_createtable(L, 0, 7);
            pushVec(L, boxes[i].position, "pos");
            pushVec(L, boxes[i].size, "size");
            lua_pushnumber(L, double(boxes[i].yaw));
            lua_setfield(L, -2, "yaw");
            lua_pushinteger(L, boxes[i].brush + 1);
            lua_setfield(L, -2, "brush");
            const LevelBrush& from = level.brushes[size_t(boxes[i].brush)];
            lua_pushstring(L, from.material.c_str());
            lua_setfield(L, -2, "material");
            // G45: a wedge's or a cylinder's exact hull (brush frame about pos, before yaw) and its shape's name.
            lua_pushstring(L, levelShapeName(from.shape));
            lua_setfield(L, -2, "shape");
            // G43: its collision layers by name, when it has its own (physics.box takes them as they are).
            for (const auto& [key, names] : { std::pair<const char*, const std::vector<std::string>*>{ "layers", &from.layers },
                                              std::pair<const char*, const std::vector<std::string>*>{ "collidesWith", &from.collidesWith } }) {
                if (names->empty()) continue;
                lua_createtable(L, int(names->size()), 0);
                for (size_t k = 0; k < names->size(); ++k) {
                    lua_pushstring(L, (*names)[k].c_str());
                    lua_rawseti(L, -2, lua_Integer(k) + 1);
                }
                lua_setfield(L, -2, key);
            }
            if (!boxes[i].points.empty()) {
                lua_createtable(L, int(boxes[i].points.size()), 0);
                for (size_t k = 0; k < boxes[i].points.size(); ++k) {
                    ScriptVM::pushVec3(L, boxes[i].points[k]);
                    lua_rawseti(L, -2, lua_Integer(k) + 1);
                }
                lua_setfield(L, -2, "points");
            }
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
    // blockout.bake(name) -> objFile, triangles: the level joined and cut (kke::bakeLevel) written as <game>/levels/<name>.obj
    vm.registerFunction("blockout", "bake", [gameFolder, fileOf, loadLevel](lua_State* L) {
        const std::string file = fileOf(gameFolder(), luaL_checkstring(L, 1));
        Level level;
        std::string why;
        if (!loadLevel(file, level, &why)) kke::luaError(L, "blockout.bake: %s", why.c_str());
        const ModelData model = bakeLevel(level);
        std::filesystem::path obj = file;
        obj.replace_extension();
        obj.replace_extension(".obj");
        if (model.meshes.empty()) kke::luaError(L, "blockout.bake: %s has no solid brushes", file.c_str());
        if (!hlodWriteObj(model, obj, &why)) kke::luaError(L, "blockout.bake: %s", why.c_str());
        // From the game's folder, as models.load takes it, when it is inside the game.
        const std::filesystem::path rel = obj.lexically_relative(gameFolder());
        lua_pushstring(L, (rel.empty() || rel.string().rfind("..", 0) == 0 ? obj : rel).generic_string().c_str());
        lua_pushinteger(L, lua_Integer(model.triangleCount()));
        return 2;
    });
    // level.importMap(mapFile, name [, scale]) -> brushes, entities, notes: writes <game>/levels/<name>.level.json
    vm.registerFunction("blockout", "importMap", [gameFolder](lua_State* L) {
        const std::string in = levelFile(gameFolder(), luaL_checkstring(L, 1));
        const std::string out = levelFile(gameFolder(), luaL_checkstring(L, 2));
        const float scale = float(luaL_optnumber(L, 3, 1.0 / 32.0));
        isolation::ifstream f(in, std::ios::binary);
        if (!f) kke::luaError(L, "blockout.importMap: can't open %s", in.c_str());
        std::stringstream ss;
        ss << f.rdbuf();
        Level level;
        std::string why;
        std::vector<std::string> notes;
        if (!importMap(ss.str(), level, &why, &notes, scale)) kke::luaError(L, "blockout.importMap: %s", why.c_str());
        if (!level.save(out, &why)) kke::luaError(L, "blockout.importMap: %s", why.c_str());
        lua_pushinteger(L, lua_Integer(level.brushes.size()));
        lua_pushinteger(L, lua_Integer(level.entities.size()));
        lua_createtable(L, int(notes.size()), 0);
        for (size_t i = 0; i < notes.size(); ++i) {
            lua_pushstring(L, notes[i].c_str());
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 3;
    });
}

} // namespace kke
