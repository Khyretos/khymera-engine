#include "JoltLayerFilter.h"

#include "khy/RigidWorld.h"

#include <Jolt/Physics/Collision/CollisionGroup.h>

namespace khy {

namespace {
// A body without this filter (the default layers) or with another filter (a ragdoll's table) counts as on layer 1 and
// colliding with all, as bodies always did.
class LayerFilter final : public JPH::GroupFilter {
public:
    bool CanCollide(const JPH::CollisionGroup& a, const JPH::CollisionGroup& b) const override {
        const auto on = [this](const JPH::CollisionGroup& g) { return g.GetGroupFilter() == this ? uint32_t(g.GetGroupID()) : 1u; };
        const auto with = [this](const JPH::CollisionGroup& g) { return g.GetGroupFilter() == this ? uint32_t(g.GetSubGroupID()) : ~0u; };
        return RigidWorld::layersTouch(on(a), with(a), on(b), with(b));
    }
};
} // namespace

JPH::Ref<JPH::GroupFilter> makeJoltLayerFilter() { return new LayerFilter(); }

} // namespace khy
