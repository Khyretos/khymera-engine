#pragma once

#include <string>
#include <vector>

namespace khy {

// What the load screen says while a game starts, under the logo (Kees 2026-12-06: "a percentage, and with what
// it's busy, and maybe some fun text underneath ... so people see something moving"): a line with the step and how
// far the start is ("Loading models" at the bar's left end, "42%" at its right), and at the bottom one tip at a time,
// changing every few seconds.
//
// The tips are the game's own, in its game.json ("loading": {"tips": ["..."], "tipSeconds": 4}), edited in the
// editor's Game settings > Loading screen; a game that lists none gets the engine's (engineTips()). A module hands
// them to the load screen through Module::loadingTips (ScriptModule reads the game's game.json).
//
// Pure logic: unit-tested (tests/test_load_progress.cpp).
struct LoadingTips {
    std::vector<std::string> tips; // empty: the engine's own
    float seconds = 4.0f;          // each tip's time on screen

    // The tip to show `clock` seconds into the start (they take turns; "" when there are none at all).
    const std::string& at(float clock) const;
    // The engine's own tips and fun lines.
    static const std::vector<std::string>& engineTips();
    // What the start is doing: the words a module said (Application::reportLoading) as they are, or a module's name in
    // plain words ("Models" -> "Loading models", "RigidBodies" -> "Waking up the physics").
    static std::string stepWords(const std::string& label, bool wordsFromModule);
    // How far, as the player reads it: "42%".
    static std::string percent(float fraction);
};

} // namespace khy
