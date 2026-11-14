---
id: platforms/android-talkback-rtl-flow
title: Screen readers on Android, RTL text in the tree, flowing water
area: platforms
kind: technique
status: merged
date: 2026-11-02
tasks: [F85]
tags: [android, talkback, accessibility, rtl]
what: TalkBack for a game that draws everything itself, right-to-left text, and flowing water.
why: Players with screen readers and RTL languages must be able to play.
how: "See the body: expose a virtual view tree to TalkBack, keep RTL in the tree, reuse water code."
source: thread lesson file lessons/android-talkback-rtl-flow.md
---

## The lesson as written by its thread

### 1. TalkBack for a game that draws everything itself
- AccessKit's Android adapter wants its own View. Ours is SDL's surface, so we expose the UI tree as *virtual views* of that surface. To do that, return an `AccessibilityNodeProvider` from a `View.AccessibilityDelegate`.
- Keep the native/Java boundary small and dumb: the engine serializes the tree as text (one tab-separated line per node, with a version number at the top), and Java parses it only when the version changes. That needs 4 JNI calls and no shared object handles.
- Java polls 5 times a second while TalkBack is on and once a second when it's off. Actions (focus, click, scroll on a slider, set text) go into a queue that the game thread drains, so engine code never runs on Android's UI thread.
- Build Java strings with `new String(bytes, "UTF-8")`, not `NewStringUTF`. The latter wants modified UTF-8 and breaks on emoji.
- Explore-by-touch needs a hover listener that maps the touch position to a virtual view id.
- The check without a person: `adb shell uiautomator dump` lists the virtual nodes under the SurfaceView.

### 2. Right-to-left text reaches the screen reader in reading order
- RmlUi stores Arabic and Hebrew already reordered for display. A screen reader that reads that string reads it backwards.
- Fix: when localization reorders a string, cache shown → logical. The tree builder then asks `Localization::logical(text)`. That is cheap, and text that was never reordered passes through unchanged.

### 3. Water that flows without stretching (flow maps on Gerstner waves)
- Read the waves upstream, `p - velocity * t`. Over time a bend shears the pattern, so use two cycles half a period apart: offsets `fract(t/T)*T` and `fract(t/T+0.5)*T`, with weight `1-|2f-1|`. Each cycle restarts only when its weight is 0.
- Put the velocity in the vertex (we used the UV slot). Sea and lake vertices have 0 there and skip the extra work.
- Do the same blend on the CPU for `water.height`, so floating objects ride the waves that are drawn.
- Speed: faster down slopes (×1 to ×2.5) and 40% slower at the banks.

### 4. Generated rivers run to the map edge
- `terrain.river` follows the land downhill until it leaves the map, so the water ribbon ended in mid-air against the sky. Cut the path before the edge (`onLand(river, margin)`).
- To get a camera spot with a clear view, add the spot and points along the line of sight to the scatter's `clear` list. Only do it in that view, so the normal world stays the same.

Tested in the cloud:
- 42 accessibility/localization tests pass, including the new RTL test.
- The Android C++ file compiles cleanly with -Wall -Wextra -Wpedantic against JNI headers.
- 7 water tests pass, 2 of them new for the flow.
- llvmpipe pictures of both river views.

### 5. Mod packs that replace any file, not only scripts (G14)
- Route every load that a Lua script asks for by a game-relative path through one function: `gameFile(path, own)` returns the highest mounted pack's copy, else the game's file.
- RmlUi: hook `SystemInterface::JoinPath`. Every referenced file (rcss, images, templates) passes through it after joining, so one resolver covers documents.
- Check the pack folders before the game folder. mods/ lives inside the game folder, so a pack's file also looks like "a game file under mods/...".
- A pack's document that leaves out its style sheet should get the game's. That way a pack only ships what it changes.
- While the game is paused, scripts' Think doesn't run. Anything that has to react to the pause menu needs an event fired by the menu itself (the "Menu" hook), not polling.

From the thread lesson file lessons/android-talkback-rtl-flow.md.
