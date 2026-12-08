#include "khy/DeviceProfile.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <utility>

namespace khy {
namespace {

struct Cost {
    const char* key;
    const char* what;
};
// The options that cost a phone GPU the most. The sun shadow number is measured (Xiaomi 23013PC75G, Adreno 730, 7 Dec: 5.08 ms of a
// 112 ms frame in the split capture); the others are the usual cost class, not measured numbers, and say "a lot" rather than a figure.
const Cost kHeavy[] = {
    { "graphics.shadows", "sun shadows cost about 5 ms a frame on a phone GPU" },
    { "graphics.shadowResolution", "bigger shadow tiles cost more on every frame" },
    { "graphics.contactShadows", "contact shadows trace the depth buffer for every pixel" },
    { "graphics.shadowRays", "ray traced shadows need a GPU with ray tracing" },
    { "graphics.globalIllumination", "bounced light costs a lot of GPU time" },
    { "graphics.instantBounce", "bounced light costs GPU time" },
    { "graphics.reflections", "reflections draw the scene again or trace it" },
    { "graphics.volumetricFog", "volumetric fog marches through the air for every pixel" },
    { "graphics.bloom", "bloom blurs the whole picture several times" },
    { "graphics.depthOfField", "depth of field blurs the picture per pixel" },
    { "graphics.motionBlur", "motion blur reads the picture several times per pixel" },
    { "graphics.taa", "temporal anti-aliasing needs extra full-screen passes and memory" },
    { "graphics.msaa", "multisampling multiplies the memory and time of every pass; it can run the phone out of memory" },
    { "graphics.cloudVolume", "volumetric clouds march through the sky for every pixel" },
    { "graphics.cloudShadows", "cloud shadows add a pass over the ground" },
    { "graphics.groundMist", "ground mist is drawn over the whole scene" },
    { "graphics.heatHaze", "heat haze draws the picture again, distorted" },
    { "graphics.virtualTexturing", "virtual textures need GPU memory and a lot of bandwidth" },
    { "graphics.frameGeneration", "frame generation needs a strong GPU and more memory" },
    { "performance.pixelBudgetMpx", "a bigger picture size limit than the profile's draws more pixels" },
};


std::string t(const Translate& tr, const std::string& english) { return tr ? tr(english) : english; }
std::string fill(std::string text, const std::string& a, const std::string& b = {}) {
    for (const auto& [mark, value] : { std::pair<const char*, const std::string*>{ "%1", &a }, { "%2", &b } })
        if (const size_t at = text.find(mark); at != std::string::npos) text.replace(at, 2, *value);
    return text;
}
} // namespace

DeviceTier deviceTier(const std::string& name) {
    if (name == "android" || name == "ios" || name == "web") return DeviceTier::Mobile;
    if (name == "software-gpu" || name == "desktop-low" || name == "integrated-gpu") return DeviceTier::Weak;
    return DeviceTier::Desktop;
}

std::string deviceHeaderText(const DeviceInfo& i, const Translate& tr) {
    std::string out = fill(t(tr, "Your device: %1"), i.gpu.empty() ? t(tr, "GPU not known yet") : i.gpu);
    if (i.cores) out += " | " + fill(t(tr, "%1 cores"), std::to_string(i.cores));
    if (i.ramMb > 0) out += " | " + fill(t(tr, "%1 GB RAM"), std::to_string((i.ramMb + 512) / 1024));
    if (!i.targetLabel.empty()) out += " | " + fill(t(tr, "profile: %1"), i.targetLabel);
    return out;
}

std::string deviceProfileNote(DeviceTier tier, const Translate& tr) {
    switch (tier) {
    case DeviceTier::Mobile:
        return t(tr, "This device starts on the mobile profile: the 3D view drawn at 720p and brought up to the screen, no shadows, contact shadows or heavy effects, so it runs "
                     "cool and smooth. Every option is still here; the heavy ones are marked in red. If the game ever crashes after a change, start it with --reset-settings or clear the app's data to get the default settings back.");
    case DeviceTier::Weak:
        return t(tr, "This device is on the low-power profile. Every option is still here; the heavy ones are marked in red.");
    case DeviceTier::Desktop: break;
    }
    return {};
}

std::string heavyOptionCost(const std::string& key) {
    for (const Cost& c : kHeavy)
        if (key == c.key) return c.what;
    return {};
}

std::string riskWarning(const std::string& key, DeviceTier tier, const std::string& gpu, bool heavier, const Translate& tr) {
    if (tier == DeviceTier::Desktop) return {};
    const std::string cost = heavyOptionCost(key);
    if (cost.empty()) return {};
    const std::string device = gpu.empty() ? t(tr, "this device") : gpu;
    if (heavier)
        return fill(t(tr, "Your device (%1) may struggle: %2. Turning it on is at your own risk and may crash the game."), device, t(tr, cost));
    return fill(t(tr, "Off by default on %1: %2. You can turn it on, at your own risk."), device, t(tr, cost));
}

} // namespace khy
