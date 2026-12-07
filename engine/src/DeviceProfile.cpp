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
    { "performance.renderScale", "a render scale above the profile's draws more pixels" },
};

} // namespace

DeviceTier deviceTier(const std::string& name) {
    if (name == "android" || name == "ios" || name == "web") return DeviceTier::Mobile;
    if (name == "software-gpu" || name == "desktop-low") return DeviceTier::Weak;
    return DeviceTier::Desktop;
}

std::string deviceHeaderText(const DeviceInfo& i) {
    std::string out = "Your device: ";
    out += i.gpu.empty() ? "GPU not known yet" : i.gpu;
    if (i.cores) out += " | " + std::to_string(i.cores) + " cores";
    if (i.ramMb > 0) out += " | " + std::to_string((i.ramMb + 512) / 1024) + " GB RAM";
    if (!i.targetLabel.empty()) out += " | profile: " + i.targetLabel;
    return out;
}

std::string deviceProfileNote(DeviceTier tier) {
    switch (tier) {
    case DeviceTier::Mobile:
        return "This device starts on the mobile profile: lower render scale and no shadows, contact shadows or heavy effects, so it runs "
               "cool and smooth. Every option is still here; the heavy ones are marked in red.";
    case DeviceTier::Weak:
        return "This device is on the low-power profile. Every option is still here; the heavy ones are marked in red.";
    case DeviceTier::Desktop: break;
    }
    return {};
}

std::string heavyOptionCost(const std::string& key) {
    for (const Cost& c : kHeavy)
        if (key == c.key) return c.what;
    return {};
}

std::string riskWarning(const std::string& key, DeviceTier tier, const std::string& gpu, bool heavier) {
    if (tier == DeviceTier::Desktop) return {};
    const std::string cost = heavyOptionCost(key);
    if (cost.empty()) return {};
    const std::string device = gpu.empty() ? std::string("this device") : gpu;
    if (heavier)
        return "Your device (" + device + ") may struggle: " + cost + ". Turning it on is at your own risk, the game may run slowly or crash. "
               "If it does, start the game with --reset-settings or clear the app's data to get the default settings back.";
    return "Off by default on " + device + ": " + cost + ". You can turn it on, at your own risk.";
}

} // namespace khy
