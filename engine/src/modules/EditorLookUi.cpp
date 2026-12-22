// Credit: see khy/ToneMap.h.
// The editor's Lighting panel (phase 3, docs/EDITOR.md "The Lighting
// panel"): the scene's look in one place, live. On the left the moods, each
// with its sky in miniature, to switch to; in the middle the sky dome from
// above with the sun on it (drag it where the light should come from), the
// camera's view and the fill light, and under it the clock's whole day; on
// the right the sky (photo or colours), the fog with how far one sees, the
// colour look with its curve and a chart, and how alive the sky is. Every
// swatch goes through the game's own tone curve, exposure, look and LUT, so
// it shows what the screen shows. What a mood holds is saved to the game's
// own copy of it (Ctrl+S); the sums are in khy/EditorLook.h (tested).
#include "khy/modules/EditorModule.h"
#include "khy/Text.h"
#include "khy/Index.h"
#include "khy/Steps.h"

#include "EditorLookRows.h"
#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/ColorLut.h"
#include "khy/DayNight.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorIconsNerd.h"
#include "khy/EditorLook.h"
#include "khy/EditorUi.h"
#include "khy/Log.h"
#include "khy/Mood.h"
#include "khy/ScriptClock.h"
#include "khy/Sky.h"
#include "khy/ToneMap.h"
#include "khy/modules/ScriptModule.h"

#include <glm/glm.hpp>
#include "khy/Gui.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
namespace nf = ui::icons::nf;
using namespace editor_windows;
using namespace look_rows;

struct LookViewState {
    // A mood in the gallery: enough of it to draw its sky in miniature.
    struct Card {
        std::string name, title, description, error;
        bool ok = false;
        Sky sky; // turned so its sun is where the mood puts it
        std::shared_ptr<const SkyImage> image;
        float imageScale = 1.0f;
        float sunAzimuth = 215.0f, sunElevation = 35.0f;
        glm::vec3 sunColour{ 1.0f };
        float exposure = 1.0f;
        ColorGrade grade;
        std::shared_ptr<const ColorLut> lut;
        bool fog = false;
        std::vector<glm::vec3> dome; // its sky's light, kThumbRings x kThumbSegments
        std::vector<uint32_t> shown; // the same as the screen shows it (made on the UI thread)
        int toneShown = -1;
    };
    std::future<std::vector<Card>> scan;
    std::vector<Card> cards;
    bool scanWanted = true;
    // The big dome: the sky's light per cell, made again when the sky or the look changes.
    std::string domeKey;
    std::vector<uint32_t> dome;
    // The clock's day, made again when its settings change.
    std::string dayKey;
    std::vector<editor::DayHour> day;
    std::vector<uint32_t> dayShown;
    int sideTab = 0, wantTab = -1;
    int view = 0, viewWant = -1; // the Mood, Weather, Lights or Bounce light view
    bool before = false; // showing the mood as its file has it
    Mood live;           // what was live when Before went on
    Mood dragStart;      // the mood when a drag started: the whole drag is one undo step
    bool dragging = false;
    bool sunDrag = false, dayDrag = false;
    SkyLife lifeStart;
    bool lifeDragging = false;
    bool visible = false;
    std::vector<std::string> skies, luts;
    std::filesystem::path listsFor;
    char newName[64] = {};
    char newTitle[96] = {};
    std::string switchTo; // a mood to go to once its unsaved changes are dealt with
    std::string want, wantTabName; // KHY_EDITOR_LOOK
    int wantFrames = 0;
};

namespace {

constexpr int kRings = 24, kSegments = 72;          // the big dome
constexpr int kThumbRings = 6, kThumbSegments = 24; // a gallery card's
constexpr int kDaySamples = 96;                     // the day strip: every quarter of an hour
constexpr float kDomeOver = 1.12f;                  // the dome draws a little below the horizon (to -10.8 degrees)

uint32_t shownColour(const glm::vec3& light, const PostParams& post, const ColorLut* lut, float alpha = 1.0f) {
    const glm::vec3 c = editor::displayColour(light, post, lut);
    return ui::srgb(c.r, c.g, c.b, alpha);
}

float linearToSrgb(float c) { return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(std::max(c, 0.0f), 1.0f / 2.4f) - 0.055f; }
float srgbToLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }

const char* compassName(float azimuth) {
    static const char* kNames[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    float a = std::fmod(azimuth, 360.0f);
    if (a < 0.0f) a += 360.0f;
    return kNames[int(std::floor((a + 22.5f) / 45.0f)) % 8];
}

std::string hourText(float hour) {
    float h = std::fmod(hour, 24.0f);
    if (h < 0.0f) h += 24.0f;
    const int minutes = int(std::floor(h * 60.0f + 0.5f)) % (24 * 60);
    char t[32]; // any int, so no compiler sees a cut
    std::snprintf(t, sizeof t, "%02d:%02d", minutes / 60, minutes % 60);
    return t;
}

std::string skyKey(const Sky& s) {
    char t[512];
    std::snprintf(t, sizeof t, "%d|%g %g %g|%g %g %g|%g %g %g|%g|%g|%g", int(s.kind), double(s.zenith.r), double(s.zenith.g),
                  double(s.zenith.b), double(s.horizon.r), double(s.horizon.g), double(s.horizon.b), double(s.ground.r), double(s.ground.g),
                  double(s.ground.b), double(s.horizonFalloff), double(s.yawDegrees), double(s.intensity));
    return std::string(t) + "|" + s.image;
}

std::string postKey(const PostParams& p, const ColorLut* lut) {
    char t[256];
    std::snprintf(t, sizeof t, "%g %g|%g %g %g %g|%g %g %g|%g %g %g|%p", double(p.tone.x), double(p.tone.y), double(p.lookSlope.r), double(p.lookSlope.g),
                  double(p.lookSlope.b), double(p.lookSlope.a), double(p.lookOffset.r), double(p.lookOffset.g), double(p.lookOffset.b),
                  double(p.lookPower.r), double(p.lookPower.g), double(p.lookPower.b), static_cast<const void*>(lut));
    return t;
}

// The image an image sky reads, and how bright it is drawn (SkyResolver: normalise x intensity).
std::shared_ptr<const SkyImage> skyImageOf(const Sky& sky, float& scale) {
    scale = 1.0f;
    if (sky.kind != Sky::Kind::Image) return nullptr;
    std::string err;
    auto img = SkyImage::cached(sky.image, &err);
    if (img) scale = img->analysis().normalise * sky.intensity;
    return img;
}

// The gallery reads every mood on a worker: decoding their sky photos takes a moment.
std::vector<LookViewState::Card> readMoods() {
    std::vector<LookViewState::Card> out;
    for (const std::string& name : listMoods()) {
        LookViewState::Card c;
        c.name = name;
        std::string err;
        const std::optional<Mood> m = loadMood(name, &err);
        if (!m) {
            c.error = err;
            out.push_back(std::move(c));
            continue;
        }
        c.ok = true;
        c.title = m->title.empty() ? name : m->title;
        c.description = m->description;
        c.sky = m->sky;
        if (c.sky.kind == Sky::Kind::None) {
            c.sky.kind = Sky::Kind::Gradient; // the renderer's clear colour: shown as the default gradient
        }
        c.sunAzimuth = m->sunAzimuthDegrees;
        c.sunElevation = m->sunElevationDegrees.value_or(35.0f);
        c.sunColour = m->sunColor.value_or(c.sky.sunColor);
        c.image = skyImageOf(c.sky, c.imageScale);
        if (c.image && c.image->analysis().hasSun) {
            const SkyImage::Analysis& a = c.image->analysis();
            c.sky.yawDegrees = m->sunAzimuthDegrees - azimuthOf(a.sunDirection);
            if (!m->sunElevationDegrees) c.sunElevation = a.sunElevationDegrees;
            if (!m->sunColor) c.sunColour = a.sunColor;
        }
        c.exposure = m->exposure;
        c.grade = m->grade;
        c.lut = m->lut;
        c.fog = m->fog.enabled;
        c.dome = editor::skyDomeLight(c.sky, c.image.get(), c.imageScale, kThumbRings, kThumbSegments);
        out.push_back(std::move(c));
    }
    return out;
}

glm::vec2 domePoint(glm::vec2 centre, float radius, float azimuth, float elevation) {
    const glm::vec2 o = editor::domeOffset(azimuth, elevation);
    return glm::vec2(centre.x + o.x * radius, centre.y + o.y * radius);
}

// The dome's cells, ring by ring from the zenith, as khy::editor::skyDomeLight lays them out.
void drawDomeCells(gui::DrawList dl, glm::vec2 c, float radius, const std::vector<uint32_t>& colours, int rings, int segments) {
    if (colours.size() < khy::toIndex(rings * segments)) return;
    for (int r = 0; r < rings; ++r) {
        const float r0 = radius * float(r) / float(rings), r1 = radius * float(r + 1) / float(rings);
        for (int g = 0; g < segments; ++g) {
            const float a0 = glm::radians(360.0f * float(g) / float(segments)), a1 = glm::radians(360.0f * float(g + 1) / float(segments));
            // A hair wider than the cell so no seams show between them.
            const float s0 = std::sin(a0 - 0.004f), c0 = std::cos(a0 - 0.004f), s1 = std::sin(a1 + 0.004f), c1 = std::cos(a1 + 0.004f);
            const uint32_t col = colours[khy::toIndex(r * segments + g)];
            dl.addQuadFilled(glm::vec2(c.x + r0 * s0, c.y - r0 * c0), glm::vec2(c.x + (r1 + 0.5f) * s0, c.y - (r1 + 0.5f) * c0),
                              glm::vec2(c.x + (r1 + 0.5f) * s1, c.y - (r1 + 0.5f) * c1), glm::vec2(c.x + r0 * s1, c.y - r0 * c1), col);
        }
    }
}

// Three numbers with red, green and blue bars, and a swatch that opens a
// picker (in sRGB, as pickers are; brighter-than-white colours keep their
// brightness). `v` is linear.
bool colourRow(const char* id, glm::vec3& v, float most, EditTrack& t) {
    gui::pushId(id);
    bool changed = false;
    const float gap = std::round(gui::style().itemSpacing.x * 0.6f), swatch = gui::frameHeight();
    const float w = std::max(16.0f, (gui::contentRegionAvail().x - swatch - gap * 3.0f) / 3.0f);
    static constexpr ui::Colour kBar[] = { ui::Colour::Bad, ui::Colour::Good, ui::Colour::Info };
    static constexpr const char* kNames[] = { "red", "green", "blue" };
    for (int k = 0; k < 3; ++k) {
        if (k) gui::sameLine(0.0f, gap);
        gui::pushId(k);
        gui::setNextItemWidth(w);
        const glm::vec2 at = gui::cursorScreenPos();
        changed |= gui::dragFloat("##c", &v[k], 0.005f, 0.0f, most, "%.3f");
        t.note();
        ui::itemTip("%s, linear light (Ctrl+click to type)", kNames[k]);
        gui::windowDrawList().addRectFilled(at, glm::vec2(at.x + 3.0f, at.y + gui::itemRectSize().y), ui::colour(kBar[k]), 2.0f);
        gui::popId();
    }
    gui::sameLine(0.0f, gap);
    const float peak = std::max({ v.r, v.g, v.b, 1.0f });
    const glm::vec3 unit = v / peak;
    glm::vec4 shown(linearToSrgb(unit.r), linearToSrgb(unit.g), linearToSrgb(unit.b), 1.0f);
    if (gui::colorButton("##swatch", shown, gui::ColorEditFlags::NoTooltip, glm::vec2(swatch, swatch))) gui::openPopup("##pick");
    ui::itemTip("Pick the colour (the wheel, hex, HSV)%s", peak > 1.0f ? "; it stays as bright as it is" : "");
    if (gui::beginPopup("##pick")) {
        float rgb[3] = { shown.x, shown.y, shown.z };
        if (gui::colorPicker3("##picker", rgb, gui::ColorEditFlags::PickerHueWheel | gui::ColorEditFlags::DisplayHex)) {
            v = glm::vec3(srgbToLinear(rgb[0]), srgbToLinear(rgb[1]), srgbToLinear(rgb[2])) * peak;
            changed = true;
        }
        t.note();
        gui::endPopup();
    }
    gui::popId();
    t.changed |= changed;
    return changed;
}

} // namespace

LookViewState& EditorModule::lookView() const {
    if (!m_lookView) m_lookView = std::make_shared<LookViewState>();
    return *m_lookView;
}

// ---------------------------------------------------------------- edits

void EditorModule::lookStep(const std::string& label, const Mood& before, const Mood& after) {
    // With "Before" on, the step's mood is shown at once and Before is off: switching it off later must not put the older one back.
    auto put = [this](const Mood& mood) {
        lookView().before = false;
        m_app->setMoodValues(mood);
        m_moodEdited = true;
    };
    m_undo.push({ label, [put, before] { put(before); }, [put, after] { put(after); } });
}

void EditorModule::lookBeforeOff() {
    LookViewState& c = lookView();
    if (!c.before) return;
    c.before = false;
    if (c.live.name == m_app->mood().name) m_app->setMoodValues(c.live); // else the game went to another mood meanwhile
}

// Puts this frame's edits of the mood into the game, and makes the undo
// step: one for a whole drag, one for a click.
void EditorModule::lookFinish(const char* label, const Mood& start, const Mood& now, bool activated, bool released, bool changed) {
    LookViewState& c = lookView();
    if (activated && !c.dragging) {
        c.dragStart = start;
        c.dragging = true;
    }
    if (changed) {
        m_app->setMoodValues(now);
        m_moodEdited = true;
    }
    if (released && c.dragging) {
        c.dragging = false;
        lookStep(std::string("Lighting: ") + label, c.dragStart, now);
    } else if (changed && !gui::isAnyItemActive()) {
        c.dragging = false;
        lookStep(std::string("Lighting: ") + label, start, now);
    } else if (c.dragging && !gui::isAnyItemActive()) {
        c.dragging = false; // ended without a change
    }
}

bool EditorModule::saveMood(std::string* message) {
    auto say = [&](const std::string& m) {
        if (message) *message = m;
    };
    if (!m_moodEdited) {
        say("The mood has nothing new to save.");
        return true;
    }
    lookBeforeOff(); // the running game has the saved mood while it is on: what is saved is the changed one
    if (m_app->mood().name.empty()) {
        say("No mood to save: the game set its light in code.");
        return false;
    }
    if (gameMoodFolder().empty()) {
        say("The mood isn't saved: this game has no folder of its own for moods (it runs no scripts).");
        return false;
    }
    const std::filesystem::path to = gameMoodFolder() / (m_app->mood().name + ".yaml");
    std::string error;
    if (!saveMoodChanges(m_app->mood(), to, &error)) {
        say("The mood isn't saved: " + error);
        return false;
    }
    m_moodEdited = false;
    say("Mood saved to " + to.string());
    return true;
}

bool EditorModule::showLook(const std::string& mood, const std::string& tab) {
    openView(Workspace::Scene);
    LookViewState& c = lookView();
    m_showLook = true;
    m_prefs.showPanel = true;
    focusWindow(kLook);
    static const char* kTabs[] = { "sky", "fog", "colour", "life" };
    for (int i = 0; i < 4; ++i)
        if (tab == kTabs[i] || (tab == "color" && i == 2)) c.wantTab = i;
    if (!mood.empty() || !tab.empty()) c.viewWant = 0; // the Mood view
    static const char* kViews[] = { "mood", "weather", "lights", "bounce" };
    for (int i = 0; i < 4; ++i)
        if (tab == kViews[i] || (tab == "gi" && i == 3)) c.viewWant = i; // or another view
    if (!mood.empty() && mood != m_app->mood().name) {
        std::string error;
        lookBeforeOff();
        const Mood before = m_app->mood();
        if (!m_app->pickMood(mood, &error)) {
            log::get(name())->warn("Lighting panel: {}", error);
            return false;
        }
        m_moodEdited = false;
        Application* app = m_app;
        const std::string was = before.name;
        m_undo.push({ "Lighting: mood " + mood,
                      [app, was, before] {
                          if (!was.empty()) app->pickMood(was);
                          app->setMoodValues(before);
                      },
                      [app, mood] { app->pickMood(mood); } });
    }
    return true;
}

int EditorModule::lookViewShown() const {
    if (!m_lookView || !m_lookView->visible || !m_showLook) return -1;
    return m_lookView->view;
}

void EditorModule::showLookView(int view) {
    openView(Workspace::Scene);
    lookView().viewWant = view;
    m_showLook = true;
    m_prefs.showPanel = true;
    focusWindow(kLook);
}

void EditorModule::watchForLook(const std::string& spec) {
    LookViewState& c = lookView();
    const std::string s = spec == "1" ? std::string() : spec;
    const size_t colon = s.find(':');
    c.want = s.substr(0, colon);
    c.wantTabName = colon == std::string::npos ? std::string() : s.substr(colon + 1);
    if (c.want.empty()) c.want = " "; // the panel only
    c.wantFrames = 4;
}

// ---------------------------------------------------------------- the panel

void EditorModule::lookPanel() {
    LookViewState& c = lookView();
    weatherSample();
    if (c.wantFrames > 0 && --c.wantFrames == 0 && !c.want.empty()) {
        showLook(c.want == " " ? std::string() : c.want, c.wantTabName);
        c.want.clear();
    }
    if (!m_showLook) {
        c.visible = false;
        return;
    }
    const std::string title = std::string(ui::utf8(tb::Bulb).s) + "  Lighting" + kLook;
    c.visible = gui::begin(title.c_str(), &m_showLook);
    if (!c.visible) {
        gui::end();
        return;
    }
    // The gallery's moods, read on a worker.
    if (c.scanWanted && !c.scan.valid()) {
        c.scanWanted = false;
        c.scan = std::async(std::launch::async, readMoods);
    }
    if (c.scan.valid() && c.scan.wait_for(std::chrono::seconds(0)) == std::future_status::ready) c.cards = c.scan.get();

    // Two views: the mood (its sky, sun, day, fog and colour) and the weather over it.
    if (gui::beginTabBar("##lookviews")) {
        auto view = [&](int i, ui::Icon icon, const char* name, const char* tip) {
            const std::string label = std::string(ui::utf8(icon).s) + "  " + name + "###lookview" + std::to_string(i);
            // The weather's glyph is in the Nerd font only; the others are in the UI font (the Nerd font
            // has no Tabler glyphs, so they showed as "?").
            const bool nerd = icon.set == ui::IconSet::Nerd;
            if (nerd) ui::pushFont(ui::font(ui::Font::Nerd));
            // Its width from this font, or the bar measures it with another and cuts the name short.
            gui::setNextItemWidth(gui::calcTextSize(label.c_str(), nullptr, true).x + gui::style().framePadding.x * 2.0f + 2.0f);
            const bool open = gui::beginTabItem(label.c_str(), nullptr, c.viewWant == i ? gui::TabItemFlags::SetSelected : 0);
            if (nerd) gui::popFont();
            ui::itemTip("%s: %s", name, tip);
            if (c.viewWant == i) c.viewWant = -1;
            if (open) c.view = i;
            return open;
        };
        const std::string tallLabel = std::string(ui::utf8(m_tallPanel ? tb::Minimize : tb::Maximize).s);
        if (gui::tabItemButton(tallLabel.c_str(), gui::TabItemFlags::Trailing | gui::TabItemFlags::NoTooltip)) setTallPanel(!m_tallPanel);
        ui::explain(m_tallPanel ? "Back to the normal panel" : "Taller panel",
                    "Makes the bottom panel about half the window (the scene view shrinks above it); again to put it back.");
        if (view(0, tb::Bucket, "Mood", "The named look: sky, sun, the clock's day, fog and colour, saved to the mood's file.")) {
            lookMoodView();
            gui::endTabItem();
        }
        if (view(1, nf::WeatherDayStormShowers, "Weather",
                 "The weather over the mood: its types, how it changes, live graphs, the wind and lightning. Live: the game's scripts set it.")) {
            weatherPanel();
            gui::endTabItem();
        }
        if (view(2, tb::Bulb, "Lights",
                 "Every light in the scene in one table: where it comes from, its colour, strength, reach and shadows, and which light this spot.")) {
            lightsPanel();
            gui::endTabItem();
        }
        if (view(3, tb::Cpu2, "Bounce light",
                 "The light that comes back off things: screen-space GI, the light probes (bake, live, instant) and the light portals.")) {
            giPanel();
            gui::endTabItem();
        }
        gui::endTabBar();
    }
    gui::end();
}

void EditorModule::lookMoodView() {
    LookViewState& c = lookView();
    const float fs = gui::fontSize();
    const Mood& mood = m_app->mood();
    const bool hasMood = !mood.name.empty();
    // The toolbar: which mood, then compare, save, revert, save as.
    ui::icon(tb::Bucket, ui::colour(ui::Colour::Cyan));
    gui::sameLine();
    if (hasMood) {
        gui::textUnformatted(mood.title.empty() ? mood.name.c_str() : mood.title.c_str());
        ui::explain("The mood", "The named look the scene uses (khy/Mood.h): its sky, sun, fill light, fog, colour look and exposure, in one small file. "
                                "Pick another on the left.");
        gui::sameLine();
        gui::textDisabled("%s%s", mood.name.c_str(), m_moodEdited ? "  (changed)" : "");
        if (gui::isItemHovered(gui::HoveredFlags::ForTooltip)) gui::setTooltip("%s", mood.file.generic_string().c_str());
    } else {
        ui::hintf("No mood: the game sets its light in code. Pick a mood on the left to start from one.");
    }
    if (hasMood) {
        gui::sameLine();
        gui::textDisabled("|");
        gui::sameLine();
        bool before = c.before;
        ui::pushIconTint(ui::colour(before ? ui::Colour::Warn : ui::Colour::Mist));
        if (ui::toggle(tb::FileDiff, "Before", &before, "The mood as saved",
                       "Shows the mood as its file has it, to compare with your changes; off puts your changes back. Nothing changes while it is on.")) {
            if (before) {
                c.live = mood;
                std::string err;
                if (std::optional<Mood> saved = loadMood(mood.name, &err)) {
                    m_app->setMoodValues(*saved);
                    c.before = true;
                } else {
                    m_status = err;
                    m_statusUntil = float(gui::time()) + 4.0f;
                }
            } else {
                lookBeforeOff();
            }
        }
        ui::popIconTint();
        gui::sameLine();
        gui::beginDisabled(c.before);
        ui::pushIconTint(ui::colour(m_moodEdited ? ui::Colour::Warn : ui::Colour::Muted));
        if (ui::iconButton(tb::DeviceFloppy, "##looksave", m_moodEdited ? "Save the mood" : "Mood saved",
                           "Writes the changed values to the game's own copy of the mood (its moods folder), keeping the file's comments and "
                           "everything else; the game starts with it from then on. Ctrl+S saves it with the rest.")) {
            std::string msg;
            saveMood(&msg);
            m_status = msg;
            m_statusUntil = float(gui::time()) + 4.0f;
        }
        ui::popIconTint();
        gui::sameLine();
        gui::beginDisabled(!m_moodEdited);
        if (ui::iconButton(tb::ArrowBackUp, "##lookrevert", "Back to the saved mood", "Drops what changed since the mood was saved (one undo step).")) {
            std::string err;
            if (std::optional<Mood> saved = loadMood(mood.name, &err)) {
                const Mood was = mood;
                m_app->setMoodValues(*saved);
                lookStep("Lighting: back to saved", was, *saved);
                m_moodEdited = false;
            }
        }
        gui::endDisabled();
        gui::sameLine();
        if (ui::iconButton(tb::FileExport, "##looksaveas", "Save as a new mood",
                           "Keeps the mood as it is now under a new name in the game's moods folder, and switches to it. The one it came from stays as "
                           "it was.")) {
            std::snprintf(c.newName, sizeof c.newName, "%s", editor::freeStem(gameMoodFolder(), mood.name, ".yaml", true).c_str());
            std::snprintf(c.newTitle, sizeof c.newTitle, "%s (2)", (mood.title.empty() ? mood.name : mood.title).c_str());
            gui::openPopup("##lookas");
        }
        gui::endDisabled();
        if (gui::beginPopup("##lookas")) {
            gui::textUnformatted("A new mood from this one");
            ui::inlineLabel("Name ");
            gui::setNextItemWidth(fs * 14.0f);
            gui::inputText("##moodName", c.newName, sizeof c.newName, gui::InputTextFlags::CharsNoBlank);
            ui::explain("Name", "The file's name (letters, digits and _): the game asks for it by this name, mood.set(\"name\").");
            ui::inlineLabel("Title  ");
            gui::setNextItemWidth(fs * 14.0f);
            gui::inputText("##moodTitle", c.newTitle, sizeof c.newTitle);
            ui::explain("Title", "What menus and this panel call it.");
            std::string name = c.newName;
            for (char& ch : name)
                if (!std::isalnum(static_cast<unsigned char>(ch))) ch = '_';
            std::error_code ec;
            const bool taken = !name.empty() && !gameMoodFolder().empty() && std::filesystem::exists(gameMoodFolder() / (name + ".yaml"), ec);
            const bool can = !name.empty() && !gameMoodFolder().empty() && !taken;
            if (gameMoodFolder().empty()) ui::message(ui::Colour::Warn, "This game has no moods folder (it runs no scripts).");
            if (taken) ui::message(ui::Colour::Warn, ("The game has a mood called " + name + " already: give this one another name.").c_str());
            gui::beginDisabled(!can);
            if (ui::button(tb::DeviceFloppy, "Save and use it", "Writes it and switches the scene to it.")) {
                Mood m = mood;
                m.title = c.newTitle;
                const std::filesystem::path to = gameMoodFolder() / (name + ".yaml");
                std::string error;
                if (saveMoodChanges(m, to, &error)) {
                    m_moodEdited = false;
                    m_app->pickMood(name, &error);
                    m_status = "New mood " + to.string();
                    c.scanWanted = true;
                } else {
                    m_status = "Not saved: " + error;
                }
                m_statusUntil = float(gui::time()) + 4.0f;
                gui::closeCurrentPopup();
            }
            gui::endDisabled();
            gui::endPopup();
        }
    }

    // Three columns: the moods, the sky and the day, the details.
    const float h = gui::contentRegionAvail().y;
    const float listW = std::max(fs * 12.0f, gui::contentRegionAvail().x * 0.19f);
    const float sideW = std::max(fs * 17.0f, gui::contentRegionAvail().x * 0.30f);
    gui::beginChild("##lookmoods", glm::vec2(listW, h), gui::ChildFlags::None);
    lookGallery();
    gui::endChild();
    gui::sameLine();
    const float midW = gui::contentRegionAvail().x - sideW - gui::style().itemSpacing.x;
    gui::beginChild("##looksky", glm::vec2(midW, h), gui::ChildFlags::None);
    gui::beginDisabled(c.before);
    const float dayH = std::min(fs * 7.2f, h * 0.42f);
    const float topH = gui::contentRegionAvail().y - dayH - gui::style().itemSpacing.y;
    const float domeW = std::min(topH, midW * 0.48f);
    gui::beginChild("##lookdome", glm::vec2(domeW, topH), gui::ChildFlags::None, gui::WindowFlags::NoScrollbar | gui::WindowFlags::NoScrollWithMouse);
    lookDome();
    gui::endChild();
    gui::sameLine();
    gui::beginChild("##looksun", glm::vec2(0, topH), gui::ChildFlags::None);
    lookSun();
    gui::endChild();
    gui::beginChild("##lookday", glm::vec2(0, 0), gui::ChildFlags::None, gui::WindowFlags::NoScrollbar | gui::WindowFlags::NoScrollWithMouse);
    lookDay();
    gui::endChild();
    gui::endDisabled();
    gui::endChild();
    gui::sameLine();
    gui::beginChild("##lookside", glm::vec2(0, h), gui::ChildFlags::None);
    gui::beginDisabled(c.before);
    lookSide();
    gui::endDisabled();
    gui::endChild();

    // Switching away from a mood with unsaved changes asks first.
    if (!c.switchTo.empty() && !gui::isPopupOpen("##lookswitch")) gui::openPopup("##lookswitch");
    if (gui::beginPopupModal("##lookswitch", nullptr, gui::WindowFlags::AlwaysAutoResize)) {
        gui::text("%s has changes that aren't saved.", mood.name.c_str());
        auto go = [&] {
            const std::string to = c.switchTo;
            c.switchTo.clear();
            showLook(to);
            gui::closeCurrentPopup();
        };
        if (ui::button(tb::DeviceFloppy, "Save them", "Saves the mood, then switches.")) {
            std::string msg;
            if (saveMood(&msg)) go();
            m_status = msg;
            m_statusUntil = float(gui::time()) + 4.0f;
        }
        gui::sameLine();
        if (ui::button(tb::ArrowBackUp, "Drop them", "Switches without saving (Ctrl+Z still brings them back).")) go();
        gui::sameLine();
        if (ui::button(tb::X, "Stay", "Keeps this mood.")) {
            c.switchTo.clear();
            gui::closeCurrentPopup();
        }
        gui::endPopup();
    }
}

void EditorModule::lookGallery() {
    LookViewState& c = lookView();
    const float fs = gui::fontSize();
    const Lighting& l = m_app->lighting();
    if (c.cards.empty()) {
        gui::textDisabled(c.scan.valid() ? "Reading the moods..." : "No moods found (assets/moods, or the game's moods folder).");
        return;
    }
    gui::DrawList dl = gui::windowDrawList();
    const float rowH = fs * 3.1f, r = fs * 1.3f;
    for (LookViewState::Card& card : c.cards) {
        gui::pushId(card.name.c_str());
        const bool current = card.name == m_app->mood().name;
        const glm::vec2 at = gui::cursorScreenPos();
        const bool pickCard = gui::selectable("##card", current, 0, glm::vec2(0, rowH));
        ui::hasTip(); // the mood's title, description, sun and exposure (below)
        if (pickCard && !current) {
            if (m_moodEdited)
                c.switchTo = card.name;
            else
                showLook(card.name);
        }
        if (gui::isItemHovered(gui::HoveredFlags::ForTooltip)) {
            if (card.ok)
                gui::setTooltip("%s (%s)\n%s\nSun from %.0f (%s), %.0f up; exposure %.2f%s", card.title.c_str(), card.name.c_str(), card.description.c_str(),
                                  double(card.sunAzimuth), compassName(card.sunAzimuth), double(card.sunElevation), double(card.exposure),
                                  card.fog ? "; fog" : "");
            else
                gui::setTooltip("%s doesn't read: %s", card.name.c_str(), card.error.c_str());
        }
        const glm::vec2 centre(at.x + fs * 0.4f + r, at.y + rowH * 0.5f);
        if (card.ok) {
            // Its sky in miniature, as the screen would show it with the mood's own exposure and look.
            const int tone = int(l.toneMapper);
            if (card.toneShown != tone || card.shown.size() != card.dome.size()) {
                const PostParams post = makePostParams(l.toneMapper, card.exposure, card.grade);
                card.shown.clear();
                for (const glm::vec3& v : card.dome) card.shown.push_back(shownColour(v, post, card.lut.get()));
                card.toneShown = tone;
            }
            drawDomeCells(dl, centre, r, card.shown, kThumbRings, kThumbSegments);
            dl.addCircle(centre, r, ui::colour(current ? ui::Colour::Neon : ui::Colour::Slate), 32, current ? 2.0f : 1.0f);
            const glm::vec2 sun = domePoint(centre, r, card.sunAzimuth, std::max(card.sunElevation, -9.0f));
            const glm::vec3 sc = glm::clamp(card.sunColour / std::max({ card.sunColour.r, card.sunColour.g, card.sunColour.b, 1e-3f }), 0.0f, 1.0f);
            dl.addCircleFilled(sun, fs * 0.22f, ui::srgb(linearToSrgb(sc.r), linearToSrgb(sc.g), linearToSrgb(sc.b)));
            dl.addCircle(sun, fs * 0.22f, ui::colour(ui::Colour::Night, 0.8f));
        } else {
            dl.addCircle(centre, r, ui::colour(ui::Colour::Bad), 24, 1.5f);
        }
        const float tx = centre.x + r + fs * 0.6f;
        dl.addText(glm::vec2(tx, at.y + rowH * 0.5f - fs * 1.05f), ui::colour(current ? ui::Colour::Neon : ui::Colour::Mist), card.ok ? card.title.c_str() : card.name.c_str());
        std::string sub = card.name;
        if (card.fog) sub += "  fog";
        if (current && m_moodEdited) sub += "  changed";
        dl.addText(glm::vec2(tx, at.y + rowH * 0.5f + fs * 0.05f), ui::colour(current && m_moodEdited ? ui::Colour::Warn : ui::Colour::Muted), sub.c_str());
        gui::popId();
    }
}

void EditorModule::lookDome() {
    LookViewState& c = lookView();
    const float fs = gui::fontSize();
    Lighting& l = m_app->lighting();
    const Mood& mood = m_app->mood();
    const glm::vec2 avail = gui::contentRegionAvail();
    const float side = std::max(fs * 6.0f, std::min(avail.x, avail.y));
    const glm::vec2 at = gui::cursorScreenPos();
    const float R = side * 0.5f / kDomeOver - fs * 0.7f; // room for N E S W outside
    const glm::vec2 centre(at.x + avail.x * 0.5f, at.y + side * 0.5f);
    gui::invisibleButton("##dome", glm::vec2(std::max(avail.x, 1.0f), side));
    ui::hasTip(); // what the dome shows, the angles under the mouse (below)
    const bool hovered = gui::isItemHovered();
    gui::DrawList dl = gui::windowDrawList();

    // The sky's cells, made again when it or the look changes.
    const PostParams post = makePostParams(l.toneMapper, l.exposure, l.grade);
    float imageScale = 1.0f;
    const std::shared_ptr<const SkyImage> image = skyImageOf(l.sky, imageScale);
    const std::string key = skyKey(l.sky) + "|" + postKey(post, l.lut.get()) + (image ? "|img" : "");
    if (key != c.domeKey) {
        c.domeKey = key;
        Sky sky = l.sky;
        if (sky.kind == Sky::Kind::None) sky.kind = Sky::Kind::Gradient;
        const std::vector<glm::vec3> light = editor::skyDomeLight(sky, image.get(), imageScale, kRings, kSegments);
        c.dome.clear();
        c.dome.reserve(light.size());
        for (const glm::vec3& v : light) c.dome.push_back(shownColour(v, post, l.lut.get()));
    }
    // The ground below the horizon, then the sky.
    {
        Sky sky = l.sky;
        if (sky.kind == Sky::Kind::None) sky.kind = Sky::Kind::Gradient;
        const glm::vec3 ground = sky.kind == Sky::Kind::Image && image ? image->sample(glm::vec3(0.0f, -0.2f, -1.0f)) * imageScale
                                                                       : gradientSkyRadiance(sky, glm::normalize(glm::vec3(0.0f, -0.15f, -1.0f)));
        dl.addCircleFilled(centre, R * kDomeOver, shownColour(ground, post, l.lut.get()), 96);
    }
    drawDomeCells(dl, centre, R, c.dome, kRings, kSegments);
    // Clouds and stars over it, as the weather and the clock have them.
    if (l.weather.clouds > 0.01f) dl.addCircleFilled(centre, R, ui::srgb(0.85f, 0.87f, 0.9f, std::min(0.75f, l.weather.clouds * 0.7f)), 96);
    if (l.night.stars > 0.01f) {
        uint32_t seed = 12345u;
        for (int i = 0; i < 90; ++i) {
            seed = seed * 1664525u + 1013904223u;
            const float a = float(seed >> 8) / float(1u << 24) * 6.2831853f;
            seed = seed * 1664525u + 1013904223u;
            const float rr = std::sqrt(float(seed >> 8) / float(1u << 24)) * R * 0.97f;
            dl.addCircleFilled(glm::vec2(centre.x + rr * std::sin(a), centre.y - rr * std::cos(a)), 1.2f, ui::srgb(1.0f, 1.0f, 1.0f, l.night.stars * 0.9f));
        }
    }
    // Height rings at 30 and 60 degrees, and the horizon.
    for (float el : { 30.0f, 60.0f }) {
        const float rr = R * (90.0f - el) / 90.0f;
        dl.addCircle(centre, rr, ui::colour(ui::Colour::Night, 0.35f), 64, 1.0f);
        char t[8];
        std::snprintf(t, sizeof t, "%.0f", double(el));
        const glm::vec2 p = domePoint(centre, R, 135.0f, el);
        dl.addText(glm::vec2(p.x + 2.0f, p.y - 2.0f), ui::colour(ui::Colour::Night, 0.65f), t);
    }
    dl.addCircle(centre, R, ui::colour(ui::Colour::Mist, 0.55f), 96, 1.5f);
    // North, east, south, west round it.
    const char* kDir[] = { "N", "E", "S", "W" };
    for (int i = 0; i < 4; ++i) {
        const float a = glm::radians(90.0f * float(i));
        const float rr = R * kDomeOver + fs * 0.45f;
        const glm::vec2 sz = gui::calcTextSize(kDir[i]);
        dl.addText(glm::vec2(centre.x + rr * std::sin(a) - sz.x * 0.5f, centre.y - rr * std::cos(a) - sz.y * 0.5f),
                    ui::colour(i == 0 ? ui::Colour::Bad : ui::Colour::Muted), kDir[i]);
    }
    // Where the camera looks: a wedge from the middle.
    {
        const Camera& cam = m_app->camera();
        const glm::vec3 d = cam.target - cam.position;
        if (glm::length(glm::vec2(d.x, d.z)) > 1e-4f) {
            const float az = azimuthOf(d);
            const float half = 30.0f;
            dl.pathLineTo(centre);
            for (int k = 0; k <= 12; ++k) dl.pathLineTo(domePoint(centre, R, az - half + 2.0f * half * float(k) / 12.0f, 0.0f));
            dl.pathFillConvex(ui::colour(ui::Colour::Lilac, 0.16f));
            ui::line(dl, centre, domePoint(centre, R, az, 0.0f), ui::colour(ui::Colour::Lilac, 0.6f), 1.5f);
            const glm::vec2 tip = domePoint(centre, R * 0.55f, az, 0.0f);
            dl.addText(glm::vec2(tip.x + 3.0f, tip.y), ui::colour(ui::Colour::Lilac, 0.85f), "camera");
        }
    }
    // The key light (the sun, or the moon at night) and the fill light.
    const glm::vec3 towards = -glm::normalize(l.lights[0].direction);
    const float sunAz = azimuthOf(towards), sunEl = glm::degrees(std::asin(std::clamp(towards.y, -1.0f, 1.0f)));
    const bool moonKey = l.night.keyIsMoon;
    if (l.night.moonBrightness > 0.01f && glm::length(l.night.towardsMoon) > 0.5f) {
        const glm::vec3 m = glm::normalize(l.night.towardsMoon);
        const glm::vec2 p = domePoint(centre, R, azimuthOf(m), glm::degrees(std::asin(std::clamp(m.y, -1.0f, 1.0f))));
        dl.addCircleFilled(p, fs * 0.42f, ui::srgb(0.85f, 0.88f, 0.95f, 0.4f + 0.6f * l.night.moonBrightness));
        dl.addText(glm::vec2(p.x + fs * 0.5f, p.y - fs * 0.5f), ui::colour(ui::Colour::Periwinkle), "moon");
    }
    if (mood.fillIntensity > 0.0f && l.lights[1].enabled) {
        const glm::vec2 p = domePoint(centre, R, mood.sunAzimuthDegrees + 180.0f, 25.0f);
        dl.addCircleFilled(p, fs * 0.28f, ui::colour(ui::Colour::Periwinkle, 0.9f));
        dl.addText(glm::vec2(p.x + fs * 0.4f, p.y - fs * 0.45f), ui::colour(ui::Colour::Periwinkle), "fill");
    }
    const glm::vec2 sun = domePoint(centre, R, sunAz, std::max(sunEl, -10.0f));
    if (!moonKey) {
        const glm::vec3 k = l.lights[0].color / std::max({ l.lights[0].color.r, l.lights[0].color.g, l.lights[0].color.b, 1e-3f });
        dl.addCircleFilled(sun, fs * 0.95f, ui::srgb(linearToSrgb(k.r), linearToSrgb(k.g), linearToSrgb(k.b), 0.25f), 32);
        dl.addCircleFilled(sun, fs * 0.5f, ui::srgb(linearToSrgb(k.r), linearToSrgb(k.g), linearToSrgb(k.b)), 32);
        dl.addCircle(sun, fs * 0.5f, ui::colour(c.sunDrag ? ui::Colour::Neon : ui::Colour::Orange), 32, 2.0f);
        // Its shadow's direction: from the middle, away from the sun.
        ui::line(dl, centre, glm::vec2(centre.x - (sun.x - centre.x) * 0.35f, centre.y - (sun.y - centre.y) * 0.35f), ui::colour(ui::Colour::Night, 0.55f), 3.0f);
    }
    // Drag the sun (the mood's; the clock moves it when it runs).
    ScriptModule* scripts = m_app->getModule<ScriptModule>();
    const bool clock = scripts && scripts->clock() && scripts->clock()->active();
    const bool canDrag = !mood.name.empty() && !clock && !c.before;
    const glm::vec2 mouse = gui::mousePos();
    if (hovered && canDrag && gui::isMouseClicked(khy::MouseButton::Left)) {
        const float dx = mouse.x - centre.x, dy = mouse.y - centre.y;
        if (std::sqrt(dx * dx + dy * dy) <= R * kDomeOver) {
            c.sunDrag = true;
            c.dragStart = mood;
        }
    }
    if (c.sunDrag) {
        if (!gui::isMouseDown(khy::MouseButton::Left)) {
            c.sunDrag = false;
            lookStep("Lighting: sun", c.dragStart, m_app->mood());
        } else {
            float az = 0.0f, el = 0.0f;
            editor::domeAngles(glm::vec2((mouse.x - centre.x) / R, (mouse.y - centre.y) / R), az, el);
            Mood m = mood;
            m.sunAzimuthDegrees = std::round(az * 2.0f) * 0.5f;
            if (!gui::keyShift()) m.sunElevationDegrees = std::clamp(std::round(el * 2.0f) * 0.5f, -10.0f, 90.0f);
            m_app->setMoodValues(m);
            m_moodEdited = true;
        }
    }
    if (hovered && !c.sunDrag && gui::isItemHovered(gui::HoveredFlags::ForTooltip | gui::HoveredFlags::DelayNormal)) {
        float az = 0.0f, el = 0.0f;
        editor::domeAngles(glm::vec2((mouse.x - centre.x) / R, (mouse.y - centre.y) / R), az, el);
        gui::beginTooltip();
        gui::textUnformatted("The sky from above: north up, east right, straight up in the middle, the horizon on the ring.");
        gui::textDisabled("Here: from %.0f (%s), %.0f up", double(az), compassName(az), double(el));
        if (clock)
            ui::message(ui::Colour::Warn, "The clock moves the sun now: set the hour under the dome.");
        else if (canDrag)
            gui::textDisabled("Drag to move the sun; with Shift only round, at the same height.");
        gui::endTooltip();
    }
    if (c.sunDrag) {
        gui::setTooltip("Sun from %.1f (%s), %.1f up", double(m_app->mood().sunAzimuthDegrees), compassName(m_app->mood().sunAzimuthDegrees),
                          double(m_app->mood().sunElevationDegrees.value_or(sunEl)));
    }
}

void EditorModule::lookSun() {
    const float fs = gui::fontSize();
    Lighting& l = m_app->lighting();
    const Mood& mood = m_app->mood();
    const glm::vec3 towards = -glm::normalize(l.lights[0].direction);
    const float sunEl = glm::degrees(std::asin(std::clamp(towards.y, -1.0f, 1.0f)));
    ui::pushIconTint(ui::colour(ui::Colour::Warn));
    ui::heading(nf::WeatherDaySunny, "Sun and fill");
    ui::popIconTint();
    if (mood.name.empty()) {
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled("The game sets its light in code; the inspector edits its lights (Lights in the scene tree). Pick a mood on the left to edit one here.");
        gui::popTextWrapPos();
        return;
    }
    ScriptModule* scripts = m_app->getModule<ScriptModule>();
    const bool clock = scripts && scripts->clock() && scripts->clock()->active();
    if (clock) {
        gui::pushStyleColor(gui::StyleColor::Text, colourVec(ui::Colour::Warn));
        gui::textWrapped("The clock lights the scene now: the sun from %.0f (%s), %.0f up, follows the hour. Turn the clock off below to edit the mood's sun.",
                           double(azimuthOf(towards)), compassName(azimuthOf(towards)), double(sunEl));
        gui::popStyleColor();
    }
    Mood m = mood;
    const Mood start = mood;
    EditTrack t;
    gui::beginDisabled(clock);
    if (beginRows("##sun")) {
        rowName("From", "Where the sun stands round the horizon", "0 is north (-z), 90 east (+x), 180 south, 270 west. Or drag the sun on the dome.");
        char fmt[32];
        std::snprintf(fmt, sizeof fmt, "%%.1f deg %s", compassName(m.sunAzimuthDegrees));
        float az = m.sunAzimuthDegrees;
        if (slider("##az", az, 0.0f, 360.0f, fmt, t)) m.sunAzimuthDegrees = az;
        rowName("Height", "How high the sun stands", "0 is sunrise or sunset, 90 straight overhead; below 0 the sun is down (the light stays a little above).");
        float el = m.sunElevationDegrees.value_or(sunEl);
        if (slider("##el", el, -10.0f, 90.0f, "%.1f deg", t)) m.sunElevationDegrees = el;
        rowName("Strength", "How strong the sunlight is", "2 to 3 is a clear day at exposure 1; under 1 an overcast or late light.");
        slider("##sunk", m.sunIntensity, 0.0f, 10.0f, "%.2f", t, gui::SliderFlags::Logarithmic);
        rowName("Colour", "The sunlight's colour (linear)", "From the sky photo when the mood names none; set it to override.");
        glm::vec3 sc = m.sunColor.value_or(l.lights[0].color);
        if (colourRow("##sunc", sc, 4.0f, t)) m.sunColor = sc;
        rowName("Fill", "The soft light from the side away from the sun", "Usually the sky's blue, filling the shadows. 0 turns it off.");
        slider("##fillk", m.fillIntensity, 0.0f, 3.0f, "%.2f", t);
        rowName("Fill colour", "The fill light's colour (linear)", "A blue fill reads as sky light; warm as light bounced off sunlit ground.");
        colourRow("##fillc", m.fillColor, 4.0f, t);
        rowName("Exposure", "How bright the whole picture is", "Scene light times this before the tone curve: 1 neutral, 2 one stop brighter, 0.5 one darker.");
        slider("##exp", m.exposure, 0.05f, 8.0f, "%.2f", t, gui::SliderFlags::Logarithmic);
        gui::endTable();
    }
    gui::endDisabled();
    lookFinish("sun and fill", start, m, t.activated, t.released, t.changed);
    // What the shadows get: the sky's fill as a swatch, with the sun's light beside it.
    const PostParams post = makePostParams(l.toneMapper, l.exposure, l.grade);
    gui::DrawList dl = gui::windowDrawList();
    const glm::vec2 at = gui::cursorScreenPos();
    const float w = gui::contentRegionAvail().x, hh = fs * 1.3f;
    const glm::vec3 lit = l.lights[0].color * l.lights[0].intensity * std::max(0.0f, towards.y) * 0.18f / 3.14159f + l.ambientColor * 0.18f;
    const glm::vec3 shade = l.ambientColor * 0.18f;
    dl.addRectFilled(at, glm::vec2(at.x + w * 0.5f, at.y + hh), shownColour(lit, post, l.lut.get()), 3.0f, gui::DrawFlags::RoundLeft);
    dl.addRectFilled(glm::vec2(at.x + w * 0.5f, at.y), glm::vec2(at.x + w, at.y + hh), shownColour(shade, post, l.lut.get()), 3.0f, gui::DrawFlags::RoundRight);
    dl.addText(glm::vec2(at.x + 6.0f, at.y + (hh - fs) * 0.5f), ui::colour(ui::Colour::Night), "grey in sun");
    dl.addText(glm::vec2(at.x + w * 0.5f + 6.0f, at.y + (hh - fs) * 0.5f), ui::colour(ui::Colour::Mist), "in shade");
    gui::dummy(glm::vec2(w, hh));
    ui::explain("A grey card", "A mid-grey surface (18%) facing up in the sun and in the shade, through the game's tone curve, exposure and look: how "
                               "bright and what colour the lit and the shadowed sides come out. The shade is the sky's fill alone.");
}

void EditorModule::lookDay() {
    LookViewState& c = lookView();
    const float fs = gui::fontSize();
    ScriptModule* scripts = m_app->getModule<ScriptModule>();
    ScriptClock* clk = scripts ? scripts->clock() : nullptr;
    if (!clk) {
        gui::textDisabled("No clock: this game runs no scripts (clock.* starts the time of day).");
        return;
    }
    const bool active = clk->active();
    DayNight& d = clk->clock();
    ScriptClock::Sync s = clk->syncState();
    bool changed = false;
    // The controls: on, running, the hour, how long a day lasts, sunrise, sunset, the noon sun, the moon.
    bool on = active;
    ui::pushIconTint(ui::colour(on ? ui::Colour::Warn : ui::Colour::Muted));
    if (ui::toggle(nf::WeatherTime3, "Clock", &on, "The time of day",
                   "On: the sun crosses the sky by the hour, through golden hour and dusk to a moonlit night (khy/DayNight.h); it lights the scene "
                   "instead of the mood's sun and sky. Off: the mood again. A game starts it itself with clock.start().")) {
        s.active = on;
        changed = true;
    }
    ui::popIconTint();
    gui::sameLine();
    gui::beginDisabled(!active);
    bool running = s.running;
    if (ui::toggle(running ? tb::PlayerPause : tb::PlayerPlay, running ? "##daypause" : "##dayplay", &running, running ? "Stop the clock" : "Run the clock",
                   "Running, the hours pass at the day's length; stopped, it holds the hour (drag on the strip to set it).")) {
        s.running = running;
        changed = true;
    }
    gui::sameLine();
    ui::pushFont(ui::font(ui::Font::Heading));
    gui::textColored(colourVec(active ? ui::Colour::Orange : ui::Colour::Muted), "%s", hourText(d.hour).c_str());
    gui::popFont();
    ui::explain("The hour", "What time it is on the clock. Drag on the strip below to set it.");
    // The day's settings fill the rest of the row, or a row of their own when it is narrow.
    const float spacing = gui::style().itemSpacing.x;
    float rowLeft = gui::contentRegionAvail().x - (gui::itemRectMax().x - gui::windowPos().x) - spacing;
    bool first = true;
    if (rowLeft < fs * 26.0f) rowLeft = gui::contentRegionAvail().x + spacing; // a row of their own
    else first = false;
    const float itemW = std::max(fs * 3.0f, rowLeft / 5.0f - spacing);
    auto num = [&](const char* id, float& v, float lo, float hi, const char* fmt, const char* what, const char* why) {
        if (!first) gui::sameLine();
        first = false;
        gui::setNextItemWidth(itemW);
        const bool ch = gui::dragFloat(id, &v, (hi - lo) / 400.0f, lo, hi, fmt, gui::SliderFlags::AlwaysClamp);
        ui::explain(what, why);
        changed |= ch;
    };
    float minutes = s.dayLength / 60.0f;
    num("##daylen", minutes, 0.1f, 240.0f, "day %.1f min", "How long a whole day lasts", "Real minutes for 24 hours. 20 is the default.");
    s.dayLength = minutes * 60.0f;
    num("##rise", s.sunrise, 0.0f, 12.0f, "sunrise %.1f h", "Sunrise", "The hour the sun comes up.");
    num("##set", s.sunset, 12.0f, 24.0f, "sunset %.1f h", "Sunset", "The hour it goes down.");
    num("##noon", s.noon, 5.0f, 90.0f, "noon %.0f°", "How high the sun climbs (degrees)",
        "Its height at midday: about 60 for a summer's day in the middle of Europe, 15 in winter, 90 at the equator.");
    num("##moon", s.moon, 0.0f, 1.0f, "moon %.2f", "The moon's phase", "0 new, 0.25 first quarter, 0.5 full, 0.75 last quarter.");
    gui::endDisabled();

    // The day as a strip: the sky's colour hour by hour, the sun's height as a line, the hour now.
    const std::string key = khy::floatText(double(d.noonElevation)) + "|" + khy::floatText(double(d.sunrise)) + "|" + khy::floatText(double(d.sunset)) + "|" +
                            khy::floatText(double(d.moonPhase)) + "|" + std::to_string(int(m_app->lighting().toneMapper));
    if (key != c.dayKey) {
        c.dayKey = key;
        c.day = editor::dayHours(d, kDaySamples);
        c.dayShown.clear();
        for (const editor::DayHour& hr : c.day) {
            // At exposure 1, so the night reads dark (the clock brightens the picture at night, which would hide it).
            const PostParams post = makePostParams(m_app->lighting().toneMapper, 1.0f, ColorGrade{});
            c.dayShown.push_back(shownColour(glm::mix(hr.horizon, hr.zenith, 0.45f), post, nullptr));
        }
    }
    const glm::vec2 at = gui::cursorScreenPos();
    const float w = gui::contentRegionAvail().x, hh = std::max(fs * 2.2f, gui::contentRegionAvail().y - fs * 1.5f);
    gui::invisibleButton("##daystrip", glm::vec2(std::max(w, 1.0f), hh + fs * 1.3f));
    ui::hasTip(); // the hour under the mouse and the sun's height then (below)
    const bool hovered = gui::isItemHovered();
    gui::DrawList dl = gui::windowDrawList();
    const float x0 = at.x, x1 = at.x + w, y0 = at.y, y1 = at.y + hh, mid = (y0 + y1) * 0.5f;
    auto xOf = [&](float hour) { return x0 + (x1 - x0) * hour / 24.0f; };
    auto yOf = [&](float elevation) { return mid - (y1 - y0) * 0.5f * elevation / 90.0f; };
    for (size_t i = 0; i < c.day.size(); ++i) {
        const float a = xOf(c.day[i].hour), b = xOf(c.day[i].hour + 24.0f / float(kDaySamples));
        dl.addRectFilled(glm::vec2(a, y0), glm::vec2(b + 0.5f, y1), c.dayShown[i]);
    }
    if (!active) dl.addRectFilled(glm::vec2(x0, y0), glm::vec2(x1, y1), ui::colour(ui::Colour::Night, 0.45f));
    ui::line(dl, glm::vec2(x0, mid), glm::vec2(x1, mid), ui::colour(ui::Colour::Night, 0.6f), 1.0f); // the horizon
    // The sun's height through the day: yellow above the horizon, periwinkle (the moon's time) below.
    for (size_t i = 0; i + 1 < c.day.size(); ++i) {
        const glm::vec2 p(xOf(c.day[i].hour), yOf(c.day[i].sunElevation)), q(xOf(c.day[i + 1].hour), yOf(c.day[i + 1].sunElevation));
        const bool up = c.day[i].sunElevation > 0.0f;
        ui::line(dl, p, q, ui::colour(up ? ui::Colour::Warn : ui::Colour::Periwinkle, active ? 1.0f : 0.6f), 2.0f);
    }
    // Sunrise and sunset, and the hours.
    for (float hr : { d.sunrise, d.sunset }) {
        ui::line(dl, glm::vec2(xOf(hr), y0), glm::vec2(xOf(hr), y1), ui::colour(ui::Colour::Orange, 0.6f), 1.0f);
        const ui::Utf8 icon = ui::utf8(hr == d.sunrise ? nf::WeatherSunrise : nf::WeatherSunset);
        dl.addText(ui::font(ui::Font::Nerd), fs, glm::vec2(xOf(hr) + 3.0f, y0 + 2.0f), ui::colour(ui::Colour::Orange), icon.s);
    }
    for (int hr = 0; hr <= 24; hr += 3) {
        const float x = std::clamp(xOf(float(hr)), x0, x1 - fs * 1.2f);
        ui::line(dl, glm::vec2(xOf(float(hr)), y1), glm::vec2(xOf(float(hr)), y1 + 4.0f), ui::colour(ui::Colour::Muted));
        dl.addText(glm::vec2(hr == 0 ? x0 : x - fs * 0.35f, y1 + 3.0f), ui::colour(ui::Colour::Muted), std::to_string(hr).c_str());
    }
    // The hour now.
    if (active) {
        const float x = xOf(d.hour);
        ui::line(dl, glm::vec2(x, y0), glm::vec2(x, y1), ui::colour(ui::Colour::Night, 0.7f), 4.0f);
        ui::line(dl, glm::vec2(x, y0), glm::vec2(x, y1), ui::colour(ui::Colour::Orange), 2.0f);
        dl.addTriangleFilled(glm::vec2(x - 6.0f, y0), glm::vec2(x + 6.0f, y0), glm::vec2(x, y0 + 8.0f), ui::colour(ui::Colour::Orange));
        dl.addCircleFilled(glm::vec2(x, yOf(c.day.empty() ? 0.0f : d.sunElevationAt(d.hour))), 4.5f, ui::colour(ui::Colour::Orange));
    } else {
        const char* t = "The clock is off: the mood lights the scene. Turn it on to see the day.";
        const glm::vec2 sz = gui::calcTextSize(t);
        dl.addText(glm::vec2((x0 + x1 - sz.x) * 0.5f, mid - sz.y * 0.5f), ui::colour(ui::Colour::Mist), t);
    }
    dl.addRect(glm::vec2(x0, y0), glm::vec2(x1, y1), ui::colour(ui::Colour::Slate), 3.0f);
    const glm::vec2 mouse = gui::mousePos();
    const float hourAt = std::clamp((mouse.x - x0) / std::max(x1 - x0, 1.0f) * 24.0f, 0.0f, 23.999f);
    if (hovered && active && gui::isMouseClicked(khy::MouseButton::Left)) c.dayDrag = true;
    if (c.dayDrag) {
        if (!gui::isMouseDown(khy::MouseButton::Left)) {
            c.dayDrag = false;
        } else {
            s.hour = hourAt;
            changed = true;
        }
    }
    if (hovered && !c.day.empty()) {
        const editor::DayHour& hr = c.day[std::min(c.day.size() - 1, size_t(hourAt / 24.0f * float(kDaySamples)))];
        gui::setTooltip("%s: the sun %.0f deg %s%s\n%s", hourText(hourAt).c_str(), double(std::abs(hr.sunElevation)),
                          hr.sunElevation >= 0.0f ? "up" : "down", hr.moonlit ? ", moonlit" : "",
                          active ? "Click or drag to set the hour." : "Turn the clock on to set the hour.");
    }
    if (changed) {
        const bool wasActive = active;
        clk->applySync(s, 0.0f);
        // Off again: the mood lights the scene as before.
        if (wasActive && !s.active) m_app->setMoodValues(m_app->mood());
    }
}

void EditorModule::lookSide() {
    LookViewState& c = lookView();
    const float fs = gui::fontSize();
    if (!gui::beginTabBar("##lookside")) return;
    const bool narrow = gui::contentRegionAvail().x < fs * 21.0f;
    auto tab = [&](int i, ui::Icon icon, const char* name, const char* tip) {
        const std::string label = std::string(ui::utf8(icon).s) + (narrow ? std::string("##") : std::string("  ")) + name;
        const bool want = c.wantTab == i;
        const bool open = gui::beginTabItem(label.c_str(), nullptr, want ? gui::TabItemFlags::SetSelected : 0);
        ui::itemTip("%s: %s", name, tip);
        if (want) c.wantTab = -1;
        if (open) c.sideTab = i;
        return open;
    };
    Lighting& l = m_app->lighting();
    const Mood& mood = m_app->mood();
    const bool hasMood = !mood.name.empty();
    const std::filesystem::path moodDir = mood.file.parent_path();
    if (hasMood && c.listsFor != moodDir) {
        c.listsFor = moodDir;
        c.skies = listSkyImages(moodDir);
        c.luts = listLuts(moodDir);
    }
    auto needMood = [&] {
        if (hasMood) return true;
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled("The game sets its light in code. Pick a mood on the left to edit its sky, fog and look here.");
        gui::popTextWrapPos();
        return false;
    };
    const PostParams post = makePostParams(l.toneMapper, l.exposure, l.grade);
    gui::DrawList dl = gui::windowDrawList();

    if (tab(0, tb::World, "Sky", "A sky photo or a gradient of colours, and how it lights the scene.")) {
        gui::beginChild("##skytab");
        if (needMood()) {
            Mood m = mood;
            const Mood start = mood;
            EditTrack t;
            if (beginRows("##sky")) {
                rowName("Sky", "What is behind everything", "A photo: an HDR picture of a real sky (Poly Haven, CC0). Colours: a gradient from the ground "
                                                            "through the horizon to straight up, with a sun disc.");
                int kind = m.sky.kind == Sky::Kind::Image ? 1 : 0;
                const bool toColours = gui::radioButton("Colours", kind == 0);
                ui::tip("A gradient from the ground through the horizon to straight up, with a sun disc.");
                if (toColours) {
                    kind = 0;
                    t.changed = true;
                }
                gui::sameLine();
                const bool toPhoto = gui::radioButton("Photo", kind == 1);
                ui::tip("An HDR picture of a real sky (assets/skies, Poly Haven CC0).");
                if (toPhoto) {
                    kind = 1;
                    t.changed = true;
                }
                if (t.changed) {
                    m.sky.kind = kind == 1 ? Sky::Kind::Image : Sky::Kind::Gradient;
                    if (kind == 1 && m.sky.image.empty() && !c.skies.empty()) m.sky.image = findSkyImage(c.skies.front(), moodDir);
                }
                if (m.sky.kind == Sky::Kind::Image) {
                    rowName("Photo", "Which sky photo", "The .hdr pictures in assets/skies (fetched when the engine is built) and next to the game's moods.");
                    const std::string current = skyImageName(m.sky.image, moodDir);
                    if (gui::beginCombo("##skyimg", current.c_str())) {
                        for (const std::string& s : c.skies)
                            if (gui::selectable(s.c_str(), s == current)) {
                                m.sky.image = findSkyImage(s, moodDir);
                                t.changed = true;
                            }
                        if (c.skies.empty()) gui::textDisabled("No sky photos found (assets/skies)");
                        gui::endCombo();
                    }
                    float scale = 1.0f;
                    const auto img = skyImageOf(m.sky, scale);
                    if (!img) {
                        rowName("", "Missing", "The photo isn't there.");
                        ui::message(ui::Colour::Warn, "Not found: the gradient shows instead.");
                    }
                    rowName("Brightness", "How bright the photo is drawn", "1 as measured (the engine evens skies out); more for a brighter sky.");
                    slider("##skyint", m.sky.intensity, 0.0f, 4.0f, "%.2f", t);
                    if (!img || !img->analysis().hasSun) {
                        rowName("Turn", "Turns the whole sky round", "Degrees about the vertical. A photo with a sun in it turns with the sun instead: drag the sun.");
                        slider("##skyyaw", m.sky.yawDegrees, -180.0f, 180.0f, "%.0f deg", t);
                    }
                } else {
                    rowName("Up", "The sky straight up (zenith)", "Linear colour; the gradient blends to the horizon colour.");
                    colourRow("##zen", m.sky.zenith, 4.0f, t);
                    rowName("Horizon", "The sky along the horizon", "The haze colour; the fog takes it too when its colour comes from the sky.");
                    colourRow("##hor", m.sky.horizon, 4.0f, t);
                    rowName("Ground", "Below the horizon", "What fills the view under the horizon line, and the light from below.");
                    colourRow("##gnd", m.sky.ground, 4.0f, t);
                    rowName("Haze band", "How thin the horizon's glow is", "1 blends evenly to straight up; more keeps the horizon colour to a thinner band.");
                    slider("##hfall", m.sky.horizonFalloff, 0.2f, 10.0f, "%.2f", t, gui::SliderFlags::Logarithmic);
                    rowName("Sun disc", "How bright the sun's disc is drawn", "Times the sun's colour, inside the disc. The light itself is the sun's Strength.");
                    slider("##disc", m.sky.sunDiscIntensity, 0.0f, 200.0f, "%.0f", t, gui::SliderFlags::Logarithmic);
                    rowName("Sun size", "The disc's width in degrees", "The real sun is 0.53; a little more reads better on screen.");
                    slider("##ssize", m.sky.sunSizeDegrees, 0.1f, 6.0f, "%.2f deg", t);
                    rowName("Glow", "The halo round the sun", "Light scattered in the air near the sun.");
                    slider("##glow", m.sky.sunGlow, 0.0f, 4.0f, "%.2f", t);
                }
                rowName("Lights the scene", "The sky fills the shadows", "On: the shade takes the sky's colours from every direction (blue from "
                                                                         "above, warm or dark from below). Off: a flat grey fill instead.");
                if (gui::checkbox("##lights", &m.sky.lightsScene)) t.changed = true;
                rowTip();
                t.note();
                gui::beginDisabled(!m.sky.lightsScene);
                rowName("Sky fill", "How strong the sky's fill light is", "1 as the sky is; less for deeper shadows.");
                slider("##amb", m.sky.ambientStrength, 0.0f, 3.0f, "%.2f", t);
                rowName("Fill colour", "How much of the sky's colour the shade keeps", "1 all of it (a blue sky fills shadows blue); 0 none (grey, as bright).");
                slider("##ambsat", m.sky.ambientSaturation, 0.0f, 1.5f, "%.2f", t);
                gui::endDisabled();
                gui::endTable();
            }
            lookFinish("sky", start, m, t.activated, t.released, t.changed);
            // The sky from the ground up to straight overhead, as the screen shows it.
            gui::spacing();
            const gui::Rect r = plotFrame("##skyside", fs * 2.2f, "The sky from just below the horizon (left) up to straight overhead (right), looking towards "
                                                                "the sun, as the screen shows it.");
            float scale = 1.0f;
            const auto img = skyImageOf(l.sky, scale);
            const glm::vec3 towards = -glm::normalize(l.lights[0].direction);
            const float az = azimuthOf(towards);
            const int n = 64;
            for (int i = 0; i < n; ++i) {
                const float el = -10.0f + 100.0f * (float(i) + 0.5f) / float(n);
                const glm::vec3 d = sunDirectionFrom(az, el);
                Sky sky = l.sky;
                if (sky.kind == Sky::Kind::None) sky.kind = Sky::Kind::Gradient;
                const float yaw = glm::radians(sky.yawDegrees), cs = std::cos(yaw), sn = -std::sin(yaw);
                const glm::vec3 light = sky.kind == Sky::Kind::Image && img ? img->sample(glm::vec3(cs * d.x + sn * d.z, d.y, -sn * d.x + cs * d.z)) * scale
                                                                            : gradientSkyRadiance(sky, d);
                const float a = r.min.x + r.width() * float(i) / float(n), b = r.min.x + r.width() * float(i + 1) / float(n);
                dl.addRectFilled(glm::vec2(a, r.min.y), glm::vec2(b + 0.5f, r.max.y), shownColour(light, post, l.lut.get()));
            }
            const float hx = r.min.x + r.width() * 10.0f / 100.0f;
            ui::line(dl, glm::vec2(hx, r.min.y), glm::vec2(hx, r.max.y), ui::colour(ui::Colour::Night, 0.6f), 1.0f);
            dl.addText(glm::vec2(hx + 3.0f, r.min.y), ui::colour(ui::Colour::Night, 0.8f), "horizon");
            const glm::vec2 sz = gui::calcTextSize("overhead");
            dl.addText(glm::vec2(r.max.x - sz.x - 3.0f, r.min.y), ui::colour(ui::Colour::Night, 0.8f), "overhead");
        }
        gui::endChild();
        gui::endTabItem();
    }

    if (tab(1, tb::Cloud, "Fog", "Height fog: thick near the ground, thinning upwards, and how far one sees.")) {
        gui::beginChild("##fogtab");
        if (needMood()) {
            Mood m = mood;
            const Mood start = mood;
            EditTrack t;
            if (beginRows("##fog")) {
                rowName("Fog", "Height fog", "Thick near the ground and thinning upwards (analytic per pixel: no noise, no flicker). The weather adds to it.");
                if (gui::checkbox("##fogon", &m.fog.enabled)) {
                    t.changed = true;
                    if (m.fog.enabled && m.fog.density <= 0.0f) m.fog.density = 0.004f;
                }
                t.note();
                gui::beginDisabled(!m.fog.enabled);
                rowName("Thickness", "How thick it is at its height, per metre", "0.001 a light haze, 0.01 a misty morning, 0.05 a thick fog.");
                slider("##den", m.fog.density, 0.0001f, 0.2f, "%.4f /m", t, gui::SliderFlags::Logarithmic);
                rowName("Thins upward", "How fast it thins going up, per metre", "More hugs the ground (a valley mist); less stands tall (haze).");
                slider("##fall", m.fog.heightFalloff, 0.001f, 2.0f, "%.3f /m", t, gui::SliderFlags::Logarithmic);
                rowName("Height", "Where it is as thick as Thickness", "World height in metres; below it the fog is thicker still.");
                slider("##fh", m.fog.height, -50.0f, 300.0f, "%.1f m", t);
                rowName("At most", "How much it hides at most", "Keeps far hills from vanishing: 1 can hide everything, 0.8 always shows a fifth.");
                slider("##fmax", m.fog.maxOpacity, 0.0f, 1.0f, "%.2f", t);
                rowName("Sky distance", "How many metres of air the sky is seen through", "0 looks through all of it: a hard line shows at the horizon of an empty sky. 600 is smooth.");
                slider("##fsky", m.fog.skyDistance, 0.0f, 5000.0f, "%.0f m", t);
                rowName("Sun glow", "How much it glows towards the sun", "Light scattered forward: looking into the sun the fog turns bright and warm.");
                slider("##fsun", m.fog.sunScatter, 0.0f, 4.0f, "%.2f", t);
                rowName("Colour", "The fog's colour", "From the sky: the horizon's colour (it matches the sky). Off: a colour of its own.");
                if (gui::checkbox("From the sky##fogsky", &m.fog.colorFromSky)) t.changed = true;
                t.note();
                if (!m.fog.colorFromSky) {
                    rowName("Own colour", "The fog's own colour (linear)", "Used when its colour doesn't come from the sky.");
                    colourRow("##fogc", m.fog.color, 4.0f, t);
                }
                gui::endDisabled();
                gui::endTable();
            }
            lookFinish("fog", start, m, t.activated, t.released, t.changed);
            // How much it hides with distance, from the camera, looking level and a little up.
            const Fog& fog = l.fog;
            const glm::vec3 eye = m_app->camera().position;
            if (fog.enabled) {
                const float see = editor::fogSeeingDistance(fog, eye.y);
                float range = see > 0.0f ? std::clamp(see * 1.6f, 50.0f, 20000.0f) : 2000.0f;
                if (see < 0.0f) {
                    const float d = editor::fogDensityAt(fog, eye.y);
                    range = d > 0.0f ? std::clamp(4.0f / d, 50.0f, 20000.0f) : 2000.0f;
                }
                gui::spacing();
                gui::pushStyleColor(gui::StyleColor::Text, colourVec(ui::Colour::Info));
                if (see > 0.0f)
                    gui::textWrapped("From the camera (%.0f m up) you see about %.0f m.", double(eye.y), double(see));
                else
                    gui::textWrapped("From the camera (%.0f m up) the far stays in sight: at most %.0f%% is hidden.", double(eye.y),
                                       double(fog.maxOpacity * 100.0f));
                gui::popStyleColor();
                ui::explain("Seeing distance", "Where the fog hides 95% of what is there, looking level from the camera's height.");
                const gui::Rect r = plotFrame("##fogplot", fs * 6.0f, "How much the fog hides (up) with distance from the camera (across): looking level (cyan) "
                                                                    "and looking 10 degrees up (lime). The dashed line is the most it hides.");
                const glm::vec3 level(0.0f, 0.0f, -1.0f), up = glm::normalize(glm::vec3(0.0f, std::tan(glm::radians(10.0f)), -1.0f));
                for (int k = 0; k < 2; ++k) {
                    const glm::vec3 dir = k == 0 ? level : up;
                    glm::vec2 prev{ 0.0f };
                    for (int i = 0; i <= 80; ++i) {
                        const float dist = range * float(i) / 80.0f;
                        const float a = editor::fogAmount(fog, eye, dir, dist);
                        const glm::vec2 p(r.min.x + r.width() * float(i) / 80.0f, r.max.y - r.height() * a);
                        if (i) ui::line(dl, prev, p, ui::colour(k == 0 ? ui::Colour::Cyan : ui::Colour::Lime), 2.0f);
                        prev = p;
                    }
                }
                const float capY = r.max.y - r.height() * std::clamp(fog.maxOpacity, 0.0f, 1.0f);
                for (const float x : khy::stepsBelow<float>(r.min.x, r.max.x, 8.0f)) ui::line(dl, glm::vec2(x, capY), glm::vec2(std::min(x + 4.0f, r.max.x), capY), ui::colour(ui::Colour::Muted), 1.0f);
                if (see > 0.0f) {
                    const float sx = r.min.x + r.width() * see / range;
                    ui::line(dl, glm::vec2(sx, r.min.y), glm::vec2(sx, r.max.y), ui::colour(ui::Colour::Info, 0.7f), 1.0f);
                }
                char t1[32];
                std::snprintf(t1, sizeof t1, "%.0f m", double(range));
                const glm::vec2 sz = gui::calcTextSize(t1);
                dl.addText(glm::vec2(r.max.x - sz.x, r.max.y - sz.y), ui::colour(ui::Colour::Muted), t1);
                dl.addText(glm::vec2(r.min.x + 2.0f, r.min.y), ui::colour(ui::Colour::Muted), "hidden");
                // Its thickness by height, the camera's height marked.
                gui::spacing();
                const gui::Rect h = plotFrame("##fogheight", fs * 5.0f, "How thick the fog is (across) at each height (up), from 20 m under its height to 150 m "
                                                                      "over it. The orange line is the camera.");
                const float lo = fog.height - 20.0f, hi = fog.height + 150.0f, most = editor::fogDensityAt(fog, lo);
                glm::vec2 prev{ 0.0f };
                for (int i = 0; i <= 60; ++i) {
                    const float y = lo + (hi - lo) * float(i) / 60.0f;
                    const float dd = most > 0.0f ? editor::fogDensityAt(fog, y) / most : 0.0f;
                    const glm::vec2 p(h.min.x + h.width() * dd, h.max.y - h.height() * float(i) / 60.0f);
                    if (i) ui::line(dl, prev, p, ui::colour(ui::Colour::Teal), 2.0f);
                    prev = p;
                }
                const float camY = h.max.y - h.height() * std::clamp((eye.y - lo) / (hi - lo), 0.0f, 1.0f);
                ui::line(dl, glm::vec2(h.min.x, camY), glm::vec2(h.max.x, camY), ui::colour(ui::Colour::Orange, 0.8f), 1.0f);
                dl.addText(glm::vec2(h.max.x - gui::calcTextSize("camera").x, camY - fs), ui::colour(ui::Colour::Orange), "camera");
                const float baseY = h.max.y - h.height() * 20.0f / (hi - lo);
                ui::line(dl, glm::vec2(h.min.x, baseY), glm::vec2(h.max.x, baseY), ui::colour(ui::Colour::Muted, 0.6f), 1.0f);
            }
        }
        gui::endChild();
        gui::endTabItem();
    }

    if (tab(2, tb::Palette, "Colour", "The colour look: presets, the four grading controls, the LUT, the tone curve, and what they do.")) {
        gui::beginChild("##colourtab");
        // The tone curve is the game's (not the mood's): live only.
        static constexpr const char* kTones[] = { "AgX", "ACES", "Reinhard", "None" };
        int tone = int(l.toneMapper);
        if (beginRows("##tone")) {
            rowName("Tone curve", "How scene light becomes screen colour", "AgX (the default): highlights go towards white without changing hue. ACES: more "
                                                                           "contrast, the film look. Reinhard: the engine's first curve. Live only: the game "
                                                                           "picks it in code (KHY_TONEMAP to try one).");
            if (gui::combo("##tonecurve", &tone, kTones, 4)) {
                const ToneMapper was = l.toneMapper, now = ToneMapper(tone);
                l.toneMapper = now;
                Application* app = m_app;
                m_undo.push({ "Lighting: tone curve", [app, was] { app->lighting().toneMapper = was; }, [app, now] { app->lighting().toneMapper = now; } });
            }
            gui::endTable();
        }
        if (needMood()) {
            Mood m = mood;
            const Mood start = mood;
            EditTrack t;
            // The presets, each with a strip of colours as it would show them.
            static constexpr const char* kPresets[] = { "none", "punchy", "golden", "cool", "faded" };
            static const glm::vec3 kChart[] = { { 0.43f, 0.27f, 0.2f }, { 0.12f, 0.24f, 0.55f }, { 0.08f, 0.18f, 0.05f }, { 0.5f, 0.05f, 0.04f },
                                                { 0.62f, 0.5f, 0.06f }, { 0.85f, 0.85f, 0.85f }, { 0.18f, 0.18f, 0.18f }, { 0.03f, 0.03f, 0.035f } };
            const std::string preset = gradePresetName(m.grade);
            const float pw = (gui::contentRegionAvail().x - gui::style().itemSpacing.x * 4.0f) / 5.0f;
            for (int i = 0; i < 5; ++i) {
                if (i) gui::sameLine();
                gui::pushId(i);
                const glm::vec2 at = gui::cursorScreenPos();
                ColorGrade g;
                ColorGrade::preset(kPresets[i], g);
                const bool picked = preset == kPresets[i];
                if (gui::selectable("##preset", false, 0, glm::vec2(pw, fs * 2.7f))) {
                    m.grade = g;
                    t.changed = true;
                }
                ui::explain(kPresets[i], i == 0 ? "No look: the colours as the tone curve gives them."
                                         : i == 1 ? "More contrast and colour."
                                         : i == 2 ? "Warm and soft, a late-afternoon light."
                                         : i == 3 ? "Blue-green shadows, cool and clean."
                                                  : "Low contrast and lifted blacks, like old film.");
                const PostParams pp = makePostParams(l.toneMapper, l.exposure, g);
                const float sw = (pw - 8.0f) / 4.0f;
                for (int k = 0; k < 8; ++k) { // two rows of four
                    const float x = at.x + 4.0f + sw * float(k % 4), y = at.y + 3.0f + float(k / 4) * fs * 0.7f;
                    dl.addRectFilled(glm::vec2(x, y), glm::vec2(x + sw, y + fs * 0.7f), shownColour(kChart[k], pp, l.lut.get()));
                }
                if (picked) dl.addRect(at, glm::vec2(at.x + pw, at.y + fs * 2.7f), ui::colour(ui::Colour::Neon), 4.0f, 2.0f);
                const glm::vec2 sz = gui::calcTextSize(kPresets[i]);
                dl.addText(glm::vec2(at.x + (pw - sz.x) * 0.5f, at.y + fs * 1.55f), ui::colour(picked ? ui::Colour::Neon : ui::Colour::Mist), kPresets[i]);
                gui::popId();
            }
            if (beginRows("##grade")) {
                auto rgb = [&](const char* id, glm::vec3& v, float lo, float hi) {
                    gui::pushId(id);
                    const float gap = std::round(gui::style().itemSpacing.x * 0.6f);
                    const float w = std::max(16.0f, (gui::contentRegionAvail().x - gap * 2.0f) / 3.0f);
                    static constexpr ui::Colour kBar[] = { ui::Colour::Bad, ui::Colour::Good, ui::Colour::Info };
                    for (int k = 0; k < 3; ++k) {
                        if (k) gui::sameLine(0.0f, gap);
                        gui::pushId(k);
                        gui::setNextItemWidth(w);
                        const glm::vec2 at = gui::cursorScreenPos();
                        t.changed |= gui::dragFloat("##c", &v[k], 0.002f, lo, hi, "%.3f");
                        t.note();
                        ui::itemTip("%s (Ctrl+click to type)", k == 0 ? "red" : k == 1 ? "green" : "blue");
                        dl.addRectFilled(at, glm::vec2(at.x + 3.0f, at.y + gui::itemRectSize().y), ui::colour(kBar[k]), 2.0f);
                        gui::popId();
                    }
                    gui::popId();
                };
                rowName("Slope", "Gain: multiplies each colour", "More than 1 brightens that channel, mostly in the highlights (ASC CDL slope).");
                rgb("slope", m.grade.slope, 0.0f, 4.0f);
                rowName("Offset", "Lift: adds to each colour", "Moves the shadows most: a little blue lifts them cool (ASC CDL offset).");
                rgb("offset", m.grade.offset, -0.5f, 0.5f);
                rowName("Power", "Gamma: bends each colour's midtones", "Below 1 brightens the midtones of that channel, above 1 darkens them (ASC CDL power).");
                rgb("power", m.grade.power, 0.1f, 4.0f);
                rowName("Saturation", "How colourful", "1 as is, 0 grey, more for stronger colour.");
                slider("##sat", m.grade.saturation, 0.0f, 2.5f, "%.2f", t);
                rowName("LUT", "A colour lookup table on top", "A .cube file colourists export (DaVinci Resolve, Photoshop): applied after everything else. "
                                                               "From assets/luts and the game's luts folder.");
                if (gui::beginCombo("##lut", m.lutName.empty() ? "none" : m.lutName.c_str())) {
                    if (gui::selectable("none", m.lutName.empty())) {
                        m.lutName.clear();
                        m.lut.reset();
                        t.changed = true;
                    }
                    for (const std::string& name : c.luts)
                        if (gui::selectable(name.c_str(), name == m.lutName)) {
                            std::string err;
                            if (auto lut = findMoodLut(name, moodDir, &err)) {
                                m.lutName = name;
                                m.lut = std::move(lut);
                                t.changed = true;
                            } else {
                                m_status = err;
                                m_statusUntil = float(gui::time()) + 4.0f;
                            }
                        }
                    gui::endCombo();
                }
                gui::endTable();
            }
            lookFinish("colour look", start, m, t.activated, t.released, t.changed);
            // The response: scene light (across, in stops round mid grey) to screen (up), per channel, with the plain curve dashed.
            gui::spacing();
            const gui::Rect r = plotFrame("##curve", fs * 6.5f, "What the screen shows (up) for each brightness of grey light (across, from 6 stops under mid "
                                                              "grey to 5 over): red, green and blue with the look, the dashed line without it. Apart, they "
                                                              "tint; steeper is more contrast.");
            const PostParams plain = makePostParams(l.toneMapper, l.exposure, ColorGrade{});
            static constexpr ui::Colour kCh[] = { ui::Colour::Bad, ui::Colour::Good, ui::Colour::Info };
            const int n = 64;
            std::vector<glm::vec3> withLook(size_t(n + 1)), without(size_t(n + 1));
            for (int i = 0; i <= n; ++i) {
                const float stops = -6.0f + 11.0f * float(i) / float(n);
                const glm::vec3 grey(0.18f * std::exp2(stops));
                withLook[size_t(i)] = editor::displayColour(grey, post, l.lut.get());
                without[size_t(i)] = editor::displayColour(grey, plain, nullptr);
            }
            auto pt = [&](int i, float v) { return glm::vec2(r.min.x + r.width() * float(i) / float(n), r.max.y - r.height() * v); };
            for (int i = 0; i < n; i += 2) ui::line(dl, pt(i, without[size_t(i)].g), pt(i + 1, without[khy::toIndex(i + 1)].g), ui::colour(ui::Colour::Muted), 1.0f);
            for (int ch = 0; ch < 3; ++ch)
                for (int i = 0; i < n; ++i) ui::line(dl, pt(i, withLook[size_t(i)][ch]), pt(i + 1, withLook[khy::toIndex(i + 1)][ch]), ui::colour(kCh[ch], 0.9f), 1.5f);
            const float midX = r.min.x + r.width() * 6.0f / 11.0f;
            ui::line(dl, glm::vec2(midX, r.min.y), glm::vec2(midX, r.max.y), ui::colour(ui::Colour::Slate), 1.0f);
            dl.addText(glm::vec2(midX + 3.0f, r.max.y - fs), ui::colour(ui::Colour::Muted), "mid grey");
            // A chart: each colour without the look (top) and with it (bottom).
            gui::spacing();
            const gui::Rect ch = plotFrame("##chart", fs * 3.0f, "Skin, sky, foliage, red, yellow, white, grey and black: without the look on top, with it below.");
            const float cw = ch.width() / 8.0f, midY = (ch.min.y + ch.max.y) * 0.5f;
            for (int k = 0; k < 8; ++k) {
                const float a = ch.min.x + cw * float(k), b = a + cw - 2.0f;
                dl.addRectFilled(glm::vec2(a, ch.min.y), glm::vec2(b, midY), shownColour(kChart[k], plain, nullptr), 2.0f, gui::DrawFlags::RoundTop);
                dl.addRectFilled(glm::vec2(a, midY), glm::vec2(b, ch.max.y), shownColour(kChart[k], post, l.lut.get()), 2.0f, gui::DrawFlags::RoundBottom);
            }
        }
        gui::endChild();
        gui::endTabItem();
    }

    if (tab(3, tb::Sparkles, "Life", "How alive the sky is: stars, meteors, clouds that change and light up.")) {
        gui::beginChild("##lifetab");
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled("Live: the game sets these with sky.* in its scripts; Copy as Lua gives the lines for it.");
        gui::popTextWrapPos();
        struct Knob {
            const char* name;
            float SkyLife::*field;
            float most;
            const char* what;
            const char* why;
        };
        static const Knob kKnobs[] = {
            { "twinkle", &SkyLife::twinkle, 2.0f, "Stars twinkle", "More near the horizon, where there is more air. 0 holds them steady." },
            { "starColors", &SkyLife::starColors, 2.0f, "Star colours", "The spread from blue-white to red and in brightness; 0 all alike." },
            { "milkyWay", &SkyLife::milkyWay, 2.0f, "Milky Way", "The faint band of the galaxy across a clear night." },
            { "meteors", &SkyLife::meteors, 15.0f, "Shooting stars", "About two a minute at 1; 15 is a meteor shower." },
            { "cloudMotion", &SkyLife::cloudMotion, 2.0f, "Clouds change", "They change shape as they drift, faster in wind. 0 keeps their shapes." },
            { "cloudLight", &SkyLife::cloudLight, 2.0f, "Light in the clouds", "Lit tops, dark bases and bright edges from the sun and moon. 0 flat." },
            { "cloudShadows", &SkyLife::cloudShadows, 2.0f, "Cloud shadows", "Their shadows moving over the ground." },
            { "cloudGlow", &SkyLife::cloudGlow, 2.0f, "Sunset glow", "Round sunset the low sun lights the clouds' undersides orange to pink." },
            { "cloudVolume", &SkyLife::cloudVolume, 1.0f, "3D clouds", "0 the flat painted layer (cheap); up to 1 volumetric: heaped clouds light shines "
                                                                       "through, with real shadows. Costs more GPU time." },
        };
        bool activated = false, released = false, changed = false;
        const SkyLife start = l.life;
        if (beginRows("##life")) {
            for (const Knob& k : kKnobs) {
                rowName(k.what, k.what, k.why);
                gui::pushId(k.name);
                changed |= gui::sliderFloat("##v", &(l.life.*(k.field)), 0.0f, k.most, "%.2f");
                activated |= gui::isItemActivated();
                released |= gui::isItemDeactivatedAfterEdit();
                gui::popId();
            }
            gui::endTable();
        }
        if (activated && !c.lifeDragging) {
            c.lifeStart = start;
            c.lifeDragging = true;
        }
        if (released && c.lifeDragging) {
            c.lifeDragging = false;
            Application* app = m_app;
            const SkyLife was = c.lifeStart, now = l.life;
            m_undo.push({ "Lighting: sky life", [app, was] { app->lighting().life = was; }, [app, now] { app->lighting().life = now; } });
        }
        (void)changed;
        if (l.life.cloudVolume > 0.0f) m_app->prepareVolumetricClouds();
        if (ui::button(tb::Copy, "Copy as Lua", "Copies sky.life{...} with these values, for the game's script.")) {
            std::string lua = "sky.life{ ";
            for (size_t i = 0; i < std::size(kKnobs); ++i) {
                char t[64];
                std::snprintf(t, sizeof t, "%s%s = %.2f", i ? ", " : "", kKnobs[i].name, double(l.life.*(kKnobs[i].field)));
                lua += t;
            }
            lua += " }";
            gui::setClipboardText(lua.c_str());
            m_status = "Copied: " + lua;
            m_statusUntil = float(gui::time()) + 4.0f;
        }
        gui::endChild();
        gui::endTabItem();
    }
    gui::endTabBar();
}

} // namespace khy
