#pragma once

#include "khy/Module.h"
#include "khy/Capabilities.h"
#include "khy/AccessKitBridge.h"
#include "khy/HudLayout.h"
#include "khy/UiAccess.h"
#include "khy/ui/Element.h"

#include <array>
#include <map>
#include <glm/glm.hpp>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>

class RenderInterface_GL3; // third_party/rmlui-gl3

namespace khy {

class RmlFrameRenderer; // RmlUi's renderer for the GPU in use (engine/src/backends/rmlui/RmlFrameRenderer.h)

// SLICE 2 of the RmlUi integration (slice 1 was init/shutdown lifecycle
// only — see README/git history). This slice made RmlUi fully visible:
// real geometry AND real textures through RmlVulkanRenderInterface, a
// bundled Noto Sans fallback font, and (originally) a small in-memory
// test document proving the whole pipeline — layout, font shaping,
// glyph atlas generation, texture upload, Vulkan draw calls — worked
// end to end.
//
// That original test document is gone now, deliberately — it was
// always meant as temporary verification, not permanent content, and
// having it hardcoded here meant every single demo using UiModule
// showed the exact same three purposeless boxes, unrelated to
// whatever that demo actually was ("this is not purposeful," a real
// and fair reported complaint). UiModule itself is content-agnostic
// now — it just owns the RmlUi Context/render pipeline/input
// forwarding; any actual document content is each demo's own choice,
// added via context() the same way MarketplaceUiModule already did.
// See khy::LightingControlsModule for a real, working example: a
// genuinely useful panel (not test boxes) that any demo can opt into.
//
// Deliberately NOT in this slice (see docs/HISTORY.md "Roadmap"):
//   - Real image-file decoding (<img>, background-image: url(...)) —
//     RmlVulkanRenderInterface::LoadTexture is still a stub; this needs
//     stb_image, which is a separate, independent piece of work.
//   - Loading documents from actual .rml/.rcss files on disk (every
//     document in this engine so far is built in-memory in C++).
//
// Resizing IS handled now: update() compares the current swapchain
// extent against the context's own dimensions every frame and calls
// SetDimensions() when they differ. Checked once per frame rather than
// reacting to the window's resize event directly, specifically to sidestep
// an event-ordering question that wasn't worth resolving cleverly: by
// the time update() runs, the swapchain has already been recreated for
// this frame (if needed), so its extent is always trustworthy here —
// whereas reacting to the resize event itself would require knowing
// whether that recreation has already happened yet in the same frame.
//
// Input (mouse/keyboard) IS wired now, via onInput() — see its
// implementation for the engine-key-to-RmlUi key mapping, which covers common
// keys (letters, digits, arrows, enter/escape/backspace/tab/delete,
// F1-F12, shift/ctrl) but isn't exhaustive (no numpad-specific keys, no
// non-US-layout punctuation beyond period/comma). Extend the mapping
// table as real need for a specific key comes up rather than trying to
// cover every key the engine knows speculatively.
class UiModule : public Module, public ISettingsListener {
public:
    UiModule();
    ~UiModule() override;
    // The module's name in logs and the editor: "UI".
    const char* name() const override { return "UI"; }
    bool drawsOnGlTier() const override { return true; } // RmlUi's GL3 renderer there (third_party/rmlui-gl3)

    // Starts RmlUi (its GL3 renderer on the GL tier) for the window and loads the fonts.
    void init(Application& app) override;
    void renderUi() override; // RmlUi layout/animation tick — see the .cpp for why not update()
    bool playerUi() const override { return true; } // menus and HUDs: also in shipping builds
    // Draws what renderUi() laid out this frame; nothing when hidden.
    void renderOverlay(const RenderContext& ctx) override;
    bool overlayLast() const override { return true; } // the game's UI is drawn over everything else in the overlay
    // Passes mouse, keyboard, wheel and text events to the UI (window points turned into context pixels); ignored when hidden.
    void onInput(const InputEvent& event) override;
    // Controller navigation: the InputModule's ui.* actions become RmlUi
    // arrow/Enter/Tab keys (spatial navigation needs `nav: auto` in RCSS).
    void frameStart(const UpdateContext& ctx) override;
    // Stops the screen reader bridge, unhooks the listeners and closes the UI.
    void shutdown() override;
    // Takes the UI scale, the crosshair look and the subtitle size and background from the settings.
    void onSettingsChanged(const EngineSettings& settings) override;

    // The aim mark in the middle of the screen (Kees 2026-11-24): off until a game asks for it
    // (Lua ui.crosshair(true)); its look is the player's, from Settings > Controls > CROSSHAIR
    // (EngineSettings::crosshair: a cross or a dot, its width and line thickness in pixels).
    void setCrosshair(bool shown);
    // A game's own typeface for its menus and HUD (a .ttf/.otf file on disk; Lua ui.font), picked in RCSS by its
    // family name (font-family) from then on. Loaded once; false (and a warning) when the file is missing or no font.
    bool loadFont(const std::string& path);
    // Whether the game asked for the crosshair (setCrosshair).
    bool crosshairShown() const { return m_crosshairOn; }
    // Hides the crosshair for a while without changing what the game asked for (setCrosshair):
    // a tool wheel or other ring in the middle of the screen covers it (task 220).
    void setCrosshairCovered(bool covered);
    // Whether something covers it now: a game that draws its own crosshair hides that too.
    bool crosshairCovered() const { return m_crosshairCovered; }
    // Split screen (G640 r3): the line between the views, `pixels` wide (0: none; at most 16). 2 by default. Lua
    // ui.splitLine(px). The crosshair shows once in each view's middle on its own.
    void setSplitLine(float pixels);
    float splitLine() const { return m_splitLinePx; } // the width setSplitLine set, in pixels

    // The UI library's own context, for the UI backend only (engine/src/backends/rmlui/RmlBackend.h rml::context): every page
    // of every module lives in it. Other code uses load(), loadText() and documents().
    void* native() const;

    // Pages in the engine's words (khy/ui/Element.h): load a .rml file (full path) or markup made in code (`name` is what the log
    // and the editor call it, and where its relative paths start). Empty when the UI isn't running or the markup is broken.
    ui::Document load(const std::string& path);
    // True once the UI is up (after init, until shutdown); false headless or when it failed to start.
    bool running() const;
    // A page from markup made in code (see load()); empty when the UI isn't running or the markup is broken.
    ui::Document loadText(const std::string& markup, const std::string& name);
    // Every page loaded now, back to front.
    std::vector<ui::Document> documents() const;
    // The UI's size in its pixels (what Element::box measures in).
    glm::vec2 size() const;
    // The element under the pointer, and the one with keyboard or pad focus (empty when none).
    ui::Element hovered() const;
    // The element with keyboard or pad focus (empty when none).
    ui::Element focused() const;

    // User-facing UI scale multiplier (1.0 = default). The effective
    // density-independent pixel ratio is this times a factor from the
    // window height (see kReferenceHeight in the .cpp), so every
    // document authored in `dp` units scales with the window and with
    // this setting. Author RCSS in dp, not px, to get this for free.
    void setUiScale(float scale) { m_uiScale = scale; }
    // The user-facing UI scale multiplier (1.0 = default).
    float uiScale() const { return m_uiScale; }
    // The dp-to-pixel ratio now: uiScale() times the window-height factor.
    float dpRatio() const { return m_dpRatio; }
    // A game's HUD up to the screen's top edge (ui.topEdge): the context's top this many dp under the screen's top
    // instead of the safe area's (the system's top inset and the profile's margin); the sides and bottom keep theirs.
    // Below 0: the safe area's top (the default).
    void setTopEdge(float dp) { m_topEdgeDp = dp; }
    // The top edge set with setTopEdge, dp; below 0 while the safe area's top is used.
    float topEdge() const { return m_topEdgeDp; }
    // The context covers the screen's safe area, not the whole window
    // (Application::uiSafeRect), so a point from the window (window points) and a
    // point in the context (what GetAbsoluteOffset() and RmlUi events give)
    // differ by more than pixelsPerPoint. Convert with these.
    float pixelsPerPoint() const { return m_pixelsPerPoint; }
    // The whole frame in pixels, and where the context (the safe area)
    // starts in it: a point projected from the 3D view (frame pixels)
    // minus frameOrigin() is where it is in the context.
    // Called every frame right before the context lays itself out, after every
    // module's update and the late camera pass: UI pinned to the 3D view (the
    // interaction outline, task 208) is placed here with this frame's camera,
    // not last frame's. Returns an id for removeBeforeLayout.
    int addBeforeLayout(std::function<void()> fn);
    // Stops a function added with addBeforeLayout(); an unknown id does nothing.
    void removeBeforeLayout(int id);
    // The whole frame's size in pixels.
    glm::vec2 frameSize() const { return { m_frameSize.x, m_frameSize.y }; }
    // Where the context (the safe area) starts in the frame, in pixels.
    glm::vec2 frameOrigin() const { return { m_origin.x, m_origin.y }; }
    // The context's size, in pixels (the safe area, its top raised by setTopEdge).
    glm::vec2 contextSize() const { return { static_cast<float>(m_wanted.x), static_cast<float>(m_wanted.y) }; }
    // A window point (window points) in context pixels.
    glm::vec2 toContext(glm::vec2 points) const { return points * m_pixelsPerPoint - glm::vec2(m_origin.x, m_origin.y); }
    glm::vec2 fromContext(glm::vec2 context) const { // back: the window's points (ImGui's coordinates)
        return (context + glm::vec2(m_origin.x, m_origin.y)) / (m_pixelsPerPoint > 0.0f ? m_pixelsPerPoint : 1.0f);
    }
    // Converts pixels of the interface to points.
    glm::vec2 toPoints(glm::vec2 contextPixels) const {
        return (contextPixels + glm::vec2(m_origin.x, m_origin.y)) / m_pixelsPerPoint;
    }

    // <prompt action="jump" label="Jump"/> in any document shows the
    // button for that action on the device the player is using, and
    // changes by itself when they switch (khy/ButtonPrompts.h). Other
    // forms: <prompt button="a"/> ("key:Space", "touch:tap", ...),
    // <prompt text="{jump} jump, {sprint} run"/>, and player="2" for
    // split screen. Needs an InputModule; without one it shows the label.
    class PromptInstancer;

    // The editor's "Show game UI" (task 158-12): hidden, the context is still
    // laid out (scripts and the editor can read it) but not drawn and it
    // takes no input.
    // The editor's UI tab draws a whole screen scaled down: lay the UI out at
    // exactly that scale, without the readable-size floor a small window gets.
    void setExactScale(bool exact) { m_exactScale = exact; }
    // The editor calls this right after it moves the game's area (setGameArea) in its own UI frame: the context is
    // placed there now, not one frame late (G760).
    void followGameArea();
    // Hides the game UI (still laid out, not drawn, takes no input) or shows it again.
    void setHidden(bool hidden) { m_hidden = hidden; }
    // Whether the game UI is hidden (setHidden).
    bool hidden() const { return m_hidden; }

    // ---- the player's HUD layout (docs/HUD_LAYOUT.md): elements a page marks with data-hud="name" (and data-hud-label="Score")
    // can be moved, sized and hidden by the player, per screen shape. A game switches it on in game.json ("hud": {"editable":
    // true}), in the editor (The game > HUD) or with Lua ui.hudEditable(true); the game shell then offers Edit HUD layout.
    // Reads game.json "hud" of this game: `game` is its folder, or its name under the program's marketplace folder (a C++
    // game: "tennis"). KHY_PROJECT_DIR wins. Lua games get it from ScriptModule.
    void useGameSettings(const std::string& game);
    // Whether players may change this game's HUD layout.
    void setHudEditable(bool editable) { m_hudEditable = editable; }
    // True when the game lets players change its HUD layout (setHudEditable).
    bool hudEditable() const { return m_hudEditable; }
    // On an upright screen the game's own view is this band of the height (0.25..0.75: the middle half); the HUD keeps off it.
    void setHudViewBand(const glm::vec2& band);
    // The band setHudViewBand gave.
    glm::vec2 hudViewBand() const { return m_hudBand; }
    // The layout: where each marked element goes. Changes show on the next frame.
    HudLayout& hudLayout() { return m_hudLayout; }
    // The layout, to read.
    const HudLayout& hudLayout() const { return m_hudLayout; }
    // The marked elements on the open pages: (data-hud, its label).
    std::vector<std::pair<std::string, std::string>> hudElements() const;
    // Opens the layout editor over the game (or closes it, saving): drag, size, hide, Reset, Done.
    void editHud(bool editing);
    // True while the layout editor is open.
    bool editingHud() const { return m_hudEditing; }
    // Writes the layout to hud_layout.json (next to input.json); false when it can't be written.
    bool saveHudLayout() const;
    // Reads hud_layout.json over an empty layout; false when there is none or it can't be read.
    bool loadHudLayout();

    // Reloads every open document's stylesheet from disk — bound to F5
    // (and Ctrl+R) so .rcss edits show up without restarting.
    void reloadStyleSheets();

    // Files documents reference (style sheets, images, templates) go
    // through this once joined: the game's packs (ENG-G14) put theirs in
    // place of the game's. Empty: the path as joined.
    void setPathResolver(std::function<std::string(const std::string&)> resolver);

private:
    // What the UI library needs by value (its system interface, the pressed on-screen buttons, the IME state): defined in the .cpp so
    // no RmlUi header is included here.
    class EngineSystemInterface;
    struct State;
    std::unique_ptr<State> m_state;
    std::unique_ptr<RmlFrameRenderer> m_renderInterface;
    std::unique_ptr<RenderInterface_GL3> m_glRenderInterface; // the GL tier's, instead
    bool m_exactScale = false;
    bool m_hidden = false; // setHidden
    bool m_drawnInMain = false; // renderOverlay drew the pages in the main window this frame: the extra windows may too (G640)
    std::unique_ptr<PromptInstancer> m_prompts;
    // On-screen buttons (ButtonPrompts::touchButton): the one under a
    // point of the window (0..1 each way), for InputModule; and the ones
    // held now (by finger id, the mouse as ~0), drawn pressed.
    // (nx, ny) = a point on the whole frame, 0..1 (as a touch InputEvent gives it).
    ui::Element screenButtonAt(float nx, float ny) const;
    // Draws `button` pressed (lower opacity) for `pointer`, releasing the one that pointer held before; an empty button only releases.
    void showScreenButtonPressed(uint64_t pointer, ui::Element button);
        bool m_finderSet = false;
    std::unique_ptr<class TouchOverlay> m_touchOverlay; // draws InputModule's touch controls
    std::unique_ptr<class HudOverlay> m_hudOverlay;     // applies m_hudLayout to the pages, draws its editor
    HudLayout m_hudLayout;
    glm::vec2 m_hudBand{ 0.25f, 0.75f };
    bool m_hudEditable = false, m_hudEditing = false;
    bool m_initialised = false;
    Application* m_app = nullptr; // needed each frame in update() to detect window resize

    float m_uiScale = 1.0f;

    // Words and captions (docs/LOCALIZATION.md, docs/ACCESSIBILITY.md).
    void loadLanguageFonts();
    // Rebuilds the subtitle lines when the subtitles, their size or their background changed.
    void syncSubtitles();
    // Shows, hides and sizes the crosshair after it or its settings changed.
    void syncCrosshair();
    bool m_crosshairOn = false, m_crosshairDirty = true, m_crosshairCovered = false;
    std::string m_crosshairStyle = "cross";
    float m_crosshairSize = 14.0f, m_crosshairThickness = 2.0f;
    // The main window's views last placed (context pixels: x, y, w, h); 0 views = one crosshair in the middle.
    std::array<glm::vec4, kMaxViews> m_crosshairRects{};
    int m_crosshairViews = 0;
    bool m_crosshairSaid = false;
    float m_splitLinePx = 2.0f;
    std::set<std::string> m_languageFonts; // font files already loaded as fallback faces
    std::set<std::string> m_loadedFonts;   // game font faces loaded by loadFont
    std::set<std::string> m_worldFonts;    // CJK/Thai/Indic faces already loaded ("path#face")
    bool m_emojiLoaded = false;
    unsigned m_lateFiles = 0;              // khy::lateFilesArrived() when fonts were last loaded
    // Screen readers (docs/ACCESSIBILITY.md "Screen reader"): the UI's tree, sent to the platform
    // through AccessKit when the build has it; without a screen reader attached, focus changes are
    // spoken through Accessibility::announce.
    void syncAccessibility(bool force);
    // Carries out what the screen reader asked: focus, click, increment, decrement and so on.
    void doAccessActions();
    ui::AccessKitBridge m_access;
    ui::AccessTree m_accessTree;
    uint64_t m_spokenFocus = 0;
    int m_accessCountdown = 0;
    bool m_accessDirty = true;
    bool m_announcerIsBridge = false;
    bool m_ownsAnnouncer = false;
    int m_localeListener = 0;
    unsigned m_subtitleRevision = ~0u;
    int m_lastAnnouncedId = 0;
    float m_subtitleSize = 1.0f, m_subtitleBackground = 0.6f;
    float m_navHeld[4] = {}, m_navRepeat[4] = {};
    float m_dpRatio = 1.0f;
    float m_topEdgeDp = -1.0f; // setTopEdge
    uint64_t m_allocPrompts = 0, m_allocHooks = 0, m_allocUpdate = 0; // KHY_ALLOC_STATS: where renderUi allocates
    double m_msClasses = 0.0, m_msPrompts = 0.0, m_msHooks = 0.0, m_msUpdate = 0.0, m_msRender = 0.0, m_msUpdateMax = 0.0;
    uint32_t m_updateOver1 = 0, m_updateOver2 = 0; // frames whose RmlUi Update took over 1 ms and over 2 ms // KHY_ALLOC_STATS: where renderUi and renderOverlay spend their time (summed, ms)
    uint32_t m_allocFrames = 0;
    std::vector<std::pair<int, std::function<void()>>> m_beforeLayout; // addBeforeLayout
    int m_nextBeforeLayout = 1;
    float m_pixelsPerPoint = 1.0f; // see Window::pixelsPerPoint()
    // The context covers the screen's safe area (Application::uiSafeRect):
    // m_origin is its top-left in frame pixels, m_frameSize the whole frame.
    glm::vec2 m_origin{0.0f, 0.0f};
    glm::vec2 m_screen{0.0f, 0.0f}; // the screen the UI is laid out for (placeContext)
    glm::ivec2 m_wanted{1, 1};       // the context's size in pixels (placeContext)
    // Places the context in the safe area of the game's area; true when its size or dp ratio changed (layout needed).
    bool placeContext();
    glm::vec2 m_frameSize{0.0f, 0.0f};
    // renderUi() laid the context out this frame (its size, Context::Update).
    // renderOverlay() draws only then: a hidden UI module (KHY_HIDE_UI, the
    // editor's "hide panels") skips renderUi(), and drawing it anyway used a
    // frame size never set, a 0 x 0 viewport (VUID-VkViewport-width-01770).
    bool m_laidOut = false;

    // Panel dragging (the panel itself is State::draggingPanel): moving a
    // whole panel by its own title bar, not scrubbing a single control's
    // value. m_dragPanelStartOffset is the panel's
    // own absolute pixel position (queried once, at drag start, via
    // GetAbsoluteOffset() rather than trying to parse whatever units
    // its left/top happen to be set in) and m_dragStartMouse is the
    // mouse position at that same moment — every subsequent motion
    // event computes a pixel delta from these two and applies it,
    // rather than accumulating small per-frame deltas that could drift
    // from the true mouse offset over a long drag.
    glm::vec2 m_dragPanelStartOffset{0.0f, 0.0f};
    glm::vec2 m_dragStartMouse{0.0f, 0.0f};
};

} // namespace khy
