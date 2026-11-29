# Devlog

Short, regular notes on what changed in Khymera and why. The full record of
how each system was built is the [development history](../HISTORY.md); the
plan is in [Going to market](../GO_TO_MARKET.md).

## November 2026: weight, light and real sounds

- **Real fracture:** a hard hit cuts a wall where it lands
  ([Breakable props](../BREAKABLES.md), task 144); a wrecking ball and a
  jackhammer street at 60 fps (tasks 144b, 132c).
- **Animation with weight:** no pops between clips (inertialization), feet
  that stay planted, a settle after each move
  ([Animation player](../ANIMATION_PLAYER.md), task 121); a walking tour
  where the body reacts to the world (task 122).
- **A town and a dungeon that light themselves at night** with clustered
  lights, moonlight and lamps that fade with distance
  ([A living town](../LIVING_TOWN.md), tasks 133 to 133g).
- **Ground mist that reacts** to gusts, wakes and the wind (task 96b).
- **Real sounds** from a sound library through named sound events; the
  synthesized sounds stay as the fallback ([Audio](../AUDIO.md), task 145).
- **Touch buttons that say what they do** ([Touch](../TOUCH.md), tasks 131b
  and 131c); **editor panels that keep their share of the window** (task 150).
- **A plain message on a CPU without AVX2** instead of a crash, in the
  terminal and in a window, and a low-end build you make yourself
  ([Platforms](../PLATFORMS.md), tasks 107 and 107c).

- **Every demo and game opens in the editor** (F2 or `KKE_EDITOR=1`), with
  its effects, sounds, scripts and events listed and editable (task 158).
- **A lessons database**: every fix Kees asked for, with why, how and the
  settings that worked ([Lessons](../lessons/index.md), task 155).

Next: walking tall on straight knees, stairs foot over foot, a walking
route with a crawl and a beam, and a city built procedurally from one seed.

## September 2026: the engine goes public

- **Public on GitHub under the MIT licence** (2026-09-03), with a Ko-fi
  page for anyone who wants to support it.
- **Lua scripting** with Garry's Mod-style hooks and timers, hot reload
  and a sandbox, and a first game written only in Lua (break the targets).
- **Movement** built on PointDown's principles: vaulting, climbing, ledge
  hang and shimmy, corners and jumping off.
- **Level saving** in the sandbox, **networking** (host, join, LAN
  discovery), **audio** with synthesized impact sounds and a sound
  visualizer.
- **This site**, the **starter template** and the first
  [tutorials](../tutorials/index.md).

Next: downloadable builds, benchmarks on real hardware, and the
v0.1.0-alpha launch.
