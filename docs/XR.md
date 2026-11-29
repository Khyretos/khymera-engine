# VR headsets (OpenXR)

Any Khymera game can be played in a VR headset through OpenXR, the open
standard every PC headset speaks: SteamVR (Valve Index, Vive, Bigscreen),
Meta's PC runtime (Quest over Link or Air Link), WiVRn and ALVR (a Quest
streamed to Linux), Monado (Linux, and its simulated headset for tests).
The engine carries the Khronos OpenXR loader itself (third_party/openxr), so
nothing else needs installing beyond the headset's own software.

## Turning it on

Nothing changes for a game until a headset is asked for:

- the player starts the game with `KHY_XR=1`, or
- the game calls `khy::xr::request();` before it makes its `Application`.

`KHY_XR=0` turns it off again whatever the game asked. When no runtime is
installed, no headset is connected, or the runtime can't draw with the
window's GPU, the game runs in the window as usual and the log says why
(`[XR] no headset: ...`).

## What the game sees

- **The camera is the player's head.** The headset's starting point is
  placed at `camera().position`, turned to the camera's heading (only the
  heading: the horizon stays level however the camera pitches). Move the
  player by moving the camera, as in a flat game; the head's own movement
  is added on top. Cutscene cameras work the same way.
- **Two eyes, drawn as two views.** The frame is drawn once per eye, side
  by side, each at the headset's own eye size (whatever the window's
  size), with each eye's exact (lopsided) field of view. Modules see this
  as split screen with two views (`RenderContext::viewIndex` 0 and 1), so
  anything that already works in split screen works in the headset. Like
  split screen, the one-view effects (TAA, FSR 2, screen-space GI and
  reflections, ray-traced shadows and contact shadows) are off.
- **The window mirrors both eyes**, fitted in with black bars where the
  shapes differ. Menus and HUDs (RmlUi, ImGui) are drawn at the window's
  own size into an image of their own and shown over the eyes there.
- **Menus and HUDs in the headset** hang on a flat panel 1.5 m in front of
  the player, 1.2 m wide, in both eyes (an OpenXR quad layer, so text stays
  sharp). It stays put while the player glances around and swings back
  smoothly once they turn more than about 35 degrees away or walk off.
  `xr->session()->setPanel(true, distance, width)` moves or resizes it;
  `setPanel(false)` turns it off for a game that puts its HUD in the world.
- **The headset sets the pace.** `xrWaitFrame` paces the loop to the
  headset's refresh; the window's vsync is turned off.
- **Controllers**, from C++:

  ```cpp
  #include "khy/modules/XrModule.h"

  if (auto* xr = app.getModule<khy::XrModule>(); xr && xr->active()) {
      const khy::XrSession::Hand& right = xr->session()->hand(1);
      if (right.trigger > 0.5f) {
          const khy::xr::Pose ray = xr->handInWorld(1, /*aim=*/true); // where it points from, in the world
          shoot(ray.position, ray.orientation * glm::vec3(0, 0, -1));
          xr->session()->vibrate(1, 0.6f, 0.05f);
      }
  }
  ```

  Each hand has its palm (`grip`) and pointing ray (`aim`), `trigger` and
  `squeeze` (0 to 1), `stick` (thumbstick or trackpad), `primary` (A / X,
  or the trackpad click) and `menu`. Bindings are suggested for the Khronos
  simple controller, Meta Touch, Valve Index and HTC Vive controllers; the
  runtime maps any other controller onto one of them.

- **Bare hands**, when the headset tracks them (Quest over Link, WiVRn or
  ALVR; Index with its controllers; Ultraleap; Pico):

  ```cpp
  if (xr->session()->handTrackingAvailable()) {
      const khy::xr::TrackedHand& left = xr->session()->trackedHand(0);
      if (left.tracked && left.pinch > 0.8f) {
          const khy::xr::Pose tip = xr->handJointInWorld(0, khy::xr::HandJoint::IndexTip);
          grab(tip.position);
      }
  }
  ```

  Each hand has all 26 OpenXR joints (`joint(HandJoint::...)`, with a
  radius each) and `pinch`, 0 to 1 from the gap between the thumb and index
  tips. The log says at start whether the headset offers it
  (`[XR] hand tracking: on`). Controllers keep working alongside.

- **Passthrough** (mixed reality): the room shows wherever the game drew
  nothing. `xr->setPassthrough(true)`, or the player starts with
  `KHY_XR_PASSTHROUGH=1`. The sky is left out and the background cleared
  to black; the eye images get alpha 0 where the light is black, and the
  headset blends the room in there (OpenXR's alpha-blend mode: Quest
  through WiVRn or ALVR, Pico, Varjo; on see-through glasses, additive).
  The window shows those parts black. `setPassthrough` returns false and
  the log says so when the headset can't show the room.

## Limits today

- **Menus on the panel** are worked with the mouse, keyboard or gamepad;
  pointing at them with a controller is not there yet.
- The render scale (`Renderer::setRenderScale`) applies to the eye size
  too: 0.75 draws each eye at three quarters and upscales it.
- **Linux and Windows** only. Quest standalone (Android) needs the loader's
  Android helpers and a manifest; macOS has no OpenXR runtimes.
- Hand tracking is checked against Monado (which offers the extension but
  whose simulated headset tracks no bare hands, so the "not tracked" path
  is what runs there) and unit tests; joints from a real hand need a
  headset that tracks them.
- Passthrough uses the runtime's blend modes. Quest over Meta's own PC
  runtime (Link) offers passthrough only through Meta's XR_FB_passthrough,
  which isn't used yet; through WiVRn or ALVR it works. Pure black
  surfaces (unlit, no ambient light) count as background. Monado's
  simulated headset is opaque, so only the image side is checked there
  (`KHY_XR_PASSTHROUGH=force` in developer builds draws for it anyway).
- Foveated rendering: each eye's view gets its own full-rate circle when variable-rate shading is on (ENG-F06, `shading.rate{mode = "foveated"}`); fixed at the middle of each eye, no eye tracking. Not checked in a headset. No depth submission yet.

## Testing without a headset

Monado's simulated headset runs anywhere, even headless with a software
GPU. On Ubuntu: `apt install monado-service libopenxr-loader1`; on Arch
(CachyOS): `pacman -S monado`. Then:

```sh
export XRT_COMPOSITOR_NULL=1 SIMULATED_ENABLE=1      # no window for the compositor, the simulated headset
export SIMULATED_ROTATE=1                            # optional: the head turns slowly
export XR_RUNTIME_JSON=/usr/share/openxr/1/openxr_monado.json
sleep 600 | monado-service &                         # stdin must stay open
KHY_XR=1 KHY_XR_CHECK=300 ./demos/farm_demo
```

`KHY_XR_CHECK=n` (developer builds) reads both eye images back after `n`
frames in the headset, logs what they show and quits:

```
[XR] XR check: 301 frames in the headset, state 5, eyes 128x128,
     left eye mean (0.381 0.508 0.447), right eye mean (0.381 0.508 0.447), eyes 0.063 m apart
[XR] XR check: HUD panel 8% covered, mean (0.009 0.011 0.016), 1.51 m from the head, heading 0 deg (the head's 0 deg)
```

State 5 is "focused" (the game has the headset); the eye means show both
eyes got a picture, and 0.063 m is the simulated headset's distance
between the eyes. The panel line says how much of the HUD panel has
something on it (farm_demo's help panel: 8%) and where it hangs. The unit tests (`khy_tests --gtest_filter='Xr*'`) check
the eye maths and that a missing runtime falls back to the window.

## How it fits together

- `khy::XrSession` (khy/Xr.h): the OpenXR instance, session, eye
  swapchains, tracking space and controller actions. It starts before the
  Vulkan device, because the runtime decides some of the device's
  extensions and its GPU (`setVulkanDeviceNeeds` in khy/VulkanDevice.h).
- `khy::XrModule` (khy/modules/XrModule.h): added by the Application when
  a session started. Each frame it waits for and begins the headset's
  frame (`frameStart`), hands the Application the two eyes
  (`Application::setEyeViews`), has the Renderer draw at the eyes' size
  (`Renderer::setHeadsetOutput`), copies the halves into the eye images
  (`Renderer::setFrameTap`) and ends the headset's frame after
  the submit (`frameEnd`).
