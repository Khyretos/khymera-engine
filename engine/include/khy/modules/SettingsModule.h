#pragma once

#include "khy/Module.h"
#include "khy/EngineSettings.h"

#include <glm/glm.hpp>
#include <string>
#include <utility>

namespace khy {

// Owns the player's EngineSettings: loads them from disk at startup,
// applies them to the running engine, and saves them on request. A
// settings menu edits settings() and calls apply() (live preview) and
// save() (keep). What "apply" actually touches:
//   window fullscreen, swapchain VSync, frame-rate limit, camera FOV,
//   shadows on/off, ambient brightness, the ImGui developer overlay,
//   max physics catch-up steps — directly on Application;
//   UI scale, mouse sensitivity/invert, audio volumes — through
//   ISettingsListener, so those modules stay optional (see
//   khy/Capabilities.h).
class SettingsModule : public Module {
public:
    explicit SettingsModule(std::string path = "settings.json") : m_path(std::move(path)) {} // the file it loads and saves

    const char* name() const override { return "Settings"; } // in logs and the module list
    bool drawsOnGlTier() const override { return true; } // draws nothing; the GL tier keeps it
    void init(Application& app) override;

    // The settings, to change.
    EngineSettings& settings() { return m_settings; }
    // The settings as saved.
    const EngineSettings& saved() const { return m_saved; }

    void apply();            // push settings() into the engine (live)
    bool save();             // write settings() to disk; it becomes saved()
    void revert();           // settings() = saved(), then apply()
    void resetToDefaults();  // settings() = the hardware target's defaults, then apply() (not saved until save())
    bool hasUnsavedChanges() const { return m_settings != m_saved; } // settings() differs from saved()
    const std::string& path() const { return m_path; }

private:
    Application* m_app = nullptr;
    std::string m_path;
    EngineSettings m_settings;
    EngineSettings m_saved;
    glm::vec3 m_baseAmbient{0.15f}; // ambient before brightness was applied
};

} // namespace khy
