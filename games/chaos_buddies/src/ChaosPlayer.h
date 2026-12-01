#pragma once
// Chaos Buddies' own walk on the shared player (games/template/animation/PlayerModule.h): every player's body, player 1,
// player 2 (Versus.h) and the friends online (Online.h), gets it.
#include "PlayerModule.h"

namespace chaos {

inline void tuneChaosPlayer(starter::PlayerModule& p) {
    p.tuneLocomotion = [](khy::Locomotion::Settings& ls) {
        // No running up walls (Kees: the 4.5 m outer walls can't be mantled; the engine's wall climb reaches 4.3 m, so from
        // rubble at the wall's foot it ran up and over the wire). A top no higher than the feet is never one.
        ls.wallClimbMaxHeight = 0.0f;
        // Walking into anything knee to waist high (rubble, the wall left under a blast hole) goes over or onto it without a
        // jump (the b62 c4throw film).
        ls.autoVaultHeight = 1.0f;
    };
}

} // namespace chaos
