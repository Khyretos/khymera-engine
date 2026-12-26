# khy/modules/SettingsModule.h

Owns the player's EngineSettings: loads them from disk at startup, applies them to the running engine, and saves them on request. A settings menu edits settings() and calls apply() (live preview) and save() (keep). What "apply" actually touches: window fullscreen, swapchain VSync, frame-rate limit, camera FOV, shadows on/off, ambient brightness, the ImGui developer overlay, max physics catch-up steps — directly on Application; UI scale, mouse sensitivity/invert, audio volumes — through ISettingsListener, so those modules stay optional (see khy/Capabilities.h).

- `class SettingsModule : public Module`: Owns the player's EngineSettings: loads them from disk at startup, applies them to the running engine, and saves them on request. A settings menu edits settings() and calls apply() (live preview) and save() (keep). What "apply" actually touches: window fullscreen, swapchain VSync, frame-rate limit, camera FOV, shadows on/off, ambient brightness, the ImGui developer overlay, max physics catch-up steps — directly on Application; UI scale, mouse sensitivity/invert, audio volumes — through ISettingsListener, so those modules stay optional (see khy/Capabilities.h).
- `EngineSettings& settings()`: The settings, to change.
- `const EngineSettings& saved() const`: The settings as saved.
- `void apply()`: push settings() into the engine (live)
- `bool save()`: write settings() to disk; it becomes saved()
- `void revert()`: settings() = saved(), then apply()
- `void resetToDefaults()`: settings() = the hardware target's defaults, then apply() (not saved until save())
- `bool hasUnsavedChanges() const`: settings() differs from saved()
- `const std::string& path() const`: 
