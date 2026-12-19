#pragma once

// Row 30: a kill of a species with no death clip goes limp instead of lying in a pose it hasn't got. The crowd stops
// drawing it; a copy of its model (ModelModule) falls as a ragdoll from where it stood (khy::ModelRagdoll), and while
// the hunter drags it home (Wildlife's drag) it is pulled by the neck to the hunter's mouth, the rest of it following
// through its joints. When the wild is done with it (eaten, gone) the copy goes too.
//
// KHY_OPTION_CROWD_RAGDOLL_KILLS: off = never (and the demo has no physics world, as before); all = every kill (the
// hunt-and-drag film); anything else = only species with no death clip. A species whose bones the ragdoll doesn't
// know (wildlife.json "ragdoll" names them) keeps its death pose, and the log says which bone it missed.

#include "Wildlife.h"

#include "khy/ModelRagdoll.h"
#include "khy/modules/ModelModule.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace khy {
class IRagdollPhysics;
}

namespace khy_crowd {

class LimpKills {
public:
    enum class Mode { Off, NoDeathClip, All };
    // From KHY_OPTION_CROWD_RAGDOLL_KILLS (unset: NoDeathClip).
    static Mode modeFromEnv();

    Mode mode = Mode::NoDeathClip;
    int maxBodies = 12; // limp at once; a kill past these keeps its death pose

    // A species' model for its limp kills (its mesh and bones; no clips needed), standing `height` metres as the
    // crowd draws it. 0: none (its kills keep their death pose).
    void setModel(size_t kind, khy::ModelModule::ModelId model, const khy::ModelData& data, float height);
    // Whether a kill of this species goes limp (the mode, a model, and for NoDeathClip no "die" clip baked).
    bool wants(size_t kind, const Wildlife::Kind& k) const;

    // Once a frame after Wildlife::step: new kills go limp, the dragged ones are pulled, the gone ones removed.
    void update(Wildlife& wild, khy::ModelModule& models, khy::IRagdollPhysics* physics, float dt);
    // Every limp body gone (a new town, the wild cleared).
    void clear();
    size_t count() const { return m_bodies.size(); }

private:
    struct Species {
        khy::ModelModule::ModelId model = 0;
        float scale = 1.0f, lowY = 0.0f, turn = 0.0f; // as BigCrowd's bake: feet on the ground, facing +Z, its height
        float mass = 20.0f;
    };
    struct Body {
        khy::ModelModule::InstanceId instance = 0;
        khy::ModelRagdoll ragdoll;
    };
    bool start(Wildlife& wild, size_t animal, khy::ModelModule& models, khy::IRagdollPhysics& physics);

    std::vector<Species> m_species;
    std::unordered_map<uint32_t, Body> m_bodies; // by the animal's ai id
    std::unordered_set<uint32_t> m_failed;       // kills that couldn't go limp: their death pose, as before
    std::unordered_set<size_t> m_warned;         // species already named in the log
    khy::ModelModule* m_models = nullptr;
};

} // namespace khy_crowd
