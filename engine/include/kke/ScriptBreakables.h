#pragma once
// ScriptBreakables: Lua's breakable.* on Jolt, for builds without FEMFX (ENG-F34).
#include "kke/Mesh.h"
#include "kke/RigidBreakables.h"
#include "kke/net/ScriptSpawns.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace kke {

class ScriptVM;

// breakable.box / remove / broken / pieces / count / blast when the game
// has Jolt but no FEMFX: the box is voxelized, cut by its material's
// pattern (kke/VoronoiFracture.h) and becomes a kke::RigidBreakables
// object; ScriptModule draws its pieces in its body batch (glass and ice
// with the translucent batch). Ids are the RigidBreakables object ids.
//
// Multiplayer (ScriptModule, docs/SCRIPTING.md "Multiplayer"): every box
// is described (script_net::RigidBoxSpawn) and onMade is asked for its
// network id; a client builds the host's with make(), and NetModule keeps
// the pieces the same (rigid() is a net::BreakableLink).
class ScriptBreakables {
public:
    explicit ScriptBreakables(RigidWorld& world);
    ~ScriptBreakables();
    ScriptBreakables(const ScriptBreakables&) = delete;
    ScriptBreakables& operator=(const ScriptBreakables&) = delete;

    void bind(ScriptVM& vm);
    // A box from its description, owned by `source`. 0 when the world is full.
    // standing: it stands on what is under it and carries its own weight
    // (RigidBreakables::Options::structural, its bottom pieces anchored,
    // the limits of its material: a glass pane or a plank wall that stays
    // up until it's hit, then what lost its hold falls; what breaks it goes
    // on through, Options::breakThrough 0.7). Local only.
    uint32_t make(const script_net::RigidBoxSpawn& desc, const std::string& source, bool standing = false);
    // breakable.structure: boxes bonded where they touch, carrying their
    // weight (kke::makeStructure, RigidBreakables::Options::structural).
    // Local only for now: not offered to the network. 0 when the world is full.
    uint32_t makeStructure(RigidFracture fracture, const glm::vec3& position, const RigidBreakables::Options& options, std::vector<glm::vec3> chunkColors,
                           const std::string& source);
    void remove(uint32_t id);
    // The box with this network id, 0 = none.
    uint32_t idOfNet(uint16_t netId) const;
    // A box was made (by a script or make()): return its network id, or 0
    // to keep it local. A box with a network id going away is reported to onGone.
    std::function<uint16_t(uint32_t id, const std::string& source, const std::vector<uint8_t>& desc)> onMade;
    std::function<void(uint16_t netId)> onGone;
    std::function<void(uint32_t id)> onRemoved; // any box going away (removed, released, cleared)
    // Hosting began: offer every box without a network id to onMade again.
    // Hosting ended: forget them all.
    void replicateAll();
    void forgetNetIds();
    // For a client: a box built from the host's description takes its id.
    void setNetId(uint32_t id, uint16_t netId);
    // A box's description and owner (world saves); null / "" when unknown.
    const std::vector<uint8_t>* descOf(uint32_t id) const;
    std::string sourceOf(uint32_t id) const;
    // Counts as broken already: update() won't report it (a restored save).
    void setBroken(uint32_t id);
    // (id, network id) of every box that has one.
    std::vector<std::pair<uint32_t, uint16_t>> netIds() const;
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
        std::vector<uint8_t> netDesc;
        uint16_t netId = 0;
        std::vector<glm::vec3> chunkColors; // breakable.structure: per piece (its material's)
    };
    void offer(Item& item);
    RigidBreakables m_rigid;
    std::vector<Item> m_items;
};

} // namespace kke
