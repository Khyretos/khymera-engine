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
- the frame-rate readout on (`graphics.fpsCounter` 1) in a phone **test build**: KD, CB and the demos as BUILD makes them for the phone
  (a build with the developer tools, not `KHY_SHIPPING`), so a phone run always says whether it holds 60 or 30 (Kees 14 Dec). A release
  build starts it off; Settings > Graphics > "Frame rate on screen" turns it off or on in both (`phoneTestBuildShowsFps`, khy/HardwareTarget.h).
  On a phone the readout is a small overlay (Kees 14 Dec): "60 FPS" in the text font, its colour green, amber or red, no box, a few
  in the strip outside the safe area at the top, beside the camera cutout (`khy::fpsOverlaySpot`): every game's HUD and the
  touch controls keep inside the safe area, so the strip is free (CB's map and KD's money card at the top left, the pause button at the top
  right). Upright it sits a quarter of the way across the cutout's band; on its side at the top, by the cutout's side. Never bigger than the
  strip (80% of its height). It takes no room: nothing in the game's HUD or menus moves
  for it (`ui.fpsBox()` is 0, so the screen is pixel for pixel the same with it off apart from the number). The frame time and the
  slowest frame stay off the phone's screen. On a PC, `KHY_FPS_SMALL=1` shows the same overlay (`KHY_FPS_CORNER=tl|tr|bl|br` puts it in a corner instead).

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
