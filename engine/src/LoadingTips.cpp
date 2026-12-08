#include "khy/LoadingTips.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>

namespace khy {

const std::vector<std::string>& LoadingTips::engineTips() {
    static const std::vector<std::string> tips = {
        "Teaching the crates how to fall over",
        "[desktop] Tip: F2 opens the editor on whatever you are looking at",
        "Counting every nail in the walls",
        "[desktop] Tip: every number in a game is a setting you can change in the editor",
        "Warming up the physics",
        "Sweeping up yesterday's rubble",
        "[desktop] Tip: in the demos, F4 flies the camera like a drone",
        "Coiling the ropes",
        "Polishing the sky",
        "Asking the clouds which way the wind blows",
    };
    return tips;
}

bool LoadingTips::showsOn(const std::string& tip, UiProfile screen, std::string* text) {
    size_t from = 0;
    while (from < tip.size() && tip[from] == ' ') ++from;
    const size_t close = tip.find(']', from);
    if (from >= tip.size() || tip[from] != '[' || close == std::string::npos) {
        if (text) *text = tip;
        return true;
    }
    // The tag: names between commas, any case; one that is not a screen's name means the brackets are the tip's own.
    bool known = true, here = false;
    for (size_t at = from + 1; at < close;) {
        const size_t end = std::min(tip.find(',', at), close);
        std::string name = tip.substr(at, end - at);
        name.erase(0, name.find_first_not_of(' '));
        name.erase(name.find_last_not_of(' ') + 1);
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const bool isScreen = name == "desktop" || name == "phone" || name == "console";
        known = known && isScreen;
        here = here || (isScreen && name == uiProfileName(screen));
        at = end + 1;
    }
    if (!known) {
        if (text) *text = tip;
        return true;
    }
    if (text) {
        size_t start = close + 1;
        while (start < tip.size() && tip[start] == ' ') ++start;
        *text = tip.substr(start);
    }
    return here;
}

std::string LoadingTips::at(float clock) const {
    std::vector<std::string> list;
    auto take = [&](const std::vector<std::string>& from) {
        for (const std::string& tip : from) {
            std::string text;
            if (showsOn(tip, profile, &text) && !text.empty()) list.push_back(std::move(text));
        }
    };
    take(tips);
    if (list.empty()) take(engineTips()); // none of the game's for this screen: the engine's
    if (list.empty()) return {};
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
