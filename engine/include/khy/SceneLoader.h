#pragma once

#include "khy/AssetCatalog.h"
#include "khy/RigidWorld.h"
#include "khy/SceneFile.h"
#include "khy/modules/ModelModule.h"

#include <glm/glm.hpp>

#include <filesystem>
#include <memory>
#include <set>

#include <string>
#include <map>
#include <memory>
#include <vector>

namespace khy {

// Puts a SceneFile into the world: models through ModelModule (textures
// from the pack's atlas, via AssetCatalog) and static collision in
// RigidWorld ("mesh": the model's own triangles, "box": its bounds).
struct LoadedScene {
    std::vector<ModelModule::InstanceId> instances;
    std::vector<RigidWorld::BodyId> bodies;
    std::vector<std::string> missing;   // assets not found in any installed pack
    size_t collisionTriangles = 0;
    glm::vec3 origin{0.0f};
};

// `origin` shifts the whole scene (several scenes side by side).
// How to load a pack asset so it looks like the pack meant: its texture
// folders, its atlas for parts with no texture of their own, and images
// named after the asset or its materials (AssetCatalog::namedTexture).
// The options' texture callbacks read `catalog` and `asset` when the model
// loads: use this one only for a load that happens before the catalog
// goes away (a scene loading now).
ModelLoadOptions packLoadOptions(const AssetCatalog& catalog, const CatalogAsset& asset);
// For options kept to load later (a person loaded the first time someone
// picks them): the callbacks share `catalog`, so it lives as long as any
// copy of the options does. `asset` must be one of its assets (15f: the
// party crashed on a catalog that had gone away).
ModelLoadOptions packLoadOptions(const std::shared_ptr<const AssetCatalog>& catalog, const CatalogAsset& asset);

// Puts a scene into the world; returns what it made.
LoadedScene loadScene(const SceneFile& scene, const AssetCatalog& catalog, ModelModule& models, RigidWorld* world,
                      const glm::vec3& origin = glm::vec3(0.0f));
// Removes a loaded scene from the world.
void unloadScene(LoadedScene& scene, ModelModule& models, RigidWorld* world);

// Loading in the background (ENG-F64, docs/SCENES.md "Streaming"): the slow half of loadScene (reading the scene file
// and parsing every model file it needs, and building the triangle trees of its mesh collisions) on a worker thread, the rest
// (GPU upload, spawning, adding the bodies to the world) on the main thread, so a streamed world loads its cells while the game runs.
struct PreparedScene {
    // One model the scene needs, parsed on the worker.
    struct Model {
        std::string path;
        ModelData data;
        std::string error; // why it could not be parsed (then no data)
    };
    SceneFile file;
    std::string error;          // the scene file itself could not be read
    std::vector<Model> models;  // parsed, not yet in the ModelModule
    // Mesh collision shapes built on the worker (RigidWorld::buildShape), by BodyDesc::shareKey; finishScene hands them to the world.
    std::map<std::string, std::shared_ptr<const void>> shapes;
};
// Any thread: reads `file` and parses every model it needs whose path is not in `have` (the ModelModule's models when
// it started), on up to `threads` cores. Touches nothing shared but reads `catalog` (do not rescan the packs meanwhile). With `shapeBuilder`
// (the world the scene will go into) it also builds the triangle trees of the scene's mesh collisions here (RigidWorld::buildShape, safe from
// any thread), so finishScene only adds bodies.
PreparedScene prepareScene(const std::filesystem::path& file, const AssetCatalog& catalog, const std::set<std::string>& have, int threads = 1,
                           RigidWorld* shapeBuilder = nullptr);
// The main thread: the scene into the world, as loadScene does, from what prepareScene made (no file read, no parse).
LoadedScene finishScene(PreparedScene& prepared, const AssetCatalog& catalog, ModelModule& models, RigidWorld* world,
                        const glm::vec3& origin = glm::vec3(0.0f));
// Collision only, no GPU (tools, tests, a dedicated server): loads each
// model's geometry straight from the file.
LoadedScene loadSceneCollision(const SceneFile& scene, const AssetCatalog& catalog, RigidWorld& world,
                               const glm::vec3& origin = glm::vec3(0.0f));

} // namespace khy
