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
#include "kke/modules/EditorModule.h"

#include "EditorLookRows.h"
#include "EditorWindows.h"
#include "kke/Application.h"
#include "kke/ColorLut.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorLook.h"
#include "kke/EditorUi.h"
#include "kke/EditorView.h"
#include "kke/LightPortals.h"
#include "kke/LightProbes.h"
#include "kke/Mood.h"
#include "kke/ScreenGi.h"
#include "kke/ScriptClock.h"
#include "kke/ToneMap.h"
#include "kke/modules/ScriptModule.h"

#include <glm/glm.hpp>
#include <imgui.h>
#include <imgui_internal.h>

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

namespace kke {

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
    const float fs = ImGui::GetFontSize();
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
        ImGui::SameLine();
        ImGui::Text("%s %d of %d", text, used, most);
        ui::explain(what, why);
        ImGui::SameLine();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float w = fs * 3.5f, hgt = fs * 0.4f, y = at.y + (ImGui::GetTextLineHeight() - hgt) * 0.5f;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(ImVec2(at.x, y), ImVec2(at.x + w, y + hgt), ui::colour(ui::Colour::Night), 2.0f);
        dl->AddRectFilled(ImVec2(at.x, y), ImVec2(at.x + w * std::clamp(float(used) / float(std::max(most, 1)), 0.0f, 1.0f), y + hgt),
                          ui::colour(used >= most ? ui::Colour::Warn : ui::Colour::Violet), 2.0f);
        ImGui::Dummy(ImVec2(w, ImGui::GetTextLineHeight()));
        ImGui::SameLine(0.0f, fs * 1.2f);
    };
    meter(nf::CodLightbulb, "Key lights", keyUsed, Lighting::kMaxLights, "Key lights",
          "Every lit pixel looks at each of the 16 (skipping ones off or out of range): the sun, the fill and the lamps that matter. A script's lamp "
          "goes to the many lights once they are full.");
    meter(nf::CodSparkle, "Many", manyOn, int(Lighting::kMaxManyLights), "Many lights",
          "Point lights past the 16, sorted into clusters on the GPU so each pixel only looks at the few near it: street lamps, candles, a town at night. "
          "No shadows.");
    meter(nf::CodEye, "Point shadows", shadowsUsed, int(ShadowMap::kMaxPointShadows), "Point shadows",
          "Lamps that cast shadows: six extra shadow passes each, so the first four that ask get them.");
    ImGui::NewLine();

    // The table's toolbar: sort, the reach in the scene view, a light alone.
    {
        ImGui::TextDisabled("Sort");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(fs * 11.0f);
        const char* sorts[] = { "In slot order", "Brightest here first" };
        ImGui::Combo("##lightsort", &c.sort, sorts, 2);
        ui::explain("Sort", "Brightest here first: by how much each lights the spot the camera is at, to find which lights matter there.");
        ImGui::SameLine();
        ui::toggle(nf::CodCircleLarge, "Reach", &c.showRanges, "The picked lamp's reach",
                   "Draws how far the picked lamp reaches (where it fades to nothing) in the scene view.");
        if (c.solo >= 0) {
            ImGui::SameLine();
            ui::pushIconTint(ui::colour(ui::Colour::Warn));
            if (ui::button(nf::CodEyeClosed, "All lights back", "Puts back the lights that were on before one was shown alone.")) {
                for (int s = 0; s < Lighting::kMaxLights && size_t(s) < c.soloWas.size(); ++s) l.lights[size_t(s)].enabled = c.soloWas[size_t(s)] != 0;
                for (size_t i = 0; i < l.manyLights.size() && Lighting::kMaxLights + i < c.soloWas.size(); ++i)
                    l.manyLights[i].enabled = c.soloWas[Lighting::kMaxLights + i] != 0;
                c.solo = -1;
            }
            ui::popIconTint();
        }
    }

    // The table.
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp |
                                  ImGuiTableFlags_Resizable;
    if (!ImGui::BeginTable("##lights", 9, flags, ImVec2(0.0f, ImGui::GetContentRegionAvail().y))) return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("On", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
    ImGui::TableSetupColumn("Light", ImGuiTableColumnFlags_WidthStretch, 1.1f);
    ImGui::TableSetupColumn("From", ImGuiTableColumnFlags_WidthStretch, 1.4f);
    ImGui::TableSetupColumn("Colour", ImGuiTableColumnFlags_WidthStretch, 0.7f);
    ImGui::TableSetupColumn("Strength", ImGuiTableColumnFlags_WidthStretch, 0.7f);
    ImGui::TableSetupColumn("Reach", ImGuiTableColumnFlags_WidthStretch, 0.7f);
    ImGui::TableSetupColumn("Shadows", ImGuiTableColumnFlags_WidthStretch, 0.6f);
    ImGui::TableSetupColumn("Here", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn("Alone", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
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
    ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
    for (int i = 0; i < 9; ++i) {
        ImGui::TableSetColumnIndex(i);
        ImGui::TableHeader(i == 8 ? "##alonehead" : kHeads[i].name);
        ui::explain(kHeads[i].what, kHeads[i].why);
    }
    if (rows.empty()) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(1);
        ImGui::TextDisabled("No lights: the scene is lit by its sky only.");
    }
    for (const Row& r : rows) {
        Light* li = slotLight(*app, r.slot);
        if (!li) continue;
        ImGui::PushID(r.slot);
        ImGui::TableNextRow();
        const bool picked = m_hasSelection && m_selected.kind == Item::Kind::Light && m_selected.id == uint32_t(r.slot);
        // On
        ImGui::TableSetColumnIndex(0);
        bool on = li->enabled;
        if (ImGui::Checkbox("##on", &on)) {
            const int slot = r.slot;
            auto set = [app, slot](bool v) {
                if (Light* t = slotLight(*app, slot)) t->enabled = v;
            };
            set(on);
            m_undo.push({ std::string(on ? "Lights: on " : "Lights: off ") + r.name, [set, on] { set(!on); }, [set, on] { set(on); } });
        }
        ImGui::SetItemTooltip("%s", on ? "On: click to switch it off" : "Off: click to switch it on");
        // Light: the pick
        ImGui::TableSetColumnIndex(1);
        const ui::Icon icon = r.sun ? nf::OctSun : r.fill ? nf::CodColorMode : li->isDirectional ? nf::CodArrowDown : nf::CodLightbulb;
        ui::icon(icon, ui::colour(li->enabled ? (r.sun ? ui::Colour::Orange : ui::Colour::Warn) : ui::Colour::Muted));
        ImGui::SameLine();
        if (ImGui::Selectable(r.name.c_str(), picked, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap |
                                                          ImGuiSelectableFlags_AllowDoubleClick)) {
            pickInScene(int(Item::Kind::Light), uint32_t(r.slot));
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) frameSelection();
        }
        // From
        ImGui::TableSetColumnIndex(2);
        ImGui::TextColored(colourVec(r.script ? ui::Colour::Teal : ui::Colour::Muted), "%s", r.from.c_str());
        ImGui::SetItemTooltip("%s", r.fromWhy.c_str());
        // Colour, as shown
        ImGui::TableSetColumnIndex(3);
        {
            const glm::vec3 shown = editor::displayColour(li->color * std::max(li->intensity, 0.0f) * 0.5f, post, nullptr);
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const float w = ImGui::GetContentRegionAvail().x, hgt = ImGui::GetTextLineHeight();
            ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + w, at.y + hgt), ui::srgb(shown.r, shown.g, shown.b), 3.0f);
            ImGui::Dummy(ImVec2(w, hgt));
            ImGui::SetItemTooltip("Linear %.2f, %.2f, %.2f: half its light on a grey card, as the screen shows it", double(li->color.r), double(li->color.g),
                                  double(li->color.b));
        }
        ImGui::TableSetColumnIndex(4);
        ImGui::Text("%.2f", double(li->intensity));
        ImGui::TableSetColumnIndex(5);
        if (li->isDirectional) ImGui::TextDisabled("everywhere");
        else if (li->range <= 0.0f) ImGui::TextDisabled("no end");
        else ImGui::Text("%.1f m", double(li->range));
        // Shadows
        ImGui::TableSetColumnIndex(6);
        if (li->isDirectional) {
            if (r.sun) ImGui::TextDisabled("%s", l.shadowsEnabled ? "map" : "off");
            else ImGui::TextDisabled("-");
        } else if (r.slot < Lighting::kMaxLights) {
            bool sh = li->castsShadows;
            if (ImGui::Checkbox("##sh", &sh)) {
                const int slot = r.slot;
                auto set = [app, slot](bool v) {
                    if (Light* t = slotLight(*app, slot)) t->castsShadows = v;
                };
                set(sh);
                m_undo.push({ "Lights: shadows " + r.name, [set, sh] { set(!sh); }, [set, sh] { set(sh); } });
            }
            ImGui::SetItemTooltip("%s", sh ? "Casts shadows (six extra passes)" : "No shadows (cheap)");
        } else {
            ImGui::TextDisabled("none");
            ImGui::SetItemTooltip("The many lights cast no shadows.");
        }
        // Here
        ImGui::TableSetColumnIndex(7);
        {
            const float share = brightest > 0.0f ? r.here / brightest : 0.0f;
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const float w = ImGui::GetContentRegionAvail().x, hgt = ImGui::GetTextLineHeight();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(ImVec2(at.x, at.y + hgt * 0.3f), ImVec2(at.x + w, at.y + hgt * 0.7f), ui::colour(ui::Colour::Night), 2.0f);
            if (share > 0.0f)
                dl->AddRectFilled(ImVec2(at.x, at.y + hgt * 0.3f), ImVec2(at.x + w * share, at.y + hgt * 0.7f), ui::colour(ui::Colour::Orange), 2.0f);
            ImGui::Dummy(ImVec2(w, hgt));
            if (li->isDirectional) ImGui::SetItemTooltip("%.0f%% of the brightest here (it reaches everywhere)", double(share * 100.0f));
            else ImGui::SetItemTooltip("%.0f%% of the brightest here; %.1f m from the camera", double(share * 100.0f), double(glm::length(li->position - eye)));
        }
        // Alone
        ImGui::TableSetColumnIndex(8);
        {
            const bool alone = c.solo == r.slot;
            ui::pushIconTint(ui::colour(alone ? ui::Colour::Warn : ui::Colour::Muted));
            if (ui::iconButton(alone ? nf::CodEye : nf::CodEyeClosed, "##alone", alone ? "Back to all lights" : "This light alone")) {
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
        ImGui::PopID();
    }
    ImGui::EndTable();
}

// ---------------------------------------------------------------- bounce light

void EditorModule::giPanel() {
    LightsViewState& c = lightsView();
    Application* app = m_app;
    Lighting& l = app->lighting();
    const float fs = ImGui::GetFontSize();
    const float h = ImGui::GetContentRegionAvail().y;
    const float colW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 2.0f) / 3.0f;
    auto heading = [&](ui::Icon icon, ui::Colour tint, const char* name, const char* what, const char* why) {
        ui::icon(icon, ui::colour(tint));
        ImGui::SameLine();
        ui::pushFont(ui::font(ui::Font::Heading));
        ImGui::TextUnformatted(name);
        ImGui::PopFont();
        ui::explain(what, why);
    };
    auto say = [&](const std::string& s) {
        m_status = s;
        m_statusUntil = float(ImGui::GetTime()) + 4.0f;
    };

    // ---- screen-space GI
    ImGui::BeginChild("##giscreen", ImVec2(colW, h), ImGuiChildFlags_None);
    heading(nf::CodVm, ui::Colour::Cyan, "On screen", "Screen-space GI",
            "Light bounced off what is on screen (a red wall tints the floor beside it) and shadow in corners and under things, one frame late. "
            "A compute pass; the player's Graphics settings switch it (Global illumination).");
    {
        bool on = app->screenGi();
        ui::pushIconTint(ui::colour(on ? ui::Colour::Good : ui::Colour::Muted));
        if (ui::toggle(on ? nf::CodPassFilled : nf::CodCircleLarge, on ? "On" : "Off", &on, "Screen-space GI",
                       "On or off for now (the player's setting decides when the game starts).")) {
            app->setScreenGi(on);
            m_undo.push({ "Bounce light: screen GI", [app, on] { app->setScreenGi(!on); }, [app, on] { app->setScreenGi(on); } });
        }
        ui::popIconTint();
        ScreenGiSettings& gi = app->screenGiSettings();
        const ScreenGiSettings start = gi;
        EditTrack t;
        ImGui::BeginDisabled(!app->screenGi());
        if (beginRows("##girows")) {
            rowName("Directions", "Slices", "How many directions each pixel looks along (each both ways). More: smoother, slower.");
            t.changed |= ImGui::SliderInt("##slices", &gi.slices, 1, 8);
            t.note();
            rowName("Steps", "Steps", "Depth samples each way. More: finds thin things further off, slower.");
            t.changed |= ImGui::SliderInt("##steps", &gi.steps, 2, 32);
            t.note();
            rowName("Reach", "Radius", "How far a surface gathers light from, in metres.");
            slider("##radius", gi.radius, 0.1f, 10.0f, "%.2f m", t, ImGuiSliderFlags_Logarithmic);
            rowName("Thickness", "Thickness", "How deep each thing on screen is taken to be: light passes behind thinner things (a pole doesn't darken the wall).");
            slider("##thick", gi.thickness, 0.01f, 2.0f, "%.2f m", t, ImGuiSliderFlags_Logarithmic);
            rowName("Old way", "Horizon only", "Every sample infinitely thick, as GTAO does: the reference this method beats. To compare.");
            t.changed |= ImGui::Checkbox("##horizon", &gi.horizonOnly);
            t.note();
            ImGui::EndTable();
        }
        ImGui::EndDisabled();
        if (t.activated && !c.giDragging) {
            c.giStart = start;
            c.giDragging = true;
        }
        if (c.giDragging && !ImGui::IsAnyItemActive()) {
            c.giDragging = false;
            const ScreenGiSettings was = c.giStart, is = gi;
            m_undo.push({ "Bounce light: screen GI settings", [app, was] { app->screenGiSettings() = was; }, [app, is] { app->screenGiSettings() = is; } });
        }
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("It only sees what is on screen: light from behind the camera comes from the probes.");
        ImGui::PopTextWrapPos();
    }
    ImGui::EndChild();
    ImGui::SameLine();

    // ---- light probes
    ImGui::BeginChild("##giprobes", ImVec2(colW, h), ImGuiChildFlags_None);
    heading(nf::CodCircuitBoard, ui::Colour::Teal, "Probes", "Light probes",
            "Points through the level that hold the light from all round them, baked by tracing rays: in rooms the sky's blue goes, beside a sunlit "
            "wall its colour comes. Used in place of the sky's light inside their box.");
    {
        const LightProbeGrid& grid = app->lightProbes();
        const float progress = app->lightProbeBakeProgress();
        if (grid.empty() && progress < 0.0f) {
            ImGui::TextDisabled("None baked: bake some below (or the game's probes.bake / probes.load).");
        } else if (!grid.empty()) {
            const glm::ivec3 d = grid.dims();
            ImGui::Text("%d x %d x %d probes, %.1f m apart", d.x, d.y, d.z, double(grid.cell().x));
            ImGui::SetItemTooltip("From %.1f, %.1f, %.1f to %.1f, %.1f, %.1f; %d inside walls (they take their neighbours' light)", double(grid.min().x),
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
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, colourVec(ui::Colour::Teal));
            ImGui::ProgressBar(progress, ImVec2(-FLT_MIN, 0.0f), "baking");
            ImGui::PopStyleColor();
        }
        if (app->lightProbesLive()) {
            ImGui::PushTextWrapPos(0.0f);
            if (app->lightProbesInstant())
                ImGui::TextColored(colourVec(ui::Colour::Good), "Instant bounce: %.1f ms a frame, %zu patches", double(app->instantProbeMs()),
                                   app->instantProbePatches());
            else
                ImGui::TextColored(colourVec(ui::Colour::Good), "Live: %llu sweeps", static_cast<unsigned long long>(app->liveProbeSweeps()));
            ImGui::PopTextWrapPos();
            if (app->lightProbesInstant() && app->instantProbeBuild() < 1.0f) {
                ImGui::ProgressBar(app->instantProbeBuild(), ImVec2(-FLT_MIN, 0.0f), "building");
            }
        }
        if (beginRows("##proberows")) {
            rowName("Used", "Probes used", "Lit surfaces take their light (off: the sky's light as if there were none, to compare). They stay baked.");
            bool shown = app->lightProbesShown();
            if (ImGui::Checkbox("##shown", &shown)) {
                app->setLightProbesShown(shown);
                m_undo.push({ "Bounce light: probes used", [app, shown] { app->setLightProbesShown(!shown); },
                              [app, shown] { app->setLightProbesShown(shown); } });
            }
            rowName("No leaks", "Probe visibility", "Each probe lights only what its rays could see, so light doesn't leak through walls (DDGI's depth test).");
            bool vis = app->lightProbeVisibility();
            if (ImGui::Checkbox("##vis", &vis)) {
                app->setLightProbeVisibility(vis);
                m_undo.push({ "Bounce light: probe visibility", [app, vis] { app->setLightProbeVisibility(!vis); },
                              [app, vis] { app->setLightProbeVisibility(vis); } });
            }
            rowName("Glow", "Glow lights", "How much glowing materials light the probes: the game's scale (probes.glow); the player's setting scales it again.");
            float glow = app->glowLightGame();
            if (ImGui::SliderFloat("##glow", &glow, 0.0f, 4.0f, "%.2f")) app->setGlowLight(glow, app->glowLightPlayer());
            rowName("In view", "Show the probes", "Draws each probe in the scene view, coloured by the light it holds (towards the camera), and their box.");
            ImGui::Checkbox("##showprobes", &c.showProbes);
            ImGui::EndTable();
        }
        ImGui::SeparatorText("Bake");
        if (beginRows("##bakerows")) {
            rowName("From", "The box's low corner", "Where the probes start (metres).");
            ImGui::DragFloat3("##bmin", &c.bake.min.x, 0.1f, -10000.0f, 10000.0f, "%.1f");
            rowName("To", "The box's high corner", "Where they end.");
            ImGui::DragFloat3("##bmax", &c.bake.max.x, 0.1f, -10000.0f, 10000.0f, "%.1f");
            rowName("Apart", "Spacing", "Metres between probes (grown if the box would need more than 32 768).");
            ImGui::SliderFloat("##spacing", &c.bake.spacing, 0.25f, 50.0f, "%.2f m", ImGuiSliderFlags_Logarithmic);
            rowName("Rays", "Rays per probe", "More: less noise in the probes, a slower bake.");
            ImGui::SliderInt("##rays", &c.bake.rays, 16, 2048, "%d", ImGuiSliderFlags_Logarithmic);
            rowName("Bounces", "Bounces", "1: the sky, and the sun on what the rays hit; 2 and more: the light on those from the probes too.");
            ImGui::SliderInt("##bounces", &c.bake.bounces, 1, 4);
            rowName("Surfaces", "Albedo", "What surfaces reflect where the game doesn't say (a body's colour when it does).");
            ImGui::SliderFloat("##albedo", &c.bake.albedo, 0.0f, 0.95f, "%.2f");
            ImGui::EndTable();
        }
        const glm::ivec3 would = glm::max(glm::ivec3(glm::floor((c.bake.max - c.bake.min) / std::max(c.bake.spacing, 0.25f))) + 1, glm::ivec3(1));
        ImGui::TextDisabled("About %d x %d x %d = %d probes", would.x, would.y, would.z, would.x * would.y * would.z);
        if (ui::button(nf::CodScreenFull, "Fit the level", "The box round the level's static bodies, a metre past the walls and from the floor up (as probes.bake does).")) {
            glm::vec3 lo, hi;
            if (app->staticSceneBounds(lo, hi)) {
                c.bake.min = lo - glm::vec3(1.0f, 0.0f, 1.0f);
                c.bake.max = hi + glm::vec3(1.0f);
            } else {
                say("No static bodies to fit the box round.");
            }
        }
        ImGui::SameLine();
        ui::pushIconTint(ui::colour(ui::Colour::Teal));
        if (ui::button(nf::CodPlay, "Bake", "Bakes the probes in this box, a few milliseconds a frame (the old ones stay until it is done).")) {
            if (!app->bakeLightProbes(c.bake)) say("Light probes need the physics world or models to bake through.");
        }
        ui::popIconTint();
        bool autoBake = app->lightProbeAutoBake();
        ImGui::SameLine();
        if (ui::toggle(nf::CodSync, "Again by itself", &autoBake, "Bake again by itself",
                       "Bakes again with these settings once what the probes see (models, the sun, lamps, static bodies) has changed and held still a second.")) {
            app->setLightProbeAutoBake(autoBake, c.bake);
        }
        ImGui::SeparatorText("Live");
        ImGui::BeginDisabled(app->lightProbes().empty());
        bool live = app->lightProbesLive();
        if (ui::toggle(nf::CodPulse, "Live", &live, "Live probes",
                       "The grid keeps relighting itself, a slice of probes a frame: a sun going down, a lamp switched on or a door opened, and the light "
                       "off screen follows in a second or two.")) {
            app->setLightProbesLive(live, c.bake, c.keep, c.budget, c.instant);
        }
        ImGui::SameLine();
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
            ImGui::EndTable();
        }
        ImGui::EndDisabled();
        ImGui::SeparatorText("Keep");
        ImGui::SetNextItemWidth(fs * 8.0f);
        ImGui::InputText("##probename", c.saveName, sizeof c.saveName, ImGuiInputTextFlags_CharsNoBlank);
        ui::explain("Name", "The file's name: probes/<name>.kkprobes; the game loads it with probes.load(\"name\").");
        ImGui::SameLine();
        ImGui::BeginDisabled(app->lightProbes().empty() || c.saveName[0] == 0);
        if (ui::button(nf::CodSave, "Save", "Writes the probes as they are now, so the game can load them instead of baking.")) {
            std::error_code ec;
            std::filesystem::create_directories("probes", ec);
            const std::string path = std::string("probes/") + c.saveName + ".kkprobes";
            say(app->lightProbes().save(path) ? "Saved " + path + " (probes.load(\"" + c.saveName + "\"))" : "Not saved: " + path);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ui::button(nf::CodCopy, "Copy as Lua", "Copies probes.bake{...} with these settings, for the game's script.")) {
            char t[512];
            std::snprintf(t, sizeof t, "probes.bake{ min = {%.1f, %.1f, %.1f}, max = {%.1f, %.1f, %.1f}, spacing = %.2f, rays = %d, bounces = %d, albedo = %.2f%s%s }",
                          double(c.bake.min.x), double(c.bake.min.y), double(c.bake.min.z), double(c.bake.max.x), double(c.bake.max.y), double(c.bake.max.z),
                          double(c.bake.spacing), c.bake.rays, c.bake.bounces, double(c.bake.albedo), app->lightProbeAutoBake() ? ", auto = true" : "",
                          app->lightProbesLive() ? (c.instant ? ", live = true, instant = true" : ", live = true") : "");
            ImGui::SetClipboardText(t);
            say(std::string("Copied: ") + t);
        }
    }
    ImGui::EndChild();
    ImGui::SameLine();

    // ---- light portals
    ImGui::BeginChild("##giportals", ImVec2(0, h), ImGuiChildFlags_None);
    heading(nf::CodWindow, ui::Colour::Lilac, "Portals", "Light portals",
            "Windows and doorways that let the sky into a room: inside a portal's room the sky's light is what comes in through its windows (and a "
            "little more), so a room is dim except where its windows face, live with the time of day. Placed by the game (portal.add).");
    {
        LightPortals& set = l.portals;
        if (beginRows("##portalrows")) {
            rowName("Left over", "Leak", "The share of the open sky's light left inside a portal's room (light that bounced about it). portal.leak(x).");
            const float was = set.leak;
            ImGui::SliderFloat("##leak", &set.leak, 0.0f, 1.0f, "%.2f");
            if (ImGui::IsItemActivated()) c.leakStart = was;
            if (ImGui::IsItemDeactivatedAfterEdit()) {
                const float before = c.leakStart, after = set.leak;
                m_undo.push({ "Bounce light: portal leak", [app, before] { app->lighting().portals.leak = before; },
                              [app, after] { app->lighting().portals.leak = after; } });
            }
            rowName("In view", "Show the portals", "Draws each portal and its room's box in the scene view.");
            ImGui::Checkbox("##showportals", &c.showPortals);
            ImGui::EndTable();
        }
        if (set.portals.empty()) {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("None: this level has no portals (portal.add{...} in its script).");
            ImGui::PopTextWrapPos();
        }
        for (size_t i = 0; i < set.portals.size(); ++i) {
            const LightPortal& p = set.portals[i];
            ImGui::PushID(int(i));
            const bool picked = m_hasSelection && m_selected.kind == Item::Kind::Portal && m_selected.id == uint32_t(i);
            char label[96];
            std::snprintf(label, sizeof label, "Portal %zu   %.1f x %.1f m", i, double(glm::length(p.halfU) * 2.0f), double(glm::length(p.halfV) * 2.0f));
            ui::icon(nf::CodWindow, ui::colour(int(i) < LightPortals::kMax ? ui::Colour::Lilac : ui::Colour::Muted));
            ImGui::SameLine();
            if (ImGui::Selectable(label, picked, ImGuiSelectableFlags_AllowDoubleClick)) {
                pickInScene(int(Item::Kind::Portal), uint32_t(i));
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) frameSelection();
            }
            ImGui::SetItemTooltip("At %.1f, %.1f, %.1f; strength %.2f%s. Click: pick it (the inspector shows its tint and strength, the handles move it with "
                                  "its room).",
                                  double(p.center.x), double(p.center.y), double(p.center.z), double(p.intensity),
                                  int(i) < LightPortals::kMax ? "" : "; past the 8 the engine uses, so it does nothing");
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
}

// ---------------------------------------------------------------- the scene view

void EditorModule::lookOverlay(ImDrawList* dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    if (!m_lookView || !m_lightsView) return;
    const int view = lookViewShown();
    if (view < 0) return;
    LightsViewState& c = lightsView();
    Application* app = m_app;
    auto line = [&](const glm::vec3& a, const glm::vec3& b, ImU32 colour, float width) {
        glm::vec2 pa, pb;
        if (editor::projectSegment(viewProj, rect, a, b, pa, pb)) ui::line(dl, ImVec2(pa.x, pa.y), ImVec2(pb.x, pb.y), colour, width);
    };
    auto box = [&](const glm::vec3& lo, const glm::vec3& hi, ImU32 colour, float width) {
        for (const auto& e : editor::boxEdges()) line(editor::boxCorner(lo, hi, e[0]), editor::boxCorner(lo, hi, e[1]), colour, width);
    };
    // Lights view: the picked lamp's reach, as three rings.
    if (view == 2 && c.showRanges && m_hasSelection && m_selected.kind == Item::Kind::Light) {
        const Light* li = slotLight(*app, int(m_selected.id));
        if (li && !li->isDirectional && li->range > 0.0f) {
            constexpr int kSteps = 64;
            const ImU32 col = ui::colour(ui::Colour::Warn, 0.7f);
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
        const float r = std::max(2.0f, ImGui::GetFontSize() * 0.22f);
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
                    dl->AddCircleFilled(ImVec2(at.x, at.y), r + 1.0f, ui::colour(ui::Colour::Night, 0.8f));
                    dl->AddCircleFilled(ImVec2(at.x, at.y), r, ui::srgb(shown.r, shown.g, shown.b));
                }
    }
    // The portals: the opening, which way the light comes in, and the room it lights.
    if (c.showPortals) {
        const LightPortals& set = app->lighting().portals;
        for (size_t i = 0; i < set.portals.size(); ++i) {
            const LightPortal& p = set.portals[i];
            const bool picked = m_hasSelection && m_selected.kind == Item::Kind::Portal && m_selected.id == uint32_t(i);
            const ImU32 col = ui::colour(ui::Colour::Lilac, picked ? 1.0f : 0.8f);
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

} // namespace kke
