# Settings reference

Every player setting of the engine: what it does, its key, its range or choices, its default, what it needs
from the computer, and how a game reads or changes it. **Generated from the settings catalog**
(`engine/src/SettingsCatalog.cpp`, by `engine/src/SettingsReference.cpp`): do not edit by hand. After changing
the catalog, run `KHY_UPDATE_DOCS=1 khy_tests --gtest_filter=SettingsCatalog.TheReferencePageIsCurrent`.

The Settings menu, Lua's `settings.*` and this page all come from that one list. The menu itself, the game's own
settings and the load screen are in [GAME_SHELL.md](GAME_SHELL.md).

## Using a setting from a game

Lua (any script, live; the menu shows the change):

```lua
settings.set("graphics.bloom", false)          -- by key; numbers are clamped into range
local q = settings.get("graphics.quality")     -- "high"
settings.set("graphics.quality", "medium")     -- a preset sets the costly ones together
hook.Add("Settings", "mine", function(key) print(key, settings.get(key)) end) -- every change
settings.open("Graphics")                       -- the menu, on that tab
```

C++ (a module, through the catalog, so ranges and checks hold):

```cpp
#include "khy/SettingsCatalog.h"
#include "khy/modules/SettingsModule.h"
auto* settings = app.getModule<khy::SettingsModule>();
std::string why;
if (khy::setSettingValue(*khy::findSetting("graphics.bloom"), settings->settings(), "false", &why)) {
    settings->apply(); // live
    settings->save();  // kept in settings.json (what the menu's Apply does)
}
```

A game's own setting (its own row on any tab, saved with the player's others) is `settings.add{...}` in Lua or
`GameShellModule::addGameSetting` in C++ ([GAME_SHELL.md](GAME_SHELL.md), "The game's own settings").

## Adding a setting to the engine

1. A field in `EngineSettings` (`engine/include/khy/EngineSettings.h`), with its default, `sanitize` and the two JSON
   lines (read and write).
2. What applies it: `SettingsModule::apply` (`engine/src/modules/SettingsModule.cpp`), live where it can be;
   otherwise mark the entry `restart`.
3. One entry in `engine/src/SettingsCatalog.cpp` on its tab and heading: `b.toggle`, `b.slider` or `b.choice`, with
   its words and a one-sentence hint (what it does and what it costs). Mark `vulkanOnly` if the OpenGL tier lacks it,
   `needs` (or `optionNeeds` per choice) for ray tracing, variable-rate shading or processor threads: the menu
   greys out what this machine can't run and says why.
4. The words in Dutch and Spanish (`assets/locales/nl.json`, `es.json`), and this page again (the command above).
   `tests/test_settings_catalog.cpp` checks all of it.
5. If it costs frame time, put it in the quality presets (`applyQualityPreset`).

## What "needs" means

| Need | What the machine must have | The menu without it |
|---|---|---|
| Vulkan only | the Vulkan renderer (not the OpenGL tier) | the row greyed out: "Vulkan only" |
| ray tracing hardware (VK_KHR_ray_query) | a GPU with VK_KHR_ray_query and its acceleration structures | that row or choice greyed out with the reason |
| buffer device addresses (the compute ray tracer) | Vulkan 1.2 buffer device addresses (almost every desktop driver) | the same |
| variable-rate shading (fragment shading rate) | VK_KHR_fragment_shading_rate with a shading-rate image | the same |
| processor threads | at least that many hardware threads | that choice greyed out |

## Display

### SCREEN

#### Window mode

Borderless sits over the desktop and switches away at once; exclusive owns the monitor, with its own resolution.

| | |
|---|---|
| Key | `graphics.windowMode` |
| Kind | one of the choices below |
| Default | `"windowed"` |
| Needs | any computer the engine runs on |
| Display | asks the player to keep it (15 s), else puts the old one back |
| Lua | `settings.set("graphics.windowMode", "windowed")` |

| Value | Shown as | Needs |
|---|---|---|
| `windowed` | Windowed | - |
| `borderless` | Full screen (borderless) | - |
| `exclusive` | Full screen (exclusive) | - |

#### Resolution

The window's size, or the monitor's mode in exclusive full screen. Borderless always uses the desktop's.

| | |
|---|---|
| Key | `graphics.resolution` |
| Kind | one of this machine's (filled in by the menu) |
| Needs | any computer the engine runs on |
| Display | asks the player to keep it (15 s), else puts the old one back |
| Lua | `settings.set("graphics.resolution", "...")` |

#### Monitor

Which screen the game shows on, when there is more than one.

| | |
|---|---|
| Key | `graphics.display` |
| Kind | one of this machine's (filled in by the menu) |
| Needs | any computer the engine runs on |
| Display | asks the player to keep it (15 s), else puts the old one back |
| Lua | `settings.set("graphics.display", "...")` |

#### Local players

Players on this computer share the window, or each gets a window of their own (on another screen when there is one).

| | |
|---|---|
| Key | `gameplay.localPlayers` |
| Kind | one of the choices below |
| Default | `"split"` |
| Needs | Vulkan only |
| Lua | `settings.set("gameplay.localPlayers", "split")` |

| Value | Shown as | Needs |
|---|---|---|
| `split` | Split screen | - |
| `windows` | Separate windows | - |

#### VSync

Waits for the screen before showing a frame: no tearing, a little more input delay.

| | |
|---|---|
| Key | `graphics.vsync` |
| Kind | on / off (`true`, `false`) |
| Default | `true` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.vsync", true)` |

#### Frame cap

The most frames a second the game draws: less heat, noise and battery.

| | |
|---|---|
| Key | `graphics.frameRateLimit` |
| Kind | one of the choices below |
| Default | `"0"` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.frameRateLimit", "0")` |

| Value | Shown as | Needs |
|---|---|---|
| `0` | Off | - |
| `30` | 30 fps | - |
| `60` | 60 fps | - |
| `75` | 75 fps | - |
| `90` | 90 fps | - |
| `120` | 120 fps | - |
| `144` | 144 fps | - |
| `165` | 165 fps | - |
| `240` | 240 fps | - |

#### Frame rate in the background

The cap while the game's window isn't in front (0 = no cap).

| | |
|---|---|
| Key | `performance.backgroundFrameRate` |
| Kind | number from 0 to 60, in steps of 5 |
| Default | `15` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("performance.backgroundFrameRate", 15)` |

#### Frame rate on screen

A big frame-rate number top left, green at 60 and up.

| | |
|---|---|
| Key | `graphics.fpsCounter` |
| Kind | one of the choices below |
| Default | `"0"` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.fpsCounter", "0")` |

| Value | Shown as | Needs |
|---|---|---|
| `0` | Off | - |
| `1` | Frames a second | - |
| `2` | With frame time | - |

### PICTURE

#### Render scale

Draws the 3D view with fewer pixels and the upscaler fills it back in: the biggest single speed-up.

| | |
|---|---|
| Key | `performance.renderScale` |
| Kind | number from 0.4 to 1, in steps of 0.05 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("performance.renderScale", 1)` |

#### Picture size limit

The most pixels the 3D view gets, in millions, whatever the screen (0.93 is 720p; 0 = no limit). A phone starts at 720p.

| | |
|---|---|
| Key | `performance.pixelBudgetMpx` |
| Kind | number from 0 to 4, in steps of 0.05 |
| Default | `0` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("performance.pixelBudgetMpx", 0)` |

#### Loose broken pieces

The most loose broken bits at once; past it the oldest bit lying still turns to dust. Progress is the same. 0 = 600. Phone: 250.

| | |
|---|---|
| Key | `performance.maxLivePieces` |
| Kind | number from 0 to 2000, in steps of 50 |
| Default | `0` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("performance.maxLivePieces", 0)` |

#### Keep the frame rate

Fewer pixels while the graphics card falls behind (down to 0.6x), more again after. Needs vsync or a limit; restart.

| | |
|---|---|
| Key | `performance.dynamicResolution` |
| Kind | on / off (`true`, `false`) |
| Default | `false` |
| Needs | Vulkan only |
| Lua | `settings.set("performance.dynamicResolution", false)` |

#### Upscaler

How a smaller picture is brought up to the screen's size. Automatic picks the best one that runs here.

| | |
|---|---|
| Key | `graphics.upscaler` |
| Kind | one of the choices below |
| Default | `"auto"` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.upscaler", "auto")` |

| Value | Shown as | Needs |
|---|---|---|
| `auto` | Automatic | - |
| `fsr3` | FSR 3.1 | - |
| `fsr2` | FSR 2 | - |
| `fsr1` | FSR 1 | - |
| `bilinear` | Plain (bilinear) | - |

#### Upscaler sharpening

0 is the sharpest, 2 is no sharpening at all.

| | |
|---|---|
| Key | `graphics.upscaleSharpness` |
| Kind | number from 0 to 2, in steps of 0.1 |
| Default | `0.2` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.upscaleSharpness", 0.2)` |

#### Frame generation

Makes an extra frame between two drawn ones: smoother motion, a little more delay.

| | |
|---|---|
| Key | `graphics.frameGeneration` |
| Kind | on / off (`true`, `false`) |
| Default | `false` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.frameGeneration", false)` |

#### Field of view

How wide the camera sees, up and down, in degrees.

| | |
|---|---|
| Key | `graphics.fieldOfView` |
| Kind | number from 50 to 110, in steps of 5 |
| Default | `60` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.fieldOfView", 60)` |

#### Brightness

Lifts or lowers the light in the shadows.

| | |
|---|---|
| Key | `graphics.brightness` |
| Kind | number from 0.25 to 2, in steps of 0.05 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.brightness", 1)` |

#### Menu and HUD size

How big menus, text and the HUD are.

| | |
|---|---|
| Key | `graphics.uiScale` |
| Kind | number from 0.75 to 1.75, in steps of 0.05 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.uiScale", 1)` |

#### Menu layout

Full screen explains each setting beside it; the side panel keeps the game in view. Automatic: full on big screens, the panel on phones.

| | |
|---|---|
| Key | `graphics.menuLayout` |
| Kind | one of the choices below |
| Default | `"auto"` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.menuLayout", "auto")` |

| Value | Shown as | Needs |
|---|---|---|
| `auto` | Automatic | - |
| `side` | Side panel | - |
| `full` | Full screen | - |

#### Renderer

Which graphics API draws the game.

| | |
|---|---|
| Key | `graphics.renderer` |
| Kind | one of the choices below |
| Default | `"auto"` |
| Needs | any computer the engine runs on |
| Takes effect | the next time the game starts |
| Lua | `settings.set("graphics.renderer", "auto")` |

| Value | Shown as | Needs |
|---|---|---|
| `auto` | Automatic | - |
| `vulkan` | Vulkan | - |
| `gl` | OpenGL | - |
| `gles` | OpenGL ES | - |

## Graphics

### QUALITY

#### Quality

Sets the costly graphics settings together. High is the default; change any one below and it shows Custom.

| | |
|---|---|
| Key | `graphics.quality` |
| Kind | one of the choices below |
| Default | `"high"` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.quality", "high")` |

| Value | Shown as | Needs |
|---|---|---|
| `low` | Low | - |
| `medium` | Medium | - |
| `high` | High | - |
| `ultra` | Ultra | - |
| `phone` | Phone-like | - |
| `custom` | Custom | - |

### EDGES

#### Multisampling

Smooths the edges of shapes.

| | |
|---|---|
| Key | `graphics.msaa` |
| Kind | one of the choices below |
| Default | `"4"` |
| Needs | any computer the engine runs on |
| Takes effect | the next time the game starts |
| Lua | `settings.set("graphics.msaa", "4")` |

| Value | Shown as | Needs |
|---|---|---|
| `1` | Off | - |
| `2` | 2x | - |
| `4` | 4x | - |
| `8` | 8x | - |

#### Texture filtering

Sharper ground and walls seen at a slant. Costs a little on a phone, which starts at 2x. Restart.

| | |
|---|---|
| Key | `graphics.anisotropy` |
| Kind | one of the choices below |
| Default | `"8"` |
| Needs | any computer the engine runs on |
| Takes effect | the next time the game starts |
| Lua | `settings.set("graphics.anisotropy", "8")` |

| Value | Shown as | Needs |
|---|---|---|
| `1` | Off | - |
| `2` | 2x | - |
| `4` | 4x | - |
| `8` | 8x | - |
| `16` | 16x | - |

#### Edge smoothing (SMAA)

Smooths the edges multisampling misses, such as leaves and fences. Costs little.

| | |
|---|---|
| Key | `graphics.smaa` |
| Kind | on / off (`true`, `false`) |
| Default | `true` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.smaa", true)` |

#### Fast edge smoothing (FXAA)

One cheap pass that smooths edges, softer than SMAA. For weak machines; SMAA wins if both are on.

| | |
|---|---|
| Key | `graphics.fxaa` |
| Kind | on / off (`true`, `false`) |
| Default | `false` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.fxaa", false)` |

#### Edge-run smoothing (CMAA)

Follows each edge and blends by the area a line through it covers: sharper than FXAA, cheaper than SMAA. SMAA wins if both are on.

| | |
|---|---|
| Key | `graphics.cmaa` |
| Kind | on / off (`true`, `false`) |
| Default | `false` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.cmaa", false)` |

#### Hashed leaf edges

Cut-out leaves use a noise test that TAA or FSR 2 smooths into soft edges. Only with MSAA off and TAA or FSR 2 on; restart.

| | |
|---|---|
| Key | `graphics.hashedAlpha` |
| Kind | on / off (`true`, `false`) |
| Default | `false` |
| Needs | Vulkan only |
| Takes effect | the next time the game starts |
| Lua | `settings.set("graphics.hashedAlpha", false)` |

#### Lite shading

Leaves the cloud and contact shadow lookups out of the shaders while those are off: same picture, less GPU time on a phone. Restart.

| | |
|---|---|
| Key | `graphics.liteShading` |
| Kind | on / off (`true`, `false`) |
| Default | `false` |
| Needs | Vulkan only |
| Takes effect | the next time the game starts |
| Lua | `settings.set("graphics.liteShading", false)` |

#### Surface decals

Scorch marks and damage drawn on surfaces. Off with lite shading also drops them (and wet and snow) from the shaders. Restart.

| | |
|---|---|
| Key | `graphics.surfaceDecals` |
| Kind | on / off (`true`, `false`) |
| Default | `true` |
| Needs | Vulkan only |
| Takes effect | the next time the game starts |
| Lua | `settings.set("graphics.surfaceDecals", true)` |

#### Lamp highlights

The glossy shine of lamps on surfaces. Off with lite shading leaves it out of the shaders: less GPU time. Restart.

| | |
|---|---|
| Key | `graphics.lampHighlights` |
| Kind | on / off (`true`, `false`) |
| Default | `true` |
| Needs | Vulkan only |
| Takes effect | the next time the game starts |
| Lua | `settings.set("graphics.lampHighlights", true)` |

#### Clustered lamps

Lamps without shadows light only the parts of the view they reach (many street lamps cost less at night). Restart.

| | |
|---|---|
| Key | `graphics.clusteredLamps` |
| Kind | on / off (`true`, `false`) |
| Default | `true` |
| Needs | Vulkan only |
| Takes effect | the next time the game starts |
| Lua | `settings.set("graphics.clusteredLamps", true)` |

#### Lean surfaces

Leaves out normal maps and shine textures: a few percent less GPU time, flatter detail up close. With flat clouds, a simpler sky. Restart.

| | |
|---|---|
| Key | `graphics.leanShading` |
| Kind | on / off (`true`, `false`) |
| Default | `false` |
| Needs | Vulkan only |
| Takes effect | the next time the game starts |
| Lua | `settings.set("graphics.leanShading", false)` |

#### Temporal smoothing (TAA)

The smoothest edges when standing still, a little softer while moving.

| | |
|---|---|
| Key | `graphics.taa` |
| Kind | on / off (`true`, `false`) |
| Default | `false` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.taa", false)` |

### SHADOWS

#### Shadows

The sun's shadows. Off is much faster and much flatter.

| | |
|---|---|
| Key | `graphics.shadows` |
| Kind | on / off (`true`, `false`) |
| Default | `true` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.shadows", true)` |

#### Shadow detail

Sharper shadow edges cost video memory and time.

| | |
|---|---|
| Key | `graphics.shadowResolution` |
| Kind | one of the choices below |
| Default | `"2048"` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.shadowResolution", "2048")` |

| Value | Shown as | Needs |
|---|---|---|
| `1024` | Normal | - |
| `2048` | High | - |

#### Contact shadows

Short, sharp shadows where things touch the ground.

| | |
|---|---|
| Key | `graphics.contactShadows` |
| Kind | on / off (`true`, `false`) |
| Default | `true` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.contactShadows", true)` |

#### Contact shadows at half rate

Half of the pixels each frame, the rest kept from the last one. A little faster.

| | |
|---|---|
| Key | `graphics.contactHalfRate` |
| Kind | on / off (`true`, `false`) |
| Default | `true` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.contactHalfRate", true)` |

#### Far shadow updates

How often the farthest shadows are drawn again. Less often is faster; far shadows of moving things lag a little.

| | |
|---|---|
| Key | `graphics.shadowCacheFrames` |
| Kind | one of the choices below |
| Default | `"4"` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.shadowCacheFrames", "4")` |

| Value | Shown as | Needs |
|---|---|---|
| `1` | Every frame | - |
| `2` | Every 2nd frame | - |
| `4` | Every 4th frame | - |

#### Far shadow detail

How detailed the things casting the farthest shadows are. Coarser is faster; the far shadow loses a little shape.

| | |
|---|---|
| Key | `graphics.shadowLodBias` |
| Kind | one of the choices below |
| Default | `"2"` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.shadowLodBias", "2")` |

| Value | Shown as | Needs |
|---|---|---|
| `0` | Full | - |
| `1` | A level coarser | - |
| `2` | Two levels coarser | - |

#### Hair shadow detail

How many hairs and how much of each cast the sun's shadow. Fast looks the same up close at a third of Full's cost.

| | |
|---|---|
| Key | `graphics.hairShadowDetail` |
| Kind | one of the choices below |
| Default | `"2"` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.hairShadowDetail", "2")` |

| Value | Shown as | Needs |
|---|---|---|
| `0` | Full | - |
| `1` | Balanced | - |
| `2` | Fast | - |

#### Ray-traced shadows

Shadows traced for real: far away only (Khymera) or everywhere (classic). Software runs on any graphics card, slower.

| | |
|---|---|
| Key | `graphics.shadowRays` |
| Kind | one of the choices below |
| Default | `"off"` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.shadowRays", "off")` |

| Value | Shown as | Needs |
|---|---|---|
| `off` | Off | - |
| `khy` | Far away (Khymera) | ray tracing hardware (VK_KHR_ray_query) |
| `classic` | Everywhere | ray tracing hardware (VK_KHR_ray_query) |
| `khy_software` | Far away, software | buffer device addresses (the compute ray tracer) |
| `classic_software` | Everywhere, software | buffer device addresses (the compute ray tracer) |

### LIGHT

#### Bounced light

Light bouncing between nearby surfaces and soft shade in corners.

| | |
|---|---|
| Key | `graphics.globalIllumination` |
| Kind | on / off (`true`, `false`) |
| Default | `false` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.globalIllumination", false)` |

#### Reflections

Reflections on smooth surfaces: from the screen, with rays past its edge (Khymera), or all with rays.

| | |
|---|---|
| Key | `graphics.reflections` |
| Kind | one of the choices below |
| Default | `"off"` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.reflections", "off")` |

| Value | Shown as | Needs |
|---|---|---|
| `off` | Off | - |
| `screen` | From the screen | - |
| `khy` | Screen and rays (Khymera) | ray tracing hardware (VK_KHR_ray_query) |
| `classic` | All rays | ray tracing hardware (VK_KHR_ray_query) |

#### Keep light out of walls

Stops light probes leaking light through walls. Costs a little time.

| | |
|---|---|
| Key | `graphics.probeVisibility` |
| Kind | on / off (`true`, `false`) |
| Default | `true` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.probeVisibility", true)` |

#### Light from glowing things

How much glowing materials light what is around them.

| | |
|---|---|
| Key | `graphics.glowLight` |
| Kind | number from 0 to 1, in steps of 0.25 |
| Default | `1` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.glowLight", 1)` |

#### Instant bounce light

Bounced light follows a lamp or the sun at once (about 1 ms of CPU). Off: it catches up in a second or two.

| | |
|---|---|
| Key | `graphics.instantBounce` |
| Kind | on / off (`true`, `false`) |
| Default | `true` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.instantBounce", true)` |

#### Variable-rate shading

Shades parts of the picture less finely where you won't notice. Faster.

| | |
|---|---|
| Key | `graphics.shadingRate` |
| Kind | one of the choices below |
| Default | `"game"` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.shadingRate", "game")` |

| Value | Shown as | Needs |
|---|---|---|
| `game` | As the game sets it | - |
| `off` | Off | - |
| `foveated` | Sharp where you look | variable-rate shading (fragment shading rate) |
| `adaptive` | Sharp where there is detail | variable-rate shading (fragment shading rate) |
| `both` | Both | variable-rate shading (fragment shading rate) |

#### Shading savings

How much variable-rate shading saves: more is faster and coarser.

| | |
|---|---|
| Key | `graphics.shadingRateStrength` |
| Kind | number from 0 to 2, in steps of 0.25 |
| Default | `1` |
| Needs | Vulkan only; variable-rate shading (fragment shading rate) |
| Lua | `settings.set("graphics.shadingRateStrength", 1)` |

### DETAIL

#### Simpler far models

Small, far objects use simpler shapes. Much faster in big scenes.

| | |
|---|---|
| Key | `graphics.autoLod` |
| Kind | on / off (`true`, `false`) |
| Default | `true` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.autoLod", true)` |

#### Detail distance

More keeps the full shapes further away; less drops them sooner.

| | |
|---|---|
| Key | `graphics.lodBias` |
| Kind | number from 0.25 to 4, in steps of 0.25 |
| Default | `2` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.lodBias", 2)` |

#### Busy scenes

In scenes with more objects than this, detail distance shrinks (to 1x at most) to keep the frame rate.

| | |
|---|---|
| Key | `graphics.lodBusyCopies` |
| Kind | one of the choices below |
| Default | `"10000"` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.lodBusyCopies", "10000")` |

| Value | Shown as | Needs |
|---|---|---|
| `0` | Off | - |
| `2500` | 2 500 | - |
| `5000` | 5 000 | - |
| `10000` | 10 000 | - |
| `20000` | 20 000 | - |
| `50000` | 50 000 | - |

#### Detail fade

Seconds an object takes to blend into its simpler shape (0 = switch at once).

| | |
|---|---|
| Key | `graphics.lodFade` |
| Kind | number from 0 to 1, in steps of 0.05 |
| Default | `0` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.lodFade", 0)` |

#### Picture cards far away

Far models with a baked picture card draw as that card.

| | |
|---|---|
| Key | `graphics.impostors` |
| Kind | on / off (`true`, `false`) |
| Default | `true` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.impostors", true)` |

#### Skip hidden objects

Objects behind others aren't drawn. Faster in towns and indoors.

| | |
|---|---|
| Key | `graphics.occlusionCulling` |
| Kind | on / off (`true`, `false`) |
| Default | `false` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.occlusionCulling", false)` |

### TEXTURES

#### Stream textures

Loads only the texture detail the screen needs. Off loads every texture whole.

| | |
|---|---|
| Key | `graphics.textureStreaming` |
| Kind | on / off (`true`, `false`) |
| Default | `true` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.textureStreaming", true)` |

#### Texture detail

Lower is blurrier and uses less video memory.

| | |
|---|---|
| Key | `graphics.textureDetail` |
| Kind | number from 0.25 to 1, in steps of 0.25 |
| Default | `1` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.textureDetail", 1)` |

#### Texture memory

The most video memory textures may use. Automatic fits the graphics card.

| | |
|---|---|
| Key | `graphics.textureMemoryMb` |
| Kind | one of the choices below |
| Default | `"0"` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.textureMemoryMb", "0")` |

| Value | Shown as | Needs |
|---|---|---|
| `0` | Auto | - |
| `512` | 512 MB | - |
| `1024` | 1024 MB | - |
| `2048` | 2048 MB | - |
| `4096` | 4096 MB | - |
| `8192` | 8192 MB | - |

#### Virtual textures

Ground baked into pages where a game uses it. Off blends the layers live.

| | |
|---|---|
| Key | `graphics.virtualTexturing` |
| Kind | on / off (`true`, `false`) |
| Default | `true` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.virtualTexturing", true)` |

#### Virtual texture cache

Smaller is blurrier sooner and uses less video memory.

| | |
|---|---|
| Key | `graphics.virtualTextureMb` |
| Kind | one of the choices below |
| Default | `"64"` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.virtualTextureMb", "64")` |

| Value | Shown as | Needs |
|---|---|---|
| `16` | 16 MB | - |
| `32` | 32 MB | - |
| `64` | 64 MB | - |
| `128` | 128 MB | - |
| `256` | 256 MB | - |

### COMPUTER

#### Use the whole computer

Off leaves room for other programs. On lets the game take every core and the full graphics card.

| | |
|---|---|
| Key | `performance.useEverything` |
| Kind | on / off (`true`, `false`) |
| Default | `false` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("performance.useEverything", false)` |

#### Worker threads

How many processor threads the game works on. Automatic leaves the rest for the computer.

| | |
|---|---|
| Key | `performance.workerThreads` |
| Kind | one of the choices below |
| Default | `"0"` |
| Needs | any computer the engine runs on |
| Takes effect | the next time the game starts |
| Lua | `settings.set("performance.workerThreads", "0")` |

| Value | Shown as | Needs |
|---|---|---|
| `0` | Automatic | - |
| `2` | 2 | 2 processor threads |
| `4` | 4 | 4 processor threads |
| `6` | 6 | 6 processor threads |
| `8` | 8 | 8 processor threads |
| `12` | 12 | 12 processor threads |
| `16` | 16 | 16 processor threads |

#### Physics borrows the free core

While soft bodies step the game only waits, so they also use the core left for the computer. Automatic threads only. Restart.

| | |
|---|---|
| Key | `performance.stepBorrowsCore` |
| Kind | on / off (`true`, `false`) |
| Default | `true` |
| Needs | any computer the engine runs on |
| Takes effect | the next time the game starts |
| Lua | `settings.set("performance.stepBorrowsCore", true)` |

## Effects

### CAMERA

#### Bloom

Bright light glows into what is around it.

| | |
|---|---|
| Key | `graphics.bloom` |
| Kind | on / off (`true`, `false`) |
| Default | `true` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.bloom", true)` |

#### Depth of field

Blurs what is in front of and behind what the camera looks at.

| | |
|---|---|
| Key | `graphics.depthOfField` |
| Kind | on / off (`true`, `false`) |
| Default | `false` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.depthOfField", false)` |

#### Motion blur

Smears the picture when the camera moves fast.

| | |
|---|---|
| Key | `graphics.motionBlur` |
| Kind | on / off (`true`, `false`) |
| Default | `false` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.motionBlur", false)` |

#### Light in the air

Fog lit for real: light shafts through trees and halos round lamps.

| | |
|---|---|
| Key | `graphics.volumetricFog` |
| Kind | on / off (`true`, `false`) |
| Default | `false` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.volumetricFog", false)` |

### WEATHER

#### Rain and snow

How much falling rain and snow is drawn (0 = none).

| | |
|---|---|
| Key | `graphics.weatherParticles` |
| Kind | number from 0 to 1, in steps of 0.25 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.weatherParticles", 1)` |

#### Wet and snowy ground

Puddles, wet shine and snow lying on the ground.

| | |
|---|---|
| Key | `graphics.weatherSurfaces` |
| Kind | number from 0 to 1, in steps of 0.25 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.weatherSurfaces", 1)` |

#### Clouds

How many weather clouds are drawn.

| | |
|---|---|
| Key | `graphics.weatherClouds` |
| Kind | number from 0 to 1, in steps of 0.25 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.weatherClouds", 1)` |

#### Ground mist

How thick the low mist that parts round you is drawn (0 = none).

| | |
|---|---|
| Key | `graphics.groundMist` |
| Kind | number from 0 to 1, in steps of 0.25 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.groundMist", 1)` |

#### Heat haze

How much the hot air over fire and torches shimmers (0 = none).

| | |
|---|---|
| Key | `graphics.heatHaze` |
| Kind | number from 0 to 1, in steps of 0.25 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.heatHaze", 1)` |

### WATER

#### Shore foam

Foam where water meets the land.

| | |
|---|---|
| Key | `graphics.waterFoam` |
| Kind | number from 0 to 1, in steps of 0.25 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.waterFoam", 1)` |

#### Wet banks and shallows

Darker wet banks and see-through shallows.

| | |
|---|---|
| Key | `graphics.waterShore` |
| Kind | number from 0 to 1, in steps of 0.25 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.waterShore", 1)` |

#### River flow speed

How fast rivers run, times the game's own (0 = still).

| | |
|---|---|
| Key | `graphics.waterFlow` |
| Kind | number from 0 to 2, in steps of 0.25 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.waterFlow", 1)` |

#### Splash spray

The drops a splash throws into the air (0 = none).

| | |
|---|---|
| Key | `graphics.waterSpray` |
| Kind | number from 0 to 1, in steps of 0.25 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.waterSpray", 1)` |

### SKY

#### Twinkling and shooting stars

Stars that twinkle and the odd shooting star at night.

| | |
|---|---|
| Key | `graphics.skyTwinkle` |
| Kind | number from 0 to 1, in steps of 0.25 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.skyTwinkle", 1)` |

#### Cloud shape and light

Finer cloud shapes and light through them.

| | |
|---|---|
| Key | `graphics.cloudDetail` |
| Kind | number from 0 to 1, in steps of 0.25 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.cloudDetail", 1)` |

#### Cloud shadows

Clouds' shadows drifting over the ground.

| | |
|---|---|
| Key | `graphics.cloudShadows` |
| Kind | number from 0 to 1, in steps of 0.25 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.cloudShadows", 1)` |

#### 3D clouds

Clouds with real depth (0 = flat clouds, much faster).

| | |
|---|---|
| Key | `graphics.cloudVolume` |
| Kind | number from 0 to 1, in steps of 0.25 |
| Default | `1` |
| Needs | Vulkan only |
| Lua | `settings.set("graphics.cloudVolume", 1)` |

#### Sunset glow on clouds

The warm light under the clouds at sunrise and sunset.

| | |
|---|---|
| Key | `graphics.cloudGlow` |
| Kind | number from 0 to 1, in steps of 0.25 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("graphics.cloudGlow", 1)` |

## Sound

### VOLUME

#### Volume

Everything the game plays.

| | |
|---|---|
| Key | `audio.master` |
| Kind | whole number from 0 to 100, in steps of 5 |
| Default | `80` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("audio.master", 80)` |

#### Music

The music.

| | |
|---|---|
| Key | `audio.music` |
| Kind | whole number from 0 to 100, in steps of 5 |
| Default | `60` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("audio.music", 60)` |

#### Effects

Footsteps, hits, the world around you.

| | |
|---|---|
| Key | `audio.effects` |
| Kind | whole number from 0 to 100, in steps of 5 |
| Default | `80` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("audio.effects", 80)` |

#### Voices

Speech and voice chat.

| | |
|---|---|
| Key | `audio.voice` |
| Kind | whole number from 0 to 100, in steps of 5 |
| Default | `100` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("audio.voice", 100)` |

#### Menus and alerts

Menu clicks and alert sounds.

| | |
|---|---|
| Key | `audio.ui` |
| Kind | whole number from 0 to 100, in steps of 5 |
| Default | `80` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("audio.ui", 80)` |

#### Quiet when in the background

No sound while another window is in front.

| | |
|---|---|
| Key | `audio.muteWhenUnfocused` |
| Kind | on / off (`true`, `false`) |
| Default | `true` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("audio.muteWhenUnfocused", true)` |

## Controls

### MOUSE

#### Look speed

How fast the mouse turns the view.

| | |
|---|---|
| Key | `controls.mouseSensitivity` |
| Kind | number from 0.1 to 3, in steps of 0.1 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("controls.mouseSensitivity", 1)` |

### CONTROLLER

#### Stick look speed

How fast the right stick turns the view.

| | |
|---|---|
| Key | `controls.controllerLookSpeed` |
| Kind | number from 0.1 to 3, in steps of 0.1 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("controls.controllerLookSpeed", 1)` |

#### Stick dead zone

How far a stick moves before it counts. Raise it if the view drifts (0 = the game's own).

| | |
|---|---|
| Key | `controls.stickDeadzone` |
| Kind | number from 0 to 0.5, in steps of 0.05 |
| Default | `0` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("controls.stickDeadzone", 0)` |

#### Trigger press point

How far a trigger goes down before it presses (0 = the game's own).

| | |
|---|---|
| Key | `controls.triggerPoint` |
| Kind | number from 0 to 0.9, in steps of 0.1 |
| Default | `0` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("controls.triggerPoint", 0)` |

#### Gyro aim

Turn the controller to turn the view, on controllers with a gyro (motion sensor).

| | |
|---|---|
| Key | `controls.gyroAim` |
| Kind | one of the choices below |
| Default | `"off"` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("controls.gyroAim", "off")` |

| Value | Shown as | Needs |
|---|---|---|
| `off` | Off | - |
| `aim` | While aiming | - |
| `always` | Always | - |

#### Gyro speed

How far the view turns when you turn the controller.

| | |
|---|---|
| Key | `controls.gyroSpeed` |
| Kind | number from 0.1 to 3, in steps of 0.1 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("controls.gyroSpeed", 1)` |

#### Controller connected card

Show a card at the bottom right naming a controller when it is plugged in or taken out.

| | |
|---|---|
| Key | `controls.controllerNotice` |
| Kind | on / off (`true`, `false`) |
| Default | `true` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("controls.controllerNotice", true)` |

#### Controller vibration

How strongly the controller shakes (0 = off).

| | |
|---|---|
| Key | `controls.vibration` |
| Kind | number from 0 to 1.5, in steps of 0.25 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("controls.vibration", 1)` |

### BOTH

#### Crouch

Press once to crouch and again to stand, or stay crouched only while the button is held.

| | |
|---|---|
| Key | `controls.crouchMode` |
| Kind | one of the choices below |
| Default | `"toggle"` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("controls.crouchMode", "toggle")` |

| Value | Shown as | Needs |
|---|---|---|
| `toggle` | Toggle | - |
| `hold` | Hold | - |

#### Invert up and down

Pushing up looks down, like a plane's stick.

| | |
|---|---|
| Key | `controls.invertY` |
| Kind | on / off (`true`, `false`) |
| Default | `false` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("controls.invertY", false)` |

#### Invert left and right

Pushing right turns the view left.

| | |
|---|---|
| Key | `controls.invertX` |
| Kind | on / off (`true`, `false`) |
| Default | `false` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("controls.invertX", false)` |

### CROSSHAIR

#### Crosshair

The aim mark in the middle of the screen, in games that show one.

| | |
|---|---|
| Key | `crosshair.style` |
| Kind | one of the choices below |
| Default | `"cross"` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("crosshair.style", "cross")` |

| Value | Shown as | Needs |
|---|---|---|
| `cross` | Cross | - |
| `dot` | Dot | - |
| `off` | Off | - |

#### Crosshair size

How wide the crosshair is, in pixels.

| | |
|---|---|
| Key | `crosshair.size` |
| Kind | number from 2 to 64, in steps of 1 |
| Default | `14` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("crosshair.size", 14)` |

#### Crosshair thickness

How thick the cross's lines are, in pixels.

| | |
|---|---|
| Key | `crosshair.thickness` |
| Kind | number from 1 to 8, in steps of 1 |
| Default | `2` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("crosshair.thickness", 2)` |

## Accessibility

### LANGUAGE

#### Language

The language of menus and subtitles. Automatic follows the computer's.

| | |
|---|---|
| Key | `text.language` |
| Kind | one of this machine's (filled in by the menu) |
| Needs | any computer the engine runs on |
| Lua | `settings.set("text.language", "...")` |

#### Subtitles

Words for speech and important sounds.

| | |
|---|---|
| Key | `text.subtitles` |
| Kind | on / off (`true`, `false`) |
| Default | `true` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("text.subtitles", true)` |

#### Subtitle size

How big the subtitles are.

| | |
|---|---|
| Key | `text.subtitleSize` |
| Kind | number from 0.75 to 2.5, in steps of 0.25 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("text.subtitleSize", 1)` |

#### Subtitle background

How dark the box behind the subtitles is (0 = none).

| | |
|---|---|
| Key | `text.subtitleBackground` |
| Kind | number from 0 to 1, in steps of 0.1 |
| Default | `0.6` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("text.subtitleBackground", 0.6)` |

### SEEING

#### Colour-blind mode

Shifts colours so the ones you mix up tell apart.

| | |
|---|---|
| Key | `accessibility.colorBlind` |
| Kind | one of the choices below |
| Default | `"off"` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("accessibility.colorBlind", "off")` |

| Value | Shown as | Needs |
|---|---|---|
| `off` | Off | - |
| `protanopia` | Protanopia (red) | - |
| `deuteranopia` | Deuteranopia (green) | - |
| `tritanopia` | Tritanopia (blue) | - |

#### Colour-blind strength

How strongly the colours are shifted.

| | |
|---|---|
| Key | `accessibility.colorBlindStrength` |
| Kind | number from 0 to 1, in steps of 0.1 |
| Default | `1` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("accessibility.colorBlindStrength", 1)` |

#### High contrast

Menus in white on black with thicker outlines.

| | |
|---|---|
| Key | `accessibility.highContrast` |
| Kind | on / off (`true`, `false`) |
| Default | `false` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("accessibility.highContrast", false)` |

#### Reduce motion

No screen shake, motion blur or camera sway.

| | |
|---|---|
| Key | `accessibility.reduceMotion` |
| Kind | on / off (`true`, `false`) |
| Default | `false` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("accessibility.reduceMotion", false)` |

#### Screen reader

Menus and notices are read out loud.

| | |
|---|---|
| Key | `accessibility.screenReader` |
| Kind | on / off (`true`, `false`) |
| Default | `false` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("accessibility.screenReader", false)` |

### PRIVACY

#### Send crash reports

When the game crashes, the report may be sent to its makers. Nothing else leaves.

| | |
|---|---|
| Key | `privacy.sendCrashReports` |
| Kind | on / off (`true`, `false`) |
| Default | `false` |
| Needs | any computer the engine runs on |
| Lua | `settings.set("privacy.sendCrashReports", false)` |

## Quality presets

`graphics.quality` (`low`, `medium`, `high`, `ultra`) sets the costly settings together: shadows, anti-aliasing,
light, detail, textures, clouds and render scale (`applyQualityPreset`). High is the engine's default, the best
look that holds 60 fps. Taste settings (depth of field, motion blur, brightness, the weather amounts) stay as the
player set them. Any row changed by hand shows the preset as Custom.
