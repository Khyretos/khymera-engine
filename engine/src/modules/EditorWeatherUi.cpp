// The Lighting panel's Weather view (phase 3, docs/EDITOR.md "The Weather
// view"): the weather over the mood, live. On the left its types, each with
// what it brings in small bars, to change to (over the seconds set under
// them) and the random weather; in the middle the last two minutes as graphs
// (clouds, rain, snow, how far one sees, wind, temperature, the wet and
// white ground, lightning, the sun let through); on the right a map of the
// wind and the strikes around the camera, and the numbers of a type, tuned
// live. The weather belongs to the game (kke/ScriptWeather.h, weather.* in
// Lua): nothing here is saved, and Copy as Lua gives the lines for its
// script. A game that runs none can be given one here to try them.
#include "kke/modules/EditorModule.h"
#include "kke/Parse.h"

#include "EditorLookRows.h"
#include "EditorWindows.h"
#include "kke/Application.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorLook.h"
#include "kke/EditorUi.h"
#include "kke/Log.h"
#include "kke/ScriptWeather.h"
#include "kke/Weather.h"
#include "kke/modules/ScriptModule.h"

#include <glm/glm.hpp>
#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace kke {

namespace nf = ui::icons::nf;
using namespace look_rows;

struct WeatherViewState {
    editor::WeatherHistory history{ 0.2f, 600 }; // two minutes
    std::string selected;                        // the type the right side tunes ("" = the weather now)
    float blendSeconds = 10.0f;
    float randomMin = 120.0f, randomMax = 300.0f, randomTransition = 40.0f;
    WeatherType dragStart;
    bool dragging = false;
    float windStart = 0.0f;
    bool windDragging = false;
    uint32_t rng = 0x2545F491u; // Strike now's distance and bearing
    std::string want;           // KKE_EDITOR_WEATHER
    float wantSeconds = 0.0f;
    int wantFrames = 0;
};

namespace {

constexpr const char* kEditorOwner = "editor";
constexpr float kMapMetres = 8000.0f;  // the wind and lightning map reaches 8 km
constexpr float kStrikeFade = 30.0f;   // seconds a strike stays on the map

float nextUnit(uint32_t& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return float(s >> 8) / float(1u << 24);
}

// "partly_cloudy" -> "Partly cloudy"
std::string titleOf(const std::string& name) {
    std::string t = name;
    for (char& ch : t)
        if (ch == '_') ch = ' ';
    if (!t.empty() && t[0] >= 'a' && t[0] <= 'z') t[0] = char(t[0] - 'a' + 'A');
    return t;
}

// A glyph for a type: by its name for the engine's own, by what it brings for a game's.
ui::Icon weatherIcon(const std::string& name, const WeatherType* t) {
    struct Named {
        const char* name;
        ui::Icon icon;
    };
    static const Named kNamed[] = {
        { "clear", nf::WeatherDaySunny }, { "partly_cloudy", nf::WeatherDayCloudy }, { "overcast", nf::WeatherCloudy },
        { "drizzle", nf::WeatherSprinkle }, { "rain", nf::WeatherRain }, { "storm", nf::WeatherThunderstorm }, { "fog", nf::WeatherFog },
        { "snow", nf::WeatherSnow }, { "blizzard", nf::WeatherSnowWind }, { "heat", nf::WeatherHot },
    };
    for (const Named& n : kNamed)
        if (name == n.name) return n.icon;
    if (!t) return nf::WeatherNa;
    if (t->lightning > 0.5f) return t->snow > 0.3f ? nf::WeatherDaySnowThunderstorm : nf::WeatherThunderstorm;
    if (t->snow > 0.3f) return t->wind > 10.0f ? nf::WeatherSnowWind : nf::WeatherSnow;
    if (t->rain > 0.4f) return t->wind > 10.0f ? nf::WeatherRainWind : nf::WeatherRain;
    if (t->rain > 0.05f) return nf::WeatherSprinkle;
    if (t->fog > 0.4f) return nf::WeatherFog;
    if (t->wind > 12.0f) return nf::WeatherStrongWind;
    if (t->clouds > 0.6f) return nf::WeatherCloudy;
    if (t->clouds > 0.2f) return nf::WeatherDayCloudy;
    if (t->temperature > 28.0f) return nf::WeatherHot;
    return nf::WeatherDaySunny;
}

ui::Colour weatherTint(const WeatherType* t) {
    if (!t) return ui::Colour::Muted;
    if (t->lightning > 0.5f) return ui::Colour::Warn;
    if (t->snow > 0.3f) return ui::Colour::Mist;
    if (t->rain > 0.05f) return ui::Colour::Info;
    if (t->fog > 0.4f) return ui::Colour::Muted;
    if (t->clouds > 0.6f) return ui::Colour::Slate;
    return ui::Colour::Orange;
}

std::string metres(float m) {
    char t[64];
    if (m >= 1000.0f) std::snprintf(t, sizeof t, "%.1f km", double(m / 1000.0f));
    else std::snprintf(t, sizeof t, "%.0f m", double(m));
    return t;
}

const char* compass8(float bearing) {
    // A bearing as the weather gives one (0 = +z, 90 = +x) on the map's compass (north = -z): 0 is south.
    static const char* kNames[] = { "S", "SE", "E", "NE", "N", "NW", "W", "SW" };
    float a = std::fmod(bearing, 360.0f);
    if (a < 0.0f) a += 360.0f;
    // +x is east; going from +z (south) towards +x (east) is going S, SE, E...
    return kNames[int(std::floor((a + 22.5f) / 45.0f)) % 8];
}

// The map's point for a bearing (degrees, 0 = +z) at `share` of its radius: x right is +x, down is +z.
ImVec2 mapPoint(ImVec2 c, float radius, float bearing, float share) {
    const float a = glm::radians(bearing);
    return ImVec2(c.x + std::sin(a) * radius * share, c.y + std::cos(a) * radius * share);
}

// The live graphs: what each shows, its scale and its colour.
struct Graph {
    editor::WeatherHistory::Channel channel;
    ui::Icon icon;
    const char* name;
    const char* what;
    const char* why;
    ui::Colour colour;
    float lo, hi; // the scale (Temperature and Wind grow to what was seen)
    bool log;     // Visibility: metres on a log scale
    bool bars;    // Flash: spikes
};

const Graph kGraphs[] = {
    { editor::WeatherHistory::Clouds, nf::WeatherCloud, "Clouds", "Cloud cover", "How much of the sky is cloud, 0 to 100%.", ui::Colour::Slate, 0.0f,
      1.0f, false, false },
    { editor::WeatherHistory::Rain, nf::WeatherRaindrops, "Rain", "Rain falling",
      "How hard it rains: 25% drizzle, 60% rain, 100% a downpour. Snow falls as rain above 2 degrees, so it shows here then.", ui::Colour::Info,
      0.0f, 1.0f, false, false },
    { editor::WeatherHistory::Snow, nf::WeatherSnowflakeCold, "Snow", "Snow falling", "How hard it snows (only below 2 degrees).",
      ui::Colour::Mist, 0.0f, 1.0f, false, false },
    { editor::WeatherHistory::Visibility, nf::WeatherFog, "Seeing", "How far you can see",
      "Through the weather's fog, rain and snow: about where things are lost (a log scale, 30 m to 20 km).", ui::Colour::Lilac, 30.0f, 20000.0f,
      true, false },
    { editor::WeatherHistory::Wind, nf::WeatherStrongWind, "Wind", "Wind speed", "Now, gusts and all, in metres a second (10 is a fresh breeze, 20 a gale).",
      ui::Colour::Cyan, 0.0f, 15.0f, false, false },
    { editor::WeatherHistory::Temperature, nf::WeatherThermometer, "Warmth", "Temperature",
      "Degrees C. The type's is the warmest of the day (15:00); it is colder at night by the daily range.", ui::Colour::Magenta, -5.0f, 25.0f,
      false, false },
    { editor::WeatherHistory::Wetness, nf::WeatherRaindrop, "Wet", "How wet the ground is",
      "Rain soaks it, sun and wind dry it: what makes surfaces darker, shiny and puddled.", ui::Colour::Teal, 0.0f, 1.0f, false, false },
    { editor::WeatherHistory::SnowCover, nf::WeatherSnow, "White", "Snow on the ground", "It builds in the cold while it snows and melts as it warms.",
      ui::Colour::Periwinkle, 0.0f, 1.0f, false, false },
    { editor::WeatherHistory::Flash, nf::WeatherLightning, "Flash", "Lightning", "Each strike's flash (its brightest), the first pulse and its echo.",
      ui::Colour::Warn, 0.0f, 1.0f, false, true },
    { editor::WeatherHistory::Sunlight, nf::WeatherDaySunny, "Sun", "Sunlight let through",
      "The share of the sun's light the weather lets through (and of the sky's, nearly so).", ui::Colour::Orange, 0.0f, 1.0f, false, false },
};

std::string valueText(const Graph& g, float v) {
    char t[64];
    switch (g.channel) {
    case editor::WeatherHistory::Visibility: return v >= 19999.0f ? std::string("20+ km") : metres(v);
    case editor::WeatherHistory::Wind: std::snprintf(t, sizeof t, "%.1f m/s", double(v)); break;
    case editor::WeatherHistory::Temperature: std::snprintf(t, sizeof t, "%.1f °C", double(v)); break;
    default: std::snprintf(t, sizeof t, "%.0f%%", double(std::clamp(v, 0.0f, 1.0f) * 100.0f)); break;
    }
    return t;
}

// Where `v` sits on the graph's scale, 0..1.
float scaleOf(const Graph& g, float lo, float hi, float v) {
    if (g.log) {
        const float a = std::log(std::max(lo, 1.0f)), b = std::log(std::max(hi, lo + 1.0f));
        return std::clamp((std::log(std::max(v, 1.0f)) - a) / (b - a), 0.0f, 1.0f);
    }
    return std::clamp((v - lo) / std::max(hi - lo, 1e-4f), 0.0f, 1.0f);
}

} // namespace

WeatherViewState& EditorModule::weatherView() const {
    if (!m_weatherView) m_weatherView = std::make_shared<WeatherViewState>();
    return *m_weatherView;
}

void EditorModule::weatherSample() {
    WeatherViewState& c = weatherView();
    ScriptModule* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return;
    ScriptWeather& sw = scripts->weather();
    if (c.wantFrames > 0 && --c.wantFrames == 0 && !c.want.empty()) {
        if (c.want == " ") showLookView(1); // the view only
        else showWeather(c.want, c.wantSeconds);
        c.want.clear();
    }
    if (sw.active()) c.history.add(sw.weather().time(), sw.weather().state());
}

bool EditorModule::showWeather(const std::string& type, float seconds) {
    showLookView(1);
    if (type.empty()) return true;
    ScriptModule* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return false;
    ScriptWeather& sw = scripts->weather();
    if (!sw.weather().hasType(type)) {
        log::get(name())->warn("Weather view: no weather called '{}'", type);
        return false;
    }
    sw.start(kEditorOwner);
    sw.weather().setWeather(type, seconds);
    weatherView().selected = type;
    return true;
}

void EditorModule::watchForWeather(const std::string& spec) {
    WeatherViewState& c = weatherView();
    const size_t colon = spec.find(':');
    c.want = spec == "1" ? std::string() : spec.substr(0, colon);
    c.wantSeconds = colon == std::string::npos ? 0.0f : float(kke::toDouble(spec.c_str() + colon + 1));
    if (c.want.empty()) c.want = " "; // the view only
    c.wantFrames = 5;
}

void EditorModule::weatherPanel() {
    ScriptModule* scripts = m_app->getModule<ScriptModule>();
    if (!scripts) {
        ImGui::TextDisabled("This game runs no scripts, so it has no weather (weather.* lives in Lua).");
        return;
    }
    WeatherViewState& c = weatherView();
    ScriptWeather& sw = scripts->weather();
    Weather& w = sw.weather();
    const float fs = ImGui::GetFontSize();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // The line on top: what the weather is, who runs it, start or stop it.
    const WeatherType* now = w.type(w.current());
    ui::icon(weatherIcon(w.current(), now), ui::colour(sw.active() ? weatherTint(now) : ui::Colour::Muted));
    ImGui::SameLine();
    if (!sw.active()) {
        ImGui::TextDisabled("No weather: the game runs none (weather.set or weather.start in its scripts).");
        ImGui::SameLine();
        if (ui::button(nf::CodPlay, "Start it here", "Runs the weather in this session from here, starting clear: pick a type on the left. "
                                                     "Live only; Stop gives the light back.")) sw.start(kEditorOwner);
    } else {
        ui::pushFont(ui::font(ui::Font::Heading));
        ImGui::TextUnformatted(titleOf(w.current()).c_str());
        ImGui::PopFont();
        ImGui::SameLine();
        if (w.changing()) {
            ImGui::TextDisabled("from %s", titleOf(w.previous()).c_str());
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, colourVec(ui::Colour::Violet));
            ImGui::ProgressBar(w.blend(), ImVec2(fs * 6.0f, ImGui::GetTextLineHeight()), "");
            ImGui::PopStyleColor();
            ui::tip("How far the change is: every number blends smoothly, so rain builds up instead of switching on.");
            ImGui::SameLine();
        }
        const bool mine = sw.owner() == kEditorOwner;
        ImGui::TextDisabled("|  %s", mine ? "started here" : ("run by " + sw.owner()).c_str());
        ImGui::SameLine();
        ui::pushIconTint(ui::colour(ui::Colour::Bad));
        if (ui::iconButton(nf::CodDebugStop, "##weatherstop", "Stop the weather",
                           mine ? "Stops the weather started here: the rain and snow go and the light is as the mood (or the clock) has it."
                                : "Stops the game's weather for now: its script starts it again when it next sets the weather.")) {
            sw.stop();
            c.history.clear();
        }
        ui::popIconTint();
    }
    // Random weather, on the right of the line.
    {
        bool random = w.random();
        ImGui::SameLine(ui::contentRight() - fs * 7.5f);
        ui::pushIconTint(ui::colour(random ? ui::Colour::Good : ui::Colour::Muted));
        if (ui::toggle(nf::CodSync, "Random", &random, "Weather that changes by itself",
                       "After a random wait between the two times set on the left it picks what follows by the transitions (clear clouds over, rain "
                       "eases to drizzle...) and blends to it. weather.random(min, max, blend) in a script.")) {
            if (random) sw.start(kEditorOwner);
            w.randomWeather(random, c.randomMin, c.randomMax, c.randomTransition);
        }
        ui::popIconTint();
    }

    const float h = ImGui::GetContentRegionAvail().y;
    const float listW = std::max(fs * 12.0f, ImGui::GetContentRegionAvail().x * 0.19f);
    const float sideW = std::max(fs * 17.0f, ImGui::GetContentRegionAvail().x * 0.30f);

    // ---- left: the types
    ImGui::BeginChild("##weathertypes", ImVec2(listW, h), ImGuiChildFlags_None);
    {
        const std::vector<std::string> names = w.typeNames();
        const float cardH = fs * 2.7f;
        for (const std::string& n : names) {
            const WeatherType* t = w.type(n);
            if (!t) continue;
            ImGui::PushID(n.c_str());
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const float cw = ImGui::GetContentRegionAvail().x;
            if (ImGui::InvisibleButton("##card", ImVec2(std::max(cw, 10.0f), cardH))) {
                sw.start(kEditorOwner);
                w.setWeather(n, c.blendSeconds);
                c.selected = n;
            }
            const bool hovered = ImGui::IsItemHovered();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_DelayNormal)) {
                ImGui::BeginTooltip();
                ImGui::TextUnformatted(titleOf(n).c_str());
                ImGui::TextDisabled("Clouds %.0f%%, rain %.0f%%, snow %.0f%%, fog %.0f%%", double(t->clouds * 100.0f), double(t->rain * 100.0f),
                                    double(t->snow * 100.0f), double(t->fog * 100.0f));
                ImGui::TextDisabled("Wind %.0f m/s (gusts %.0f%%), %.0f °C by day, %.0f strikes a minute", double(t->wind), double(t->gust * 100.0f),
                                    double(t->temperature), double(t->lightning));
                ImGui::TextDisabled("Click: change to it over %.0f s (set under the list).", double(c.blendSeconds));
                ImGui::EndTooltip();
            }
            const bool current = sw.active() && n == w.current();
            const bool picked = n == (c.selected.empty() ? w.current() : c.selected);
            const ImVec2 to(at.x + cw, at.y + cardH);
            dl->AddRectFilled(at, to, ui::colour(picked ? ui::Colour::Plum : ui::Colour::Panel, hovered ? 1.0f : 0.8f), 5.0f);
            if (current) dl->AddRect(at, to, ui::colour(ui::Colour::Neon), 5.0f, 2.0f);
            const float big = fs * 1.6f;
            dl->AddText(ui::font(ui::Font::Nerd), big, ImVec2(at.x + fs * 0.45f, at.y + (cardH - big) * 0.5f), ui::colour(weatherTint(t)),
                        ui::utf8(weatherIcon(n, t)).s);
            const float x0 = at.x + fs * 2.6f;
            dl->AddText(ImVec2(x0, at.y + fs * 0.3f), ui::colour(ui::Colour::Mist), titleOf(n).c_str());
            // What it brings, in small bars: clouds, rain, snow, fog, wind, lightning.
            const float bars[] = { t->clouds, t->rain, t->snow, t->fog, std::min(t->wind / 25.0f, 1.0f), std::min(t->lightning / 15.0f, 1.0f) };
            static constexpr ui::Colour kBar[] = { ui::Colour::Slate, ui::Colour::Info, ui::Colour::Mist,
                                                   ui::Colour::Lilac, ui::Colour::Cyan, ui::Colour::Warn };
            const float by = at.y + fs * 1.65f, bh = fs * 0.55f;
            const float bw = std::max(4.0f, (to.x - x0 - fs * 0.5f) / 6.0f - 3.0f);
            for (int k = 0; k < 6; ++k) {
                const float bx = x0 + float(k) * (bw + 3.0f);
                dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw, by + bh), ui::colour(ui::Colour::Night), 2.0f);
                if (bars[k] > 0.0f) dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw * std::clamp(bars[k], 0.04f, 1.0f), by + bh), ui::colour(kBar[k]), 2.0f);
            }
            ImGui::PopID();
            ImGui::Dummy(ImVec2(0.0f, 1.0f));
        }
        ImGui::Spacing();
        ImGui::SeparatorText("Changing");
        if (beginRows("##weatherchange")) {
            EditTrack t;
            rowName("Over", "Change over", "How long a change to a type clicked above takes: every number blends (0: at once). weather.set(name, seconds).");
            slider("##blend", c.blendSeconds, 0.0f, 120.0f, "%.0f s", t);
            rowName("Wait", "Random: how long each weather holds",
                    "The shortest and longest wait before random weather changes again (it picks a time between them).");
            float wait[2] = { c.randomMin, c.randomMax };
            const bool waitChanged = ImGui::DragFloat2("##wait", wait, 1.0f, 5.0f, 3600.0f, "%.0f s");
            rowName("Blend", "Random: how long its changes take", "The seconds each random change blends over.");
            const bool blendChanged = slider("##rblend", c.randomTransition, 0.0f, 300.0f, "%.0f s", t);
            if (waitChanged) {
                c.randomMin = std::max(5.0f, std::min(wait[0], wait[1]));
                c.randomMax = std::max(c.randomMin, std::max(wait[0], wait[1]));
            }
            if ((waitChanged || blendChanged) && w.random()) w.randomWeather(true, c.randomMin, c.randomMax, c.randomTransition);
            ImGui::EndTable();
        }
    }
    ImGui::EndChild();
    ImGui::SameLine();

    // ---- middle: the last two minutes
    const float midW = ImGui::GetContentRegionAvail().x - sideW - ImGui::GetStyle().ItemSpacing.x;
    ImGui::BeginChild("##weathergraphs", ImVec2(midW, h), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    {
        const editor::WeatherHistory& hist = c.history;
        const size_t n = hist.size();
        const float axisH = ImGui::GetTextLineHeight() + 2.0f;
        const float rows = float(std::size(kGraphs));
        const float rowH = std::max(fs * 1.5f, (ImGui::GetContentRegionAvail().y - axisH) / rows - 2.0f);
        const float labelW = fs * 8.5f;
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const float fullW = ImGui::GetContentRegionAvail().x;
        const float px0 = origin.x + labelW, px1 = origin.x + fullW - 2.0f;
        const float span = hist.span();
        const float mouseX = ImGui::GetIO().MousePos.x;
        const bool hoverPlots = ImGui::IsWindowHovered() && mouseX >= px0 && mouseX <= px1;
        // The sample under the mouse (they are drawn from the right edge, the newest at "now").
        const float samplePx = (px1 - px0) / std::max(hist.span() / hist.every(), 1.0f);
        long hoverSample = -1;
        if (hoverPlots && n > 0) {
            const long fromRight = long(std::floor((px1 - mouseX) / samplePx));
            if (fromRight >= 0 && size_t(fromRight) < n) hoverSample = long(n) - 1 - fromRight;
        }
        for (size_t gi = 0; gi < std::size(kGraphs); ++gi) {
            const Graph& g = kGraphs[gi];
            const float y0 = origin.y + float(gi) * (rowH + 2.0f), y1 = y0 + rowH;
            // The name and the value now.
            ImGui::SetCursorScreenPos(ImVec2(origin.x, y0 + (rowH - ImGui::GetTextLineHeight()) * 0.5f));
            ui::icon(g.icon, ui::colour(g.colour));
            ImGui::SameLine();
            ImGui::TextUnformatted(g.name);
            ui::explain(g.what, g.why);
            const float v = n ? hist.latest(g.channel) : 0.0f;
            const std::string vt = n ? valueText(g, v) : std::string("-");
            const float tw = ImGui::CalcTextSize(vt.c_str()).x;
            dl->AddText(ImVec2(px0 - tw - fs * 0.5f, y0 + (rowH - ImGui::GetTextLineHeight()) * 0.5f), ui::colour(n ? ui::Colour::Mist : ui::Colour::Muted),
                        vt.c_str());
            dl->AddRectFilled(ImVec2(px0, y0), ImVec2(px1, y1), ui::colour(ui::Colour::Night, 0.85f), 3.0f);
            if (n == 0) continue;
            float lo = g.lo, hi = g.hi;
            if (g.channel == editor::WeatherHistory::Temperature || g.channel == editor::WeatherHistory::Wind) {
                for (size_t i = 0; i < n; ++i) {
                    lo = std::min(lo, hist.at(g.channel, i) - 1.0f);
                    hi = std::max(hi, hist.at(g.channel, i) + 1.0f);
                }
                if (g.channel == editor::WeatherHistory::Wind) lo = 0.0f;
            }
            // Zero (and freezing) as a faint line.
            const float zeroAt = g.channel == editor::WeatherHistory::Temperature ? scaleOf(g, lo, hi, 0.0f) : -1.0f;
            if (zeroAt > 0.0f && zeroAt < 1.0f) {
                const float zy = y1 - 2.0f - zeroAt * (rowH - 4.0f);
                ui::line(dl, ImVec2(px0, zy), ImVec2(px1, zy), ui::colour(ui::Colour::Info, 0.35f), 1.0f);
            }
            const uint32_t line = ui::colour(g.colour), fill = ui::colour(g.colour, 0.22f);
            ImVec2 prev;
            for (size_t i = 0; i < n; ++i) {
                const float x = px1 - float(n - 1 - i) * samplePx;
                if (x < px0) continue;
                const float s = scaleOf(g, lo, hi, hist.at(g.channel, i));
                const ImVec2 p(x, y1 - 2.0f - s * (rowH - 4.0f));
                if (g.bars) {
                    if (s > 0.01f) ui::line(dl, ImVec2(x, y1 - 2.0f), p, line, std::max(1.5f, samplePx));
                    continue;
                }
                ui::line(dl, ImVec2(x, y1 - 2.0f), p, fill, std::max(1.0f, samplePx + 0.5f));
                if (i > 0 && prev.x >= px0) ui::line(dl, prev, p, line, 1.5f);
                prev = p;
            }
            if (hoverSample >= 0) {
                const float x = px1 - float(long(n) - 1 - hoverSample) * samplePx;
                ui::line(dl, ImVec2(x, y0), ImVec2(x, y1), ui::colour(ui::Colour::Mist, 0.5f), 1.0f);
            }
        }
        // The time under them.
        const float ay = origin.y + rows * (rowH + 2.0f);
        float leftmost = FLT_MAX; // labels go from "now" leftwards, each only where it fits
        for (int s = 0; s <= int(span); s += 30) {
            const float x = px1 - (px1 - px0) * float(s) / span;
            ui::line(dl, ImVec2(x, ay), ImVec2(x, ay + 3.0f), ui::colour(ui::Colour::Muted), 1.0f);
            char t[32];
            if (s == 0) std::snprintf(t, sizeof t, "now");
            else std::snprintf(t, sizeof t, "%d s ago", s);
            const float tw = ImGui::CalcTextSize(t).x;
            const float tx = std::clamp(x - tw * 0.5f, px0, px1 - tw);
            if (tx + tw + fs * 0.6f > leftmost) continue;
            dl->AddText(ImVec2(tx, ay + 2.0f), ui::colour(ui::Colour::Muted), t);
            leftmost = tx;
        }
        if (n == 0) {
            const char* msg = sw.active() ? "The graphs fill as the weather runs (paused, they wait)." : "Start the weather and the graphs fill as it runs.";
            const ImVec2 ts = ImGui::CalcTextSize(msg);
            dl->AddText(ImVec2(px0 + (px1 - px0 - ts.x) * 0.5f, origin.y + rows * (rowH + 2.0f) * 0.5f - ts.y), ui::colour(ui::Colour::Muted), msg);
        }
        if (hoverSample >= 0) {
            ImGui::BeginTooltip();
            ImGui::TextDisabled("%.0f s ago", double(float(long(n) - 1 - hoverSample) * hist.every()));
            for (const Graph& g : kGraphs) ImGui::Text("%s  %s", g.name, valueText(g, hist.at(g.channel, size_t(hoverSample))).c_str());
            ImGui::EndTooltip();
        }
        ImGui::SetCursorScreenPos(ImVec2(origin.x, ay + axisH));
        ImGui::Dummy(ImVec2(1.0f, 1.0f));
    }
    ImGui::EndChild();
    ImGui::SameLine();

    // ---- right: the wind and the strikes, then a type's numbers
    ImGui::BeginChild("##weatherside", ImVec2(0, h), ImGuiChildFlags_None);
    weatherSide();
    ImGui::EndChild();
}

void EditorModule::weatherSide() {
    ScriptModule* scripts = m_app->getModule<ScriptModule>();
    if (!scripts) return;
    WeatherViewState& c = weatherView();
    ScriptWeather& sw = scripts->weather();
    Weather& w = sw.weather();
    const WeatherState& s = w.state();
    const float fs = ImGui::GetFontSize();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // The map: the camera in the middle, north up as on the sky dome, 2 km rings to 8 km.
    const float mapSize = std::min(ImGui::GetContentRegionAvail().x * 0.55f, std::max(fs * 9.0f, ImGui::GetContentRegionAvail().y * 0.45f));
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##weathermap", ImVec2(mapSize, mapSize));
    const bool hovered = ImGui::IsItemHovered();
    const ImVec2 mc(at.x + mapSize * 0.5f, at.y + mapSize * 0.5f);
    const float radius = mapSize * 0.5f - fs * 0.9f;
    dl->AddCircleFilled(mc, radius, ui::colour(ui::Colour::Night), 64);
    // The rings' distances where they have room, else only the outer one's.
    const bool roomy = radius / 4.0f > ImGui::GetTextLineHeight() * 1.8f;
    for (int k = 1; k <= 4; ++k) {
        const float r = radius * float(k) / 4.0f;
        dl->AddCircle(mc, r, ui::colour(ui::Colour::Muted, k == 4 ? 0.7f : 0.3f), 64, 1.0f);
        if (roomy ? k < 4 : k == 4) {
            char t[16];
            std::snprintf(t, sizeof t, "%d km", k * 2);
            dl->AddText(ImVec2(mc.x + r * 0.7071f + 2.0f, mc.y + r * 0.7071f - 2.0f), ui::colour(ui::Colour::Muted, 0.8f), t);
        }
    }
    const struct {
        const char* n;
        float dx, dy;
    } kDirs[] = { { "N", 0, -1 }, { "E", 1, 0 }, { "S", 0, 1 }, { "W", -1, 0 } };
    for (const auto& d : kDirs) {
        const ImVec2 ts = ImGui::CalcTextSize(d.n);
        const ImVec2 p(mc.x + d.dx * (radius + fs * 0.5f) - ts.x * 0.5f, mc.y + d.dy * (radius + fs * 0.5f) - ts.y * 0.5f);
        dl->AddText(p, ui::colour(d.n[0] == 'N' ? ui::Colour::Bad : ui::Colour::Mist), d.n);
    }
    // The strikes: where they were, fading over half a minute.
    const float nowTime = w.time();
    const Weather::Strike* closest = nullptr;
    float nearD = fs * 0.8f;
    for (const Weather::Strike& k : w.strikes()) {
        const float age = nowTime - k.time;
        if (age < 0.0f || age > kStrikeFade) continue;
        const ImVec2 p = mapPoint(mc, radius, k.bearing, std::min(k.distance / kMapMetres, 1.0f));
        const float fade = 1.0f - age / kStrikeFade;
        if (age < 1.0f) dl->AddCircleFilled(p, fs * (0.9f - 0.5f * age), ui::colour(ui::Colour::Warn, 0.35f * (1.0f - age)));
        dl->AddText(ui::font(ui::Font::Nerd), fs * 0.95f, ImVec2(p.x - fs * 0.3f, p.y - fs * 0.5f), ui::colour(ui::Colour::Warn, 0.25f + 0.75f * fade),
                    ui::utf8(nf::WeatherLightning).s);
        const float d = std::hypot(ImGui::GetIO().MousePos.x - p.x, ImGui::GetIO().MousePos.y - p.y);
        if (hovered && d < nearD) {
            nearD = d;
            closest = &k;
        }
    }
    // The wind: the arrow it blows along now (gusts and drift), and the way it was set as a mark on the rim.
    const float setDir = w.windDirectionSet();
    const ImVec2 rim = mapPoint(mc, radius, setDir, 1.0f);
    dl->AddCircleFilled(rim, fs * 0.32f, ui::colour(ui::Colour::Cyan));
    if (sw.active()) {
        const float share = std::clamp(s.windSpeed / 20.0f, 0.12f, 1.0f);
        const ImVec2 tip = mapPoint(mc, radius, s.windDirection, share);
        const ImVec2 tail = mapPoint(mc, radius, s.windDirection + 180.0f, share * 0.35f);
        ui::line(dl, tail, tip, ui::colour(ui::Colour::Cyan), 3.0f);
        const float a = glm::radians(s.windDirection);
        const ImVec2 dir(std::sin(a), std::cos(a)), side(-dir.y, dir.x);
        const float head = fs * 0.55f;
        dl->AddTriangleFilled(ImVec2(tip.x + dir.x * head * 0.6f, tip.y + dir.y * head * 0.6f),
                              ImVec2(tip.x - dir.x * head * 0.5f + side.x * head * 0.5f, tip.y - dir.y * head * 0.5f + side.y * head * 0.5f),
                              ImVec2(tip.x - dir.x * head * 0.5f - side.x * head * 0.5f, tip.y - dir.y * head * 0.5f - side.y * head * 0.5f),
                              ui::colour(ui::Colour::Cyan));
    }
    dl->AddCircleFilled(mc, 3.0f, ui::colour(ui::Colour::Lilac));
    // Drag on the map to set where the wind blows towards.
    if (ImGui::IsItemActivated()) {
        c.windStart = setDir;
        c.windDragging = true;
    }
    if (ImGui::IsItemActive()) {
        const ImVec2 m = ImGui::GetIO().MousePos;
        if (std::hypot(m.x - mc.x, m.y - mc.y) > 4.0f) {
            float b = glm::degrees(std::atan2(m.x - mc.x, m.y - mc.y));
            if (b < 0.0f) b += 360.0f;
            if (ImGui::GetIO().KeyShift) b = std::round(b / 45.0f) * 45.0f;
            w.setWindDirection(std::fmod(b, 360.0f));
        }
    }
    if (ImGui::IsItemDeactivated() && c.windDragging) {
        c.windDragging = false;
        const float was = c.windStart, is = w.windDirectionSet();
        if (was != is) {
            Application* app = m_app;
            auto set = [app](float d) {
                if (ScriptModule* sm = app->getModule<ScriptModule>()) sm->weather().weather().setWindDirection(d);
            };
            m_undo.push({ "Weather: wind direction", [set, was] { set(was); }, [set, is] { set(is); } });
        }
    }
    if (closest) {
        ImGui::BeginTooltip();
        ImGui::Text("Lightning %s %s", metres(closest->distance).c_str(), compass8(closest->bearing));
        ImGui::TextDisabled("%.0f s ago; its thunder came %.1f s after the flash (sound covers 343 m a second)", double(nowTime - closest->time),
                            double(closest->distance / 343.0f));
        ImGui::EndTooltip();
    } else if (hovered && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_DelayNormal)) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted("Wind and lightning around the camera");
        ImGui::PushTextWrapPos(fs * 22.0f);
        ImGui::TextDisabled("North up and east right, as on the sky dome; rings every 2 km. The arrow is the wind now (longer when stronger), the "
                            "dot on the rim where it was set to blow. Drag to turn it (Shift: in 45 degree steps). Strikes show for half a minute.");
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }

    // Beside the map: the wind and the lightning in words, and Strike now.
    ImGui::SameLine();
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(0.0f);
    ui::icon(nf::WeatherStrongWind, ui::colour(ui::Colour::Cyan));
    ImGui::SameLine();
    if (sw.active())
        ImGui::Text("%.1f m/s towards %s", double(s.windSpeed), compass8(s.windDirection));
    else
        ImGui::TextDisabled("Set towards %s", compass8(setDir));
    ui::explain("The wind", "Where it blows to, and how fast now. It gusts round its mean and drifts a few degrees round the way it was set. Particles, "
                            "grass, cloth and the clouds feel it. weather.wind(degrees) in a script.");
    if (sw.active()) ImGui::TextDisabled("mean %.0f m/s, gusts %.0f%%", double(s.wind), double(s.gust * 100.0f));
    ImGui::Spacing();
    ui::icon(nf::WeatherLightning, ui::colour(ui::Colour::Warn));
    ImGui::SameLine();
    ImGui::Text("%.1f strikes a minute", double(sw.active() ? s.lightning : 0.0f));
    ui::explain("Lightning", "How often it strikes in this weather: a flash that flickers twice, and its thunder later (heard a second for every 343 m).");
    ImGui::PopTextWrapPos();
    ImGui::BeginDisabled(!sw.active());
    ui::pushIconTint(ui::colour(ui::Colour::Warn));
    if (ui::button(nf::WeatherLightning, "Strike now", "A strike somewhere within 4 km: its flash lights the scene, its thunder comes after.")) {
        const float distance = 400.0f + 3600.0f * nextUnit(c.rng);
        w.strike(distance, 360.0f * nextUnit(c.rng));
    }
    ui::popIconTint();
    ImGui::EndDisabled();
    ImGui::PushTextWrapPos(0.0f);
    if (!sw.active()) ImGui::TextDisabled("(start the weather first)");
    else if (!w.strikes().empty()) {
        const Weather::Strike& last = w.strikes().back();
        ImGui::TextDisabled("Last: %s %s, %.0f s ago", metres(last.distance).c_str(), compass8(last.bearing), double(nowTime - last.time));
    }
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    ImGui::SetCursorScreenPos(ImVec2(at.x, std::max(at.y + mapSize, ImGui::GetItemRectMax().y) + ImGui::GetStyle().ItemSpacing.y));

    // A type's numbers, tuned live.
    std::string name = c.selected.empty() || !w.hasType(c.selected) ? w.current() : c.selected;
    const WeatherType* type = w.type(name);
    if (!type) return;
    ImGui::BeginChild("##weathertype");
    ui::icon(weatherIcon(name, type), ui::colour(weatherTint(type)));
    ImGui::SameLine();
    ui::pushFont(ui::font(ui::Font::Heading));
    ImGui::TextUnformatted(titleOf(name).c_str());
    ImGui::PopFont();
    ImGui::SameLine();
    const bool isNow = sw.active() && name == w.current();
    ImGui::TextDisabled("%s", isNow ? "now" : "not on");
    ui::explain(isNow ? "The weather now" : "Not the weather now",
                isNow ? "Its numbers below change the scene at once. Ctrl+Z undoes a drag." : "Its numbers change the type; click it on the left to change to it.");
    WeatherType t = *type;
    EditTrack track;
    if (beginRows("##weathernumbers")) {
        rowName("Clouds", "Cloud cover", "How much of the sky is cloud.");
        slider("##clouds", t.clouds, 0.0f, 1.0f, "%.2f", track);
        rowName("Rain", "Rain", "0.25 drizzle, 0.6 rain, 1 a downpour. Snow above 2 degrees falls as rain.");
        slider("##rain", t.rain, 0.0f, 1.0f, "%.2f", track);
        rowName("Snow", "Snow", "How hard it snows below 2 degrees.");
        slider("##snow", t.snow, 0.0f, 1.0f, "%.2f", track);
        rowName("Fog", "Fog", "1: you can't see 50 m. On top of the mood's own fog.");
        slider("##fog", t.fog, 0.0f, 1.0f, "%.2f", track);
        rowName("Wind", "Wind", "Its mean speed, metres a second.");
        slider("##wind", t.wind, 0.0f, 40.0f, "%.1f m/s", track);
        rowName("Gusts", "Gusts", "How much it varies round the mean, as a share of it.");
        slider("##gust", t.gust, 0.0f, 1.0f, "%.2f", track);
        rowName("Warmest", "Temperature", "Degrees C at the warmest of the day (15:00). Below 2 its snow stays snow.");
        slider("##temperature", t.temperature, -40.0f, 50.0f, "%.0f °C", track);
        rowName("Lightning", "Lightning", "Strikes a minute (a storm has 8).");
        slider("##lightning", t.lightning, 0.0f, 60.0f, "%.1f / min", track);
        rowName("Sunlight", "Sunlight", "The share of the sun's light that gets through.");
        slider("##sunlight", t.sunlight, 0.0f, 1.5f, "%.2f", track);
        rowName("Sky light", "Sky light", "The share of the sky's fill light (the shadows' light).");
        slider("##ambient", t.ambient, 0.0f, 1.5f, "%.2f", track);
        rowName("Colour", "Colour saturation", "Below 1 greys the scene's colours, as a dull day does.");
        slider("##saturation", t.saturation, 0.0f, 1.5f, "%.2f", track);
        ImGui::EndTable();
    }
    if (track.activated && !c.dragging) {
        c.dragStart = *type;
        c.dragging = true;
    }
    if (track.changed) {
        std::string error;
        if (!w.retuneType(t, &error)) {
            m_status = "Weather: " + error;
            m_statusUntil = float(ImGui::GetTime()) + 4.0f;
        }
    }
    if (c.dragging && !ImGui::IsAnyItemActive()) {
        c.dragging = false;
        const WeatherType was = c.dragStart, is = *w.type(name);
        Application* app = m_app;
        auto set = [app](const WeatherType& v) {
            if (ScriptModule* sm = app->getModule<ScriptModule>()) sm->weather().weather().retuneType(v);
        };
        m_undo.push({ "Weather: " + name, [set, was] { set(was); }, [set, is] { set(is); } });
    }

    ImGui::SeparatorText("The ground");
    if (beginRows("##weatherground")) {
        EditTrack g;
        float wet = s.wetness, white = s.snowCover;
        rowName("Wet", "How wet the ground is now", "Set it by hand (a game starting after rain); the weather carries on from there. weather.ground(wet, snow).");
        if (slider("##wet", wet, 0.0f, 1.0f, "%.2f", g)) w.setGround(wet, s.snowCover);
        rowName("White", "Snow on the ground now", "Set it by hand; it melts or builds from there.");
        if (slider("##white", white, 0.0f, 1.0f, "%.2f", g)) w.setGround(s.wetness, white);
        rowName("Day range", "Warmest to coldest", "Degrees between the warmest part of the day and the coldest, before dawn.");
        slider("##range", w.dailyRange, 0.0f, 30.0f, "%.0f °C", g);
        rowName("Soaks in", "Seconds to soak", "How long heavy rain takes to soak the ground.");
        slider("##soak", w.soakSeconds, 1.0f, 600.0f, "%.0f s", g, ImGuiSliderFlags_Logarithmic);
        rowName("Dries in", "Seconds to dry", "How long full sun takes to dry it (wind helps; frozen ground hardly dries).");
        slider("##dry", w.drySeconds, 1.0f, 3600.0f, "%.0f s", g, ImGuiSliderFlags_Logarithmic);
        rowName("Snow builds", "Seconds to whiten", "How long heavy snow takes to cover the ground.");
        slider("##build", w.snowBuildSeconds, 1.0f, 1200.0f, "%.0f s", g, ImGuiSliderFlags_Logarithmic);
        rowName("Melts in", "Seconds to melt", "How long the snow takes to melt at a few degrees (faster when warmer, in sun or rain).");
        slider("##melt", w.meltSeconds, 1.0f, 3600.0f, "%.0f s", g, ImGuiSliderFlags_Logarithmic);
        ImGui::EndTable();
    }
    ImGui::TextDisabled("%s", sw.hourFromClock() ? "The warmth follows the clock's hour." : "The warmth's hour was set by the game (weather.time).");

    ImGui::Spacing();
    if (ui::button(nf::CodCopy, "Copy as Lua", "Copies weather.define{...} with this type's numbers (and how the weather is set now), for the game's script. "
                                               "The weather isn't saved with the mood: it is the game's to run.")) {
        char line[1024];
        std::snprintf(line, sizeof line,
                      "weather.define{ name = \"%s\", clouds = %.2f, rain = %.2f, snow = %.2f, fog = %.2f, wind = %.1f, gust = %.2f, "
                      "temperature = %.0f, lightning = %.1f, sunlight = %.2f, ambient = %.2f, saturation = %.2f }",
                      name.c_str(), double(t.clouds), double(t.rain), double(t.snow), double(t.fog), double(t.wind), double(t.gust),
                      double(t.temperature), double(t.lightning), double(t.sunlight), double(t.ambient), double(t.saturation));
        std::string lua = line;
        char more[256];
        std::snprintf(more, sizeof more, "\nweather.wind(%.0f)", double(w.windDirectionSet()));
        lua += more;
        if (w.random()) {
            std::snprintf(more, sizeof more, "\nweather.random(%.0f, %.0f, %.0f)", double(c.randomMin), double(c.randomMax), double(c.randomTransition));
            lua += more;
        } else if (sw.active()) {
            lua += "\nweather.set(\"" + w.current() + "\")";
        }
        ImGui::SetClipboardText(lua.c_str());
        m_status = "Copied: " + lua.substr(0, lua.find('\n'));
        m_statusUntil = float(ImGui::GetTime()) + 4.0f;
    }
    ImGui::EndChild();
}

} // namespace kke
