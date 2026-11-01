#pragma once
// ScriptBreakables: Lua's breakable.* on Jolt, for builds without FEMFX (ENG-F34).
#include "kke/Mesh.h"
#include "kke/RigidBreakables.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace kke {

class ScriptVM;

// breakable.box / remove / broken / pieces / count / blast when the game
// has Jolt but no FEMFX: the box is voxelized, cut by its material's
// pattern (kke/VoronoiFracture.h) and becomes a kke::RigidBreakables
// object; ScriptModule draws its pieces in its body batch (glass and ice
// with the translucent batch). Ids are the RigidBreakables object ids.
// Local only: these aren't replicated to other players yet.
class ScriptBreakables {
public:
    explicit ScriptBreakables(RigidWorld& world);
    ~ScriptBreakables();
    ScriptBreakables(const ScriptBreakables&) = delete;
    ScriptBreakables& operator=(const ScriptBreakables&) = delete;

    void bind(ScriptVM& vm);
    // After the world stepped this frame, with its contacts. Returns the
    // ids that broke for the first time (for the Break hook).
    std::vector<uint32_t> update(float dt, const std::vector<RigidWorld::Contact>& contacts);
    // Every piece, in world space: solid ones into (v, idx), see-through
    // ones (glass, ice) into (gv, gidx) with drawTranslucent's uv.
    void appendMeshes(std::vector<Vertex>& v, std::vector<uint32_t>& idx, std::vector<Vertex>& gv, std::vector<uint32_t>& gidx) const;
    void release(const std::string& source);
    void clear();
    size_t count() const { return m_items.size(); }
    RigidBreakables& rigid() { return m_rigid; }
    size_t maxPerScript = 64;

private:
    struct Item {
        uint32_t id = 0;
        std::string source;
        glm::vec3 color{1.0f};
        bool glass = false;
        bool broken = false;
    };
    RigidBreakables m_rigid;
    std::vector<Item> m_items;
};

} // namespace kke
