#pragma once

#include "khy/EngineSettings.h"
#include "khy/Platform.h"

#include <string>
#include <vector>

namespace khy {

// Hardware targets (docs/PLATFORMS.md): a named device class with the
// settings a game should START on there. A Steam Deck opens at 800p-sized
// UI, 2x MSAA and a 60 fps cap; a phone at a reduced render scale, no
// shadows and 30 fps. The player's saved settings always win: a target
// only changes the defaults a missing settings.json key falls back to.
//
// The same engine and the same game run on every target. What a target
// cannot do is make a phone as fast as a gaming PC; it makes the scaling
// predictable, and khy_bench (tools/benchmarks/) measures each one.
struct HardwareTarget {
    std::string name;        // "steam-deck", used by KHY_TARGET and CMake presets
    std::string displayName; // "Steam Deck"
    std::string description;
    float targetFps = 60.0f; // the frame rate content should be budgeted for here
    // Settings overrides in exactly the settings.json format (JSON or
    // YAML text; see khy/EngineSettings.h). Keys it leaves out keep the
    // engine defaults.
    std::string settings;
    // Bumped when the recommended settings change. A saved settings file from an older revision has the values that still equal the
    // old recommendation moved to the new one (kProfileMoves in EngineSettings.cpp); values the player chose are kept.
    int revision = 1;
};

// Every known target: the built-in ones, then any added by
// registerHardwareTarget() / loadHardwareTargetsFile().
std::vector<HardwareTarget> hardwareTargets();
// nullptr if no target has that name. The pointer stays valid for the
// life of the program; registerHardwareTarget() may change what it points to.
const HardwareTarget* findHardwareTarget(const std::string& name);

// Adds a target, or replaces the one with the same name. For a private
// console backend or a game with its own tiers.
void registerHardwareTarget(const HardwareTarget& target);

// Reads targets from a data file (targets.json or targets.yml, see
// khy/DataFile.h): { "targets": [ { "name": ..., "displayName": ...,
// "description": ..., "targetFps": ..., "settings": { ...settings.json
// sections... } } ] }. Returns how many were registered; a missing file
// is not an error (0, no message), a broken one sets *error.
int loadHardwareTargetsFile(const std::string& path, std::string* error = nullptr);

// EngineSettings{} with the target's overrides applied and sanitized.
EngineSettings settingsForTarget(const HardwareTarget& target);

// True when the target starts with the frame-rate readout on (graphics.fpsCounter 1): a phone or tablet (android, ios) in a
// build with the developer tools (a test or private build; not KHY_SHIPPING), unless the target's own settings name
// fpsCounter. settingsForTarget applies it.
bool phoneTestBuildShowsFps(const HardwareTarget& target);

// Which target this device is, and why (for the log).
struct TargetChoice {
    const HardwareTarget* target = nullptr; // never null from chooseHardwareTarget()
    std::string reason;
    bool asked = false; // KHY_TARGET or the build's KHY_DEFAULT_TARGET chose it
};

// Pure decision, unit-tested:
// 1. `requested` (KHY_TARGET) when it names a known target;
// 2. `buildDefault` (the CMake preset's KHY_DEFAULT_TARGET) when known;
// 3. a recognised device: Android / iOS by OS, Steam Deck by DMI name or
//    Steam's Game Mode flag, other PC handhelds by DMI name;
// 4. "desktop-low" for machines with <= 2 cores or < 6 GB of RAM;
// 5. "desktop".
TargetChoice chooseHardwareTarget(const platform::DeviceHints& hints, const std::string& requested = {},
                                  const std::string& buildDefault = {});

// Once the Vulkan device is known: when it is a CPU (Mesa lavapipe, on a
// graphics chip without a Vulkan driver), an automatic "desktop" or
// "desktop-low" choice becomes "software-gpu". Asked-for targets and
// recognised devices stay. Pure, unit-tested.
TargetChoice refineForSoftwareGpu(const TargetChoice& choice, bool softwareRasterizer, const std::string& deviceName);

// Once the Vulkan device is known: an automatic "desktop" or "desktop-low" choice on an integrated GPU (Vulkan's device type, or an Intel
// name) becomes "integrated-gpu". Asked-for targets and recognised devices stay. Pure, unit-tested.
TargetChoice refineForIntegratedGpu(const TargetChoice& choice, bool integrated, const std::string& deviceName);

// chooseHardwareTarget() for this device: platform::deviceHints(), the
// KHY_TARGET environment variable and the compiled-in KHY_DEFAULT_TARGET.
TargetChoice detectHardwareTarget();

} // namespace khy
