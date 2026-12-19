#pragma once

#include "khy/AudioMixer.h"
#include "khy/Module.h"
#include "khy/ui/Element.h"

#include <glm/glm.hpp>
#include <string>
#include <unordered_map>
#include <vector>


namespace khy {

class AudioModule;

// Sound made visible, for deaf and hard-of-hearing players (docs/AUDIO.md
// "Accessibility"). Every playing sound becomes a mark on a ring around
// the screen centre, in the direction it comes from (top = ahead), sized
// by loudness, coloured by category, drawn hollow when it comes through a
// wall; optional captions name the material ("Metal impact"). Sounds with
// no position (UI, music) are captioned at the bottom.
//
// Everything is the player's to tune: on/off, size, opacity, which
// categories show, their colours, how quiet a sound may be and still
// show, captions. Saved to a JSON file (default accessibility.json).
//
// A separate module from AudioModule on purpose: its overlay has to stay
// on when engine panels are hidden, and a game can swap it for its own.
// The overlay is RmlUi (needs a UiModule), drawn in frameStart: it shows
// with the ImGui developer panels hidden, in shipping builds, and whatever
// setUiVisible says (that hides only the settings window). The settings
// window itself is still ImGui ("Customize..." in the Audio panel).
class SoundVisualizerModule : public Module {
public:
    struct Settings {
        bool enabled = false;                    // opt-in; games can turn it on by default
        float ringScale = 0.40f;                 // ring radius, fraction of the smaller screen side
        float markScale = 1.0f;                  // mark size, x (0.25..4)
        float opacity = 0.85f;                   // of the marks and captions
        float minLoudness = 0.02f;               // quieter sounds get no mark (0..1)
        bool captions = true;                    // names beside the marks and at the bottom
        float holdSeconds = 0.8f;                // how long a mark stays after the sound
        // Which categories of sound are shown.
        bool showCategory[size_t(SoundCategory::Count)] = {true, true, true, true, true, true, true};
        // The colour of each category.
        glm::vec3 color[size_t(SoundCategory::Count)] = {
            {1.00f, 0.75f, 0.20f},  // Impact: amber
            {0.60f, 0.85f, 1.00f},  // Footstep: light blue
            {0.40f, 1.00f, 0.50f},  // Voice: green
            {0.75f, 0.75f, 0.75f},  // Ambient: grey
            {0.90f, 0.90f, 1.00f},  // UI
            {0.85f, 0.55f, 1.00f},  // Music: violet
            {1.00f, 0.25f, 0.25f},  // Alert: red
        };
    };

    // Settings are read from and saved to `settingsPath`.
    explicit SoundVisualizerModule(std::string settingsPath = "accessibility.json");
    const char* name() const override { return "SoundVisualizer"; }
    bool drawsOnGlTier() const override { return true; } // an ImGui panel
    std::vector<ModuleDependency> dependencies() const override; // AudioModule and UiModule, both optional
    void init(Application& app) override;                 // finds AudioModule, load()s the settings
    void frameStart(const UpdateContext& ctx) override;    // draws (or clears) the ring overlay
    void renderUi() override;                              // the ImGui settings window while showPanel
    void shutdown() override;                              // closes the overlay document

    Settings settings;      // the player's choices (load/save)
    bool showPanel = false; // the settings window is open

    // Reads the settings from a file.
    bool load(); // false: no file or a bad one (logged); the defaults stay
    // Saves the settings to a file.
    bool save() const; // false is logged

    // Where a sound at `azimuth` lands on the ring (screen pixels): exposed
    // for tests; 0 = straight up, +pi/2 = right.
    static glm::vec2 ringPoint(float azimuth, glm::vec2 center, float radius);
    // The caption a sound with no place (UI, music) gets at the bottom of
    // the screen: "Metal Impact", or the category alone for the default
    // material ("Music", not "Default Music"). Empty for the mood's own
    // ambience loop (`moodBed`, AudioModule::ambienceVoice): it is the air
    // of the place and never stops, so a caption for it would never leave
    // the screen (task 128c: "[Default Ambient]" floated over the editor).
    static std::string bottomCaption(const ActiveSound& s, const std::string& materialName, uint32_t moodBed);
    // A material's name as a caption shows it: empty for the default
    // material (id 0, or a table entry named "Default"), which says nothing
    // about the sound.
    static std::string captionMaterial(uint32_t material, const std::string& name);
    // The caption beside a mark on the ring: the materials heard from that
    // direction and the category, "Wood + Stone Impact", "(muffled)" when
    // every one of them came through a wall. The caller leaves the default
    // material out of `materials`, so a plain hit reads "Impact", not
    // "Default Impact" (task 152).
    static std::string ringCaption(const std::vector<std::string>& materials, SoundCategory category, bool muffled);

private:
    void drawOverlay(float dt); // the marks and captions for this frame
    bool makeDocument();        // the overlay document, once (false without a running UiModule, logged once)
    ui::Element pooled(std::vector<ui::Element>& pool, size_t index, const char* cls); // pool[index], made with class `cls` if new
    void drawPanel();           // the ImGui settings window

    Application* m_app = nullptr;    // set in init()
    AudioModule* m_audio = nullptr;  // the sounds to show (null: nothing to show)
    struct Mark { ActiveSound sound; float level = 0.0f; }; // a sound held on screen; level fades after it stops
    std::unordered_map<uint32_t, Mark> m_marks; // by the sound's id
    std::string m_path;              // the settings file
    ui::Document m_doc = nullptr;    // the overlay
    ui::Element m_marksEl = nullptr; // the marks' parent
    ui::Element m_bottomEl = nullptr; // the bottom caption line
    std::vector<ui::Element> m_bars, m_captionEls; // reused every frame; extras hidden
    size_t m_barsShown = 0, m_captionsShown = 0; // how many of each were shown last frame
    std::string m_bottomShown;       // the bottom caption last written
    bool m_noUiLogged = false;       // the "needs a UiModule" warning was given
};

} // namespace khy
