#include "khy/LoadingTips.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

namespace khy {

const std::vector<std::string>& LoadingTips::engineTips() {
    static const std::vector<std::string> tips = {
        "Teaching the crates how to fall over",
        "Tip: F2 opens the editor on whatever you are looking at",
        "Counting every nail in the walls",
        "Tip: every number in a game is a setting you can change in the editor",
        "Warming up the physics",
        "Sweeping up yesterday's rubble",
        "Tip: in the demos, F4 flies the camera like a drone",
        "Coiling the ropes",
        "Polishing the sky",
        "Asking the clouds which way the wind blows",
    };
    return tips;
}

const std::string& LoadingTips::at(float clock) const {
    static const std::string none;
    const std::vector<std::string>& list = tips.empty() ? engineTips() : tips;
    if (list.empty()) return none;
    const float each = std::max(0.5f, std::isfinite(seconds) ? seconds : 4.0f);
    const auto turn = static_cast<size_t>(std::max(0.0f, clock) / each);
    return list[turn % list.size()];
}

std::string LoadingTips::stepWords(const std::string& label, bool wordsFromModule) {
    static const std::map<std::string, std::string> plain = {
        { "Settings", "Reading your settings" },     { "Input", "Plugging in the controls" },
        { "RigidBodies", "Waking up the physics" },  { "Models", "Loading models" },
        { "UI", "Laying out the menus" },            { "GameShell", "Setting up the menus" },
        { "Audio", "Tuning the sounds" },            { "Scripts", "Running the game's scripts" },
        { "Particles", "Lighting the fires" },       { "Terrain", "Raising the land" },
        { "Stats", "Starting the counters" },        { "DebugControl", "Opening the developer tools" },
        { "Editor", "Opening the editor" },          { "DemoControls", "Plugging in the controls" },
    };
    std::string words = label;
    if (!wordsFromModule) {
        const auto it = plain.find(label);
        // A name of words already ("Building the town", a mid-game load) stays as it is.
        words = it != plain.end()                      ? it->second
                : label.empty()                        ? std::string("Starting")
                : label.find(' ') != std::string::npos ? label
                                                       : "Starting " + label;
    }
    return words;
}

std::string LoadingTips::percent(float fraction) {
    const int p = static_cast<int>(std::lround(std::clamp(std::isfinite(fraction) ? fraction : 0.0f, 0.0f, 1.0f) * 100.0f));
    char text[16];
    std::snprintf(text, sizeof text, "%d%%", p);
    return text;
}

} // namespace khy
