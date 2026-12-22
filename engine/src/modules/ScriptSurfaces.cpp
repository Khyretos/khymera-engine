// Surfaces (task 158-7, docs/EDITOR.md "Surfaces"): another texture in place
// of a model's albedo textures, chosen in the editor for one copy or for
// every copy of an asset, kept in editor_placed.json ("textures",
// "assetTextures") and put back whenever such a model is placed. Synty packs
// ship recoloured versions of one atlas (Texture_01_A, _B, _C): swapping the
// atlas recolours a wall without touching its file. The swap is
// ModelModule::setTextureOverride, one descriptor set per texture, so many
// copies with the same texture still draw together.
#include "khy/modules/ScriptModule.h"

#include "khy/Decals.h"

#include "khy/Application.h"
#include "khy/AssetCatalog.h"
#include "khy/DataFile.h"
#include "khy/DevTools.h"
#include "khy/Isolation.h"
#include "khy/LuaAux.h"
#include "khy/Log.h"
#include "khy/MaterialLibrary.h"
#include "khy/ModelCutDefaults.h"
#include "khy/PropMaterials.h"
#include "khy/TextureStyle.h"
#include "khy/RuntimeFolder.h"
#include "khy/ScriptVM.h"
#include "khy/modules/ModelModule.h"
#include "khy/Paint.h"

#include <lua.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace khy {

namespace {
std::string runtimeBase() {
    const char* base = khy::runtimeBasePath();
    return base ? base : "";
}

// `file` relative to `root` as a forward-slash path, or "" when it is not inside.
std::string inside(const std::string& root, const std::filesystem::path& file) {
    if (root.empty()) return {};
    std::error_code ec;
    const std::filesystem::path rel = std::filesystem::weakly_canonical(file, ec).lexically_relative(std::filesystem::weakly_canonical(root, ec));
    if (ec || rel.empty() || *rel.begin() == ".." || rel.is_absolute()) return {};
    return rel.generic_string();
}
} // namespace

std::string ScriptModule::packsFolder() {
    return findAssetFolder("assets/synty", { "KHY_ASSETS_DIR", "KHY_SYNTY_DIR" }, runtimeBase());
}

std::string ScriptModule::materialLooksFile() const {
    std::string folder = gameFolder();
    if (const char* project = dev::env("KHY_PROJECT_DIR"); project && *project) folder = project;
    return folder.empty() ? std::string() : (std::filesystem::path(folder) / "material_looks.json").string();
}

bool ScriptModule::setPropTuning(const std::string& asset, const MaterialTuning& tuning, std::string* why) {
    PropMaterials::shared().setTuning(asset, tuning);
    return setPropMaterial(asset, PropMaterials::shared().chosen(asset), why); // saves both
}

bool ScriptModule::setPropMaterial(const std::string& asset, const std::string& material, std::string* why) {
    PropMaterials& props = PropMaterials::shared();
    props.set(asset, material);
    const std::string looks = materialLooksFile();
    if (looks.empty()) {
        if (why) *why = "no game folder to save prop_materials.json in";
        return false;
    }
    const std::filesystem::path file = std::filesystem::path(looks).parent_path() / "prop_materials.json";
    khy::isolation::ofstream out{ file, std::ios::binary | std::ios::trunc };
    out << props.toJson().dump(2) << '\n';
    if (!out) {
        if (why) *why = "can't write " + file.string();
        return false;
    }
    return true;
}

std::string ScriptModule::gameDataFile(const std::string& name) const {
    const std::string looks = materialLooksFile();
    return looks.empty() ? std::string() : (std::filesystem::path(looks).parent_path() / name).string();
}

namespace {
bool writeJson(const std::string& file, const nlohmann::json& j, std::string* why) {
    if (file.empty()) {
        if (why) *why = "no game folder to save in";
        return false;
    }
    khy::isolation::ofstream out{ std::filesystem::path(file), std::ios::binary | std::ios::trunc };
    out << j.dump(2) << '\n';
    if (!out) {
        if (why) *why = "can't write " + file;
        return false;
    }
    return true;
}
} // namespace

bool ScriptModule::saveModelMaterials(const ModelMaterialOverrides& overrides, std::string* why) {
    m_modelMaterials = overrides;
    if (auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr)
        models->setMaterialOverrides(
            m_modelMaterials, [this](const std::string& key) { return storedTexturePath(key); },
            [this](const std::string& stored) { return resolveTexture(stored); }, false);
    return writeJson(gameDataFile("model_materials.json"), m_modelMaterials.toJson(), why);
}

bool ScriptModule::saveGameMaterials(const std::vector<std::string>& ids, std::string* why) {
    const std::string file = gameDataFile("materials.json");
    nlohmann::json all = nlohmann::json::object();
    std::error_code ec;
    if (!file.empty() && std::filesystem::is_regular_file(file, ec)) {
        std::string err;
        if (!datafile::loadFile(file, all, &err) || !all.is_object()) {
            if (why) *why = file + " is not readable (" + err + "): not overwritten";
            return false;
        }
    }
    for (const std::string& id : ids)
        if (const MaterialInfo* m = MaterialLibrary::shared().find(id)) all[id] = MaterialLibrary::toJson(*m);
    return writeJson(file, all, why);
}

void ScriptModule::loadMaterialLooks() {
    {
        // materials.json: the game's own library materials (the Material Editor's Save), then model_materials.json.
        std::error_code ec;
        if (const std::string file = gameDataFile("materials.json"); !file.empty() && std::filesystem::is_regular_file(file, ec)) {
            nlohmann::json j;
            std::string why;
            if (!datafile::loadFile(file, j, &why) || !MaterialLibrary::shared().add(j, &why)) log::get(name())->warn("{} not used: {}", file, why);
            else log::get(name())->info("{} material(s) from {}", j.size(), file);
        }
        m_modelMaterials.clear();
        if (const std::string file = gameDataFile("model_materials.json"); !file.empty() && std::filesystem::is_regular_file(file, ec)) {
            nlohmann::json j;
            std::string why;
            if (!datafile::loadFile(file, j, &why) || !m_modelMaterials.fromJson(j, &why)) log::get(name())->warn("{} not used: {}", file, why);
        }
        // model_cuts.json: faces cut out of a model's material into their own as it loads (khy/ModelFaceCut.h), over the
        // engine's own (assets/kits/model_cuts.json, G670: Synty vehicles' painted-in windows; khy/ModelCutDefaults.h)
        nlohmann::json cutsJson = nlohmann::json::object();
        if (const std::string file = gameDataFile("model_cuts.json"); !file.empty() && std::filesystem::is_regular_file(file, ec)) {
            std::string why;
            if (!datafile::loadFile(file, cutsJson, &why)) log::get(name())->warn("{} not used: {}", file, why);
        }
        {
            std::vector<std::filesystem::path> engineFiles;
            if (const char* base = runtimeBasePath()) engineFiles.push_back(std::filesystem::path(base) / "assets" / "kits" / "model_cuts.json");
            engineFiles.push_back(std::filesystem::path("assets") / "kits" / "model_cuts.json");
            for (const auto& file : engineFiles) {
                if (!std::filesystem::is_regular_file(file, ec)) continue;
                nlohmann::json j;
                std::string why;
                if (!datafile::loadFile(file.string(), j, &why)) log::get(name())->warn("{} not used: {}", file.string(), why);
                else cutsJson = withDefaultCuts(std::move(cutsJson), j);
                break;
            }
        }
        ModelFaceCuts cuts;
        if (std::string why; !cuts.fromJson(cutsJson, &why)) log::get(name())->warn("model cuts not used: {}", why);
        if (auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr) models->setFaceCuts(cuts);
        if (auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr)
            models->setMaterialOverrides(
                m_modelMaterials, [this](const std::string& key) { return storedTexturePath(key); },
                [this](const std::string& stored) { return resolveTexture(stored); });
    }
    if (const std::string looks = materialLooksFile(); !looks.empty()) {
        const std::filesystem::path props = std::filesystem::path(looks).parent_path() / "prop_materials.json";
        std::error_code ec;
        PropMaterials::shared().clear(); // another project's choices
        if (std::filesystem::is_regular_file(props, ec)) {
            nlohmann::json choices;
            std::string why;
            if (!datafile::loadFile(props, choices, &why) || !PropMaterials::shared().add(choices, &why))
                log::get(name())->warn("{} not used: {}", props.string(), why);
        }
        // Stylised pictures (khy/TextureStyle.h): {pattern: style}, before any of the game's pictures load.
        const std::filesystem::path styles = std::filesystem::path(looks).parent_path() / "texture_styles.json";
        TextureStyles::shared().clear();
        if (std::filesystem::is_regular_file(styles, ec)) {
            nlohmann::json rules;
            std::string why;
            if (!datafile::loadFile(styles, rules, &why) || !TextureStyles::shared().fromJson(rules, &why))
                log::get(name())->warn("{} not used: {}", styles.string(), why);
        }
    }
    const std::string file = materialLooksFile();
    std::error_code ec;
    if (file.empty() || !std::filesystem::is_regular_file(file, ec)) return;
    nlohmann::json looks;
    std::string why;
    if (!datafile::loadFile(file, looks, &why) || !MaterialLibrary::shared().addLooks(looks, &why))
        log::get(name())->warn("{} not used: {}", file, why);
    else
        log::get(name())->info("{} material look(s) from {}", looks.size(), file);
}

bool ScriptModule::setMaterialLook(const std::string& material, const MaterialLook& look, std::string* why) {
    MaterialLibrary& library = MaterialLibrary::shared();
    library.setLook(material, look);
    if (look.texture) m_pieceTextures.erase(*look.texture); // a file put there since is found now
    const std::string file = materialLooksFile();
    if (file.empty()) {
        if (why) *why = "no game folder to save material_looks.json in";
        return false;
    }
    khy::isolation::ofstream out{ std::filesystem::path(file), std::ios::binary | std::ios::trunc };
    out << library.looksJson().dump(2) << '\n';
    if (!out) {
        if (why) *why = "can't write " + file;
        return false;
    }
    return true;
}

std::string ScriptModule::storedTexturePath(const std::string& file) {
    if (file.empty()) return {};
    if (std::string rel = inside(gameFolder(), file); !rel.empty()) return rel;
    if (std::string rel = inside(packsFolder(), file); !rel.empty()) return rel;
    // The engine's own runtime files (assets/animations/UAL1_Standard.fbx): kept relative too, so a saved path holds on
    // another machine (the Material Editor's model_materials.json keys).
    if (std::string rel = inside(runtimeBase(), file); !rel.empty()) return rel;
    return file;
}

std::vector<std::string> relocatedTexturePaths(const std::string& absolutePath) {
    std::vector<std::string> out;
    std::string s = absolutePath;
    std::replace(s.begin(), s.end(), '\\', '/');
    if (s.empty() || (s[0] != '/' && !(s.size() > 2 && s[1] == ':'))) return out; // relative: nothing to relocate
    auto add = [&](std::string rel) {
        if (!rel.empty() && std::find(out.begin(), out.end(), rel) == out.end()) out.push_back(std::move(rel));
    };
    if (const size_t at = s.rfind("/runtime/"); at != std::string::npos) add(s.substr(at + 9));
    if (const size_t at = s.find("/assets/"); at != std::string::npos) add(s.substr(at + 1));
    if (const size_t at = s.find("/games/"); at != std::string::npos) {
        const size_t next = s.find('/', at + 7);
        if (next != std::string::npos) add(s.substr(next + 1));
    }
    return out;
}

std::string ScriptModule::resolveTexture(const std::string& stored) {
    if (stored.empty()) return {};
    std::error_code ec;
    const std::filesystem::path p(stored);
    if (p.is_absolute()) {
        if (std::filesystem::is_regular_file(p, ec)) return stored;
        // Baked on another machine (a wreck's stored paths): the same file under this machine's game, packs or runtime folder.
        for (const std::string& rel : relocatedTexturePaths(stored))
            for (const std::string& root : { gameFolder(), packsFolder(), runtimeBase() }) {
                if (root.empty()) continue;
                const std::filesystem::path f = std::filesystem::path(root) / rel;
                if (std::filesystem::is_regular_file(f, ec)) return f.string();
            }
        return {};
    }
    for (const std::string& root : { gameFolder(), packsFolder(), runtimeBase() }) {
        if (root.empty()) continue;
        const std::filesystem::path f = std::filesystem::path(root) / p;
        if (std::filesystem::is_regular_file(f, ec)) return f.string();
    }
    return {};
}

std::string ScriptModule::decalTexturePath(const std::string& name) {
    const std::vector<std::string>& builtIn = decalBuiltIns();
    if (name.empty() || std::find(builtIn.begin(), builtIn.end(), name) != builtIn.end()) return name;
    if (name.size() > 4 && name.compare(name.size() - 4, 4, ".png") == 0) return name; // a path already
    const std::string found = resolveTexture("assets/decals/" + name + ".png");
    return found.empty() ? name : found;
}

Paint ScriptModule::resolvedPaint(Paint paint) {
    if (!paint.decal.empty()) {
        const std::string file = resolveTexture(paint.decal);
        if (file.empty()) log::get(name())->warn("paint decal {} not found: the decal part keeps its own picture", paint.decal);
        paint.decal = file;
    }
    return paint;
}

void ScriptModule::applySurface(ModelModule::InstanceId instance, const std::string& key) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models || !instance) return;
    // Paint (G448): the copy's own, else its asset's
    if (auto p = key.empty() ? m_placed.paints.end() : m_placed.paints.find(key); p != m_placed.paints.end()) models->setPaint(instance, resolvedPaint(p->second));
    else if (!m_placed.assetPaints.empty())
        if (auto a = m_placed.assetPaints.find(assetOfModel(models->instanceModel(instance))); a != m_placed.assetPaints.end())
            models->setPaint(instance, resolvedPaint(a->second));
    // models.color's colours kept for this copy (Move into Scene, Duplicate)
    if (auto c = key.empty() ? m_placed.materialColours.end() : m_placed.materialColours.find(key); c != m_placed.materialColours.end())
        for (const auto& [material, colour] : c->second) models->setMaterialColor(instance, material, colour);
    std::string stored;
    if (auto t = key.empty() ? m_placed.textures.end() : m_placed.textures.find(key); t != m_placed.textures.end()) stored = t->second;
    else if (!m_placed.assetTextures.empty())
        if (auto a = m_placed.assetTextures.find(assetOfModel(models->instanceModel(instance))); a != m_placed.assetTextures.end()) stored = a->second;
    if (stored.empty()) return;
    const std::string file = resolveTexture(stored);
    if (file.empty()) {
        log::get(name())->warn("texture {} for {} not found (editor_placed.json): the model keeps its own", stored, key.empty() ? std::string("a model") : key);
        return;
    }
    models->setTextureOverride(instance, file);
}

void ScriptModule::applyAssetSurfaces() {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models || (m_placed.assetTextures.empty() && m_placed.assetPaints.empty())) return;
    for (ModelModule::InstanceId id : models->instanceIds())
        if (models->textureOverride(id).empty() && models->paint(id).empty()) applySurface(id, placedKey(id));
}

bool ScriptModule::setSurfaceTexture(ModelModule::InstanceId instance, const std::string& file, bool everyCopy, std::string* why) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto fail = [&](const std::string& w) {
        if (why) *why = w;
        return false;
    };
    if (!models || !models->instanceModel(instance)) return fail("not a model");
    const std::string stored = storedTexturePath(file);
    const std::string resolved = file.empty() ? std::string() : resolveTexture(stored);
    if (!file.empty() && resolved.empty()) return fail("no such texture: " + file);
    const ModelModule::ModelId model = models->instanceModel(instance);
    if (everyCopy) {
        const std::string asset = assetOfModel(model);
        if (asset.empty()) return fail("this model's file is in neither a pack nor the game's folder: a texture for every copy could not be kept");
        if (stored.empty()) m_placed.assetTextures.erase(asset);
        else m_placed.assetTextures[asset] = stored;
        // Every copy without a texture of its own follows.
        for (ModelModule::InstanceId id : models->instanceIds()) {
            if (models->instanceModel(id) != model) continue;
            const std::string key = placedKey(id);
            if (!key.empty() && m_placed.textures.count(key)) continue;
            models->setTextureOverride(id, resolved);
        }
        return true;
    }
    const std::string key = placedKey(instance);
    if (key.empty()) return fail("this model is made by the game's C++ code, so one copy's texture can't be kept: use every copy");
    if (stored.empty()) {
        m_placed.textures.erase(key);
        models->setTextureOverride(instance, {});
        applySurface(instance, key); // back to its asset's texture, if it has one
    } else {
        m_placed.textures[key] = stored;
        models->setTextureOverride(instance, resolved);
    }
    return true;
}

std::string ScriptModule::surfaceTexture(ModelModule::InstanceId instance, bool* everyCopy) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (everyCopy) *everyCopy = false;
    if (!models) return {};
    if (const std::string key = placedKey(instance); !key.empty())
        if (auto t = m_placed.textures.find(key); t != m_placed.textures.end()) return t->second;
    if (m_placed.assetTextures.empty()) return {};
    if (auto a = m_placed.assetTextures.find(assetOfModel(models->instanceModel(instance))); a != m_placed.assetTextures.end()) {
        if (everyCopy) *everyCopy = true;
        return a->second;
    }
    return {};
}

std::string ScriptModule::surfaceTextureOf(ModelModule::InstanceId instance, bool everyCopy) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models) return {};
    const auto& kept = everyCopy ? m_placed.assetTextures : m_placed.textures;
    const auto it = kept.find(everyCopy ? assetOfModel(models->instanceModel(instance)) : placedKey(instance));
    return it == kept.end() ? std::string() : it->second;
}

Paint ScriptModule::surfacePaintOf(ModelModule::InstanceId instance, bool everyCopy) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models) return {};
    const auto& kept = everyCopy ? m_placed.assetPaints : m_placed.paints;
    const auto it = kept.find(everyCopy ? assetOfModel(models->instanceModel(instance)) : placedKey(instance));
    return it == kept.end() ? Paint{} : it->second;
}

bool ScriptModule::setSurfacePaint(ModelModule::InstanceId instance, const Paint& paint, bool everyCopy, std::string* why) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto fail = [&](const std::string& w) {
        if (why) *why = w;
        return false;
    };
    if (!models || !models->instanceModel(instance)) return fail("not a model");
    const ModelModule::ModelId model = models->instanceModel(instance);
    if (!models->paintSlots(model)) return fail("this model has no paint slots (materials named Paint, Paint2, Paint3, Decal)");
    Paint stored = paint;
    stored.decal = storedTexturePath(paint.decal);
    const Paint drawn = resolvedPaint(stored);
    if (!paint.decal.empty() && drawn.decal.empty()) return fail("no such decal picture: " + paint.decal);
    if (everyCopy) {
        const std::string asset = assetOfModel(model);
        if (asset.empty()) return fail("this model's file is in neither a pack nor the game's folder: a paint for every copy could not be kept");
        if (stored.empty()) m_placed.assetPaints.erase(asset);
        else m_placed.assetPaints[asset] = stored;
        // Every copy without a paint of its own follows.
        for (ModelModule::InstanceId id : models->instanceIds()) {
            if (models->instanceModel(id) != model) continue;
            const std::string key = placedKey(id);
            if (!key.empty() && m_placed.paints.count(key)) continue;
            models->setPaint(id, drawn);
        }
        return true;
    }
    const std::string key = placedKey(instance);
    if (key.empty()) return fail("this model is made by the game's code, so one copy's paint can't be kept: use every copy, or paint it from Lua");
    if (stored.empty()) {
        m_placed.paints.erase(key);
        models->setPaint(instance, {});
        applySurface(instance, key); // back to its asset's paint, if it has one
    } else {
        m_placed.paints[key] = stored;
        models->setPaint(instance, drawn);
    }
    return true;
}

Paint ScriptModule::surfacePaint(ModelModule::InstanceId instance, bool* everyCopy) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (everyCopy) *everyCopy = false;
    if (!models) return {};
    if (const std::string key = placedKey(instance); !key.empty())
        if (auto p = m_placed.paints.find(key); p != m_placed.paints.end()) return p->second;
    if (auto a = m_placed.assetPaints.find(assetOfModel(models->instanceModel(instance))); a != m_placed.assetPaints.end()) {
        if (everyCopy) *everyCopy = true;
        return a->second;
    }
    return {};
}

namespace {
void pushPaint(lua_State* L, const Paint& paint, uint32_t slots) {
    lua_createtable(L, 0, 5);
    const std::pair<const char*, const std::optional<glm::vec3>*> colours[] = { { "main", &paint.main }, { "secondary", &paint.secondary }, { "tertiary", &paint.tertiary } };
    for (const auto& [field, colour] : colours)
        if (*colour) {
            ScriptVM::pushVec3(L, **colour);
            lua_setfield(L, -2, field);
        }
    if (!paint.decal.empty()) {
        lua_pushstring(L, paint.decal.c_str());
        lua_setfield(L, -2, "decal");
    }
    lua_createtable(L, 4, 0); // the model's slots, by name
    int n = 0;
    for (const auto& [bit, slot] : { std::pair{ PaintSlot::Main, "main" }, { PaintSlot::Secondary, "secondary" }, { PaintSlot::Tertiary, "tertiary" }, { PaintSlot::Decal, "decal" } })
        if (slots & (1u << static_cast<unsigned>(bit))) {
            lua_pushstring(L, slot);
            lua_rawseti(L, -2, ++n);
        }
    lua_setfield(L, -2, "slots");
}
} // namespace

int ScriptModule::luaPaint(lua_State* L, ModelModule::InstanceId instance, int arg, const char* fn) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models || !models->instanceModel(instance)) return luaL_error(L, "%s: there is no model %d", fn, int(instance));
    Paint paint = models->paint(instance);
    if (lua_istable(L, arg)) {
        // a part left out keeps what it has; false takes it off (the material's own)
        const std::pair<const char*, std::optional<glm::vec3>*> colours[] = { { "main", &paint.main }, { "secondary", &paint.secondary }, { "tertiary", &paint.tertiary } };
        for (const auto& [field, colour] : colours) {
            lua_getfield(L, arg, field);
            if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) colour->reset();
            else if (lua_istable(L, -1)) colour->emplace(glm::clamp(ScriptVM::toVec3(L, -1, glm::vec3(1.0f)), glm::vec3(0.0f), glm::vec3(1.0f)));
            else if (!lua_isnil(L, -1)) return luaL_error(L, "%s: %s is a colour {r, g, b} (0..1) or false", fn, field);
            lua_pop(L, 1);
        }
        lua_getfield(L, arg, "decal");
        if ((lua_isboolean(L, -1) && !lua_toboolean(L, -1)) || (lua_type(L, -1) == LUA_TSTRING && !*lua_tostring(L, -1))) paint.decal.clear();
        else if (lua_type(L, -1) == LUA_TSTRING) {
            const std::string file = resolveTexture(lua_tostring(L, -1));
            if (file.empty()) return luaL_error(L, "%s: no decal picture '%s' in the game's folder or the packs", fn, lua_tostring(L, -1));
            paint.decal = file;
        } else if (!lua_isnil(L, -1)) return luaL_error(L, "%s: decal is a picture file or false", fn);
        lua_pop(L, 1);
        models->setPaint(instance, paint);
    } else if (lua_isboolean(L, arg) && !lua_toboolean(L, arg)) {
        paint = {};
        models->setPaint(instance, paint); // false: all of it off
    } else if (!lua_isnoneornil(L, arg)) {
        return luaL_error(L, "%s: the paint is a table {main, secondary, tertiary, decal} or false", fn);
    }
    pushPaint(L, models->paint(instance), models->paintSlots(models->instanceModel(instance)));
    return 1;
}

} // namespace khy
