#pragma once

#include "khy/Combat.h"

#include <cstdint>
#include <vector>

namespace khy {

// Where every fighter's hurt boxes were over the last few ticks, so a
// host can judge a swing where the attacker saw its target (lag
// compensation, docs/HITBOXES.md "Online play"):
//
//   history.record(tick, combat);          // every tick, after placing the hurt boxes
//   // a client says it swung at tick 412.5 (what it was drawing):
//   if (history.rewind(412.5f, combat)) {  // everyone else back where they were
//       ... resolve that swing (CombatWorld::step with only it active, or your own test) ...
//       history.restore(combat);           // and back to now
//   }
//
// Plain data: no clocks or threads, so it replays the same everywhere.
class HitboxHistory {
public:
    explicit HitboxHistory(size_t ticks = 32); // keeps this many ticks back (at least 2)

    // This tick's feet, facing and hurt boxes of every fighter. Ticks
    // count up; one older than the newest kept is ignored.
    void record(uint32_t tick, const CombatWorld& world);
    // Puts every fighter recorded at `tick` where it was then: between two
    // recorded ticks the capsules are blended (same boxes in both) and so is
    // a skin's pose (khy::blendPoseMatrix, same bone count), so a
    // client's interpolated view can be matched. Fighters `except` (the
    // attacker: it swung from where it is) stay. Keeps the present for
    // restore(). False (nothing moved) if the tick is no longer kept or
    // not yet recorded.
    bool rewind(float tick, CombatWorld& world, CombatantId except = 0);
    // Everyone back to before rewind().
    void restore(CombatWorld& world);

    // How many ticks it keeps.
    size_t capacity() const { return m_frames.size(); }
    // True when the tick is kept.
    bool has(float tick) const;
    // The newest tick.
    uint32_t newest() const { return m_newest; }
    // The oldest tick.
    uint32_t oldest() const;

    // One fighter's place at a tick.
    struct Pose {
        CombatantId id = 0;
        glm::vec3 feet{0.0f}, facing{0.0f, 0.0f, -1.0f};
        std::vector<HurtBox> boxes;
        // G1013: its skin then (Combatant::setSkin; null pieces = none), rewound with the boxes so a skin hit is judged
        // on the arm where it was.
        const std::vector<BonePiece>* skinPieces = nullptr;
        // The skin's model-to-world matrix then.
        glm::mat4 skinModel{1.0f};
        // The skin matrices then (one per bone).
        std::vector<glm::mat4> skinMatrices;
    };

private:
    struct Frame {
        uint32_t tick = 0;
        bool used = false;
        std::vector<Pose> poses; // by id order
    };
    const Frame* frame(uint32_t tick) const; // that tick's poses, or nullptr when not kept

    std::vector<Frame> m_frames; // ring, tick % size
    uint32_t m_newest = 0;
    bool m_any = false;
    std::vector<Pose> m_saved; // the present, while rewound
};

} // namespace khy
