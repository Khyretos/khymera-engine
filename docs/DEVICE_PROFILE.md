# Device profile

Every game on the engine starts on settings that suit the device it runs on, and tells the player what its device is. Nothing is locked:
every option stays in Settings, and a heavy one on a weak device is only marked in red.

## What the engine detects

No privileged access, nothing is sent anywhere.

| What | From |
|---|---|
| GPU name | Vulkan (`vkGetPhysicalDeviceProperties`), known once the device is up: `Application::deviceInfo().gpu` |
| Logical cores, RAM | the operating system (`platform::deviceHints()`; on Linux what this program may use: cpuset and cgroup limits) |
| Kind of device | the hardware target (`khy/HardwareTarget.h`): `android`, `ios`, `web`, `steam-deck`, `handheld-pc`, `desktop`, `desktop-low`, `software-gpu` |

`deviceTier(target)` (`khy/DeviceProfile.h`) turns the target into **Mobile** (phone, tablet, web), **Weak** (a CPU as GPU, 2 cores or under 6 GB)
or **Desktop**.

## The mobile profile

The `android` and `ios` targets start clean. The baseline device is a Xiaomi 23013PC75G (Adreno 730):

- render scale 0.7 (0.75 on iOS), 60 fps cap, UI 1.5x
- no shadows (1024-pixel tiles if turned on), no contact shadows, no bounced light (`instantBounce`, `globalIllumination`), no volumetric fog, flat clouds (`cloudVolume` 0, no cloud shadows), no SMAA (2x MSAA stays),
  no TAA, no bloom, no depth of field, no motion blur

A player's saved `settings.json` always wins over the profile. A game changes the profile for its own tiers with `targets.json` (see
`docs/PLATFORMS.md`), or the game.json `settings` overlay.

## What the player sees

At the top of Settings > Graphics: one line, `Your device: Adreno (TM) 730 | 8 cores | 8 GB RAM | profile: Android phone/tablet`, and on
Mobile and Weak devices a second line saying what the profile switched off.

On Mobile and Weak devices, focusing a heavy option shows a line in red in the panel beside the menu. While the option is above what the
profile starts on (the player turned it on) it reads `Your device (...) may struggle: <cost>. Turning it on is at your own risk and may crash the game.`; while it is at the profile's value it reads `Off by default on ...: <cost>. You can turn it on, at your own risk.`
There is no popup and nothing blocks; the menu's rows end higher while the line shows, so it never covers the focused row (`body.warned` in game_shell.rml). The reset advice (`--reset-settings`, clearing the app's data) is in the profile note at the top. The list of heavy options and their cost phrases is `kHeavy` in `engine/src/DeviceProfile.cpp`. The sun
shadow cost is measured on the baseline phone; the rest name the cost class, not a figure.

## For game makers

- Your own Settings rows are not in the list; mark a costly one by adding its key to `kHeavy`, or register a hardware target with your tier's
  settings (`registerHardwareTarget`).
- `Application::deviceInfo()` gives the same facts to a script or a module (name your own header line with `deviceHeaderText`).
- The mobile settings are tested in `tests/test_device_profile.cpp`.

Fail-safes for a game that will not start: [SAFE_START.md](SAFE_START.md).
