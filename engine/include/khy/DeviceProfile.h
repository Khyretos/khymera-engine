#pragma once

#include <functional>
#include <string>

namespace khy {

// The device profile (docs/DEVICE_PROFILE.md): what this machine is, in words a player reads at the top of Settings > Graphics, and
// which options are heavy for it. The profile itself is the hardware target (khy/HardwareTarget.h: "android", "desktop", ...): it picks the
// settings a game STARTS on. Nothing here limits the player: every option stays available, and a heavy one on a weak device only shows a
// red line in the panel beside the menu ("turning it on is at your own risk"). No privileged access: the GPU's name comes from Vulkan,
// the cores and RAM from the operating system (khy/Platform.h deviceHints()).
// Turns an English sentence into the player's language (Localization::tr); the default leaves it as it is. Sentences hold %1 and %2 for the
// parts that are filled in after translating.
using Translate = std::function<std::string(const std::string&)>;

// What the engine knows of this device: GPU, CPU, memory and platform, read without special rights.
struct DeviceInfo {
    std::string gpu;          // Vulkan's device name ("Adreno (TM) 730"); empty before the GPU is known
    std::string targetName;   // the hardware target: "android"
    std::string targetLabel;  // "Android phone/tablet"
    unsigned cores = 0;       // logical processor cores this program may use
    int ramMb = 0;
};

// The device class a profile starts from: mobile, desktop or console.
enum class DeviceTier : unsigned char {
    Mobile,  // phones and tablets (the Xiaomi's Adreno 730 is the baseline), the web
    Weak,    // a CPU as GPU, or a PC with 2 cores or under 6 GB: heavy options struggle here too
    Desktop, // PCs, handhelds, consoles' PC-class devices: no warnings
};
// The device class for a hardware target's name.
DeviceTier deviceTier(const std::string& targetName);

// One line: "Your device: Adreno (TM) 730 | 8 cores | 8 GB RAM | profile: Android phone/tablet" (what is unknown is left out).
std::string deviceHeaderText(const DeviceInfo& info, const Translate& tr = {});
// A second line under it for Mobile and Weak devices, "" on a desktop: what the profile switched off by default.
std::string deviceProfileNote(DeviceTier tier, const Translate& tr = {});

// What a setting costs, as a short phrase ("sun shadows: about 5 ms a frame on a phone GPU"); "" for a setting that is not a heavy one.
// (English: translate it with the Translate function when showing it.)
std::string heavyOptionCost(const std::string& settingKey);
// The red line for the panel: "" when the device is a Desktop or the setting is not heavy. `heavierThanProfile` is true while the
// setting is above what the profile starts on (the player turned it on): the wording then says it is at their own risk.
std::string riskWarning(const std::string& settingKey, DeviceTier tier, const std::string& gpu, bool heavierThanProfile, const Translate& tr = {});

} // namespace khy
