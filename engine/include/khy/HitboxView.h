#pragma once

#include "khy/Combat.h"

#include <vector>

namespace khy {

class DebugDrawModule;

// The hitbox view (docs/HITBOXES.md): draws a CombatWorld's hurt boxes
// coloured by zone, every strike volume (grey at rest, orange while its
// attack is active), each sweep's path from last step's place to this
// one, and where hits landed (a red cross and the box it hit, fading over
// half a second). What you tune hitboxes with, frame by frame:
//
//   khy::HitboxView view;            // a member
//   const auto& hits = combat.step(dt);
//   view.update(dt, hits);           // every step
//   if (view.visible()) view.draw(*debugDraw, combat);  // every frame
class HitboxView {
public:
    bool visible() const { return m_visible; }
    void setVisible(bool on) { m_visible = on; } // whether the game draws it (it keeps hits either way)
    void toggle() { m_visible = !m_visible; } // shown <-> hidden
    // Keeps this step's hits to show for a while; ages the older ones.
    void update(float dt, const std::vector<HitEvent>& hits);
    // Also takes the hits update() kept into what is shown.
    void draw(DebugDrawModule& draw, const CombatWorld& combat);
    // How long a hit stays on screen (seconds).
    float hitLinger = 0.5f;

private:
    // A kept hit: the hurt box it landed on and how long it has shown.
    struct Shown {
        HitEvent hit;
        Capsule box;     // the hurt box it landed on, as it was
        bool hasBox = false;
        float age = 0.0f;
    };
    std::vector<Shown> m_hits;
    std::vector<HitEvent> m_pending; // boxes are looked up at the next draw
    bool m_visible = false;
};

} // namespace khy
