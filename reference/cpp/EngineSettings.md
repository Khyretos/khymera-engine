# khy/EngineSettings.h

Credit: see khy/Smaa.h.

- `struct EngineSettings`: Player-facing settings, as plain data: what a Settings menu edits and what gets saved to disk. Deliberately knows nothing about Vulkan, SDL or modules — khy::SettingsModule is what applies these to a running Application. Keeping the data separate means the JSON round-trip is unit-testable (tests/test_engine_settings.cpp) and a game can add its own fields in `custom` without touching the engine.
- `struct Graphics`: The window and the picture: size, fullscreen, quality and the costly effects.
- `struct Audio`: The audio settings: the volumes.
- `struct Controls`: The control settings: mouse speed, inverted Y and so on.
- `struct Gameplay`: The gameplay settings: difficulty and so on.
- `struct Performance`: The resource governor's inputs (khy/ResourceGovernor.h): by default the engine takes what it needs and leaves the rest of the machine alone; "use everything" lifts that.
- `struct Text`: Language and captions (docs/LOCALIZATION.md, docs/ACCESSIBILITY.md).
- `struct Crosshair`: The aim mark in the middle of the screen, for games that show one (UiModule::setCrosshair, Lua ui.crosshair). Kees 2026-11-24: its width in pixels and whether it is a cross or a dot are the player's.
- `struct Accessibility`: What lets more people play (docs/ACCESSIBILITY.md). Each is a switch the game and the engine read; none changes the rules of a game.
- `struct Privacy`: What may leave the machine (docs/CRASH_REPORTS.md). Nothing does unless the player says so.
- `void sanitize()`: Clamps every numeric field into its valid range and fixes unknown enum-like strings. Called after loading, and by menus after edits, so a hand-edited or old settings file can never put the engine in a broken state (e.g. a 0 FOV or a 50x UI scale).
- `std::string settingsToJson(const EngineSettings& settings)`: JSON <-> settings. Loading is forgiving on purpose: missing keys keep their defaults and unknown keys are ignored, so settings files from an older or newer build still load. Only unparseable JSON is an error. `defaults` is what a missing key falls back to: plain EngineSettings{} or the hardware target's preset (khy/HardwareTarget.h), so a Steam Deck starts on Steam Deck settings and the player's saved choices still win.
- `EngineSettings settingsFromJson(const std::string& json, const EngineSettings& defaults = EngineSettings{})`: throws std::runtime_error on invalid JSON
- `EngineSettings loadSettingsFile(const std::string& path, std::string* errorOut = nullptr, const EngineSettings& defaults = EngineSettings{})`: File helpers. loadSettingsFile returns defaults (and never throws) if the file is missing or unreadable — a first run has no file yet.
- `[[nodiscard]] bool saveSettingsFile(const EngineSettings& settings, const std::string& path)`: false when it can't write (a .yml path stays YAML)
- `bool settingsSaveBlocked(std::string* why = nullptr)`: G858: true when this run must not write the player's settings file: an automated run (KHY_QUIT_AT_FRAME, KHY_SHOTS or KHY_SETTINGS_READONLY=1 set), unless KHY_SETTINGS_SAVE=1. A proof run on a software GPU (llvmpipe) saved its lowered settings (shadows off, render scale 0.75) next to the build when a script called settings.set, and later proof runs from that folder loaded them and lost their shadows. `why` names the switch.
- `uint32_t liteShadingBits(const EngineSettings::Graphics& g)`: The lighting parts the surface shaders are built without under graphics.liteShading: 2 = cloud shadows (while graphics.cloudShadows is 0), 8 = decals and weather, 256 = ground mist (while groundMist is 0), 512 = the volumetric fog grid (while volumetricFog is off) on surfaces (while surfaceDecals is off and weatherSurfaces 0), 4 = contact and ray shadow lookups (while contact shadows and ray shadows are both off). 1024 = the point lights' glossy highlight (while lampHighlights is off). 2048 = lean surfaces and 4096 = the lean sky (while leanShading is on; with or without liteShading; the lean sky only while cloudVolume is 0, G495). The rest are 0 when liteShading is off.
