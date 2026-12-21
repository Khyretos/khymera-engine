// Credit: see khy/LightProbes.h.
// The Lighting panel's Lights and Bounce light views (phase 3, docs/EDITOR.md
// "The Lights view" and "The Bounce light view").
//
// Lights: every light in the scene in one table (the mood's sun and fill,
// the lamps scripts placed, the ones the game's code made), where each comes
// from, its colour as the screen shows it, how strong, how far it reaches,
// whether it casts shadows and how much it lights the spot the camera is at,
// with what the engine has room for (16 key lights, the many lights, four
// point shadows). A row picks the light (the inspector and the handles take
// it); a light can be switched off, or shown alone.
//
// Bounce light: the light that comes back off things. Screen-space GI (what
// is on screen lights its neighbours), the light probes (a grid baked
// through the level, kept live, or relit every frame: instant bounce) and
// the light portals (windows that let the sky into a room). The probes and
// portals are drawn in the scene view while this view shows.
#include "khy/Isolation.h"
#include "khy/modules/EditorModule.h"

#include "EditorLookRows.h"
#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/ColorLut.h"
#include "khy/EditorIcons.h"
#include "khy/EditorIconsNerd.h"
#include "khy/EditorLook.h"
#include "khy/EditorUi.h"
#include "khy/EditorView.h"
#include "khy/LightPortals.h"
#include "khy/LightProbes.h"
#include "khy/LightmapPlaces.h"
#include "khy/Mood.h"
#include "khy/ScreenGi.h"
#include "khy/ScriptClock.h"
#include "khy/ToneMap.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ScriptModule.h"

#include <glm/glm.hpp>
#include "khy/Gui.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
namespace tbf = ui::icons::tbf;
namespace nf = ui::icons::nf;
using namespace look_rows;

struct LightsViewState {
    int sort = 0;               // 0: by slot; 1: what lights the camera's spot most first
    bool showRanges = true;     // the picked lamp's reach in the scene view
    bool showProbes = true;     // the probes in the scene view (Bounce light view)
    bool showPortals = true;
    int solo = -1;              // the light shown alone (its slot), -1 none
    std::vector<uint8_t> soloWas; // who was on before
    ProbeBakeSettings bake;
    bool bakeSet = false;       // `bake` taken from the grid there is
    float keep = 0.85f, budget = 2.0f;
    bool instant = false;
    char saveName[64] = "level";
    ScreenGiSettings giStart;
    bool giDragging = false;
    float leakStart = 0.15f;
};

namespace {

Light* slotLight(Application& app, int slot) {
    Lighting& l = app.lighting();
    if (slot < 0) return nullptr;
    if (slot < Lighting::kMaxLights) return &l.lights[size_t(slot)];
    const size_t i = size_t(slot - Lighting::kMaxLights);
    return i < l.manyLights.size() ? &l.manyLights[i] : nullptr;
}

float luminance(const glm::vec3& c) { return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b; }

// One row of the table.
struct Row {
    int slot = 0;
    std::string name, from, fromWhy;
    bool sun = false, fill = false, script = false;
    float here = 0.0f; // how much it lights the camera's spot (relative units)
};

} // namespace

LightsViewState& EditorModule::lightsView() const {
    if (!m_lightsView) m_lightsView = std::make_shared<LightsViewState>();
    return *m_lightsView;
}

void EditorModule::pickInScene(int kind, uint32_t id) {
    for (const Item& it : frameItems())
        if (int(it.kind) == kind && it.id == id) {
            m_selected = it;
            m_hasSelection = true;
            m_inspectorFor = InspectorFor::Scene;
            return;
        }
}

// ---------------------------------------------------------------- lights

void EditorModule::lightsPanel() {
    LightsViewState& c = lightsView();
    Application* app = m_app;
    Lighting& l = app->lighting();
    const float fs = gui::fontSize();
    const Mood& mood = app->mood();
    const bool hasMood = !mood.name.empty();
    ScriptModule* scripts = app->getModule<ScriptModule>();
    const bool clockOn = scripts && scripts->clock() && scripts->clock()->active();
    const glm::vec3 eye = app->camera().position;
    const PostParams post = makePostParams(l.toneMapper, l.exposure, l.grade);

    // The rows: every key light that is on or was placed, every many light that is on.
    std::vector<Row> rows;
    float brightest = 0.0f;
    int keyUsed = 0, shadowsUsed = 0;
    for (int s = 0; s < Lighting::kMaxLights; ++s) {
        const Light& li = l.lights[size_t(s)];
        const std::string key = scripts ? scripts->lightKey(s) : std::string();
        const bool moodSlot = hasMood && s < 2 && li.isDirectional;
        const bool wasOn = c.solo >= 0 && size_t(s) < c.soloWas.size() && c.soloWas[size_t(s)] != 0; // off only while one shows alone
        if (!li.enabled && key.empty() && !moodSlot && !wasOn) continue;
        if (li.enabled) ++keyUsed;
        if (li.castsPointShadow()) ++shadowsUsed;
        Row r;
        r.slot = s;
        r.script = !key.empty();
        if (s == 0 && li.isDirectional) {
            r.sun = true;
            r.name = "Sun";
            r.from = clockOn ? "the clock" : hasMood ? "the mood" : "the game's code";
            r.fromWhy = clockOn ? "The day/night clock moves it now (Lighting > Mood, the day strip)." : hasMood ? "Saved with the mood." : "Set by the game's code.";
        } else if (s == 1 && li.isDirectional && hasMood) {
            r.fill = true;
            r.name = "Fill";
            r.from = "the mood";
            r.fromWhy = "The mood's fill light, from the other side: saved with the mood.";
        } else {
            r.name = (li.isDirectional ? "Directional " : "Light ") + std::to_string(s);
            r.from = key.empty() ? "the game's code" : key;
            r.fromWhy = key.empty() ? "Made by the game's code: changes are live only." : "Placed by a script (light.point): Save keeps its position, colour, strength and range.";
        }
        r.here = li.enabled ? luminance(li.color) * li.intensity * li.falloffAt(eye) : 0.0f;
        brightest = std::max(brightest, r.here);
        rows.push_back(r);
    }
    int manyOn = 0;
    for (size_t i = 0; i < l.manyLights.size(); ++i) {
        const Light& li = l.manyLights[i];
        const bool wasOn = c.solo >= 0 && Lighting::kMaxLights + i < c.soloWas.size() && c.soloWas[Lighting::kMaxLights + i] != 0;
        if (!li.enabled && !wasOn) continue;
        if (li.enabled) ++manyOn;
        Row r;
        r.slot = Lighting::kMaxLights + int(i);
        const std::string key = scripts ? scripts->lightKey(r.slot) : std::string();
        r.script = !key.empty();
        r.name = "Lamp " + std::to_string(i);
        r.from = key.empty() ? "the game's code" : key;
        r.fromWhy = key.empty() ? "One of the many lights, made by the game's code." : "A script's lamp that went to the many lights (the 16 key slots were full).";
        r.here = luminance(li.color) * li.intensity * li.falloffAt(eye);
        brightest = std::max(brightest, r.here);
        rows.push_back(r);
    }
    if (c.sort == 1) std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.here > b.here; });

    // The budget line: what the engine has room for.
    auto meter = [&](ui::Icon icon, const char* text, int used, int most, const char* what, const char* why) {
        ui::icon(icon, ui::colour(used >= most ? ui::Colour::Warn : ui::Colour::Orange));
        gui::sameLine();
        gui::text("%s %d of %d", text, used, most);
        ui::explain(what, why);
        gui::sameLine();
        const glm::vec2 at = gui::cursorScreenPos();
        const float w = fs * 3.5f, hgt = fs * 0.4f, y = at.y + (gui::textLineHeight() - hgt) * 0.5f;
        gui::DrawList dl = gui::windowDrawList();
        dl.addRectFilled(glm::vec2(at.x, y), glm::vec2(at.x + w, y + hgt), ui::colour(ui::Colour::Night), 2.0f);
        dl.addRectFilled(glm::vec2(at.x, y), glm::vec2(at.x + w * std::clamp(float(used) / float(std::max(most, 1)), 0.0f, 1.0f), y + hgt),
                          ui::colour(used >= most ? ui::Colour::Warn : ui::Colour::Violet), 2.0f);
        gui::dummy(glm::vec2(w, gui::textLineHeight()));
        gui::sameLine(0.0f, fs * 1.2f);
    };
    meter(tb::Bulb, "Key lights", keyUsed, Lighting::kMaxLights, "Key lights",
          "Every lit pixel looks at each of the 16 (skipping ones off or out of range): the sun, the fill and the lamps that matter. A script's lamp "
          "goes to the many lights once they are full.");
    meter(tb::Sparkles, "Many", manyOn, int(Lighting::kMaxManyLights), "Many lights",
          "Point lights past the 16, sorted into clusters on the GPU so each pixel only looks at the few near it: street lamps, candles, a town at night. "
          "No shadows.");
    meter(tb::Eye, "Lamp shadows", shadowsUsed, int(ShadowMap::kMaxPointShadows), "Lamp shadows",
          "Lamps that cast shadows, the first four that ask: six extra shadow passes for a point light, only the faces its cone "
          "reaches for a spot (one for a lamp pointing down with a cone under 43 degrees).");
    gui::textDisabled("%d shadow passes", l.shadowFacesDrawn()); // G837 step 2: what the lamps' shadows cost a frame

    // The table's toolbar: sort, the reach in the scene view, a light alone.
    {
        gui::textDisabled("Sort");
        gui::sameLine();
        gui::setNextItemWidth(fs * 11.0f);
        const char* sorts[] = { "In slot order", "Brightest here first" };
        gui::combo("##lightsort", &c.sort, sorts, 2);
        ui::explain("Sort", "Brightest here first: by how much each lights the spot the camera is at, to find which lights matter there.");
        gui::sameLine();
        ui::toggle(tb::Circle, "Reach", &c.showRanges, "The picked lamp's reach",
                   "Draws how far the picked lamp reaches (where it fades to nothing) in the scene view.");
        if (c.solo >= 0) {
            gui::sameLine();
            ui::pushIconTint(ui::colour(ui::Colour::Warn));
            if (ui::button(tb::EyeOff, "All lights back", "Puts back the lights that were on before one was shown alone.")) {
                for (int s = 0; s < Lighting::kMaxLights && size_t(s) < c.soloWas.size(); ++s) l.lights[size_t(s)].enabled = c.soloWas[size_t(s)] != 0;
                for (size_t i = 0; i < l.manyLights.size() && Lighting::kMaxLights + i < c.soloWas.size(); ++i)
                    l.manyLights[i].enabled = c.soloWas[Lighting::kMaxLights + i] != 0;
                c.solo = -1;
            }
            ui::popIconTint();
        }
    }

    // The table.
    const int flags = gui::TableFlags::RowBg | gui::TableFlags::BordersInnerV | gui::TableFlags::ScrollY | gui::TableFlags::SizingStretchProp |
                                  gui::TableFlags::Resizable;
    if (!gui::beginTable("##lights", 9, flags, glm::vec2(0.0f, gui::contentRegionAvail().y))) return;
    gui::tableSetupScrollFreeze(0, 1);
    gui::tableSetupColumn("On", gui::TableColumnFlags::WidthFixed, gui::frameHeight());
    gui::tableSetupColumn("Light", gui::TableColumnFlags::WidthStretch, 1.1f);
    gui::tableSetupColumn("From", gui::TableColumnFlags::WidthStretch, 1.4f);
    gui::tableSetupColumn("Colour", gui::TableColumnFlags::WidthStretch, 0.7f);
    gui::tableSetupColumn("Strength", gui::TableColumnFlags::WidthStretch, 0.7f);
    gui::tableSetupColumn("Reach", gui::TableColumnFlags::WidthStretch, 0.7f);
    gui::tableSetupColumn("Shadows", gui::TableColumnFlags::WidthStretch, 0.6f);
    gui::tableSetupColumn("Here", gui::TableColumnFlags::WidthStretch, 1.0f);
    gui::tableSetupColumn("Alone", gui::TableColumnFlags::WidthFixed, gui::frameHeight());
    // The headers, each with what it means.
    struct Head {
        const char* name;
        const char* what;
        const char* why;
    };
    static const Head kHeads[] = {
        { "On", "On", "Whether it shines (Ctrl+Z undoes)." },
        { "Light", "Light", "Click a row to pick it: the inspector shows all of it and the handles move it. Double-click flies to it." },
        { "From", "Where it comes from", "The mood (saved with it), the clock, a script's light.point (Save keeps your edits) or the game's code (live only)." },
        { "Colour", "Colour", "As the screen shows it: half its light on a grey card, through the game's tone curve, exposure and look." },
        { "Strength", "Strength", "Its intensity (the colour times this)." },
        { "Reach", "Reach", "How far a lamp reaches before fading to nothing; everywhere for the sun." },
        { "Shadows", "Shadows", "Whether it casts shadows: the sun's map, or a lamp's six-sided one (four at most)." },
        { "Here", "Here", "How much it lights the spot the camera is at, against the brightest light there: which lights matter here." },
        { "", "Alone", "Shows this light alone (the others off) to see what it does; again, or All lights back, to put them back." },
    };
    gui::tableNextRow(gui::TableRowFlags::Headers);
    for (int i = 0; i < 9; ++i) {
        gui::tableSetColumnIndex(i);
        gui::tableHeader(i == 8 ? "##alonehead" : kHeads[i].name);
        ui::explain(kHeads[i].what, kHeads[i].why);
    }
    if (rows.empty()) {
        gui::tableNextRow();
        gui::tableSetColumnIndex(1);
        gui::textDisabled("No lights: the scene is lit by its sky only.");
    }
    for (const Row& r : rows) {
        Light* li = slotLight(*app, r.slot);
        if (!li) continue;
        gui::pushId(r.slot);
        gui::tableNextRow();
        const bool picked = m_hasSelection && m_selected.kind == Item::Kind::Light && m_selected.id == uint32_t(r.slot);
        // On
        gui::tableSetColumnIndex(0);
        bool on = li->enabled;
        if (gui::checkbox("##on", &on)) {
            const int slot = r.slot;
            auto set = [app, slot](bool v) {
                if (Light* t = slotLight(*app, slot)) t->enabled = v;
            };
            set(on);
            m_undo.push({ std::string(on ? "Lights: on " : "Lights: off ") + r.name, [set, on] { set(!on); }, [set, on] { set(on); } });
        }
        ui::itemTip("%s", on ? "On: click to switch it off" : "Off: click to switch it on");
        // Light: the pick
        gui::tableSetColumnIndex(1);
        const ui::Icon icon = r.sun ? tb::Sun : r.fill ? tb::Contrast : li->isDirectional ? tb::ArrowDown : tb::Bulb;
        ui::icon(icon, ui::colour(li->enabled ? (r.sun ? ui::Colour::Orange : ui::Colour::Warn) : ui::Colour::Muted));
        gui::sameLine();
        if (gui::selectable(r.name.c_str(), picked, gui::SelectableFlags::SpanAllColumns | gui::SelectableFlags::AllowOverlap |
                                                          gui::SelectableFlags::AllowDoubleClick)) {
            pickInScene(int(Item::Kind::Light), uint32_t(r.slot));
            if (gui::isMouseDoubleClicked(khy::MouseButton::Left)) frameSelection();
        }
        // From
        gui::tableSetColumnIndex(2);
        gui::textColored(colourVec(r.script ? ui::Colour::Teal : ui::Colour::Muted), "%s", r.from.c_str());
        ui::itemTip("%s", r.fromWhy.c_str());
        // Colour, as shown
        gui::tableSetColumnIndex(3);
        {
            const glm::vec3 shown = editor::displayColour(li->color * std::max(li->intensity, 0.0f) * 0.5f, post, nullptr);
            const glm::vec2 at = gui::cursorScreenPos();
            const float w = gui::contentRegionAvail().x, hgt = gui::textLineHeight();
            gui::windowDrawList().addRectFilled(at, glm::vec2(at.x + w, at.y + hgt), ui::srgb(shown.r, shown.g, shown.b), 3.0f);
            gui::dummy(glm::vec2(w, hgt));
            ui::itemTip("Linear %.2f, %.2f, %.2f: half its light on a grey card, as the screen shows it", double(li->color.r), double(li->color.g),
                                  double(li->color.b));
        }
        gui::tableSetColumnIndex(4);
        gui::text("%.2f", double(li->intensity));
        gui::tableSetColumnIndex(5);
        if (li->isDirectional) gui::textDisabled("everywhere");
        else if (li->range <= 0.0f) gui::textDisabled("no end");
        else gui::text("%.1f m", double(li->range));
        // Shadows
        gui::tableSetColumnIndex(6);
        if (li->isDirectional) {
            if (r.sun) gui::textDisabled("%s", l.shadowsEnabled ? "map" : "off");
            else gui::textDisabled("-");
        } else if (r.slot < Lighting::kMaxLights) {
            bool sh = li->castsShadows;
            if (gui::checkbox("##sh", &sh)) {
                const int slot = r.slot;
                auto set = [app, slot](bool v) {
                    if (Light* t = slotLight(*app, slot)) t->castsShadows = v;
                };
                set(sh);
                m_undo.push({ "Lights: shadows " + r.name, [set, sh] { set(!sh); }, [set, sh] { set(sh); } });
            }
            ui::itemTip("%s", sh ? "Casts shadows (six extra passes)" : "No shadows (cheap)");
        } else {
            gui::textDisabled("none");
            ui::itemTip("The many lights cast no shadows.");
        }
        // Here
        gui::tableSetColumnIndex(7);
        {
            const float share = brightest > 0.0f ? r.here / brightest : 0.0f;
            const glm::vec2 at = gui::cursorScreenPos();
            const float w = gui::contentRegionAvail().x, hgt = gui::textLineHeight();
            gui::DrawList dl = gui::windowDrawList();
            dl.addRectFilled(glm::vec2(at.x, at.y + hgt * 0.3f), glm::vec2(at.x + w, at.y + hgt * 0.7f), ui::colour(ui::Colour::Night), 2.0f);
            if (share > 0.0f)
                dl.addRectFilled(glm::vec2(at.x, at.y + hgt * 0.3f), glm::vec2(at.x + w * share, at.y + hgt * 0.7f), ui::colour(ui::Colour::Orange), 2.0f);
            gui::dummy(glm::vec2(w, hgt));
            if (li->isDirectional) ui::itemTip("%.0f%% of the brightest here (it reaches everywhere)", double(share * 100.0f));
            else ui::itemTip("%.0f%% of the brightest here; %.1f m from the camera", double(share * 100.0f), double(glm::length(li->position - eye)));
        }
        // Alone
        gui::tableSetColumnIndex(8);
        {
            const bool alone = c.solo == r.slot;
            ui::pushIconTint(ui::colour(alone ? ui::Colour::Warn : ui::Colour::Muted));
            if (ui::iconButton(alone ? tb::Eye : tb::EyeOff, "##alone", alone ? "Back to all lights" : "This light alone")) {
                if (c.solo < 0) {
                    c.soloWas.assign(size_t(Lighting::kMaxLights) + l.manyLights.size(), 0);
                    for (int s = 0; s < Lighting::kMaxLights; ++s) c.soloWas[size_t(s)] = l.lights[size_t(s)].enabled ? 1 : 0;
                    for (size_t i = 0; i < l.manyLights.size(); ++i) c.soloWas[Lighting::kMaxLights + i] = l.manyLights[i].enabled ? 1 : 0;
                }
                if (alone) {
                    for (int s = 0; s < Lighting::kMaxLights; ++s) l.lights[size_t(s)].enabled = c.soloWas[size_t(s)] != 0;
                    for (size_t i = 0; i < l.manyLights.size() && Lighting::kMaxLights + i < c.soloWas.size(); ++i)
                        l.manyLights[i].enabled = c.soloWas[Lighting::kMaxLights + i] != 0;
                    c.solo = -1;
                } else {
                    for (int s = 0; s < Lighting::kMaxLights; ++s) l.lights[size_t(s)].enabled = s == r.slot;
                    for (size_t i = 0; i < l.manyLights.size(); ++i) l.manyLights[i].enabled = Lighting::kMaxLights + int(i) == r.slot;
                    c.solo = r.slot;
                }
            }
            ui::popIconTint();
        }
        gui::popId();
    }
    gui::endTable();
}

// ---------------------------------------------------------------- bounce light

void EditorModule::giPanel() {
    LightsViewState& c = lightsView();
    Application* app = m_app;
    Lighting& l = app->lighting();
    const float fs = gui::fontSize();
    const float h = gui::contentRegionAvail().y;
    const float colW = (gui::contentRegionAvail().x - gui::style().itemSpacing.x * 2.0f) / 3.0f;
    auto heading = [&](ui::Icon icon, ui::Colour tint, const char* name, const char* what, const char* why) {
        ui::icon(icon, ui::colour(tint));
        gui::sameLine();
        ui::pushFont(ui::font(ui::Font::Heading));
        gui::textUnformatted(name);
        gui::popFont();
        ui::explain(what, why);
    };
    auto say = [&](const std::string& s) {
        m_status = s;
        m_statusUntil = float(gui::time()) + 4.0f;
    };

    // ---- screen-space GI
    gui::beginChild("##giscreen", glm::vec2(colW, h), gui::ChildFlags::None);
    heading(tb::Server, ui::Colour::Cyan, "On screen", "Screen-space GI",
            "Light bounced off what is on screen (a red wall tints the floor beside it) and shadow in corners and under things, one frame late. "
            "A compute pass; the player's Graphics settings switch it (Global illumination).");
    {
        bool on = app->screenGi();
        ui::pushIconTint(ui::colour(on ? ui::Colour::Good : ui::Colour::Muted));
        if (ui::toggle(on ? tbf::CircleCheck : tb::Circle, on ? "On" : "Off", &on, "Screen-space GI",
                       "On or off for now (the player's setting decides when the game starts).")) {
            app->setScreenGi(on);
            m_undo.push({ "Bounce light: screen GI", [app, on] { app->setScreenGi(!on); }, [app, on] { app->setScreenGi(on); } });
        }
        ui::popIconTint();
        ScreenGiSettings& gi = app->screenGiSettings();
        const ScreenGiSettings start = gi;
        EditTrack t;
        gui::beginDisabled(!app->screenGi());
        if (beginRows("##girows")) {
            rowName("Directions", "Slices", "How many directions each pixel looks along (each both ways). More: smoother, slower.");
            t.changed |= gui::sliderInt("##slices", &gi.slices, 1, 8);
            t.note();
            rowName("Steps", "Steps", "Depth samples each way. More: finds thin things further off, slower.");
            t.changed |= gui::sliderInt("##steps", &gi.steps, 2, 32);
            t.note();
            rowName("Reach", "Radius", "How far a surface gathers light from, in metres.");
            slider("##radius", gi.radius, 0.1f, 10.0f, "%.2f m", t, gui::SliderFlags::Logarithmic);
            rowName("Thickness", "Thickness", "How deep each thing on screen is taken to be: light passes behind thinner things (a pole doesn't darken the wall).");
            slider("##thick", gi.thickness, 0.01f, 2.0f, "%.2f m", t, gui::SliderFlags::Logarithmic);
            rowName("Fast", "Shade only (fast)", "Corner shade only, no bounced colour: 16 ray bits and the same number of depth samples as the bounce pass (Directions x Steps x 2) on a fixed pattern (CORTAO's way, without noise). Cheaper. To compare.");
            t.changed |= gui::checkbox("##shadeonly", &gi.shadeOnly);
            t.note();
            gui::beginDisabled(!(app->renderer().taa() || app->renderer().fsr2Wanted()));
            rowName("Few samples", "Noisy (TAA / FSR 2)", "A random offset per pixel and frame, so Directions 2 and Steps 4 do what 4 and 8 do: the temporal filter averages the grain. Only works while TAA or FSR 2 is on (greyed out otherwise).");
            t.changed |= gui::checkbox("##noisy", &gi.noisy);
            t.note();
            gui::endDisabled();
            rowName("Old way", "Horizon only", "Every sample infinitely thick, as GTAO does: the reference this method beats. To compare.");
            t.changed |= gui::checkbox("##horizon", &gi.horizonOnly);
            t.note();
            gui::endTable();
        }
        gui::endDisabled();
        if (t.activated && !c.giDragging) {
            c.giStart = start;
            c.giDragging = true;
        }
        if (c.giDragging && !gui::isAnyItemActive()) {
            c.giDragging = false;
            const ScreenGiSettings was = c.giStart, is = gi;
            m_undo.push({ "Bounce light: screen GI settings", [app, was] { app->screenGiSettings() = was; }, [app, is] { app->screenGiSettings() = is; } });
        }
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled("It only sees what is on screen: light from behind the camera comes from the probes.");
        gui::popTextWrapPos();
    }
    gui::endChild();
    gui::sameLine();

    // ---- light probes
    gui::beginChild("##giprobes", glm::vec2(colW, h), gui::ChildFlags::None);
    heading(tb::Cpu2, ui::Colour::Teal, "Probes", "Light probes",
            "Points through the level that hold the light from all round them, baked by tracing rays: in rooms the sky's blue goes, beside a sunlit "
            "wall its colour comes. Used in place of the sky's light inside their box.");
    {
        const LightProbeGrid& grid = app->lightProbes();
        const float progress = app->lightProbeBakeProgress();
        if (grid.empty() && progress < 0.0f) {
            gui::textDisabled("None baked: bake some below (or the game's probes.bake / probes.load).");
        } else if (!grid.empty()) {
            const glm::ivec3 d = grid.dims();
            gui::text("%d x %d x %d probes, %.1f m apart", d.x, d.y, d.z, double(grid.cell().x));
            ui::itemTip("From %.1f, %.1f, %.1f to %.1f, %.1f, %.1f; %d inside walls (they take their neighbours' light)", double(grid.min().x),
                                  double(grid.min().y), double(grid.min().z), double(grid.max().x), double(grid.max().y), double(grid.max().z),
                                  grid.invalidProbes());
            if (!c.bakeSet) {
                c.bake.min = grid.min();
                c.bake.max = grid.max();
                c.bake.spacing = grid.cell().x;
                c.bakeSet = true;
            }
        }
        if (progress >= 0.0f) {
            gui::pushStyleColor(gui::StyleColor::PlotHistogram, colourVec(ui::Colour::Teal));
            gui::progressBar(progress, glm::vec2(-FLT_MIN, 0.0f), "baking");
            gui::popStyleColor();
        }
        if (app->lightProbesLive()) {
            gui::pushTextWrapPos(0.0f);
            if (app->lightProbesInstant())
                gui::textColored(colourVec(ui::Colour::Good), "Instant bounce: %.1f ms a frame, %zu patches", double(app->instantProbeMs()),
                                   app->instantProbePatches());
            else
                gui::textColored(colourVec(ui::Colour::Good), "Live: %llu sweeps", static_cast<unsigned long long>(app->liveProbeSweeps()));
            gui::popTextWrapPos();
            if (app->lightProbesInstant() && app->instantProbeBuild() < 1.0f) {
                gui::progressBar(app->instantProbeBuild(), glm::vec2(-FLT_MIN, 0.0f), "building");
            }
        }
        if (beginRows("##proberows")) {
            rowName("Used", "Probes used", "Lit surfaces take their light (off: the sky's light as if there were none, to compare). They stay baked.");
            bool shown = app->lightProbesShown();
            if (gui::checkbox("##shown", &shown)) {
                app->setLightProbesShown(shown);
                m_undo.push({ "Bounce light: probes used", [app, shown] { app->setLightProbesShown(!shown); },
                              [app, shown] { app->setLightProbesShown(shown); } });
            }
            rowName("No leaks", "Probe visibility", "Each probe lights only what its rays could see, so light doesn't leak through walls (DDGI's depth test).");
            bool vis = app->lightProbeVisibility();
            if (gui::checkbox("##vis", &vis)) {
                app->setLightProbeVisibility(vis);
                m_undo.push({ "Bounce light: probe visibility", [app, vis] { app->setLightProbeVisibility(!vis); },
                              [app, vis] { app->setLightProbeVisibility(vis); } });
            }
            rowName("Glow", "Glow lights", "How much glowing materials light the probes: the game's scale (probes.glow); the player's setting scales it again.");
            float glow = app->glowLightGame();
            if (gui::sliderFloat("##glow", &glow, 0.0f, 4.0f, "%.2f")) app->setGlowLight(glow, app->glowLightPlayer());
            rowName("In view", "Show the probes", "Draws each probe in the scene view, coloured by the light it holds (towards the camera), and their box.");
            gui::checkbox("##showprobes", &c.showProbes);
            gui::endTable();
        }
        gui::separatorText("Bake");
        if (beginRows("##bakerows")) {
            rowName("From", "The box's low corner", "Where the probes start (metres).");
            gui::dragFloat3("##bmin", &c.bake.min.x, 0.1f, -10000.0f, 10000.0f, "%.1f");
            rowName("To", "The box's high corner", "Where they end.");
            gui::dragFloat3("##bmax", &c.bake.max.x, 0.1f, -10000.0f, 10000.0f, "%.1f");
            rowName("Apart", "Spacing", "Metres between probes (grown if the box would need more than 32 768).");
            gui::sliderFloat("##spacing", &c.bake.spacing, 0.25f, 50.0f, "%.2f m", gui::SliderFlags::Logarithmic);
            rowName("Rays", "Rays per probe", "More: less noise in the probes, a slower bake.");
            gui::sliderInt("##rays", &c.bake.rays, 16, 2048, "%d", gui::SliderFlags::Logarithmic);
            rowName("Bounces", "Bounces", "1: the sky, and the sun on what the rays hit; 2 and more: the light on those from the probes too.");
            gui::sliderInt("##bounces", &c.bake.bounces, 1, 4);
            rowName("Surfaces", "Albedo", "What surfaces reflect where the game doesn't say (a body's colour when it does).");
            gui::sliderFloat("##albedo", &c.bake.albedo, 0.0f, 0.95f, "%.2f");
            gui::endTable();
        }
        const glm::ivec3 would = glm::max(glm::ivec3(glm::floor((c.bake.max - c.bake.min) / std::max(c.bake.spacing, 0.25f))) + 1, glm::ivec3(1));
        gui::textDisabled("About %d x %d x %d = %d probes", would.x, would.y, would.z, would.x * would.y * would.z);
        if (ui::button(tb::Maximize, "Fit the level", "The box round the level's static bodies, a metre past the walls and from the floor up (as probes.bake does).")) {
            glm::vec3 lo, hi;
            if (app->staticSceneBounds(lo, hi)) {
                c.bake.min = lo - glm::vec3(1.0f, 0.0f, 1.0f);
                c.bake.max = hi + glm::vec3(1.0f);
            } else {
                say("No static bodies to fit the box round.");
            }
        }
        gui::sameLine();
        ui::pushIconTint(ui::colour(ui::Colour::Teal));
        if (ui::button(tb::PlayerPlay, "Bake", "Bakes the probes in this box, a few milliseconds a frame (the old ones stay until it is done).")) {
            if (!app->bakeLightProbes(c.bake)) say("Light probes need the physics world or models to bake through.");
        }
        ui::popIconTint();
        bool autoBake = app->lightProbeAutoBake();
        gui::sameLine();
        if (ui::toggle(tb::RefreshDot, "Again by itself", &autoBake, "Bake again by itself",
                       "Bakes again with these settings once what the probes see (models, the sun, lamps, static bodies) has changed and held still a second.")) {
            app->setLightProbeAutoBake(autoBake, c.bake);
        }
        gui::separatorText("Live");
        gui::beginDisabled(app->lightProbes().empty());
        bool live = app->lightProbesLive();
        if (ui::toggle(tb::ActivityHeartbeat, "Live", &live, "Live probes",
                       "The grid keeps relighting itself, a slice of probes a frame: a sun going down, a lamp switched on or a door opened, and the light "
                       "off screen follows in a second or two.")) {
            app->setLightProbesLive(live, c.bake, c.keep, c.budget, c.instant);
        }
        gui::sameLine();
        if (ui::toggle(nf::WeatherLightning, "Instant", &c.instant, "Instant bounce",
                       "The whole grid relit every frame from what its rays saw once: a light change shows in the next frame. The player's \"Instant bounce "
                       "light\" setting can turn it off.")) {
            if (app->lightProbesLive()) app->setLightProbesLive(true, c.bake, c.keep, c.budget, c.instant);
        }
        if (beginRows("##liverows")) {
            EditTrack t;
            rowName("Keeps", "Keep", "The share of the old light each relight keeps: 0.85 settles in about 15 sweeps. Lower: quicker, more flicker.");
            slider("##keep", c.keep, 0.0f, 0.99f, "%.2f", t);
            rowName("Budget", "Budget", "Milliseconds of one core a frame for the relighting.");
            slider("##budget", c.budget, 0.25f, 8.0f, "%.2f ms", t);
            // Taken when a drag ends: starting live probes again on every step would restart them.
            if (t.released && app->lightProbesLive()) app->setLightProbesLive(true, c.bake, c.keep, c.budget, c.instant);
            gui::endTable();
        }
        gui::endDisabled();
        gui::separatorText("Keep");
        gui::setNextItemWidth(fs * 8.0f);
        gui::inputText("##probename", c.saveName, sizeof c.saveName, gui::InputTextFlags::CharsNoBlank);
        ui::explain("Name", "The file's name: probes/<name>.kkprobes; the game loads it with probes.load(\"name\").");
        gui::sameLine();
        gui::beginDisabled(app->lightProbes().empty() || c.saveName[0] == 0);
        if (ui::button(tb::DeviceFloppy, "Save", "Writes the probes as they are now, so the game can load them instead of baking.")) {
            std::error_code ec;
            auto* scripts = app->getModule<ScriptModule>();
            const std::filesystem::path dir = std::filesystem::path(scripts ? scripts->projectFolder() : std::string()) / "probes"; // in the game's folder (R7)
            khy::isolation::makeFolders(dir, ec);
            const std::string path = (dir / (std::string(c.saveName) + ".kkprobes")).string();
            say(app->lightProbes().save(path) ? "Saved " + path + " (probes.load(\"" + c.saveName + "\"))" : "Not saved: " + path);
        }
        gui::endDisabled();
        gui::sameLine();
        if (ui::button(tb::Copy, "Copy as Lua", "Copies probes.bake{...} with these settings, for the game's script.")) {
            char t[512];
            std::snprintf(t, sizeof t, "probes.bake{ min = {%.1f, %.1f, %.1f}, max = {%.1f, %.1f, %.1f}, spacing = %.2f, rays = %d, bounces = %d, albedo = %.2f%s%s }",
                          double(c.bake.min.x), double(c.bake.min.y), double(c.bake.min.z), double(c.bake.max.x), double(c.bake.max.y), double(c.bake.max.z),
                          double(c.bake.spacing), c.bake.rays, c.bake.bounces, double(c.bake.albedo), app->lightProbeAutoBake() ? ", auto = true" : "",
                          app->lightProbesLive() ? (c.instant ? ", live = true, instant = true" : ", live = true") : "");
            gui::setClipboardText(t);
            say(std::string("Copied: ") + t);
        }
        // Lightmaps for still things (task 87, docs/LIGHTMAPS.md): one atlas for every model copy a lightmap suits,
        // the sun as the key light stands now. A look in the editor; the game draws with it through models.lightmap.
        gui::separatorText("Lightmap");
        static float lightmapTexels = 4.0f;
        static int lightmapSky = 64;
        static char lightmapName[64] = "level";
        auto* models = app->getModule<ModelModule>();
        if (beginRows("##lightmaprows")) {
            rowName("Fine", "Texels a metre", "How fine the baked shadows are: 4 = one texel each 25 cm. Finer: sharper, a bigger picture, a slower bake.");
            gui::sliderFloat("##lmtexels", &lightmapTexels, 0.5f, 32.0f, "%.1f", gui::SliderFlags::Logarithmic);
            rowName("Sky", "Sky rays", "Rays per texel for how much sky each spot sees. More: less noise in corners and under things, a slower bake.");
            gui::sliderInt("##lmsky", &lightmapSky, 8, 512, "%d", gui::SliderFlags::Logarithmic);
            rowName("Name", "File", "The mask's file: lightmaps/<name>.png in the game's folder.");
            gui::inputText("##lmname", lightmapName, sizeof lightmapName, gui::InputTextFlags::CharsNoBlank);
            gui::endTable();
        }
        auto* lmScripts = app->getModule<ScriptModule>();
        // Only copies with an id that is the same every run (a script's or the editor's): the level keeps them by it, so the
        // game draws the same copies with the picture again (task 87; a copy C++ made has no such id).
        const std::vector<ModelModule::InstanceId> suits = models ? models->stillInstances() : std::vector<ModelModule::InstanceId>{};
        std::vector<ModelModule::InstanceId> still = lmScripts ? lmScripts->stableCopies(suits) : std::vector<ModelModule::InstanceId>{};
        const size_t named = still.size();
        // Nor what its script moves, shows and hides, or hangs on something (a carried prop, a door): baked light is wrong
        // once it moves, and a copy that is somewhere else in the game takes the whole atlas with it (row 87 round 2).
        // Round 3: nor what the game made as it ran (spawned after its first seconds: CB's legendary crate ring), nor flat paint
        // lying on something (baked, it and the ground under it came out black).
        if (lmScripts)
            std::erase_if(still, [&](ModelModule::InstanceId id) {
                return lmScripts->modelDriven(id) || lmScripts->spawnedInPlay(id) || !lmScripts->placedParent(lmScripts->placedKey(id)).empty();
            });
        const size_t notMoved = still.size();
        if (models) {
            std::vector<LightmapCopyBox> boxes(still.size());
            for (size_t k = 0; k < still.size(); ++k) models->instanceBounds(still[k], boxes[k].lo, boxes[k].hi);
            const std::vector<size_t> paint = flatDressing(boxes);
            for (size_t n = paint.size(); n-- > 0;) still.erase(still.begin() + std::ptrdiff_t(paint[n]));
        }
        gui::textDisabled("%d model copies a lightmap suits (no skin, no leaves or glass)", int(still.size()));
        if (suits.size() > still.size())
            ui::tip(("Left out: " + std::to_string(suits.size() - named) + " copies the game's C++ made, which the level can't name, " +
                     std::to_string(named - notMoved) + " that their script moves, hangs on something or made as the game ran, and " +
                     std::to_string(notMoved - still.size()) + " flat paint lying on something (it keeps live light).").c_str());
        const std::filesystem::path lmFile = std::filesystem::path(lmScripts ? lmScripts->projectFolder() : std::string()) / "lightmaps" /
                                             (std::string(lightmapName) + ".png"); // in the game's folder (R7)
        gui::beginDisabled(still.empty() || lightmapName[0] == 0);
        ui::pushIconTint(ui::colour(ui::Colour::Teal));
        if (ui::button(tb::PlayerPlay, "Bake lightmap",
                       "Bakes the sun's shadows and the sky each spot sees onto every model copy a lightmap suits, as they stand, and draws them "
                       "with it. Moving things still shade them live. Can take a while for a big level.")) {
            const std::filesystem::path& file = lmFile;
            std::string why;
            if (!khy::isolation::checkWrite(file, &why)) {
                say("Not baked: " + why);
            } else {
                ModelModule::LightmapBakeRequest request;
                request.maskFile = file.string();
                request.layout.texelsPerMeter = lightmapTexels;
                request.bake.skyRays = lightmapSky;
                const Light& key = l.lights[0];
                if (key.enabled && key.isDirectional && glm::length(key.direction) > 1e-6f) request.sunDirection = -glm::normalize(key.direction);
                const std::string error = models->bakeLightmaps(still, request);
                // Kept with the level (task 87): which copies, in this order, and how fine, beside the picture, for the scene
                // open now; opening that scene (in the game too) draws them with it again, no script needed.
                std::string kept;
                if (error.empty() && lmScripts) {
                    LightmapRecord record;
                    record.picture = file.filename().string();
                    record.scene = lmScripts->openSceneName();
                    record.texelsPerMeter = request.layout.texelsPerMeter;
                    record.maxSize = request.layout.maxSize;
                    record.padding = request.layout.padding;
                    std::vector<LightmapCopyPlace> places; // what each was and where it stood: a missing one is laid out from it
                    const std::filesystem::path game = std::filesystem::path(lmScripts->projectFolder()).lexically_normal();
                    for (const ModelModule::InstanceId id : still) {
                        record.copies.push_back(lmScripts->entityId(id));
                        // A model in the game's folder by its path from there (the game may be copied elsewhere); a pack's as it is.
                        std::string model = models->modelPath(models->instanceModel(id));
                        const std::filesystem::path rel = std::filesystem::path(model).lexically_normal().lexically_relative(game);
                        if (!game.empty() && !rel.empty() && *rel.begin() != "..") model = rel.generic_string();
                        places.push_back({ lmScripts->placedKey(id), model, models->transform(id) });
                    }
                    const std::filesystem::path recordFile = lightmapRecordFile(file);
                    khy::isolation::ofstream out(recordFile, std::ios::binary | std::ios::trunc);
                    out << lightmapRecordJson(record, places);
                    out.close();
                    if (out) {
                        kept = ", kept for " + (record.scene.empty() ? std::string("the game's own world") : "the scene " + record.scene) + " (lightmaps/" +
                               recordFile.filename().string() + ")";
                        lmScripts->loadSceneLightmaps(); // from now on the scene's copies are drawn with it when it opens
                    } else {
                        kept = ", but lightmaps/" + recordFile.filename().string() + " could not be written: the game won't load it";
                    }
                }
                say(error.empty() ? "Baked " + std::to_string(still.size()) + " copies into " + request.maskFile + kept : "Not baked: " + error);
            }
        }
        ui::popIconTint();
        gui::endDisabled();
        gui::sameLine();
        if (ui::button(tb::Trash, "Clear lightmap",
                       "The copies drawn with this lightmap (its name above) go back to live light only, and the level no longer loads it. "
                       "The picture stays; its record is kept as .lightmap.json.cleared, to rename back.")) {
            int cleared = 0;
            if (models)
                for (const ModelModule::InstanceId id : suits)
                    if (models->lightmapOf(id) == lmFile.string()) {
                        models->clearLightmap(id);
                        ++cleared;
                    }
            std::string note;
            const std::filesystem::path recordFile = lightmapRecordFile(lmFile);
            std::error_code ec;
            if (std::filesystem::is_regular_file(recordFile, ec)) {
                std::filesystem::path off = recordFile;
                off += ".cleared";
                if (khy::isolation::rename(recordFile, off, ec)) note = "; the level no longer loads it";
                else note = "; its record could not be set aside (" + ec.message() + "): the level still loads it";
            }
            if (lmScripts) lmScripts->loadSceneLightmaps();
            say("Live light again on " + std::to_string(cleared) + " copies" + note + ".");
        }
    }
    gui::endChild();
    gui::sameLine();

    // ---- light portals
    gui::beginChild("##giportals", glm::vec2(0, h), gui::ChildFlags::None);
    heading(tb::AppWindow, ui::Colour::Lilac, "Portals", "Light portals",
            "Windows and doorways that let the sky into a room: inside a portal's room the sky's light is what comes in through its windows (and a "
            "little more), so a room is dim except where its windows face, live with the time of day. Placed by the game (portal.add).");
    {
        LightPortals& set = l.portals;
        if (beginRows("##portalrows")) {
            rowName("Left over", "Leak", "The share of the open sky's light left inside a portal's room (light that bounced about it). portal.leak(x).");
            const float was = set.leak;
            gui::sliderFloat("##leak", &set.leak, 0.0f, 1.0f, "%.2f");
            if (gui::isItemActivated()) c.leakStart = was;
            if (gui::isItemDeactivatedAfterEdit()) {
                const float before = c.leakStart, after = set.leak;
                m_undo.push({ "Bounce light: portal leak", [app, before] { app->lighting().portals.leak = before; },
                              [app, after] { app->lighting().portals.leak = after; } });
            }
            rowName("In view", "Show the portals", "Draws each portal and its room's box in the scene view.");
            gui::checkbox("##showportals", &c.showPortals);
            gui::endTable();
        }
        if (set.portals.empty()) {
            gui::pushTextWrapPos(0.0f);
            gui::textDisabled("None: this level has no portals (portal.add{...} in its script).");
            gui::popTextWrapPos();
        }
        for (size_t i = 0; i < set.portals.size(); ++i) {
            const LightPortal& p = set.portals[i];
            gui::pushId(int(i));
            const bool picked = m_hasSelection && m_selected.kind == Item::Kind::Portal && m_selected.id == uint32_t(i);
            char label[96];
            std::snprintf(label, sizeof label, "Portal %zu   %.1f x %.1f m", i, double(glm::length(p.halfU) * 2.0f), double(glm::length(p.halfV) * 2.0f));
            ui::icon(tb::AppWindow, ui::colour(int(i) < LightPortals::kMax ? ui::Colour::Lilac : ui::Colour::Muted));
            gui::sameLine();
            if (gui::selectable(label, picked, gui::SelectableFlags::AllowDoubleClick)) {
                pickInScene(int(Item::Kind::Portal), uint32_t(i));
                if (gui::isMouseDoubleClicked(khy::MouseButton::Left)) frameSelection();
            }
            ui::itemTip("At %.1f, %.1f, %.1f; strength %.2f%s. Click: pick it (the inspector shows its tint and strength, the handles move it with "
                                  "its room).",
                                  double(p.center.x), double(p.center.y), double(p.center.z), double(p.intensity),
                                  int(i) < LightPortals::kMax ? "" : "; past the 8 the engine uses, so it does nothing");
            gui::popId();
        }
    }
    gui::endChild();
}

// ---------------------------------------------------------------- the scene view

void EditorModule::lookOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    if (!m_lookView || !m_lightsView) return;
    const int view = lookViewShown();
    if (view < 0) return;
    LightsViewState& c = lightsView();
    Application* app = m_app;
    auto line = [&](const glm::vec3& a, const glm::vec3& b, uint32_t colour, float width) {
        glm::vec2 pa, pb;
        if (editor::projectSegment(viewProj, rect, a, b, pa, pb)) ui::line(dl, glm::vec2(pa.x, pa.y), glm::vec2(pb.x, pb.y), colour, width);
    };
    auto box = [&](const glm::vec3& lo, const glm::vec3& hi, uint32_t colour, float width) {
        for (const auto& e : editor::boxEdges()) line(editor::boxCorner(lo, hi, e[0]), editor::boxCorner(lo, hi, e[1]), colour, width);
    };
    // Lights view: the picked lamp's reach, as three rings.
    if (view == 2 && c.showRanges && m_hasSelection && m_selected.kind == Item::Kind::Light) {
        const Light* li = slotLight(*app, int(m_selected.id));
        if (li && !li->isDirectional && li->range > 0.0f) {
            constexpr int kSteps = 64;
            const uint32_t col = ui::colour(ui::Colour::Warn, 0.7f);
            for (int axis = 0; axis < 3; ++axis) {
                glm::vec3 prev{ 0.0f };
                for (int s = 0; s <= kSteps; ++s) {
                    const float a = 2.0f * 3.14159265f * float(s) / float(kSteps);
                    glm::vec3 o(0.0f);
                    const float u = std::cos(a) * li->range, v = std::sin(a) * li->range;
                    if (axis == 0) o = glm::vec3(u, 0.0f, v);
                    else if (axis == 1) o = glm::vec3(u, v, 0.0f);
                    else o = glm::vec3(0.0f, u, v);
                    const glm::vec3 p = li->position + o;
                    if (s > 0) line(prev, p, col, axis == 0 ? 1.5f : 1.0f);
                    prev = p;
                }
            }
        }
    }
    if (view != 3) return;
    // Bounce light view: the probes, coloured by the light they hold towards the camera, and their box.
    const LightProbeGrid& grid = app->lightProbes();
    if (c.showProbes && !grid.empty()) {
        box(grid.min(), grid.max(), ui::colour(ui::Colour::Teal, 0.6f), 1.0f);
        const glm::ivec3 d = grid.dims();
        // At most about 4000 dots: every n-th along each axis in a big grid.
        const int stride = std::max(1, int(std::ceil(std::cbrt(float(d.x) * float(d.y) * float(d.z) / 4000.0f))));
        const Lighting& l = app->lighting();
        const PostParams post = makePostParams(l.toneMapper, l.exposure, l.grade);
        const glm::vec3 eye = app->camera().position;
        const float r = std::max(2.0f, gui::fontSize() * 0.22f);
        for (int z = 0; z < d.z; z += stride)
            for (int y = 0; y < d.y; y += stride)
                for (int x = 0; x < d.x; x += stride) {
                    const glm::vec3 p = grid.probePosition(x, y, z);
                    glm::vec2 at;
                    if (!editor::projectPoint(viewProj, rect, p, at)) continue;
                    const glm::vec3 toEye = eye - p;
                    const glm::vec3 n = glm::length(toEye) > 1e-4f ? glm::normalize(toEye) : glm::vec3(0.0f, 1.0f, 0.0f);
                    const glm::vec3 light = glm::max(LightProbeGrid::evaluate(grid.at(x, y, z), n), glm::vec3(0.0f));
                    const glm::vec3 shown = editor::displayColour(light * 0.5f, post, nullptr); // on a grey card, as the Lights view's swatches
                    dl.addCircleFilled(glm::vec2(at.x, at.y), r + 1.0f, ui::colour(ui::Colour::Night, 0.8f));
                    dl.addCircleFilled(glm::vec2(at.x, at.y), r, ui::srgb(shown.r, shown.g, shown.b));
                }
    }
    // The portals: the opening, which way the light comes in, and the room it lights.
    if (c.showPortals) {
        const LightPortals& set = app->lighting().portals;
        for (size_t i = 0; i < set.portals.size(); ++i) {
            const LightPortal& p = set.portals[i];
            const bool picked = m_hasSelection && m_selected.kind == Item::Kind::Portal && m_selected.id == uint32_t(i);
            const uint32_t col = ui::colour(ui::Colour::Lilac, picked ? 1.0f : 0.8f);
            const glm::vec3 a = p.center - p.halfU - p.halfV, b = p.center + p.halfU - p.halfV, cc = p.center + p.halfU + p.halfV, dd = p.center - p.halfU + p.halfV;
            line(a, b, col, 2.0f);
            line(b, cc, col, 2.0f);
            line(cc, dd, col, 2.0f);
            line(dd, a, col, 2.0f);
            line(p.center, p.center + glm::normalize(p.normal) * 0.6f, ui::colour(ui::Colour::Warn, 0.9f), 2.0f);
            box(p.roomMin, p.roomMax, ui::colour(ui::Colour::Lilac, picked ? 0.6f : 0.25f), 1.0f);
        }
    }
}

} // namespace khy
