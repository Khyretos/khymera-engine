// A limp body pulled along by one of its bodies (khy/ModelRagdoll.h, row 30): the pull's change of speed.
#include "khy/ModelRagdoll.h"

#include <gtest/gtest.h>

using khy::RagdollPull;
using khy::ragdollPullChange;

TEST(ModelRagdoll, APullHeadsForTheTargetNoFasterThanItsMaxSpeed) {
    RagdollPull p;
    p.response = 0.25f;
    p.gain = 12.0f;
    p.maxSpeed = 4.0f;
    // 10 m away, standing: it wants 40 m/s, capped to 4 m/s along +x; this 1/60 s step gives 12/60 = 20% of it.
    const glm::vec3 dv = ragdollPullChange(glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(10.0f, 0.0f, 0.0f), 1.0f / 60.0f, p);
    EXPECT_NEAR(dv.x, 0.8f, 1e-4f);
    EXPECT_NEAR(dv.y, 0.0f, 1e-6f);
    EXPECT_NEAR(dv.z, 0.0f, 1e-6f);
    // A long step gets all of the wanted speed and never more.
    const glm::vec3 all = ragdollPullChange(glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(10.0f, 0.0f, 0.0f), 1.0f, p);
    EXPECT_NEAR(all.x, 4.0f, 1e-4f);
}

TEST(ModelRagdoll, AtTheTargetItStopsWhatMovesAndLeavesWhatStandsAlone) {
    RagdollPull p;
    p.gain = 12.0f;
    EXPECT_NEAR(glm::length(ragdollPullChange(glm::vec3(1.0f, 0.0f, 2.0f), glm::vec3(0.0f), glm::vec3(1.0f, 0.0f, 2.0f), 0.02f, p)), 0.0f, 1e-6f);
    // Overshooting at 3 m/s: braked (24% of it this 0.02 s step).
    const glm::vec3 dv = ragdollPullChange(glm::vec3(0.0f), glm::vec3(3.0f, 0.0f, 0.0f), glm::vec3(0.0f), 0.02f, p);
    EXPECT_NEAR(dv.x, -0.72f, 1e-4f);
}

TEST(ModelRagdoll, CloseByItClosesTheGapInItsResponseTime) {
    RagdollPull p;
    p.response = 0.5f;
    p.maxSpeed = 10.0f;
    p.gain = 1000.0f; // all at once
    // 0.6 m behind: 1.2 m/s wanted (under the cap), all of it this step.
    const glm::vec3 dv = ragdollPullChange(glm::vec3(0.0f, 0.0f, 0.6f), glm::vec3(0.0f), glm::vec3(0.0f), 0.01f, p);
    EXPECT_NEAR(dv.z, -1.2f, 1e-4f);
    EXPECT_EQ(ragdollPullChange(glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(1.0f), 0.0f, p), glm::vec3(0.0f));
}
