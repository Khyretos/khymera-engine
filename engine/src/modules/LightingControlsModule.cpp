#include "khy/modules/LightingControlsModule.h"
#include "khy/Text.h"
#include "khy/Application.h"
#include "khy/modules/UiModule.h"
#include "khy/Log.h"


#include <stdexcept>
#include <cstdlib>

namespace khy {

namespace {

// Same absolute-positioning convention already proven working
// throughout every other RML document in this engine (RmlUiShowcaseModule,
// MarketplaceUiModule) -- positioned where UiModule's old test boxes
// used to sit, so every demo that already had screen space reserved
// there keeps looking the same shape, just with real content now.
const char* kLightingControlsRml = R"(
<rml>
<head>
    <title>Lighting Controls</title>
    <style>
        // pointer-events: none on body specifically -- a real,
        // significant bug this fixes, found by direct diagnostic
        // logging, not assumed: every RmlUi document's <body> covers
        // the FULL viewport for hit-testing by default, regardless of
        // where its own visible content actually sits. With several
        // of this engine's UI panels each living in their own
        // document, shown simultaneously side by side on one screen,
        // the most-recently-shown document's own full-screen,
        // invisible body sat on top in z-order and silently absorbed
        // every click across the *entire* screen -- including areas
        // far outside its own visible panel, over completely different
        // panels' content. That's a real, direct explanation for
        // multiple real, reported symptoms at once: sliders that
        // never responded to drag, panels that couldn't be dragged
        // by their title bar, clicks that seemed to land on nothing.
        // pointer-events: none here lets clicks pass straight through
        // the invisible parts of this document's body to whatever's
        // actually underneath; .panel below opts back into normal
        // hit-testing explicitly, since it's the one real, visible
        // thing in this document that should still receive clicks.
        body { color: #ffffff; font-family: Noto Sans; pointer-events: none; }
        .panel { position: absolute; left: 40dp; top: 500dp; width: 740dp; max-width: 92%; background-color: #1a1d2e; padding: 14dp; pointer-events: auto; }
        .panel h1 { display: block; font-size: 18dp; color: #a0c8ff; margin-bottom: 8dp; font-family: Noto Sans; }
        .row { display: block; margin-top: 8dp; }
        .row span { display: inline-block; width: 160dp; font-family: Noto Sans; }
        input.range { width: 300dp; height: 18dp; vertical-align: -4dp; }
        input.range slidertrack { display: block; width: 300dp; height: 12dp; margin-top: 3dp; background-color: #333344; border: 1dp #666677; }
        input.range sliderbar { display: block; width: 16dp; height: 16dp; margin-top: -3dp; background-color: #4a7ac9; border: 1dp #6a9aee; }
        input.range sliderbar:hover { background-color: #5a8ad9; }
        button { display: inline-block; background-color: #333344; color: #ffffff; padding: 6dp 14dp; border: 1dp #666677; margin-top: 10dp; margin-right: 8dp; font-family: Noto Sans; }
        button:hover { background-color: #4a7ac9; }
    </style>
</head>
<body style="width:100%; height:100%; pointer-events:none;">
    <div id="lighting-controls-panel" class="panel">
        <h1 class="draggable-handle">Lighting Controls -- real khy::Lighting state, changed live</h1>
        <div class="row"><span>Ambient</span><input id="ambient" type="range" min="0" max="1" step="0.01" value="0.15"/></div>
        <div class="row"><span>Key light intensity</span><input id="key-intensity" type="range" min="0" max="3" step="0.05" value="1.0"/></div>
        <div class="row"><span>Fill light intensity</span><input id="fill-intensity" type="range" min="0" max="2" step="0.05" value="0.0"/></div>
        <button id="preset-warm">Warm key + cool fill</button>
        <button id="preset-dramatic">Dramatic (low ambient)</button>
        <button id="preset-flat">Flat (bright ambient)</button>
        <button id="preset-reset">Reset to default</button>
    </div>
</body>
</rml>
)";

float readSliderValue(ui::Element element, float fallback) {
    if (!element) return fallback;
    try {
        return std::stof(element.value());
    } catch (...) {
        return fallback;
    }
}

// A preset button: button clicks dispatch through the UI's normal event path, so this needs none of the click-position handling
// UiModule applies specifically to input.range.
void applyPreset(Application& app, ui::Document doc, const std::string& id) {
    Lighting& lighting = app.lighting();
    auto setSlider = [doc](const char* elementId, float value) { doc.find(elementId).setValue(khy::floatText(double(value))); };

    if (id == "preset-warm") {
        lighting.ambientColor = glm::vec3(0.15f, 0.15f, 0.15f);
        lighting.lights[0].color = glm::vec3(1.0f, 0.85f, 0.65f);
        lighting.lights[0].intensity = 1.0f;
        lighting.lights[1].enabled = true;
        lighting.lights[1].isDirectional = true;
        lighting.lights[1].direction = glm::normalize(glm::vec3(0.6f, -0.3f, 0.5f));
        lighting.lights[1].color = glm::vec3(0.55f, 0.65f, 0.85f);
        lighting.lights[1].intensity = 0.4f;
        setSlider("ambient", lighting.ambientColor.x);
        setSlider("key-intensity", lighting.lights[0].intensity);
        setSlider("fill-intensity", lighting.lights[1].intensity);
    } else if (id == "preset-dramatic") {
        lighting.ambientColor = glm::vec3(0.03f, 0.03f, 0.05f);
        lighting.lights[0].intensity = 1.6f;
        lighting.lights[1].enabled = false;
        setSlider("ambient", lighting.ambientColor.x);
        setSlider("key-intensity", lighting.lights[0].intensity);
        setSlider("fill-intensity", 0.0f);
    } else if (id == "preset-flat") {
        lighting.ambientColor = glm::vec3(0.6f, 0.6f, 0.6f);
        lighting.lights[0].intensity = 0.5f;
        lighting.lights[1].enabled = false;
        setSlider("ambient", lighting.ambientColor.x);
        setSlider("key-intensity", lighting.lights[0].intensity);
        setSlider("fill-intensity", 0.0f);
    } else if (id == "preset-reset") {
        const Lighting::WaterLook water = lighting.water; // the player's setting, not a look
        lighting = Lighting{}; // real default-constructed state, not hand-copied duplicate values
        lighting.water = water;
        lighting.lights[1].enabled = false;
        setSlider("ambient", lighting.ambientColor.x);
        setSlider("key-intensity", lighting.lights[0].intensity);
        setSlider("fill-intensity", 0.0f);
    }
}

} // namespace

LightingControlsModule::~LightingControlsModule() = default;

LightingControlsModule::LightingControlsModule(float left, float top) : m_left(left), m_top(top) {}

void LightingControlsModule::init(Application& app) {
    m_app = &app;
    UiModule* ui = app.getModule<UiModule>();
    if (!ui || !ui->running()) {
        throw std::runtime_error("LightingControlsModule requires khy::UiModule to be added and initialised first");
    }

    m_document = ui->loadText(kLightingControlsRml, "lighting_controls");
    if (!m_document) {
        throw std::runtime_error("LightingControlsModule: the panel's markup failed to load");
    }
    m_document.show(true);

    // Real repositioning via SetProperty, not baked into the RML/RCSS
    // string — lets more than one instance of this kind of content
    // module share a screen at different positions instead of always
    // landing at the same hardcoded spot.
    //
    // Percentages now, not pixels -- see MaterialGridModule.cpp's own
    // identical comment for the full account of the real, reported
    // bug this fixes (fixed-pixel positioning meant panels went
    // partly or entirely off-screen at any window size other than
    // 1600x900, confirmed by actually resizing the window). m_left/
    // m_top stay pixel values in this class's own public constructor
    // API; converted to a percentage of the 1600x900 reference design
    // size here, the one point they're actually applied.
    if (ui::Element panel = m_document.find("lighting-controls-panel")) {
        panel.setProperty("left", khy::floatText(double(m_left / 1600.0f * 100.0f)) + "%");
        panel.setProperty("top", khy::floatText(double(m_top / 900.0f * 100.0f)) + "%");
    }

    for (const char* buttonId : { "preset-warm", "preset-dramatic", "preset-flat", "preset-reset" }) {
        const std::string id = buttonId;
        m_document.find(id).listen("click", [this, id](const ui::ElementEvent&) { applyPreset(*m_app, m_document, id); });
    }
}

void LightingControlsModule::update(const UpdateContext& /*ctx*/) {
    if (!m_document || !m_app) return;

    // Polled once per frame rather than driven by RmlUi's own Change
    // event -- see the class comment for why this deliberate
    // simplicity is the right call for the small number of values
    // here.
    float ambient = readSliderValue(m_document.find("ambient"), m_lastAmbient);
    float keyIntensity = readSliderValue(m_document.find("key-intensity"), m_lastKeyIntensity);
    float fillIntensity = readSliderValue(m_document.find("fill-intensity"), m_lastFillIntensity);

    if (ambient != m_lastAmbient) {
        m_app->lighting().ambientColor = glm::vec3(ambient);
        m_lastAmbient = ambient;
    }
    if (keyIntensity != m_lastKeyIntensity) {
        m_app->lighting().lights[0].intensity = keyIntensity;
        m_lastKeyIntensity = keyIntensity;
    }
    if (fillIntensity != m_lastFillIntensity) {
        m_app->lighting().lights[1].enabled = (fillIntensity > 0.0f);
        m_app->lighting().lights[1].isDirectional = true;
        if (m_app->lighting().lights[1].intensity <= 0.0f) {
            // First time fill gets turned on from a slider (rather than
            // a preset button, which sets a real direction/color of its
            // own) -- give it a sensible default direction/color so
            // it's not just a same-angle duplicate of the key light.
            m_app->lighting().lights[1].direction = glm::normalize(glm::vec3(0.6f, -0.3f, 0.5f));
            m_app->lighting().lights[1].color = glm::vec3(0.55f, 0.65f, 0.85f);
        }
        m_app->lighting().lights[1].intensity = fillIntensity;
        m_lastFillIntensity = fillIntensity;
    }
}

void LightingControlsModule::shutdown() {
    m_document.close(); // the preset buttons' listeners go with it
}

} // namespace khy
