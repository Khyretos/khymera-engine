#pragma once
// The pickup callout (docs/CALLOUT.md): a thing you can grab, use or pick up
// gets a dot on its middle, a thin straight line from the dot to a small
// label beside the crosshair, and in the label its name, its condition
// ("26%") and the button with what it does ("F GRAB"). Our own look: a dark
// panel, an orange edge, the key as a cap.
//
//   auto& callout = app.addModule<khy::CalloutModule>();
//   khy::Callout c;
//   c.world = crate.centre; c.name = "Supply crate"; c.condition = 0.26f;
//   c.input = "interact"; c.label = "Grab";
//   callout.show("crate", c);          // every frame it is in reach; it fades when you stop
//
// Games with the shared InteractionModule get it for free (it shows what has
// the focus here when this module is added). Lua: callout.show / hide / look.
// Drawn with RmlUi, so it shows in every build and on both renderers.

#include "khy/Callout.h"
#include "khy/Module.h"
#include "khy/ui/Element.h"

#include <glm/glm.hpp>

#include <map>
#include <string>

namespace khy {

class InputModule;

// What one callout says and where it points.
struct Callout {
    glm::vec3 world{ 0.0f };      // the middle of the thing, in the world: the dot goes here
    std::string name;             // "Supply crate"
    float condition = -1.0f;      // 0..1 shown as "26%" with a bar; below 0 shows none
    std::string detail;           // a short extra after the name ("12 kg"); optional
    std::string input = "interact"; // the input action whose key is shown
    std::string label = "Grab";   // what pressing it does
    glm::vec2 cross{ 0.5f, 0.5f };  // the crosshair: where the panel sits, 0..1 across and down the view
    glm::vec2 viewMin{ 0.0f, 0.0f }; // the view this is for, 0..1 of the window (a split screen's half)
    glm::vec2 viewMax{ 1.0f, 1.0f };
};

// The pickup callout: dot, line and label for what you can grab.
class CalloutModule : public Module {
public:
    // How it looks, every number tunable (Lua callout.look{...}).
    struct Settings {
        glm::vec3 accent{ 1.0f, 0.55f, 0.12f }; // the panel's edge and the dot's core (Khymera orange)
        glm::vec3 line{ 1.0f, 1.0f, 1.0f };     // the line and the dot's ring
        float lineWidth = 1.6f;   // px at 1080p
        float dot = 9.0f;         // the dot's size, px at 1080p
        float gap = 46.0f;        // px at 1080p between the crosshair and the panel
        float hold = 0.18f;       // seconds a callout stays after the last show()
        bool upper = true;        // the name in capitals
        bool enabled = true;
    };

    CalloutModule();
    // The module's name.
    const char* name() const override { return "Callout"; }
    std::vector<ModuleDependency> dependencies() const override;
    bool drawsOnGlTier() const override { return true; }
    void init(Application& app) override;
    void update(const UpdateContext& ctx) override;
    void shutdown() override;

    // Shows (or refreshes) the callout under `key`; it goes when not refreshed for `hold` seconds.
    void show(const std::string& key, const Callout& callout);
    // Takes it away at once.
    void hide(const std::string& key);
    // The settings, to change.
    Settings& settings() { return m_settings; }
    // How many callouts show now.
    size_t count() const { return m_live.size(); }
    // What shows now as plain text ("F  GRAB  Supply crate 26%"), "" when none: checks and logs read it.
    const std::string& plain() const { return m_plain; }
    // The layout of the first one shown now (checks read it), or null.
    const CalloutLayout* layout() const { return m_haveLayout ? &m_layout : nullptr; }

    static constexpr int kSlots = 3;

private:
    // One callout on screen: its item, element and place.
    struct Live {
        Callout callout;
        float until = 0.0f;
        float since = 0.0f;
    };
    void layoutAll(); // UiModule::addBeforeLayout: this frame's camera
    // Opens the callout document if it is not open yet.
    void ensureDoc();

    Application* m_app = nullptr;
    InputModule* m_input = nullptr;
    Settings m_settings;
    std::map<std::string, Live> m_live;
    ui::Document m_doc = nullptr;
    std::string m_markup[kSlots]; // what each panel says now
    bool m_shown[kSlots] = {};
    std::string m_plain;
    CalloutLayout m_layout;
    bool m_haveLayout = false;
    int m_layoutHook = 0;
    float m_time = 0.0f;
};

} // namespace khy
