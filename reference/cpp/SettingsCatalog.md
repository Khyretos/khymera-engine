# khy/SettingsCatalog.h

Every setting a player can change, described once: its key in settings.json, the tab and heading it sits under, its words, a one-line hint, its range or choices, and how to read and write it. The shared Settings menu (GameShellModule) draws its pages from this list, Lua reads and changes any setting by key (settings.get / settings.set, docs/api/lua settings.yaml), and the tests check that every saved setting is in it, with a hint and its Dutch and Spanish words (tests/test_settings_catalog.cpp).

- `enum class SettingsTab : uint8_t`: Adding a player setting to the engine: the field in EngineSettings (with sanitize and the JSON lines), what applies it (SettingsModule::apply), and one entry here. The menu, Lua and the checks follow from that.
- `const char* settingsTabName(SettingsTab tab)`: The tab's English name ("Display"), the menu's tab strip and Lua's `tab` field.
- `bool settingsTabFromName(std::string_view name, SettingsTab& out)`: From a name, any case ("graphics"); false when there is no such tab.
- `struct SettingNeed`: What a setting, or one of its choices, needs from this computer besides Vulkan (G149: the menu greys out what this machine can't run and says why, as Unity, Godot and Unreal hide or grey a quality option the hardware lacks). Credit: see engine/src/SettingsReference.cpp.
- `enum Gpu : uint8_t`: GPU features a setting needs (flags): ray queries, software rays, variable shading rate.
- `struct MachineCaps`: What this computer has, for SettingNeed (Application::machineCaps on the running game).
- `struct SettingInfo`: One setting a player can change: its key, label, and how to read and write it.
- `enum class Kind : uint8_t`: What kind of control: a toggle, a slider or a choice.
- `std::function<int(const EngineSettings&)> getIndex`: Reads the choice as a number.
- `std::function<void(EngineSettings&, int)> setIndex`: Sets the choice from a number.
- `std::function<std::string(const EngineSettings&)> getText`: Reads the setting as text.
- `std::function<bool(EngineSettings&, const std::string&)> setText`: Sets the setting from text; false when it is wrong.
- `std::function<bool(const EngineSettings&)> visible`: Shown only while this says so (subtitle size while subtitles are on); unset: always.
- `const std::vector<SettingInfo>& settingsCatalog()`: The whole list, in the menu's order (tab by tab, heading by heading).
- `const SettingInfo* findSetting(std::string_view key)`: the setting with this key, or null
- `bool desktopOnlySetting(std::string_view key)`: True for a setting that only means something on a desktop (window mode, monitor, resolution, VSync): the phone's menu leaves it out.
- `std::string settingLockedBy(const SettingInfo& info, const MachineCaps& caps)`: Why this machine can't use the setting ("" when it can): "Vulkan only", "Needs ray tracing hardware", ...
- `std::string settingOptionLockedBy(const SettingInfo& info, size_t option, const MachineCaps& caps)`: Why it can't use choice `option` of a Choice setting ("" when it can).
- `std::string settingNeedText(const SettingNeed& need)`: A SettingNeed in words, for the manual ("ray tracing hardware, 8 processor threads"); "" for none.
- `std::string settingsReferenceMarkdown()`: docs/SETTINGS_REFERENCE.md: every setting, its key, range, default, needs and how to use it (SettingsReference.cpp).
- `std::string settingValue(const SettingInfo& info, const EngineSettings& s)`: A setting's value as text: "true" / "false", a number ("0.75", "80"), or the choice's value ("fsr2", "1920x1080"). Setting it back clamps numbers into range; false (and `why`) for a value the setting can't take.
- `bool setSettingValue(const SettingInfo& info, EngineSettings& s, const std::string& value, std::string* why = nullptr)`: the other way, as above
- `enum class QualityPreset : uint8_t`: One press for the look: each preset sets the costly graphics settings together (shadows, anti-aliasing, light, detail, textures, clouds, render scale). High is the engine's default; Ultra adds the ray-traced and screen-space extras. Taste settings (depth of field, motion blur, brightness, the weather amounts) are left as the player set them. PhoneLike (G494): the phone profile's costly settings on a desktop (720p cap, no sun or contact shadows, lite and lean surfaces, no clouds or mist, decals and weather surfaces off, 250 loose pieces), for a weak PC or an integrated GPU.
- `void applyQualityPreset(EngineSettings& s, QualityPreset preset)`: Sets the settings to a quality preset. On a phone or tablet build every preset keeps the phone's picture-size limit, and Low is never costlier than the phone's own profile (the overload below, with the android target's settings).
- `void applyQualityPreset(EngineSettings& s, QualityPreset preset, const EngineSettings* device)`: The same on a device whose profile is `device` (nullptr: a desktop, no floor): every preset keeps the device's picture-size limit, and Low takes, setting by setting, the cheaper of the preset and the device profile (G849: Low on a phone was rebuilt from the desktop defaults and turned the sun's shadows, decals, mist and 8x anisotropy back on, so it ran slower than the phone's default).
- `void keepNoCostlierThan(EngineSettings& s, const EngineSettings& device)`: Low never costlier than `device`: each costly setting the cheaper of the two (a switch off when either has it off, a level the lower one, lite/lean shading on when either has it on, the smaller picture limit).
- `int qualityPresetNamed(const char* name)`: KHY_QUALITY's names (low, medium, high, ultra, phone): the preset's index, -1 for nullptr or another name. Read by the settings module AND by the renderer's start-up (MSAA is chosen there, before any module: G849 r5, the phone's Low bench kept MSAA 2 because only the settings module applied the preset).
- `int matchingQualityPreset(const EngineSettings& s)`: The preset the settings match, or -1 ("Custom") once one of its settings was changed by hand.
- `const std::vector<int>& frameCapChoices()`: The frame caps the menu offers (0 = off) and the nearest one to a cap.
- `int nearestFrameCap(float fps)`: the offered cap nearest `fps`
- `[[nodiscard]] bool parseResolution(std::string_view text, int& width, int& height)`: "1920x1080" -> 1920, 1080; false for anything else. "auto" is no size (0 x 0).
- `std::string resolutionText(int width, int height)`: "auto" for 0 x 0
- `InputMap::PlayerFeel playerFeelFrom(const EngineSettings& s)`: Settings > Controls as the input maps' player feel (InputMap::PlayerFeel).
