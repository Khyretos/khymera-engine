#pragma once
// Chaos Buddies' own walk on the shared player (games/template/animation/PlayerModule.h): every player's body, player 1,
// player 2 (Versus.h) and the friends online (Online.h), gets it.
#include "PlayerModule.h"

#include <algorithm>
#include <cstdlib>

namespace chaos {

inline void tuneChaosPlayer(starter::PlayerModule& p) {
    p.smoothEdges = true; // G540: walking over debris and concrete stuttered on the inner edges of the pieces
    p.rubbleGlide = true; // G540: and the drawn body glides over what catch is left
    p.autoPosture = false; // Kees 15 Dec 21:35: no crouch/crawl by itself near low things (a vehicle); C crouches, held or twice lies down
    p.rubblePassMass = 6.0f; // G540 r2: pieces up to 6 kg and 16 cm high are walked through and pushed aside; bigger ones stepped on
    p.tuneLocomotion = [](khy::Locomotion::Settings& ls) {
        // No running up walls (Kees: the 4.5 m outer walls can't be mantled; the engine's wall climb reaches 4.3 m, so from
        // rubble at the wall's foot it ran up and over the wire). A top no higher than the feet is never one.
        ls.wallClimbMaxHeight = 0.0f;
        // Walking into anything knee to waist high (rubble, the wall left under a blast hole) goes over or onto it without a
        // jump (the b62 c4throw film).
        ls.autoVaultHeight = 1.0f;
        // Run 5 and sprint 8 m/s (Kees 12 Dec, "Faster run and sprint" card; were the engine's 3.6 / 6.2): the UAL jog clip's
        // stride covers 5.85 m/s and the sprint's 8.99, so at 3.6 / 6.2 the legs strode ahead of the body (the floaty run).
        // The body's mixer takes the same speeds (PlayerBody::load). KHY_OPTION_RUN_SPEED / KHY_OPTION_SPRINT_SPEED
        // (m/s) for a compare; KHY_OPTION_RUN_SPEED=3.6 KHY_OPTION_SPRINT_SPEED=6.2 is the before.
        auto speed = [](const char* name, float fallback) {
            const char* v = std::getenv(name);
            const float f = v ? std::strtof(v, nullptr) : 0.0f;
            return f > 0.5f && f < 20.0f ? f : fallback;
        };
        ls.runSpeed = speed("KHY_OPTION_RUN_SPEED", 5.0f);
        ls.sprintSpeed = std::max(ls.runSpeed + 0.5f, speed("KHY_OPTION_SPRINT_SPEED", 8.0f));
        // The turn back at those speeds (PC 13 Dec, d77443f62: worst planted-foot slide 39 -> 57 cm, 0.3 s into a turn back
        // at 4.3 m/s): a sharp turn slows to turnSpeedFactor of the speed while the way swings round (600 degrees a
        // second), and at 0.6 x 5 m/s the body swung round at twice the old sideways pull with a foot planted. 0.43 x 5 =
        // 2.15 m/s, the old 0.6 x 3.6 [theory: the slide goes back to about 39 cm]. KHY_OPTION_TURN_SLOW=0.6 is the before.
        ls.turnSpeedFactor = std::clamp(0.6f * 3.6f / ls.runSpeed, 0.1f, 1.0f);
        if (const char* v = std::getenv("KHY_OPTION_TURN_SLOW")) {
            const float f = std::strtof(v, nullptr);
            if (f > 0.05f && f <= 1.0f) ls.turnSpeedFactor = f;
        }
        // A held jump this fast is the running long jump (engine 4.5 m/s, between the old run 3.6 and sprint 6.2): at a
        // 5 m/s run every running jump became a long jump. Kept between run and sprint. KHY_OPTION_LONG_JUMP_MIN=4.5 is the
        // before.
        ls.longJumpMinSpeed = speed("KHY_OPTION_LONG_JUMP_MIN", ls.runSpeed + 0.5f);
    };
}

} // namespace chaos
