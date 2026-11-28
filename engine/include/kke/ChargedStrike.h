#pragma once
// A charged strike (Kees 2026-11-28: "the longer you hold it, the farther it goes behind ... you release on the sweet
// spot, which means extra damage, or else you release it just with a lot of force"): hold the button to charge, the
// arm or the tool winds back further the longer it is held, and letting go strikes with a force that grows with the
// charge; let go inside the sweet spot (a band near the top) for a bonus. Shared by Chaos Buddies' slap and Kreative
// Destruction's hammers: the numbers are each item's data (a "charge" block), the body reads the state every frame.
//
// The usual charge-and-release of games (a bow's draw, a charged melee): the pose is the strike clip itself, held at a
// time that moves with the charge (Unity: Animator normalizedTime / Playable time; Godot: AnimationPlayer.seek), then
// played on from there at release. Learned from those; our own code.
//
//   kke::ChargedStrike charge(settings);
//   every frame: charge.update(dt, buttonHeld);
//   charge.state().charge (0..1), .sweet, .released (this frame), .force, .radius
//
// Credit: original (Kees's charge rules; the sweet-spot window from Chaos Buddies' slap, data/items.json).

#include <algorithm>

namespace kke {

// An item's charge numbers (its data's "charge" block, kke/LuaCharge.h).
struct ChargeSettings {
    float maxS = 1.2f;        // s of holding to a full charge
    float windBack = 1.0f;    // share of the clip's wind-up the pose reaches at a full charge (0..1)
    float sweetFrom = 0.78f;  // the sweet spot: from this share of the charge ...
    float sweetTo = 1.0f;     // ... to this one
    float sweetOverS = 0.25f; // held this long at full and the sweet spot is gone (holding too long)
    float sweetBonus = 1.5f;  // damage times this on a sweet-spot release
    float forceMin = 0.25f;   // force at no charge (a tap), as a share of the item's own numbers ...
    float forceMax = 1.0f;    // ... and at a full charge
    float forceCurve = 1.0f;  // the charge to that power: above 1 the last part of the charge counts most
    float radiusMin = 0.6f;   // the blast radius (the size of the break) at no charge, a share of the item's ...
    float radiusMax = 1.0f;   // ... and at a full charge
    float tapS = 0.12f;       // let go before this: a tap (no wind-up shown)
};

// What it is doing now: plain values, read every frame (the body, the meter, the hit).
struct ChargeState {
    bool charging = false;  // the button is held
    float heldS = 0.0f;     // s held
    float charge = 0.0f;    // 0..1
    bool sweet = false;     // letting go now hits the sweet spot
    float windBack = 0.0f;  // 0..1: how far into the clip's wind-up the pose is (charge x settings.windBack)
    bool released = false;  // let go this frame: the strike goes now, with the numbers below
    bool tap = false;       // that release was a tap
    float force = 0.0f;     // the release's force (push, blast impulse), a share of the item's own: forceMin..forceMax
    float radius = 0.0f;    // the release's blast radius share (radiusMin..radiusMax)
    float damage = 0.0f;    // the release's damage share: force, x sweetBonus on the sweet spot
};

// One hold-to-charge strike: update it every frame with the button, read state().
class ChargedStrike {
public:
    // With the default settings.
    ChargedStrike() = default;
    // With an item's settings.
    explicit ChargedStrike(const ChargeSettings& s) : m_settings(s) {}
    // The settings, to change (the next frame uses them).
    ChargeSettings& settings() { return m_settings; }
    // The settings.
    const ChargeSettings& settings() const { return m_settings; }
    // One frame: `held` is the button. A release is reported for exactly one frame.
    void update(float dt, bool held);
    // Drops a charge without striking (knocked out, the item changed).
    void cancel();
    // What it is doing now (released is true on the release frame only).
    const ChargeState& state() const { return m_state; }

    // The numbers for a charge (0..1) held `heldS` seconds: what a release at that moment would give.
    static bool sweetAt(const ChargeSettings& s, float charge, float heldS);
    static float forceAt(const ChargeSettings& s, float charge);
    static float radiusAt(const ChargeSettings& s, float charge);

private:
    ChargeSettings m_settings;
    ChargeState m_state;
};

} // namespace kke
