#pragma once

#include <glm/glm.hpp>

#include <string>
#include <vector>

namespace khy {

// Where a planted foot slides (G731, after CB's G608: 5.0 cm a plant against a 3 cm limit, and 10 cm on the standing
// foot, with no way to say in which part of the foot lock it happened). Each frame a foot is down it is told where the
// foot's ground point is and which part of the lock the foot is in; it adds the move over the ground to that part, for
// the whole run and for the plant, and keeps the plants that slid furthest: when each began, how long it lasted, its
// slide in each part and its biggest single-frame jump (a twitch of the planted foot).
//
// CharacterIk feeds it while it measures (Settings::measure, KHY_ANIM_STATS=1 in the player); the player's
// "foot lock phases" log line is report(). Pure CPU, no rig: the tests drive it with made-up feet.
class FootLockTrace {
public:
    // The part of the foot lock a planted foot is in (CharacterIk's Lock: weight easing in, held, easing out, none).
    enum Phase { TakingHold = 0, Held, LettingGo, NoHold, kPhases };

    // One plant, from the frame the foot came down to the frame it lifted.
    struct Plant {
        int foot = 0;                    // 0 left, 1 right
        double startSeconds = 0.0;       // the clock (step's `now`) when it came down
        double seconds = 0.0;            // how long it stayed down
        int frames = 0;                  // frames it was down
        double cm = 0.0;                 // how far its ground point travelled over the ground
        double phaseCm[kPhases] = {};    // the same, by the part of the lock each frame's move happened in
        double jumpCm = 0.0;             // the biggest move in a single frame
        int jumpPhase = NoHold;          // the part of the lock that frame was in
        double jumpSeconds = 0.0;        // the clock at that frame
    };

    // The plants kept as the worst (the furthest slides): 5 unless changed.
    explicit FootLockTrace(int keep = 5) : m_keep(keep) {}

    // One frame of one foot: `planted` true while it is down; `ground` its ground point (x, z in metres);
    // `phase` the part of the lock it is in; `now` the clock in seconds. A plant ends on the first frame it is not down.
    void step(int foot, bool planted, const glm::vec2& ground, Phase phase, double now);

    // Plants that ended since the start (or clear()).
    int plants() const { return m_plants; }
    // Centimetres slid in one part of the lock, over every ended plant.
    double phaseCm(Phase phase) const { return m_phaseCm[phase]; }
    // The same divided by the plants: centimetres a plant (0 without plants).
    double phaseCmPerPlant(Phase phase) const { return m_plants ? m_phaseCm[phase] / double(m_plants) : 0.0; }
    // The part of the lock with the most slide (NoHold without plants).
    Phase worstPhase() const;
    // The biggest single-frame jump of any planted foot, cm.
    double jumpWorstCm() const { return m_jumpWorst; }
    // The worst plants, furthest slide first.
    const std::vector<Plant>& worst() const { return m_worst; }

    // "N plants; cm a plant: taking hold a, held b, letting go c, no hold d (most: held); biggest one-frame jump j cm;
    // worst plants: left at 12.40 s (0.52 s, 31 frames) 9.8 cm = taking hold 0.4, held 8.9, letting go 0.5,
    // no hold 0.0, jump 2.1 cm at 12.71 s (held); ..." (tools/anim_weight/check_log.py reads it).
    std::string report() const;

    // Its log name: "taking hold", "held", "letting go", "no hold".
    static const char* phaseName(Phase phase);
    // Starts counting again (the worst list too).
    void clear();

private:
    // Puts an ended plant in the worst list when it slid further than the last kept one.
    void keepIfWorst(const Plant& plant);

    int m_keep = 5;
    int m_plants = 0;
    double m_phaseCm[kPhases] = {};
    double m_jumpWorst = 0.0;
    std::vector<Plant> m_worst;
    // Each foot's plant under way.
    bool m_down[2] = { false, false };
    glm::vec2 m_last[2]{};
    Plant m_now[2];
};

} // namespace khy
