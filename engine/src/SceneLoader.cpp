#include "khy/SceneLoader.h"
#include "khy/Platform.h"

#include "khy/Log.h"
#include "khy/TaskPool.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <thread>

namespace khy {

namespace {

// The object's own pack first (when the scene names one), then the
// scene's pack order, then any pack.
const CatalogAsset* findAsset(const AssetCatalog& catalog, const SceneObject& o, const SceneFile& scene) {
    if (o.pack.empty()) return catalog.find(o.asset, scene.packs);
    std::vector<std::string> prefer{ o.pack };
    prefer.insert(prefer.end(), scene.packs.begin(), scene.packs.end());
    return catalog.find(o.asset, prefer);
}

void addGround(const SceneFile& scene, const glm::vec3& origin, RigidWorld& world, LoadedScene& out) {
    if (scene.groundSize.x <= 0.0f || scene.groundSize.y <= 0.0f) return;
    RigidWorld::BodyDesc g;
    g.motion = RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(scene.groundSize.x * 0.5f, 0.25f, scene.groundSize.y * 0.5f);
    g.position = origin + glm::vec3(0.0f, -0.25f, 0.0f);
    g.material = 1;
    out.bodies.push_back(world.add(g));
}

// What a placement's mesh collision shares: the model's own triangles in model space, moved to the placement's pivot. Same for every
// placement of the model with the same pivot rule, so the world builds it once (shareKey).
void fillMeshShape(RigidWorld::BodyDesc& b, const SceneObject& o, const ModelData& d) {
    const glm::vec3 c = (d.boundsMin + d.boundsMax) * 0.5f;
    const glm::vec3 pivot = o.pivot ? glm::vec3(0.0f) : glm::vec3(-c.x, -d.boundsMin.y, -c.z);
    b.shape = RigidWorld::Shape::Mesh;
    b.motion = RigidWorld::Motion::Static;
    b.shareKey = d.sourcePath + (o.pivot ? "|pivot" : "|ground");
    for (const ModelMesh& m : d.meshes) {
        if (m.skinned) continue;
        const uint32_t base = static_cast<uint32_t>(b.points.size());
        for (const ModelVertex& v : m.vertices) b.points.push_back(v.position + pivot);
        for (uint32_t i : m.indices) b.indices.push_back(base + i);
    }
}

// `shapes` (may be null): collision shapes prepareScene built on its worker, by shareKey; the first placement of a model hands its shape to
// the world (adoptShape) instead of building it here.
void addCollision(const SceneObject& o, const ModelData& model, const glm::mat4& t, RigidWorld& world, LoadedScene& out,
                  const std::map<std::string, std::shared_ptr<const void>>* shapes = nullptr) {
    const ModelData* d = &model;
    if (o.collision == SceneObject::Collision::None) return;
    RigidWorld::BodyDesc b;
    b.motion = RigidWorld::Motion::Static;
    b.material = 1;
    if (o.collision == SceneObject::Collision::Box) {
        // Bounds as an oriented box (scale and yaw only, as placed).
        const glm::vec3 c = (d->boundsMin + d->boundsMax) * 0.5f;
        b.shape = RigidWorld::Shape::Box;
        b.halfExtents = glm::max((d->boundsMax - d->boundsMin) * 0.5f * glm::abs(o.scale), glm::vec3(0.02f));
        b.position = glm::vec3(t * glm::vec4(c, 1.0f));
        b.rotation = glm::angleAxis(glm::radians(o.yaw), glm::vec3(0, 1, 0));
    } else {
        // The model's own triangles, shared by every placement of the model
        // (RigidWorld builds the mesh once per shareKey, OPTIMIZATION.md #48):
        // in model space, moved to the placement's pivot, then placed by
        // position, yaw and scale. t = shift * T * R * S * pivot (SceneFile::placement).
        const glm::vec3 c = (d->boundsMin + d->boundsMax) * 0.5f;
        const glm::vec3 pivot = o.pivot ? glm::vec3(0.0f) : glm::vec3(-c.x, -d->boundsMin.y, -c.z);
        b.shape = RigidWorld::Shape::Mesh;
        b.shareKey = d->sourcePath + (o.pivot ? "|pivot" : "|ground");
        b.position = glm::vec3((t * glm::translate(glm::mat4(1.0f), -pivot))[3]);
        b.rotation = glm::angleAxis(glm::radians(o.yaw), glm::vec3(0, 1, 0));
        b.scale = o.scale;
        if (shapes && !world.hasSharedShape(b))
            if (auto it = shapes->find(b.shareKey); it != shapes->end()) world.adoptShape(b, it->second);
        if (!world.hasSharedShape(b)) {
            for (const ModelMesh& m : d->meshes) {
                if (m.skinned) continue;
                const uint32_t base = static_cast<uint32_t>(b.points.size());
                for (const ModelVertex& v : m.vertices) b.points.push_back(v.position + pivot);
                for (uint32_t i : m.indices) b.indices.push_back(base + i);
            }
            if (b.indices.size() < 3) return;
        }
        size_t tris = 0;
        for (const ModelMesh& m : d->meshes)
            if (!m.skinned) tris += m.indices.size() / 3;
        if (tris == 0) return;
        out.collisionTriangles += tris;
    }
    RigidWorld::BodyId body = world.add(b);
    if (body != RigidWorld::kNoBody) out.bodies.push_back(body);
}

} // namespace

namespace {

// `keep` (may be null) holds the catalog for as long as the callbacks live.
ModelLoadOptions packOptions(const AssetCatalog& catalog, const CatalogAsset& asset, const std::shared_ptr<const AssetCatalog>& keep) {
    ModelLoadOptions opts;
    opts.loadAnimations = false;
    if (const CatalogPack* pack = catalog.pack(asset.pack)) {
        opts.textureSearchPaths = pack->textureDirs;
        if (pack->own) {
            // The game's own models (AssetCatalog::addOwnModels): as the
            // file says, clips included; no pack atlas to fall back on.
            opts.loadAnimations = true;
            return opts;
        }
        // Some meshes point at another pack's atlas: use this one's.
        opts.fallbackTexture = pack->defaultTexture;
        opts.assetTexture = catalog.namedTexture(asset);
        opts.atlasForUntextured = !pack->defaultTexture.empty();
        const CatalogAsset* a = &asset; // one of the catalog's own: lives as long as it does
        const AssetCatalog* c = &catalog;
        opts.textureForMaterial = [c, a, keep](const std::string& m) { return c->namedTexture(*a, m); };
        opts.atlasForMissing = [c, keep](const std::string& file) { return c->atlasFor(file); };
        if (pack->materialList) {
            // Synty's MaterialList: leaves and branches drawn with their own
            // cut-out images, from both sides, trees split into leaves and
            // trunk to do it.
            opts.splitFoliage = true;
            opts.textureForMesh = [c, a, keep](const std::string& mesh, FoliagePart part) { return c->meshTexture(*a, mesh, part); };
        }
    }
    return opts;
}

} // namespace

ModelLoadOptions packLoadOptions(const AssetCatalog& catalog, const CatalogAsset& asset) { return packOptions(catalog, asset, nullptr); }

ModelLoadOptions packLoadOptions(const std::shared_ptr<const AssetCatalog>& catalog, const CatalogAsset& asset) {
    const AssetCatalog& c = *catalog;
    return packOptions(c, asset, catalog);
}

namespace {

// What loadScene and finishScene share once the model files are parsed:
// the models into the module (GPU upload) in scene order, then every
// placement and its collision. `parsed` are models read beforehand
// (an error instead of data for one that failed); anything else the scene
// needs and the module lacks is loaded here.
LoadedScene place(const SceneFile& scene, const AssetCatalog& catalog, ModelModule& models, RigidWorld* world, const glm::vec3& origin,
                  std::vector<PreparedScene::Model>& parsed, const std::map<std::string, std::shared_ptr<const void>>* shapes = nullptr) {
    LoadedScene out;
    out.origin = origin;
    std::map<std::string, ModelModule::ModelId> loaded; // asset -> model (each file loads once)
    const glm::mat4 shift = glm::translate(glm::mat4(1.0f), origin);
    if (world) addGround(scene, origin, *world, out);
    std::set<std::string> failed;
    for (PreparedScene::Model& p : parsed) {
        if (!p.error.empty()) {
            log::get("Scene")->error("{}", p.error);
            failed.insert(p.path);
        } else if (!models.find(p.path)) {
            models.add(std::move(p.data), p.path); // loaded meanwhile (another scene): the module keeps its first
        }
    }

    for (const SceneObject& o : scene.objects) {
        ModelModule::ModelId id = 0;
        const std::string key = o.pack + "/" + o.asset;
        if (auto it = loaded.find(key); it != loaded.end()) id = it->second;
        else {
            const CatalogAsset* asset = findAsset(catalog, o, scene);
            if (asset && !failed.count(asset->path)) {
                id = models.load(asset->path, packLoadOptions(catalog, *asset));
            }
            loaded[key] = id;
            if (!id) out.missing.push_back(o.asset);
        }
        if (!id) continue;
        const ModelData* d = models.model(id);
        // A texture variant (the sandbox's per-object "Texture"): found by
        // file name in the asset's pack, so the scene works on any machine.
        std::string texture;
        if (!o.texture.empty()) {
            const CatalogAsset* asset = findAsset(catalog, o, scene);
            if (const CatalogPack* pack = asset ? catalog.pack(asset->pack) : nullptr)
                for (const std::string& v : pack->textureVariants)
                    // by its file name: the editor's Save Scene writes the path it keeps ("POLYGON_Town/Textures/x.png", G899)
                    if (std::filesystem::path(v).filename() == std::filesystem::path(o.texture).filename()) { texture = v; break; }
            if (texture.empty())
                log::get("Scene")->warn("scene '{}': texture '{}' for '{}' isn't in its pack; using the model's own", scene.name, o.texture, o.asset);
        }
        for (int gz = 0; gz < o.gridCount.y; ++gz)
            for (int gx = 0; gx < o.gridCount.x; ++gx) {
                const glm::mat4 t = shift * SceneFile::placement(o, d->boundsMin, d->boundsMax, { gx, gz });
                out.instances.push_back(models.spawn(id, t));
                if (!texture.empty()) models.setTextureOverride(out.instances.back(), texture);
                if (world) addCollision(o, *d, t, *world, out, shapes);
            }
    }
    if (world && !out.bodies.empty()) world->optimizeBroadPhase();
    log::get("Scene")->info("scene '{}': {} instances, {} collision bodies ({} triangles){}", scene.name, out.instances.size(), out.bodies.size(),
                            out.collisionTriangles, out.missing.empty() ? "" : ", " + std::to_string(out.missing.size()) + " asset(s) missing");
    for (const std::string& m : out.missing) log::get("Scene")->warn("scene '{}': asset '{}' isn't in any installed pack", scene.name, m);
    return out;
}

// Every file the scene needs that is not in `have`, once each, parsed on up to `threads` cores.
std::vector<PreparedScene::Model> parseModels(const SceneFile& scene, const AssetCatalog& catalog, const std::function<bool(const std::string&)>& have,
                                              int threads) {
    std::vector<const CatalogAsset*> assets;
    std::set<std::string> seen;
    for (const SceneObject& o : scene.objects) {
        const CatalogAsset* asset = findAsset(catalog, o, scene);
        if (asset && !have(asset->path) && seen.insert(asset->path).second) assets.push_back(asset);
    }
    std::vector<PreparedScene::Model> parsed(assets.size());
    auto parseOne = [&](size_t i) {
        parsed[i].path = assets[i]->path;
        try {
            parsed[i].data = loadModel(assets[i]->path, packLoadOptions(catalog, *assets[i]));
        } catch (const std::exception& e) {
            parsed[i].error = e.what();
        }
    };
    const int n = static_cast<int>(std::min<size_t>(assets.size(), static_cast<size_t>(std::max(1, threads))));
    if (n > 1) {
        TaskPool pool(n);
        pool.run(assets.size(), parseOne);
    } else {
        for (size_t i = 0; i < assets.size(); ++i) parseOne(i);
    }
    return parsed;
}

} // namespace

LoadedScene loadScene(const SceneFile& scene, const AssetCatalog& catalog, ModelModule& models, RigidWorld* world, const glm::vec3& origin) {
    // Every file the scene needs and the module doesn't have yet, read and
    // parsed on all cores (docs/OPTIMIZATION.md #54); the GPU upload stays on
    // this thread, in scene order (place()).
    std::vector<PreparedScene::Model> parsed =
        parseModels(scene, catalog, [&models](const std::string& path) { return models.find(path) != 0; },
                    static_cast<int>(std::clamp(platform::usableCpuCount(), 1u, 8u)));
    if (parsed.size() < 2) parsed.clear(); // one file: models.load() in place(), as before
    return place(scene, catalog, models, world, origin, parsed);
}

namespace {
// The triangle trees of the scene's mesh collisions (the slow part of adding them: ENG-F64), built here on the worker for every model
// this scene parsed (a model already in the ModelModule has been placed before, so its shape most likely stands in the world already).
void buildCollisionShapes(PreparedScene& scene, const AssetCatalog& catalog, RigidWorld& builder, int threads) {
    std::map<std::string, const PreparedScene::Model*> parsed;
    for (const PreparedScene::Model& m : scene.models)
        if (m.error.empty()) parsed[m.path] = &m;
    struct Job {
        RigidWorld::BodyDesc desc;
    };
    std::vector<Job> jobs;
    std::set<std::string> seen;
    for (const SceneObject& o : scene.file.objects) {
        if (o.collision != SceneObject::Collision::Mesh) continue;
        const CatalogAsset* asset = findAsset(catalog, o, scene.file);
        if (!asset) continue;
        const auto it = parsed.find(asset->path);
        if (it == parsed.end()) continue;
        Job j;
        fillMeshShape(j.desc, o, it->second->data);
        if (j.desc.indices.size() < 3 || !seen.insert(j.desc.shareKey).second) continue;
        jobs.push_back(std::move(j));
    }
    std::vector<std::shared_ptr<const void>> built(jobs.size());
    auto build = [&](size_t i) { built[i] = builder.buildShape(jobs[i].desc); };
    const int n = static_cast<int>(std::min<size_t>(jobs.size(), static_cast<size_t>(std::max(1, threads))));
    if (n > 1) {
        TaskPool pool(n);
        pool.run(jobs.size(), build);
    } else {
        for (size_t i = 0; i < jobs.size(); ++i) build(i);
    }
    for (size_t i = 0; i < jobs.size(); ++i)
        if (built[i]) scene.shapes[jobs[i].desc.shareKey] = std::move(built[i]);
}
} // namespace

PreparedScene prepareScene(const std::filesystem::path& file, const AssetCatalog& catalog, const std::set<std::string>& have, int threads, RigidWorld* shapeBuilder) {
    PreparedScene out;
    try {
        out.file = SceneFile::load(file.string());
    } catch (const std::exception& e) {
        out.error = e.what();
        return out;
    }
    out.models = parseModels(out.file, catalog, [&have](const std::string& path) { return have.count(path) != 0; }, threads);
    if (shapeBuilder) buildCollisionShapes(out, catalog, *shapeBuilder, threads);
    return out;
}

LoadedScene finishScene(PreparedScene& prepared, const AssetCatalog& catalog, ModelModule& models, RigidWorld* world, const glm::vec3& origin) {
    return place(prepared.file, catalog, models, world, origin, prepared.models, &prepared.shapes);
}

LoadedScene loadSceneCollision(const SceneFile& scene, const AssetCatalog& catalog, RigidWorld& world, const glm::vec3& origin) {
    LoadedScene out;
    out.origin = origin;
    addGround(scene, origin, world, out);
    std::map<std::string, ModelData> cache;
    const glm::mat4 shift = glm::translate(glm::mat4(1.0f), origin);
    for (const SceneObject& o : scene.objects) {
        if (o.collision == SceneObject::Collision::None) continue;
        const std::string key = o.pack + "/" + o.asset;
        auto it = cache.find(key);
        if (it == cache.end()) {
            ModelData d;
            if (const CatalogAsset* a = findAsset(catalog, o, scene)) {
                try {
                    ModelLoadOptions opts;
                    opts.loadAnimations = false;
                    d = loadModel(a->path, opts);
                } catch (const std::exception& e) {
                    // Counted as missing below; the reason goes to the log.
                    log::get("Scene")->warn("scene: {} ({}) didn't load: {}", o.asset, a->path, e.what());
                }
            }
            if (d.meshes.empty()) out.missing.push_back(o.asset);
            it = cache.emplace(key, std::move(d)).first;
        }
        if (it->second.meshes.empty()) continue;
        for (int gz = 0; gz < o.gridCount.y; ++gz)
            for (int gx = 0; gx < o.gridCount.x; ++gx)
                addCollision(o, it->second, shift * SceneFile::placement(o, it->second.boundsMin, it->second.boundsMax, { gx, gz }), world, out);
    }
    if (!out.bodies.empty()) world.optimizeBroadPhase();
    return out;
}

void unloadScene(LoadedScene& scene, ModelModule& models, RigidWorld* world) {
    for (ModelModule::InstanceId i : scene.instances) models.remove(i);
    if (world)
        for (RigidWorld::BodyId b : scene.bodies) world->remove(b);
    scene = LoadedScene{};
}

} // namespace khy
