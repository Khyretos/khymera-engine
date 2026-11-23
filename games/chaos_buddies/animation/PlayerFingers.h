#pragma once

// Task 121c: PlayerBody's fingers on the edge it holds (PlayerFingers.cpp).
// In its own file so the hang's finger work stays apart from the body's
// other layers.

#include "PlayerBody.h"

#include "kke/EdgeFingers.h"

#include <glm/glm.hpp>

namespace starter {

struct PlayerBody::Fingers {
    kke::EdgeFingers placer;
    bool on = true;            // KKE_EDGE_FINGERS=0 turns it off (the clip's fingers, as before task 121c)
    float hold[2] = { 0.0f, 0.0f };          // this frame: how much each hand holds the edge (gripEdge)
    glm::vec3 corner[2]{}, out[2]{};         // the held edge (world): a point on it, out of its face
    bool haveEdge[2] = { false, false };
    float knuckleUp = 0.020f;  // m above the top, past the finger's radius
    glm::quat drawnHand[2]{ glm::quat(1, 0, 0, 0), glm::quat(1, 0, 0, 0) }; // last frame's hand turns after the arm IK (world)
    bool haveDrawnHand[2] = { false, false };
    bool clipOwned = false;                 // last frame: a clip owned the hands (handoff)
    glm::vec3 handoffFrom[2]{};             // model space: where the hand was drawn as the clip took it
    float handoffT[2] = { 1.0f, 1.0f };     // 0..1 through the handoff (1: none)
    glm::vec3 handoffGap[2]{};              // model space: drawn minus the clip's wrist as it started
    bool haveGap[2] = { false, false };
    kke::HandRig hands[2];                 // the mannequin's hands (kke::makeHandRig, as Equipment measures them)
    bool haveHands = false;
    FingerStats stats;
    double gapSumMm = 0.0;
    uint64_t gapCount = 0;
    Fingers();
};

} // namespace starter
