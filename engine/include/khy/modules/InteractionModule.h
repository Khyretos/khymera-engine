#pragma once
// The one interaction system every 3D game and demo shares (task 208,
// docs/INTERACTION.md). Walk up to something you can use: it gets a white
// outline, and low in the middle of the screen the prompt says the button
// and what it does ("E Pick up the lantern", "E Light the brazier"). A
// thing with several actions (a chair: Sit, Pick up) shows them as a short
// list; the mouse wheel or the d-pad up / down moves the choice and the
// button does the chosen one. A press is an event: the thing's owner is
// called back with the action's id. No prompt is ever on screen for
// something you can't reach.
//
//   auto& inter = app.addModule<khy::InteractionModule>();
//   inter.setPlayerSource([&](khy::Interactables::Player& p) { p.feet = ...; p.facing = ...; return true; });
//   khy::Interactable chair;
//   chair.name = "chair"; chair.world = transform; chair.half = { 0.3f, 0.5f, 0.3f }; chair.center.y = 0.5f;
//   chair.actions = khy::actionsForTags({ "sittable", "pickup" });   // Sit, Pick up
//   chair.onAction = [](const khy::Interactable&, const khy::InteractAction& a) { if (a.id == "sit") ... };
//   inter.things().add(chair);
//
// Things that move or that the game finds itself each frame (khy_demo's
// items on the ground) are offered instead: things().offer(key, thing),
// every frame they are there. Lua: interact.add / set / remove / focus
// (ScriptModule), and every button.add button goes through here too.
//
// With a khy::CalloutModule added, a thing with one action is shown as the
// pickup callout instead: a dot on its middle, a line to a label beside the
// crosshair (name, condition, key and action). Lists keep the prompt below.
//
// The outline is the screen outline of the thing's box, drawn with RmlUi
// boxes along its sides (every build, both renderers; no extra 3D pass:
// nothing to cost frames). KHY_INTERACT_DEBUG=1 (or
// settings().debug) outlines every interactable near you in grey with its
// name and reach, the focused one white: the debug view.

#include "khy/Interactables.h"
#include "khy/Module.h"
#include "khy/ui/Element.h"

#include <functional>
#include <string>
#include <utility>
#include <vector>


namespace khy {

class InputModule;
class CalloutModule;

// The one interaction system every 3D game shares: things to use, grab or sit on.
class InteractionModule : public Module {
// How interaction looks and feels: colours, ranges and times.
public:
    // Every look and feel number, tunable (Lua interact.look{...}).
    struct Settings {
        glm::vec4 color{ 1.0f, 1.0f, 1.0f, 0.95f }; // the outline (white)
        float width = 2.2f;          // px at 1080p (scaled with the window height)
        float glow = 7.0f;           // px of soft halo round it; 0 = none
        float glowAlpha = 0.22f;
        float pulse = 0.18f;         // how much the alpha breathes (0 = steady)
        float pulseSpeed = 0.8f;     // breaths per second
        float pad = 3.0f;            // px between the thing and its outline
        float promptBottom = 0.30f;  // the prompt's bottom edge, a fraction of the screen height from the bottom (lower half), with no outline
        bool promptFollows = true;   // the prompt sits just under the outline (kept in the lower half, clear of the controls bar)
        int listRows = 5;            // at most this many rows of a list show at once (it scrolls)
        bool outline = true;
        bool prompt = true;          // off: a game draws its own from focused() / chosen()
        bool callout = true;         // with a CalloutModule: a thing with one action shows as the pickup callout (dot, line, label), not the outline and prompt
        bool debug = false;          // every interactable near you outlined (grey), the focused one white
        float debugRadius = 12.0f;   // m
    };

    // Something that happened: which thing, its owner, name and action.
    struct Event {
        int thing = 0;
        std::string owner, name, action;
    };

    InteractionModule();
    const char* name() const override { return "Interaction"; } // in logs and the module list
    std::vector<ModuleDependency> dependencies() const override;
    bool drawsOnGlTier() const override { return true; } // RmlUi and ImGui drawing only

    void init(Application& app) override;
    void update(const UpdateContext& ctx) override;
    void renderUi() override;
    void shutdown() override;

    // The things that can be interacted with.
    Interactables& things() { return m_things; }
    // The things (read only).
    const Interactables& things() const { return m_things; }
    // The settings, to change.
    Settings& settings() { return m_settings; }

    // Where the player is and faces, asked once a frame. Without one the
    // camera's target is the feet and the camera faces.
    using PlayerSource = std::function<bool(Interactables::Player&)>;
    // Sets where the player is.
    void setPlayerSource(PlayerSource source) { m_playerSource = std::move(source); }
    // While any of these says true (a bag open, riding, a cutscene), no
    // focus, no prompt, no press. The pause menu always counts.
    void addBlocker(std::function<bool()> blocks) { m_blockers.push_back(std::move(blocks)); }

    // The list of choices shows now (more than one action): games leave the
    // wheel and the d-pad up / down to it (no camera zoom while it does).
    bool listOpen() const { return m_listOpen; }
    // The thing in focus now, or null (what a game's own HUD may read).
    const Interactable* focused() const { return m_blocked ? nullptr : m_things.focused(); }
    // The presses this frame, in order (besides each thing's onAction).
    const std::vector<Event>& events() const { return m_events; }
    // The prompt as plain text ("E  Pick up the lantern"), "" when none: checks and logs read it.
    const std::string& promptPlain() const { return m_plain; }

    // The input actions that move the choice (bound by init when the game
    // has none: wheel up / d-pad up, wheel down / d-pad down).
    static constexpr const char* kPrev = "interact.prev";
    static constexpr const char* kNext = "interact.next";
    static constexpr const char* kListContext = "interact.list";

private:
    bool blocked() const; // a menu is open or a game blocker says so: nothing can be used
    // Records the event, logs it and calls the thing's onAction (on a copy).
    void fire(const Interactable& thing, const InteractAction& action);
    void updatePrompt(); // the prompt for the focused thing: one action, or a short list
    void layoutOutline(); // UiModule::addBeforeLayout: this frame's camera

    Application* m_app = nullptr;
    InputModule* m_input = nullptr;
    CalloutModule* m_callout = nullptr;
    bool m_calloutOn = false; // this frame the focused thing is shown as a callout
    Interactables m_things;
    Settings m_settings;
    PlayerSource m_playerSource;
    std::vector<std::function<bool()>> m_blockers;
    std::vector<Event> m_events;
    ui::Document m_doc = nullptr;
    std::string m_shown; // the prompt markup on screen now
    std::string m_plain;
    std::string m_loggedFocus;
    bool m_blocked = false;
    bool m_listOpen = false;
    bool m_docShown = false;
    bool m_edgesShown = false;
    int m_layoutHook = 0;
    float m_time = 0.0f;
    Interactables::Player m_player;
};

} // namespace khy
