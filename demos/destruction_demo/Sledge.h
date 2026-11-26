#pragma once
// The destruction demo's sledgehammer (Kees 2026-11-25: "the sledge in the destruction demo"): Synty
// POLYGON_Construction SM_Tool_Hammer_Sledge in both hands, carried upright by the right shoulder, a level
// swing on fire and an overhead one on alt fire. It is the same swing Kreative Destruction and Chaos Buddies
// use (kke/TwoHandTool.h, kke/TwoHandBody.h: one shared sledgehammer, no copies); this file only feeds it
// this demo's body (PlayerBody::hand) and says when the head lands. The grips are the ones Kreative
// Destruction's editor gave the model (games/kreative_destruction/interactions.json, kept here as the
// same JSON so either can be checked against the other).
#include "kke/Equipment.h"
#include "kke/TwoHandBody.h"
#include "kke/TwoHandTool.h"

#include <glm/glm.hpp>

#include <optional>

namespace starter {
class PlayerBody;
}

namespace kke_destruct {

using starter::PlayerBody;

class Sledge {
public:
    // The blow: kke::RigidBreakables::crackHit's impulse (the demo's sledgeHit and Chaos Buddies use the same).
    float impulse = 5.0e5f;
    float seconds = 1.3f, hitAt = 0.6f; // a whole swing, and when the head lands
    float reach = 1.9f;                 // m from the chest a target can be

    // The grips and the head from the JSON above (model space of the Synty file).
    void setup();
    const kke::Equippable& item() const { return m_item; }

    // Each frame after the clip, before the IK (PlayerBody::beforeIk): the tool posed for the swing or the
    // hold at `pace` (0 standing .. 1 walking .. 2 running) and both hands put on its handle. `raiseTo`
    // 1 takes it up into the hands, 0 lets it down (another tool picked).
    void hold(PlayerBody& body, const kke::Equipment& equip, const glm::mat4& toWorld, const glm::vec3& facing, float pace, float raiseTo, float dt);
    // Starts a swing (none while one plays): level or overhead, at `target` (world) with the face looking
    // `face` into it, or through the air ahead. False when one is still playing.
    bool start(bool overhead, const glm::vec3& feet, const glm::vec3& facing, const std::optional<glm::vec3>& target, const glm::vec3& face);
    // Moves the swing on; true on the frame the head reaches the hit.
    bool advance(float dt);
    bool swinging() const { return m_swing.active(); }
    // Where the tool is drawn (world), and how far it is up in the hands (0..1).
    const glm::mat4& itemWorld() const { return m_itemWorld; }
    float raised() const { return m_raise; }
    // The swing's low blow: degrees the body bows now (PlayerBody::bend).
    float bowNow() const { return m_swing.lowBow * m_swing.lowNow(); }
    const std::optional<glm::vec3>& target() const { return m_target; }

private:
    kke::TwoHandSwing m_swing;
    kke::Equippable m_item;
    glm::vec3 m_face{ 0.0f, 0.0f, 1.0f };
    float m_length = 0.7f, m_faceOffset = 0.0f;
    glm::mat4 m_itemWorld{ 1.0f };
    float m_raise = 0.0f, m_pace = 0.0f, m_paceVel = 0.0f;
    std::optional<glm::vec3> m_target;
    bool m_ready = false;
};

} // namespace kke_destruct
