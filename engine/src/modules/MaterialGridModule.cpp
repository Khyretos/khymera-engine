#include "khy/modules/MaterialGridModule.h"
#include "khy/Text.h"

#if KHY_ENABLE_FEMFX

#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/modules/UiModule.h"
#include "khy/modules/PhysicsModule.h"


#include <stdexcept>
#include <vector>
#include <string>

namespace khy {

namespace {

struct MaterialPreset {
    const char* id;
    const char* label;
    const char* swatchColor;
    Material material;
};

// Real, differentiated values, not five copies of the same numbers with
// different names -- each chosen to match Material.h's own documented
// intent (wood bends, glass is brittle and snaps near its yield point,
// rubber barely breaks at all).
const MaterialPreset kPresets[] = {
    // textureId values match khy::PhysicsModule's own material texture
    // library generation order exactly (0=Wood, 1=Stone, 2=Iron,
    // 3=Rubber, 4=Glass) -- see that class's own init() comment.
    //
    // fractureStressThreshold/plasticYieldThreshold values below were
    // retuned a second time, against real, measured data this time --
    // not scaled by a stiffness-based formula the way the first
    // retuning was. That first pass (see git history) fixed the
    // original values being unreachably high, but its own "scale
    // linearly with stiffness" assumption turned out backwards from
    // reality in a real test: Rubber (a supposedly tough, high
    // threshold) shattered under the same impact Iron (a supposedly
    // tougher, even higher threshold) survived intact.
    //
    // Root-caused properly this time by reading FEMFX's own source
    // (FEMFXUpdateTetState.cpp): stress there is computed as
    // `stiffness_matrix * displacement`, not stiffness alone -- and a
    // real, temporary diagnostic added directly to that same file
    // (logging updatedState.maxStressEigenvalue right before the
    // fracture check, since FEMFX exposes no public API for this
    // value) measured the ACTUAL stress each material produces under
    // this project's own standard "Spawn fracturable cube" impact.
    // Real numbers, not estimates:
    //   Rubber (stiffness 1e5):  stress ranged ~1,200  to ~8,450
    //   Wood   (stiffness 1e7):  stress ranged ~1,483  to ~22,485
    //   Stone  (stiffness 3e7):  stress ranged ~2,386  to ~52,794
    //   Glass  (stiffness 7e7):  stress ranged ~4,719  to ~36,640
    //   Iron   (stiffness 2e8):  stress ranged ~6,690  to ~314,820
    // Stress genuinely does trend upward with stiffness across this
    // real data (confirming the underlying physics), but the ranges
    // overlap substantially -- a single "stiffness x constant" formula
    // was never going to place every material's threshold correctly
    // relative to its own real range, which is exactly why the first
    // retuning still got the Rubber/Iron ordering backwards. These
    // values are chosen relative to each material's own measured
    // range instead: Glass and Stone sit near the low end of their own
    // range (so they reliably fracture under a real impact), Wood
    // sits mid-range, Iron sits high in its own range (so it mostly
    // just dents instead of shattering), and Rubber sits above its own
    // observed maximum entirely (so it never fractures under this
    // demo's own real impacts, only bounces).
    { "wood",   "Wood",   "#8a5a2b", []{ Material m; m.density=600.0f;  m.stiffness=1.0e7f; m.poissonsRatio=0.30f; m.fractureStressThreshold=8000.0f;   m.plasticYieldThreshold=6000.0f;   m.plasticCreep=0.3f; m.metallic=0.0f; m.roughness=0.75f; m.textureId=0; return m; }() },
    { "stone",  "Stone",  "#7a7a7a", []{ Material m; m.density=2500.0f; m.stiffness=3.0e7f; m.poissonsRatio=0.25f; m.fractureStressThreshold=4000.0f;   m.plasticYieldThreshold=3000.0f;   m.plasticCreep=0.1f; m.metallic=0.0f; m.roughness=0.9f; m.textureId=1; return m; }() },
    { "iron",   "Iron",   "#b0b8c0", []{ Material m; m.density=7870.0f; m.stiffness=2.0e8f; m.poissonsRatio=0.30f; m.fractureStressThreshold=150000.0f; m.plasticYieldThreshold=100000.0f; m.plasticCreep=0.2f; m.metallic=0.9f; m.roughness=0.35f; m.textureId=2; return m; }() },
    { "rubber", "Rubber", "#2b2b2b", []{ Material m; m.density=1200.0f; m.stiffness=1.0e5f; m.poissonsRatio=0.45f; m.fractureStressThreshold=1000000.0f; m.plasticYieldThreshold=700000.0f; m.plasticCreep=0.05f; m.metallic=0.0f; m.roughness=0.95f; m.textureId=3; return m; }() },
    { "glass",  "Glass",  "#bfe3f0", []{ Material m; m.density=2500.0f; m.stiffness=7.0e7f; m.poissonsRatio=0.22f; m.fractureStressThreshold=2000.0f;   m.plasticYieldThreshold=1800.0f;   m.plasticCreep=0.02f; m.metallic=0.0f; m.roughness=0.05f; m.textureId=4; return m; }() },
};
constexpr int kNumPresets = sizeof(kPresets) / sizeof(kPresets[0]);

const char* kMaterialGridRml = R"(
<rml>
<head>
    <title>Material Grid</title>
    <style>
        // pointer-events: none on body -- see LightingControlsModule's
        // own comment for the full account of the real, multi-symptom
        // bug this fixes (every document's body covering the full
        // viewport for hit-testing, most-recently-shown one absorbing
        // clicks meant for panels behind/below it).
        body { color: #ffffff; font-family: Noto Sans; pointer-events: none; }
        /* Narrower than this module's first version (740px -> 440px,
           cards 110px -> 78px) — the original width assumed this panel
           had the full bottom row to itself, which was true in
           the physics bench but not once khy_demo (see docs/HISTORY.md "Complete
           khy_demo showcase") needed to fit this beside
           LightingControlsModule's own panel on the same screen. */
        .gridpanel { position: absolute; left: 40dp; top: 500dp; width: 460dp; max-width: 92%; background-color: #1a1d2e; padding: 14dp; pointer-events: auto; }
        .gridpanel h1 { display: block; font-size: 15dp; color: #a0c8ff; margin-bottom: 10dp; font-family: Noto Sans; }
        .card { display: inline-block; width: 70dp; height: 118dp; margin-right: 6dp; background-color: #262636; border: 2dp #333344; padding: 4dp; text-align: center; }
        .card:hover { border: 2dp #6a9aee; background-color: #2d2d42; }
        .card.selected { border: 2dp #4a7ac9; background-color: #2a3a5a; }
        .swatch { display: block; width: 44dp; height: 44dp; margin-left: auto; margin-right: auto; margin-bottom: 5dp; border: 1dp #00000080; }
        .cardlabel { display: block; font-size: 12dp; color: #ffffff; font-family: Noto Sans; }
        .cardstat { display: block; font-size: 10dp; color: #9aa0c0; font-family: Noto Sans; }
        .hint { display: block; margin-top: 10dp; font-size: 12dp; color: #7fd8a0; font-family: Noto Sans; }
    </style>
</head>
<body style="width:100%; height:100%; pointer-events:none;">
    <div id="material-grid-panel" class="gridpanel">
        <h1 class="draggable-handle">Material Grid -- select what "Spawn tetrahedron" spawns next</h1>
        <div id="card-wood" class="card selected">
            <div class="swatch" style="background-color:#8a5a2b;"/>
            <p class="cardlabel">Wood</p>
            <p class="cardstat">density 6.0e+02</p>
            <p class="cardstat">stiff 1.0e+07</p>
        </div>
        <div id="card-stone" class="card">
            <div class="swatch" style="background-color:#7a7a7a;"/>
            <p class="cardlabel">Stone</p>
            <p class="cardstat">density 2.5e+03</p>
            <p class="cardstat">stiff 3.0e+07</p>
        </div>
        <div id="card-iron" class="card">
            <div class="swatch" style="background-color:#b0b8c0;"/>
            <p class="cardlabel">Iron</p>
            <p class="cardstat">density 7.9e+03</p>
            <p class="cardstat">stiff 2.0e+08</p>
        </div>
        <div id="card-rubber" class="card">
            <div class="swatch" style="background-color:#2b2b2b;"/>
            <p class="cardlabel">Rubber</p>
            <p class="cardstat">density 1.2e+03</p>
            <p class="cardstat">stiff 1.0e+05</p>
        </div>
        <div id="card-glass" class="card">
            <div class="swatch" style="background-color:#bfe3f0;"/>
            <p class="cardlabel">Glass</p>
            <p class="cardstat">density 2.5e+03</p>
            <p class="cardstat">stiff 7.0e+07</p>
        </div>
        <p class="hint" id="selection-hint">Selected: Wood</p>
    </div>
</body>
</rml>
)";

} // namespace

// A click on a card, same pattern as
// LightingControlsModule's preset buttons -- button/div clicks
// already dispatch correctly through RmlUi's normal event path (unlike
// input.range, see UiModule.cpp's own comment on that real, separately
// diagnosed quirk), so no click-position workaround is needed here.
namespace {

// A card was clicked (the listener sits on the card, so a click on its swatch or label counts too): pick its material and mark it.
void pickCard(Application& app, ui::Document document, int i) {
    PhysicsModule* physics = app.getModule<PhysicsModule>();
    if (physics) {
        physics->selectedMaterial() = kPresets[i].material;
    }

    // Real visual selection state, not just internal data --
    // toggle the "selected" class off every card, on for the
    // one actually clicked, matching a real inventory grid's
    // own feedback rather than a silent state change.
    for (int j = 0; j < kNumPresets; ++j) {
        std::string otherCardId = std::string("card-") + kPresets[j].id;
        if (ui::Element card = document.find(otherCardId)) {
            card.setClass("selected", j == i);
        }
    }
    if (ui::Element hint = document.find("selection-hint")) {
        hint.setMarkup(std::string("Selected: ") + kPresets[i].label);
    }
}

} // namespace

MaterialGridModule::~MaterialGridModule() = default;

MaterialGridModule::MaterialGridModule(float left, float top) : m_left(left), m_top(top) {}

void MaterialGridModule::init(Application& app) {
    m_app = &app;
    UiModule* ui = app.getModule<UiModule>();
    if (!ui || !ui->running()) {
        throw std::runtime_error("MaterialGridModule requires khy::UiModule to be added and initialised first");
    }
    if (!app.getModule<PhysicsModule>()) {
        throw std::runtime_error("MaterialGridModule requires khy::PhysicsModule to be added and initialised first");
    }

    m_document = ui->loadText(kMaterialGridRml, "material_grid");
    if (!m_document) {
        throw std::runtime_error("MaterialGridModule: the grid's markup failed to load");
    }
    m_document.show(true);

    // See LightingControlsModule.cpp's own identical comment on this
    // same pattern — real repositioning via SetProperty, not baked
    // into the RML/RCSS string.
    //
    // Percentages now, not pixels -- a real, reported bug this fixes:
    // fixed-pixel left/top meant every panel stayed at the exact same
    // ABSOLUTE screen position regardless of the actual window size,
    // so shrinking the window (or running at any resolution other
    // than the 1600x900 this was designed against) pushed panels
    // partly or entirely off-screen instead of scaling with it —
    // confirmed directly by actually resizing the window and taking a
    // real screenshot, not assumed from the RCSS alone. m_left/m_top
    // stay pixel values in this class's own public constructor API
    // (unchanged, so no call site needs to change) but get converted
    // to a percentage of the 1600x900 reference design size here, at
    // the one point they're actually applied — RmlUi resolves
    // percentage left/top against its containing block's own current
    // size, so this now genuinely scales with whatever the window
    // actually is.
    if (ui::Element panel = m_document.find("material-grid-panel")) {
        panel.setProperty("left", khy::floatText(double(m_left / 1600.0f * 100.0f)) + "%");
        panel.setProperty("top", khy::floatText(double(m_top / 900.0f * 100.0f)) + "%");
        khy::log::get(name())->info("MaterialGrid panel repositioned to left={} top={}", m_left, m_top);
    } else {
        khy::log::get(name())->warn("MaterialGrid: could not find element 'material-grid-panel' to reposition");
    }

    // Wood is the grid's own default-selected card -- set explicitly
    // here too, not left to coincidence, so this module's own default
    // and PhysicsModule's actual state are guaranteed to agree.
    if (PhysicsModule* physics = app.getModule<PhysicsModule>()) {
        physics->selectedMaterial() = kPresets[0].material;
    }

    for (int i = 0; i < kNumPresets; ++i)
        m_document.find(std::string("card-") + kPresets[i].id).listen("click", [this, i](const ui::ElementEvent&) { pickCard(*m_app, m_document, i); });
}

void MaterialGridModule::shutdown() {
    m_document.close(); // the cards' listeners go with it (they belong to the UI, BUG-025 can't happen)
}

int MaterialGridModule::presetCount() { return kNumPresets; }

const char* MaterialGridModule::presetLabel(int index) { return index >= 0 && index < kNumPresets ? kPresets[index].label : ""; }

Material MaterialGridModule::presetMaterial(int index) { return index >= 0 && index < kNumPresets ? kPresets[index].material : Material{}; }

} // namespace khy

#endif // KHY_ENABLE_FEMFX
