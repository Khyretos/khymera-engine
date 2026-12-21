// Ids for everything (task 234, docs/UUIDS.md): the UUID of a placed thing and of an asset, and the Lua
// calls that find one by its id:
//
//   scene.byId(id)   -> entity or nil     scene.idOf(thing) -> id         (things: models, lights)
//   asset.byId(id)   -> asset  or nil     asset.idOf(path)  -> id         asset.list([kind]) -> assets
//
// Both results are small tables (id, kind, ...) with an `as` method that casts them to what a script can use:
// `e:as("model")` is the thing for models.move, `e:as("script")` the script that placed it, `a:as("script")` a
// script asset, `a:as("model")` a model asset for models.spawn. A cast to something it is not gives nil and why.
#include "khy/modules/ScriptModule.h"
#include "../ProjectList.h"
#include "khy/RuntimeFolder.h"

#include "khy/Application.h"
#include "khy/Isolation.h"
#include "khy/LightmapPlaces.h"
#include "khy/Log.h"
#include "khy/ProjectRegistry.h"
#include "khy/ScriptVM.h"
#include "khy/modules/ModelModule.h"

#include "khy/LuaAux.h"

#include <lua.h>

#include <filesystem>
#include <iterator>
#include <string>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace khy {

// ------------------------------------------------------------------------------------------ ids in C++

Uuid ScriptModule::projectId() {
    if (!m_projectId) {
        // Made on first use in a folder that can be written (a developer's); a shipped game reads the one it shipped with.
        const std::filesystem::path dir = projectFolder(); // the open project's .khy/, not the runtime copy's
        // A game that came with the engine keeps no .khy/ of its own in the engine's files: its ids are derived instead
        // (the editor's "Make my own copy" makes a project that has one).
        Uuid id = project::idOf(dir, !projects::shippedProject(dir, programsRoot()));
        m_projectId = id; // nil when there is no .khy and none can be made: ids are then derived from the keys alone
    }
    return *m_projectId;
}

AssetRegistry& ScriptModule::assetIds() {
    if (!m_assetIds) {
        m_assetIds = std::make_unique<AssetRegistry>();
        const AssetScanReport r = m_assetIds->scan(projectFolder(), !projects::shippedProject(projectFolder(), programsRoot())); // no .meta files written into the engine's own games
        auto log = log::get(name());
        if (r.created) log->info("asset ids: {} new, {} assets in {}", r.created, r.files, projectFolder());
        for (const auto& d : r.duplicates)
            log->warn("asset id {} was shared by {} files (a copy made outside the engine); {} got new ids", d.id, d.reissued.size() + 1, d.reissued.size());
    }
    return *m_assetIds;
}

namespace {
// The script that placed something, as a path inside the scripts folder ("level.lua", "ai/guard.lua"); "editor" stays as it is.
std::string scriptName(const std::string& source, const std::string& scriptsDir) {
    if (source.empty() || source == "editor") return source;
    std::error_code ec;
    const std::string rel = std::filesystem::relative(source, scriptsDir, ec).generic_string();
    if (ec || rel.empty() || rel.rfind("..", 0) == 0) return std::filesystem::path(source).filename().generic_string();
    return rel;
}

// The id of a key: the saved one, else derived from the project's id and the key.
std::string idForKey(const EditorOverrides& placed, const Uuid& project, const std::string& key) {
    if (auto it = placed.ids.find(key); it != placed.ids.end()) return it->second;
    return Uuid::derive(project, key).str();
}
} // namespace

std::string ScriptModule::entityId(ModelModule::InstanceId instance) {
    for (const ModelInstance& m : m_models)
        if (m.id == instance && !m.key.empty()) return idForKey(m_placed, projectId(), m.key);
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!instance || !models || !models->instanceModel(instance)) return {};
    auto it = m_transientIds.find(instance);
    if (it == m_transientIds.end()) {
        const Uuid id = Uuid::make();
        it = m_transientIds.emplace(instance, id).first;
        m_transientBack[id] = instance;
    }
    return it->second.str();
}

std::vector<ModelModule::InstanceId> ScriptModule::stableCopies(const std::vector<ModelModule::InstanceId>& instances) const {
    std::unordered_set<ModelModule::InstanceId> keyed;
    for (const ModelInstance& m : m_models)
        if (!m.key.empty()) keyed.insert(m.id);
    std::vector<ModelModule::InstanceId> out;
    for (const ModelModule::InstanceId id : instances)
        if (keyed.count(id)) out.push_back(id);
    return out;
}

void ScriptModule::loadSceneLightmaps() {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    // The copies the scene before was drawn with go back to live light (the scene's own copies are gone already).
    if (models)
        for (const ModelModule::InstanceId id : m_lightmapped)
            if (models->instanceModel(id) && !models->lightmapOf(id).empty()) models->clearLightmap(id);
    m_lightmapped.clear();
    m_lightmapsToLoad.clear();
    m_lightmapKeys.clear();
    m_lightmapScene = m_placed.scene;
    m_lightmapsRead = true;
    m_lightmapWait = m_lightmapTry = 0.0;
    const std::string game = projectFolder();
    if (game.empty()) return;
    std::vector<std::string> problems;
    for (LightmapRecord& r : lightmapRecordsIn(std::filesystem::path(game) / "lightmaps", &problems))
        if (r.scene == m_placed.scene) m_lightmapsToLoad.push_back(std::move(r));
    for (const std::string& p : problems) log::get("Scripts")->error("lightmaps/{} (not used)", p);
}

namespace {
// The record's places, read from its file again (lightmapRecordsIn keeps only what every record has).
std::vector<LightmapCopyPlace> placesOf(const std::filesystem::path& folder, const std::string& picture) {
    isolation::ifstream in(lightmapRecordFile(folder / picture), std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return lightmapRecordPlaces(text);
}

// Row 87 round 2: some of a kept lightmap's copies are not in the scene (the editor had them, the game spawns them
// otherwise or not at all). The atlas is laid out from every copy's mesh in bake order, so the missing ones are laid out
// from where the record says they stood (their model loaded again), and the copies that are there are drawn with it.
// Before, one missing copy kept all of them on live light, and the log said only the missing ones did.
void drawLightmapWithout(ModelModule* models, const std::filesystem::path& folder, const LightmapRecord& record,
                         const std::unordered_map<std::string, ModelModule::InstanceId>& byId, size_t missing,
                         std::vector<ModelModule::InstanceId>& lightmapped) {
    if (!models) return;
    const std::vector<LightmapCopyPlace> places = placesOf(folder, record.picture);
    std::string named; // the first few missing ones, by key and model
    size_t listed = 0;
    for (size_t k = 0; k < record.copies.size() && listed < 6; ++k)
        if (!byId.count(record.copies[k]) && k < places.size()) {
            named += (named.empty() ? "" : ", ") + places[k].key + " (" + std::filesystem::path(places[k].model).filename().string() + ")";
            ++listed;
        }
    if (missing > listed && listed) named += ", ...";
    const std::string mask = (folder / record.picture).string();
    const auto said = [&](size_t drawn, const char* how) {
        log::get("Scripts")->warn("lightmaps/{}: drawn on {} of its {} copies{}; {} are not in the scene (deleted, or a script spawns them "
                                  "otherwise now): {}. The ground where they stood stays dark until you bake it again in the editor's "
                                  "light panel",
                                  record.picture, drawn, record.copies.size(), how, missing, named.empty() ? "(not named: bake again)" : named);
    };
    // Round 3: the layout the bake kept, when it fits every copy that is here. No unwrap (about 40 s on the CB arena, the
    // game frozen) and no mesh for the missing ones.
    {
        LightmapLayout kept;
        std::vector<LightmapLayoutSize> sizes;
        if (readLightmapLayout(lightmapLayoutFile(folder / record.picture), kept, sizes) && sizes.size() == record.copies.size()) {
            std::vector<std::pair<size_t, ModelModule::InstanceId>> here;
            std::vector<LightmapMesh> meshes;
            bool fits = true;
            for (size_t k = 0; k < record.copies.size() && fits; ++k) {
                const auto at = byId.find(record.copies[k]);
                if (at == byId.end()) continue;
                const ModelData* data = models->model(models->instanceModel(at->second));
                if (!data) continue;
                meshes.push_back(lightmapMesh(*data, models->transform(at->second)));
                fits = layoutFits(sizes[k], meshes.back());
                here.emplace_back(k, at->second);
            }
            if (fits) {
                size_t drawn = 0;
                for (size_t n = 0; n < here.size(); ++n) {
                    const ModelData* data = models->model(models->instanceModel(here[n].second));
                    const std::vector<LightmappedPart> parts = lightmappedParts(*data, meshes[n], kept.meshes[here[n].first]);
                    if (!parts.empty() && models->setLightmap(here[n].second, parts, mask)) {
                        lightmapped.push_back(here[n].second);
                        ++drawn;
                    }
                }
                said(drawn, ", by the bake's layout");
                return;
            }
        }
    }
    if (places.empty()) {
        log::get("Scripts")->warn("lightmaps/{}: {} of its {} copies are not in the scene, and the record is from before it kept where each "
                                  "stood: none of the {} are drawn with it (live light). Bake it again in the editor's light panel",
                                  record.picture, missing, record.copies.size(), record.copies.size());
        return;
    }
    std::vector<LightmapMesh> meshes;
    std::vector<const ModelData*> datas;
    std::vector<ModelModule::InstanceId> ids;
    meshes.reserve(record.copies.size());
    for (size_t k = 0; k < record.copies.size(); ++k) {
        const auto at = byId.find(record.copies[k]);
        const ModelData* data = nullptr;
        glm::mat4 place = places[k].place;
        ModelModule::InstanceId id = 0;
        if (at != byId.end()) {
            id = at->second;
            data = models->model(models->instanceModel(id));
            place = models->transform(id);
        } else {
            // Kept inside the game's folder as a path from it (the editor writes it so): the game may stand elsewhere now.
            const std::filesystem::path file = places[k].model;
            if (const ModelModule::ModelId m = models->load((file.is_relative() ? folder.parent_path() / file : file).string())) data = models->model(m);
        }
        if (!data) {
            log::get("Scripts")->warn("lightmaps/{}: copy {} ({}) can't be laid out (its model does not load): none of its {} copies are "
                                      "drawn with it. Bake it again in the editor's light panel",
                                      record.picture, places[k].key, places[k].model, record.copies.size());
            return;
        }
        meshes.push_back(lightmapMesh(*data, place));
        datas.push_back(data);
        ids.push_back(id);
    }
    LightmapLayoutOptions options;
    options.texelsPerMeter = record.texelsPerMeter;
    options.maxSize = record.maxSize;
    options.padding = record.padding;
    const LightmapLayout layout = layoutLightmap(meshes, options); // the same meshes and options: the bake's unwrap
    if (!layout.error.empty()) {
        log::get("Scripts")->warn("lightmaps/{} not drawn: {}", record.picture, layout.error);
        return;
    }
    size_t drawn = 0;
    for (size_t k = 0; k < ids.size(); ++k) {
        if (!ids[k]) continue;
        const std::vector<LightmappedPart> parts = lightmappedParts(*datas[k], meshes[k], layout.meshes[k]);
        if (!parts.empty() && models->setLightmap(ids[k], parts, mask)) {
            lightmapped.push_back(ids[k]);
            ++drawn;
        }
    }
    said(drawn, ", unwrapped again (no layout kept that fits)");
}
} // namespace

void ScriptModule::tickLightmaps(float dt) {
    if (!m_addedPlaced) return; // the editor's own copies are not placed yet
    if (!m_lightmapsRead || m_lightmapScene != m_placed.scene) loadSceneLightmaps();
    if (m_lightmapsToLoad.empty()) return;
    m_lightmapWait += double(dt);
    if ((m_lightmapTry -= double(dt)) > 0.0) return;
    m_lightmapTry = 0.25;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models) return;
    // Every keyed copy by its id, once a look: the scripts may still be spawning the scene's copies.
    std::unordered_map<std::string, ModelModule::InstanceId> byId;
    const Uuid project = projectId();
    for (const ModelInstance& m : m_models)
        if (!m.key.empty() && models->instanceModel(m.id)) byId.emplace(idForKey(m_placed, project, m.key), m.id);
    const std::filesystem::path folder = std::filesystem::path(projectFolder()) / "lightmaps";
    constexpr double kWaitForCopies = 30.0; // a level whose scripts spawn over its first seconds
    std::unordered_map<std::string, ModelModule::InstanceId> byKey;
    for (const ModelInstance& m : m_models)
        if (!m.key.empty() && models->instanceModel(m.id)) byKey.emplace(m.key, m.id);
    for (auto it = m_lightmapsToLoad.begin(); it != m_lightmapsToLoad.end();) {
        // A copy whose id is not here may be here by its key: ids come from the project's id, and a build that left
        // .khy/project.json behind (the phone's) has another one (row 87 round 3).
        auto keys = m_lightmapKeys.find(it->picture);
        if (keys == m_lightmapKeys.end()) {
            std::vector<std::string> list;
            for (LightmapCopyPlace& p : placesOf(folder, it->picture)) list.push_back(std::move(p.key));
            keys = m_lightmapKeys.emplace(it->picture, std::move(list)).first;
        }
        if (keys->second.size() == it->copies.size())
            for (size_t c = 0; c < it->copies.size(); ++c)
                if (!byId.count(it->copies[c]))
                    if (const auto k = byKey.find(keys->second[c]); k != byKey.end()) byId.emplace(it->copies[c], k->second);
        std::vector<ModelModule::InstanceId> ids;
        size_t missing = 0;
        for (const std::string& id : it->copies) {
            const auto at = byId.find(id);
            if (at == byId.end()) ++missing;
            else ids.push_back(at->second);
        }
        if (missing > 0 && m_lightmapWait < kWaitForCopies) {
            // Said once, at the first look: a log with no lightmap line for 30 s read as "not loaded" (row 87 round 2).
            static std::unordered_set<std::string> told; // one per picture and scene, for this run
            if (told.insert(it->scene + "|" + it->picture).second)
                log::get("Scripts")->info("lightmaps/{}: {} of its {} copies are not in the scene yet: drawn when they are, or in {:.0f} s "
                                          "without them", it->picture, missing, it->copies.size(), kWaitForCopies);
            ++it;
            continue;
        }
        if (missing > 0) {
            drawLightmapWithout(models, folder, *it, byId, missing, m_lightmapped);
        } else {
            ModelModule::LightmapBakeRequest request;
            request.maskFile = (folder / it->picture).string();
            request.layout.texelsPerMeter = it->texelsPerMeter;
            request.layout.maxSize = it->maxSize;
            request.layout.padding = it->padding;
            request.reuse = true; // the same copies, order and options: the same unwrap as the bake
            if (const std::string why = models->bakeLightmaps(ids, request); !why.empty())
                log::get("Scripts")->warn("lightmaps/{} not drawn: {}", it->picture, why);
            else
                m_lightmapped.insert(m_lightmapped.end(), ids.begin(), ids.end());
        }
        it = m_lightmapsToLoad.erase(it);
    }
}

std::string ScriptModule::lightEntityId(int slot) {
    const std::string key = lightKey(slot);
    return key.empty() ? std::string() : idForKey(m_placed, projectId(), key);
}

ScriptModule::EntityRef ScriptModule::findEntity(const std::string& id) {
    EntityRef out;
    const auto parsed = Uuid::parse(id);
    if (!parsed) return out;
    out.id = parsed->str();
    for (const ModelInstance& m : m_models) {
        if (m.key.empty()) continue;
        if (idForKey(m_placed, projectId(), m.key) == out.id) {
            out.kind = EntityRef::Kind::Model;
            out.instance = m.id;
            out.key = m.key;
            out.source = scriptName(m.source, m_dir);
            out.stable = true;
            return out;
        }
    }
    for (const PlacedLight& p : m_placedLights) {
        if (idForKey(m_placed, projectId(), p.key) == out.id) {
            out.kind = EntityRef::Kind::Light;
            out.slot = p.slot;
            out.key = p.key;
            out.source = scriptName(p.source, m_dir);
            out.stable = true;
            return out;
        }
    }
    if (auto it = m_transientBack.find(*parsed); it != m_transientBack.end()) {
        auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
        if (models && models->instanceModel(it->second)) {
            out.kind = EntityRef::Kind::Model;
            out.instance = it->second;
        }
    }
    return out;
}

// ------------------------------------------------------------------------------------------ Lua

namespace {

constexpr const char* kEntityMeta = "khy.entity";
constexpr const char* kAssetMeta = "khy.asset";

// e:as(what)
int castEntity(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    const char* what = luaL_checkstring(L, 2);
    lua_getfield(L, 1, "kind");
    const std::string kind = lua_tostring(L, -1) ? lua_tostring(L, -1) : "";
    lua_pop(L, 1);
    const std::string want = what;
    auto no = [&](const std::string& why) {
        lua_pushnil(L);
        lua_pushstring(L, why.c_str());
        return 2;
    };
    if (want == "model" || want == "light") {
        if (kind != want) return no("this is a " + kind + ", not a " + want);
        lua_getfield(L, 1, "thing");
        return 1;
    }
    if (want == "script") {
        lua_getfield(L, 1, "script");
        if (lua_isnil(L, -1)) return no("no script placed this (the editor or the engine did)");
        lua_newtable(L);
        lua_pushvalue(L, -2);
        lua_setfield(L, -2, "file");
        lua_getfield(L, 1, "id");
        lua_setfield(L, -2, "entity");
        return 1;
    }
    return no("cast to \"model\", \"light\" or \"script\"");
}

// a:as(what)
int castAsset(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    const char* what = luaL_checkstring(L, 2);
    lua_getfield(L, 1, "kind");
    const std::string kind = lua_tostring(L, -1) ? lua_tostring(L, -1) : "";
    lua_pop(L, 1);
    const std::string want = what;
    if (want == "script" && kind == "script") {
        lua_newtable(L);
        lua_getfield(L, 1, "path");
        lua_setfield(L, -2, "file");
        lua_getfield(L, 1, "id");
        lua_setfield(L, -2, "asset");
        return 1;
    }
    if (want == "model" && kind == "model") {
        lua_getfield(L, 1, "model"); // filled in by asset.byId (models.load's id), nil when it would not load
        if (!lua_isnil(L, -1)) return 1;
        lua_pop(L, 1);
        lua_pushnil(L);
        lua_getfield(L, 1, "why");
        return 2;
    }
    if ((want == "image" || want == "sound" || want == "font" || want == "ui" || want == "scene" || want == "level" || want == "prefab" ||
         want == "data") &&
        kind == want) {
        lua_getfield(L, 1, "path");
        return 1;
    }
    lua_pushnil(L);
    const std::string why = "this is a " + kind + " asset, not a " + want;
    lua_pushstring(L, why.c_str());
    return 2;
}

void makeMeta(lua_State* L, const char* name, lua_CFunction cast) {
    if (luaL_newmetatable(L, name)) {
        lua_newtable(L);
        lua_pushcfunction(L, cast);
        lua_setfield(L, -2, "as");
        lua_setfield(L, -2, "__index");
    }
}

} // namespace

void ScriptModule::bindIds() {
    ScriptVM& vm = *m_vm;

    auto pushEntity = [](lua_State* L, const EntityRef& e) {
        lua_newtable(L);
        lua_pushstring(L, e.id.c_str());
        lua_setfield(L, -2, "id");
        lua_pushstring(L, e.kind == EntityRef::Kind::Light ? "light" : "model");
        lua_setfield(L, -2, "kind");
        lua_pushinteger(L, e.kind == EntityRef::Kind::Light ? lua_Integer(e.slot) : lua_Integer(e.instance));
        lua_setfield(L, -2, "thing");
        lua_pushstring(L, e.key.c_str());
        lua_setfield(L, -2, "key");
        if (!e.source.empty() && e.source != "editor") {
            lua_pushstring(L, e.source.c_str());
            lua_setfield(L, -2, "script");
        }
        lua_pushboolean(L, e.stable);
        lua_setfield(L, -2, "stable");
        makeMeta(L, kEntityMeta, castEntity);
        lua_setmetatable(L, -2);
    };
    auto pushAsset = [this](lua_State* L, const AssetRecord& r, bool withModel) {
        lua_newtable(L);
        const std::string id = r.id.str();
        lua_pushstring(L, id.c_str());
        lua_setfield(L, -2, "id");
        lua_pushstring(L, r.kind.c_str());
        lua_setfield(L, -2, "kind");
        lua_pushstring(L, r.path.c_str());
        lua_setfield(L, -2, "path");
        const size_t slash = r.path.rfind('/');
        const std::string file = slash == std::string::npos ? r.path : r.path.substr(slash + 1);
        lua_pushstring(L, file.c_str());
        lua_setfield(L, -2, "name");
        if (withModel && r.kind == "model") {
            std::string why;
            const ModelModule::ModelId model = loadAsset(r.path, &why);
            if (model) lua_pushinteger(L, lua_Integer(model));
            else lua_pushnil(L);
            lua_setfield(L, -2, "model");
            if (!model) {
                lua_pushstring(L, why.c_str());
                lua_setfield(L, -2, "why");
            }
        }
        makeMeta(L, kAssetMeta, castAsset);
        lua_setmetatable(L, -2);
    };

    // scene.byId(id) -> entity, or nil when no thing has it now
    vm.registerFunction("scene", "byId", [this, pushEntity](lua_State* L) {
        const EntityRef e = findEntity(luaL_checkstring(L, 1));
        if (e.kind == EntityRef::Kind::None) {
            lua_pushnil(L);
            return 1;
        }
        pushEntity(L, e);
        return 1;
    });
    // scene.idOf(thing [, "light"]) -> id, or nil for a thing that does not exist
    vm.registerFunction("scene", "idOf", [this](lua_State* L) {
        const lua_Integer n = luaL_checkinteger(L, 1);
        const bool light = lua_isstring(L, 2) && std::string(lua_tostring(L, 2)) == "light";
        const std::string id = light ? lightEntityId(int(n)) : entityId(ModelModule::InstanceId(n));
        if (id.empty()) lua_pushnil(L);
        else lua_pushstring(L, id.c_str());
        return 1;
    });
    // asset.byId(id) -> asset, or nil when this project has no asset with it
    vm.registerFunction("asset", "byId", [this, pushAsset](lua_State* L) {
        const AssetRecord* r = assetIds().find(std::string(luaL_checkstring(L, 1)));
        if (!r) {
            lua_pushnil(L);
            return 1;
        }
        pushAsset(L, *r, true);
        return 1;
    });
    // asset.idOf("assets/models/crate.glb") -> id, or nil when it is not an asset of this project
    vm.registerFunction("asset", "idOf", [this](lua_State* L) {
        const auto id = assetIds().idOf(luaL_checkstring(L, 1), true);
        if (id) lua_pushstring(L, id->str().c_str());
        else lua_pushnil(L);
        return 1;
    });
    // asset.list([kind]) -> the project's assets (of that kind)
    vm.registerFunction("asset", "list", [this, pushAsset](lua_State* L) {
        const std::string kind = lua_isstring(L, 1) ? lua_tostring(L, 1) : "";
        lua_newtable(L);
        lua_Integer i = 0;
        for (const AssetRecord& r : assetIds().records()) {
            if (!kind.empty() && r.kind != kind) continue;
            pushAsset(L, r, false);
            lua_rawseti(L, -2, ++i);
        }
        return 1;
    });
}

} // namespace khy
