#pragma once

#include "khy/AssetCatalog.h"
#include "khy/Mesh.h"
#include "khy/Module.h"
#include "khy/RigidWorld.h"
#include "khy/modules/ModelModule.h"

#include <glm/glm.hpp>

#include <memory>
#include <string>
#include <vector>

namespace khy {
class Application;
class DynamicMeshRenderer;
class RigidBodyModule;
} // namespace khy

namespace command_kit {

// One box as 24 flat-shaded vertices.
void appendBox(const glm::vec3& center, const glm::vec3& half, const glm::vec3& color, std::vector<khy::Vertex>& v,
               std::vector<uint32_t>& idx);

// The ground, and art from the asset packs when they are on this machine
// (assets/synty or KHY_ASSETS_DIR; never committed). Every model a game
// asked for is remembered, so it can list what it used (docs/SCENES.md).
class Scenery {
public:
    // `onlyPacks`: look only in these packs (any folder name the pack goes
    // by, khy::packKey); empty = every pack. A game that names its packs
    // starts at once on a big library instead of reading every folder.
    Scenery(khy::Application& app, khy::ModelModule& models, khy::RigidBodyModule& rigid, std::vector<std::string> onlyPacks = {});
    ~Scenery();

    // A flat field `half` metres each way from the origin, with a Jolt floor.
    void ground(float half, const glm::vec3& color);
    bool hasPacks() const { return !m_catalog.assets.empty(); }
    const khy::AssetCatalog& catalog() const { return m_catalog; }

    // Loads a pack model by name (any pack; `packs` first). 0 if missing.
    khy::ModelModule::ModelId model(const std::string& name, const std::vector<std::string>& packs = {}, bool animations = false);
    // Places one; `collide` adds a static box from its bounds. 0 if missing.
    khy::ModelModule::InstanceId place(const std::string& name, const glm::vec3& pos, float yawDegrees, float scale = 1.0f,
                                       bool collide = true, const std::vector<std::string>& packs = {});
    // A coloured block with a static collider (the fallback for missing art, or level geometry).
    void block(const glm::vec3& center, const glm::vec3& half, const glm::vec3& color, bool collide = true);

    // Every static box collider placed so far (place with `collide`,
    // block): what a navmesh is built from (khy::ai::NavMesh), with the
    // ground as `groundHalf` metres each way.
    struct Collider {
        glm::vec3 center{0.0f}, half{0.0f};
        float yaw = 0.0f; // degrees, as place() took it
    };
    const std::vector<Collider>& colliders() const { return m_colliders; }
    float groundHalf() const { return m_groundHalf; }

    const std::vector<std::string>& used() const { return m_used; } // asset names, in first-use order
    void logUsed(const char* who) const;

    void render(const khy::RenderContext& ctx);
    void renderShadow(const khy::ShadowRenderContext& ctx);

private:
    khy::Application& m_app;
    khy::ModelModule& m_models;
    khy::RigidBodyModule& m_rigid;
    khy::AssetCatalog m_catalog;
    std::vector<std::string> m_used;
    std::vector<khy::Vertex> m_blockVerts;
    std::vector<uint32_t> m_blockIdx;
    bool m_blocksDirty = false;
    std::unique_ptr<khy::DynamicMeshRenderer> m_ground, m_blocks;
    std::vector<khy::RigidWorld::BodyId> m_bodies;
    std::vector<Collider> m_colliders;
    float m_groundHalf = 0.0f;
};

} // namespace command_kit
