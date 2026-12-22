// Credit: see khy/City.h.
// The editor's City panel (task 93, docs/CITY.md and docs/EDITOR.md "The City panel"): a top-down map of a city made of
// data (khy/City.h). Paint the population (where people live; roads grow only where there are enough) and the direction
// (which way the streets run), drop a centre, press Grow, drag a road node and watch the blocks and lots follow, pick a
// block and give it a style, and look at the score (how much of home, shop, work and park a walk reaches) as a colour
// over the blocks. Save writes city/<name>.json in the game's scripts folder; Load reads it back. Every stroke, drag and
// button is one undo step. Steps given without numbers use sensible defaults (pop and dir paint the middle with a radius of
// 30 % of the city, road lays one across it, lots turns lots on, overlay and tool pick the next one), so "new,pop,grow" works.
//
// Test steps (nobody has to click): KHY_EDITOR_CITY_STEPS=step,step,... runs one step every 10 frames through the same
// calls the mouse uses: new:size, centre:x:z, pop:x:z:radius:amount, dir:x:z:radius:degrees, grow, seed:n, move:node:x:z,
// road:x1:z1:x2:z2, cut:x:z (take away the road there), style:x:z:Name, overlay:none|population|direction|score,
// lots:on|off, controls:on|off (off leaves the map alone in the window, for pictures), tool:Name, save:name, load:name, undo, redo, fit.
#include "khy/modules/EditorModule.h"
#include "khy/Index.h"
#include "khy/Parse.h"

#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Log.h"
#include "khy/modules/ScriptModule.h"

#include "khy/Gui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using city::City;
using city::Style;

namespace {

enum Tool { ToolPopulation, ToolDirection, ToolCentre, ToolRoad, ToolStyle };
enum Overlay { OverlayNone, OverlayPopulation, OverlayDirection, OverlayScore };

const char* kToolNames[] = { "Population", "Direction", "Centre", "Road", "Style" };
const char* kToolTips[] = { "Population: paint where people live on the map (hold Shift to erase).",
                            "Direction: drag on the map to say which way the streets run there.",
                            "Centre: click the map to drop a place roads grow from (Shift-click or right-click removes one).",
                            "Road: drag a node to move it, drag on empty ground to add a road, right-click a road to remove it.",
                            "Style: click a block and pick what it is for (homes, shops, a park, ...)." };
const char* kOverlayNames[] = { "none", "population", "direction", "score" };

uint32_t styleColour(Style s) {
    switch (s) {
    case Style::Residential: return khy::ui::rgba(176, 150, 110, 150);
    case Style::Shops: return khy::ui::rgba(222, 140, 60, 170);
    case Style::Mixed: return khy::ui::rgba(150, 110, 190, 160);
    case Style::Work: return khy::ui::rgba(100, 130, 170, 160);
    case Style::Park: return khy::ui::rgba(70, 160, 80, 170);
    default: return khy::ui::rgba(120, 120, 120, 120);
    }
}

uint32_t scoreColour(float s) { // red to green
    const float t = std::clamp(s, 0.0f, 1.0f);
    return khy::ui::rgba(uint32_t(int(220 * (1.0f - t) + 40 * t)), uint32_t(int(60 * (1.0f - t) + 190 * t)), 60, 200);
}

} // namespace

bool EditorModule::showCity() {
    m_showCity = true;
    openView(Workspace::Procedural, editor_windows::kCity);
    return true;
}

void EditorModule::cityCommit(const char* label) {
    m_cityDirty = false;
    if (!m_citySnap) return;
    auto before = std::make_shared<City>(*m_citySnap), after = std::make_shared<City>(m_city);
    pushUnsaved({ std::string("City: ") + label, [this, before] { m_city = *before; }, [this, after] { m_city = *after; } }, &m_cityUnsaved);
    m_citySnap = std::make_unique<City>(m_city);
}

void EditorModule::cityStep(const std::string& step) {
    std::vector<std::string> f;
    {
        std::stringstream ss(step);
        std::string part;
        while (std::getline(ss, part, ':')) f.push_back(part);
    }
    if (f.empty()) return;
    auto num = [&](size_t i) { return i < f.size() ? float(khy::toDouble(f[i].c_str())) : 0.0f; };
    const std::string& cmd = f[0];
    if (!m_cityDirty || !m_citySnap) m_citySnap = std::make_unique<City>(m_city);
    bool edited = true;
    if (cmd == "new") {
        city::Params p = m_city.params;
        if (f.size() > 1) p.size = num(1);
        m_city = City(p);
        m_cityLabel = "new city";
    } else if (cmd == "centre") {
        m_city.addCentre({ num(1), num(2) });
        m_cityLabel = "add centre";
    } else if (cmd == "pop") {
        m_city.paintPopulation({ num(1), num(2) }, f.size() > 3 ? num(3) : m_city.params.size * 0.3f, f.size() > 4 ? num(4) : 1.0f);
        m_cityLabel = "paint population";
    } else if (cmd == "dir") {
        m_city.paintDirection({ num(1), num(2) }, f.size() > 3 ? num(3) : m_city.params.size * 0.3f, num(4) * 3.14159265f / 180.0f);
        m_cityLabel = "paint direction";
    } else if (cmd == "grow") {
        m_city.grow();
        m_cityLabel = "grow";
    } else if (cmd == "seed") {
        m_city.params.seed = uint32_t(std::max(0.0f, num(1)));
        m_cityLabel = "seed";
    } else if (cmd == "move") {
        m_city.moveNode(int(num(1)), { num(2), num(3) });
        m_cityLabel = "move road node";
    } else if (cmd == "road") {
        const float q = m_city.params.size * 0.25f; // no numbers: one road across the middle
        if (f.size() > 4) m_city.addRoad({ num(1), num(2) }, { num(3), num(4) }, 6.0f);
        else m_city.addRoad({ -q, 0.0f }, { q, 0.0f }, 6.0f);
        m_cityLabel = "add road";
    } else if (cmd == "cut") {
        m_city.removeRoadAt({ num(1), num(2) }, 6.0f);
        m_cityLabel = "remove road";
    } else if (cmd == "style" && f.size() > 3) {
        Style s;
        const int b = m_city.blockAt({ num(1), num(2) });
        if (city::styleFromName(f[3], s) && b >= 0) {
            m_citySel = b;
            m_city.setStyle(b, s);
        }
        m_cityLabel = "block style";
    } else if (cmd == "overlay") {
        if (f.size() > 1) {
            for (int i = 0; i < 4; ++i)
                if (f[1] == kOverlayNames[i]) m_cityOverlay = i;
        } else {
            m_cityOverlay = (m_cityOverlay + 1) % 4; // no name: the next overlay
        }
        edited = false;
    } else if (cmd == "controls" && f.size() > 1) {
        m_cityControls = f[1] != "off";
        edited = false;
    } else if (cmd == "lots") {
        m_cityLots = f.size() < 2 || f[1] != "off"; // no word: on
        edited = false;
    } else if (cmd == "tool") {
        if (f.size() > 1) {
            for (int i = 0; i < 5; ++i)
                if (f[1] == kToolNames[i]) m_cityTool = i;
        } else {
            m_cityTool = (m_cityTool + 1) % 5; // no name: the next tool
        }
        edited = false;
    } else if (cmd == "save" && f.size() > 1) {
        std::snprintf(m_cityName, sizeof(m_cityName), "%s", f[1].c_str());
        citySave(&m_cityMsg);
        edited = false;
    } else if (cmd == "load" && f.size() > 1) {
        std::snprintf(m_cityName, sizeof(m_cityName), "%s", f[1].c_str());
        cityLoad(&m_cityMsg);
        edited = false;
    } else if (cmd == "undo") {
        undo();
        edited = false;
    } else if (cmd == "redo") {
        redo();
        edited = false;
    } else if (cmd == "fit") {
        m_cityFitted = false;
        edited = false;
    } else {
        log::get(name())->warn("KHY_EDITOR_CITY_STEPS: unknown step '{}'", cmd);
        edited = false;
    }
    if (edited) cityCommit(m_cityLabel.c_str());
}

bool EditorModule::citySave(std::string* message) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const std::filesystem::path file = std::filesystem::path(scripts ? scripts->scriptsDir() : ".") / "city" / (std::string(m_cityName) + ".json");
    std::string err;
    if (!m_city.save(file, &err)) {
        if (message) *message = "City not saved: " + err;
        return false;
    }
    m_cityUnsaved = false;
    if (message) *message = "Saved the city to " + file.string();
    return true;
}

bool EditorModule::cityLoad(std::string* message) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const std::filesystem::path file = std::filesystem::path(scripts ? scripts->scriptsDir() : ".") / "city" / (std::string(m_cityName) + ".json");
    City loaded;
    std::string err;
    if (!City::load(file, loaded, &err)) {
        if (message) *message = "City not loaded: " + err;
        return false;
    }
    m_city = std::move(loaded);
    m_cityUnsaved = false;
    m_citySel = -1;
    m_cityFitted = false;
    if (message) *message = "Loaded " + file.string();
    return true;
}

// Hooks and test steps: they run every frame whatever view is up (the view only draws the panel).
void EditorModule::cityTick() {
    // The hook.
    if (!m_cityHookRead) {
        m_cityHookRead = true;
        if (const char* h = dev::env("KHY_EDITOR_CITY_STEPS"); h && *h) {
            const std::string all = h;
            size_t from = 0;
            while (from <= all.size()) {
                const size_t comma = all.find(',', from);
                const std::string one = all.substr(from, comma == std::string::npos ? std::string::npos : comma - from);
                if (!one.empty()) m_citySteps.push_back(one);
                if (comma == std::string::npos) break;
                from = comma + 1;
            }
            m_showCity = true;
            m_cityStepWait = 30;
        }
    }
    if (!m_citySteps.empty() && m_open && m_cityStepWait-- <= 0) {
        m_cityStepWait = 10;
        openView(Workspace::Procedural, editor_windows::kCity);
        const std::string step = m_citySteps.front();
        m_citySteps.erase(m_citySteps.begin());
        cityStep(step);
    }
}

void EditorModule::cityPanel() {
    if (!m_showCity) return;
    const std::string title = std::string(ui::utf8(tb::Forms).s) + "  City streets" + editor_windows::kCity;
    if (!gui::begin(title.c_str(), &m_showCity)) {
        gui::end();
        return;
    }
    if (!m_cityDirty || !m_citySnap) m_citySnap = std::make_unique<City>(m_city); // before whatever changes this frame
    bool changed = false;
    city::Params& p = m_city.params;
    if (m_cityControls) {
    // Tools.
    for (int i = 0; i < 5; ++i) {
        if (i) gui::sameLine();
        if (gui::radioButton(kToolNames[i], m_cityTool == i)) m_cityTool = i;
        ui::tip(kToolTips[i]); // R6: each tool says what it does (the tip audit found them bare)
    }
    ui::sameLineIfFits(gui::fontSize() * 12.0f);
    ui::inlineLabel("Overlay");
    gui::setNextItemWidth(gui::fontSize() * 7.5f);
    gui::combo("##overlay", &m_cityOverlay, "none\0population\0direction\0score\0");
    ui::itemTip("What to colour: the population map, the direction map, or each block's score (red: little within a walk, green: home, shop, work and park all there).");
    gui::sameLine();
    gui::checkbox("Lots", &m_cityLots);
    ui::itemTip("Show the building plots in each block.");
    // Buttons.
    if (ui::button(tb::PlayerPlay, "Grow", "Grows roads from every centre along the direction map where the population is enough. Roads you drew stay; the rest are made again.")) {
        m_city.grow();
        changed = true;
        m_cityLabel = "grow";
    }
    gui::sameLine();
    if (ui::button(tb::ClearAll, "Clear roads", "Removes every road, the ones you drew too. The maps stay.")) {
        m_city.clearRoads();
        changed = true;
        m_cityLabel = "clear roads";
    }
    gui::sameLine();
    if (ui::button(tb::ClearAll, "Clear maps", "Wipes the population and direction maps. The roads stay.")) {
        std::fill(m_city.population.begin(), m_city.population.end(), 0.0f);
        std::fill(m_city.directed.begin(), m_city.directed.end(), uint8_t(0));
        changed = true;
        m_cityLabel = "clear maps";
    }
    gui::sameLine();
    gui::beginDisabled(!m_undo.canUndo()); // greyed with nothing to take back (U3 sweep b54)
    if (ui::button(tb::ArrowBackUp, "Undo", m_undo.canUndo() ? "Undoes the last change (Ctrl+Z)." : "Greyed: no change to take back yet.")) undo();
    gui::endDisabled();
    gui::sameLine();
    gui::beginDisabled(!m_undo.canRedo());
    if (ui::button(tb::ArrowForwardUp, "Redo", m_undo.canRedo() ? "Does the undone change again (Ctrl+Y)." : "Greyed: Undo has taken nothing back to put back.")) redo();
    gui::endDisabled();
    gui::sameLine();
    if (ui::button(tb::Maximize, "Fit", "Fits the whole map in the view.")) m_cityFitted = false;
    gui::sameLine();
    gui::setNextItemWidth(gui::fontSize() * 7.5f);
    gui::inputText("##cityname", m_cityName, sizeof(m_cityName));
    ui::itemTip("The file name: city/<name>.json in the game's scripts folder.");
    gui::sameLine();
    if (ui::button(tb::DeviceFloppy, "Save", "Writes the changes to disk.")) citySave(&m_cityMsg);
    gui::sameLine();
    if (ui::button(tb::FolderOpen, "Load", "Reads the saved file back.")) cityLoad(&m_cityMsg);
    }
    // Rule 2 (docs/editor-ui-guidelines.md): the map fills the left, the settings sit in sections on the right.
    auto settingsColumn = [&] {
        bool lotsChanged = false, roadsChanged = false;
        auto slider = [](const char* name, const char* tip, float* v, float lo, float hi, const char* fmt) {
            ui::prop(name, tip);
            const bool moved = gui::sliderFloat((std::string("##") + name).c_str(), v, lo, hi, fmt);
            ui::tip(tip); // the slider says it too, not only its label
            return moved;
        };
        if (ui::section(tb::GitMerge, "Roads", true, "How roads grow from the centres.")) {
            if (ui::beginProps("##cityRoads")) {
                roadsChanged |= slider("Spacing", "Metres between side streets when roads grow.", &p.spacing, 24.0f, 160.0f, "%.0f m");
                roadsChanged |= slider("Min population", "Roads stop growing where the population is below this.", &p.minPopulation, 0.02f, 0.9f, "%.2f");
                ui::prop("Seed", "The same seed and maps grow the same roads.");
                int seed = int(p.seed);
                if (gui::inputInt("##seed", &seed, 0)) {
                    p.seed = uint32_t(std::max(0, seed));
                    roadsChanged = true;
                } // no +/- buttons: a seed is a name, not an amount
                ui::tip("The same seed and maps grow the same roads. Type another number for other roads.");
                ui::endProps();
            }
            ui::endSection();
        }
        if (ui::section(tb::BoxModel2, "Blocks and lots", true, "The building plots inside each block, and the walk score.")) {
            if (ui::beginProps("##cityLots")) {
                lotsChanged |= slider("Lot width", "How wide one building plot is.", &p.lotWidth, 6.0f, 40.0f, "%.0f m");
                lotsChanged |= slider("Lot depth", "How deep one building plot is.", &p.lotDepth, 6.0f, 40.0f, "%.0f m");
                lotsChanged |= slider("Walk", "How far a walk reaches, for the score.", &p.walk, 80.0f, 800.0f, "%.0f m");
                lotsChanged |= slider("Road half width", "Half a road's width: the blocks start this far from its middle line.", &p.roadHalfWidth, 2.0f, 14.0f, "%.0f m");
                ui::endProps();
            }
            ui::endSection();
        }
        if (roadsChanged) {
            m_cityDirty = true; // one undo step once the slider is let go
            m_cityLabel = "road settings";
        }
        if (lotsChanged) {
            m_city.rebuildBlocks();
            m_cityDirty = true;
            m_cityLabel = "lot settings";
        }
        if (ui::section(tb::Bucket, "Brush", true, "The population and direction brushes.")) {
            if (ui::beginProps("##cityBrush")) {
                slider("Size", "The brush's radius.", &m_cityBrush, 5.0f, 120.0f, "%.0f m");
                slider("Amount", "How hard the population brush paints.", &m_cityAmount, 0.05f, 1.0f, "%.2f");
                ui::endProps();
            }
            ui::endSection();
        }
        // The block picked.
        if (ui::section(tb::Forms, "Picked block", true, "Click a block on the map with the Style tool.")) {
            if (m_citySel >= 0 && size_t(m_citySel) < m_city.blocks.size()) {
                const city::Block& b = m_city.blocks[size_t(m_citySel)];
                gui::textWrapped("Block %d: %.0f m2, %zu lots, score %.2f, now %s", m_citySel, double(b.area), b.lots.size(), double(b.score), city::styleName(b.resolved));
                bool first = true;
                for (Style st : { Style::Auto, Style::Residential, Style::Shops, Style::Mixed, Style::Park, Style::Work }) {
                    // Wrap the style chips to the next line when the column is full (rule 7).
                    const float w = gui::calcTextSize(city::styleName(st)).x + gui::style().framePadding.x * 2.0f;
                    if (!first && gui::contentRegionAvail().x > w + gui::style().itemSpacing.x) gui::sameLine();
                    first = false;
                    if (gui::smallButton(city::styleName(st))) {
                        m_city.setStyle(m_citySel, st);
                        changed = true;
                        m_cityLabel = "block style";
                    }
                }
            } else {
                ui::hint((std::to_string(m_city.edges.size()) + " roads, " + std::to_string(m_city.blocks.size()) + " blocks. Style tool: click a block.").c_str());
            }
            ui::endSection();
        }
        if (!m_cityMsg.empty()) ui::message(ui::Colour::Info, m_cityMsg.c_str());
    };
    if (m_cityControls) {
        ui::beginSplit("##citySplit", 22.0f, 0.68f);
    }
    // The map.
    gui::beginChild("##citymap", glm::vec2(0, std::max(gui::fontSize() * 8.0f, gui::contentRegionAvail().y - (m_cityControls && !ui::splitIsWide() ? gui::fontSize() * 4.0f : 0.0f))), true, gui::WindowFlags::NoScrollbar | gui::WindowFlags::NoScrollWithMouse);
    {
        gui::DrawList dl = gui::windowDrawList();
        const glm::vec2 p0 = gui::cursorScreenPos(), size = gui::contentRegionAvail();
        if (!m_cityFitted || m_cityFitFrames < 10) {
            m_cityZoom = std::max(0.05f, std::min(size.x, size.y) / (p.size * 1.04f));
            m_cityView = glm::vec2(0.0f);
            m_cityFitted = true;
            ++m_cityFitFrames;
        }
        const glm::vec2 mid(p0.x + size.x * 0.5f, p0.y + size.y * 0.5f);
        auto toScreen = [&](const glm::vec2& w) { return glm::vec2(mid.x + (w.x - m_cityView.x) * m_cityZoom, mid.y + (w.y - m_cityView.y) * m_cityZoom); };
        auto toWorld = [&](const glm::vec2& s) { return glm::vec2((s.x - mid.x) / m_cityZoom + m_cityView.x, (s.y - mid.y) / m_cityZoom + m_cityView.y); };
        gui::invisibleButton("##citycanvas", size, gui::ButtonFlags::MouseButtonLeft | gui::ButtonFlags::MouseButtonMiddle | gui::ButtonFlags::MouseButtonRight);
        ui::hasTip(); // the map: what the left button does is the picked tool's tip; the wheel zooms, the middle button moves it

        const bool hovered = gui::isItemHovered(), active = gui::isItemActive();
        const glm::vec2 world = toWorld(gui::mousePos());
        if (hovered && gui::mouseWheel() != 0.0f) {
            const glm::vec2 before = toWorld(gui::mousePos());
            m_cityZoom = std::clamp(m_cityZoom * (gui::mouseWheel() > 0 ? 1.15f : 1.0f / 1.15f), 0.03f, 20.0f);
            const glm::vec2 after = toWorld(gui::mousePos());
            m_cityView += before - after;
        }
        if (hovered && gui::isMouseDragging(khy::MouseButton::Middle)) m_cityView -= glm::vec2(gui::mouseDelta().x, gui::mouseDelta().y) / m_cityZoom;
        dl.pushClipRect(p0, glm::vec2(p0.x + size.x, p0.y + size.y), true);
        const float half = p.size * 0.5f;
        dl.addRectFilled(toScreen({ -half, -half }), toScreen({ half, half }), khy::ui::rgba(28, 30, 38, 255));
        const float cell = p.size / float(p.cells);
        if (m_cityOverlay == OverlayPopulation || m_cityOverlay == OverlayDirection || m_cityTool == ToolPopulation || m_cityTool == ToolDirection) {
            for (int z = 0; z < p.cells; ++z)
                for (int x = 0; x < p.cells; ++x) {
                    const size_t i = khy::toIndex(z * p.cells + x);
                    const glm::vec2 a(-half + float(x) * cell, -half + float(z) * cell);
                    if (m_cityOverlay == OverlayPopulation || m_cityTool == ToolPopulation) {
                        if (m_city.population[i] > 0.01f) dl.addRectFilled(toScreen(a), toScreen(a + glm::vec2(cell)), khy::ui::rgba(230, 150, 50, uint32_t(int(40 + 150 * m_city.population[i]))));
                    }
                    if ((m_cityOverlay == OverlayDirection || m_cityTool == ToolDirection) && m_city.directed[i] && m_cityZoom * cell > 5.0f) {
                        const glm::vec2 c = a + glm::vec2(cell * 0.5f);
                        const glm::vec2 d(std::cos(m_city.direction[i]), std::sin(m_city.direction[i]));
                        dl.addLine(toScreen(c - d * cell * 0.4f), toScreen(c + d * cell * 0.4f), khy::ui::rgba(120, 200, 255, 220), 2.0f);
                    }
                }
        }
        // Blocks: tinted by style, or by score.
        for (size_t bi = 0; bi < m_city.blocks.size(); ++bi) {
            const city::Block& b = m_city.blocks[bi];
            std::vector<glm::vec2> pts;
            pts.reserve(b.outline.size());
            for (const glm::vec2& v : b.outline) pts.push_back(toScreen(v));
            dl.addConcavePolyFilled(pts.data(), int(pts.size()), m_cityOverlay == OverlayScore ? scoreColour(b.score) : styleColour(b.resolved));
            if (int(bi) == m_citySel) {
                for (size_t i = 0; i < pts.size(); ++i) dl.addLine(pts[i], pts[(i + 1) % pts.size()], khy::ui::rgba(255, 255, 255, 255), 3.0f);
            }
        }
        if (m_cityLots)
            for (const city::Block& b : m_city.blocks)
                for (const city::Lot& l : b.lots) {
                    const float c = std::cos(l.angle), s = std::sin(l.angle);
                    const glm::vec2 hx = glm::vec2(c, s) * l.size.x * 0.5f, hy = glm::vec2(-s, c) * l.size.y * 0.5f;
                    const glm::vec2 q[4] = { toScreen(l.centre - hx - hy), toScreen(l.centre + hx - hy), toScreen(l.centre + hx + hy), toScreen(l.centre - hx + hy) };
                    const uint32_t col = l.use == city::Use::Shop ? khy::ui::rgba(255, 200, 90, 230) : l.use == city::Use::Work ? khy::ui::rgba(150, 190, 240, 230) : khy::ui::rgba(235, 225, 205, 230);
                    dl.addConvexPolyFilled(q, 4, khy::ui::rgba((col >> 0) & 255, (col >> 8) & 255, (col >> 16) & 255, 120));
                    for (int k = 0; k < 4; ++k) dl.addLine(q[k], q[(k + 1) % 4], col, 1.0f);
                }
        // Roads.
        for (const city::Edge& e : m_city.edges) {
            const float w = std::max(1.5f, p.roadHalfWidth * 2.0f * m_cityZoom * (e.kind == 0 ? 1.0f : 0.6f));
            dl.addLine(toScreen(m_city.nodes[size_t(e.a)].p), toScreen(m_city.nodes[size_t(e.b)].p), e.manual ? khy::ui::rgba(255, 230, 140, 255) : khy::ui::rgba(190, 190, 200, 255), w);
        }
        if (m_cityTool == ToolRoad)
            for (size_t i = 0; i < m_city.nodes.size(); ++i) dl.addCircleFilled(toScreen(m_city.nodes[i].p), 4.0f, khy::ui::rgba(255, 255, 255, 220));
        for (const glm::vec2& c : m_city.centres) {
            dl.addCircleFilled(toScreen(c), 7.0f, khy::ui::rgba(240, 90, 90, 255));
            dl.addCircle(toScreen(c), 11.0f, khy::ui::rgba(255, 255, 255, 255), 0, 2.0f);
        }
        if (m_cityDragRoad) dl.addLine(toScreen(m_cityRoadFrom), toScreen(world), khy::ui::rgba(255, 230, 140, 200), 3.0f);
        // The brush.
        const float brush = m_cityBrush;
        if (hovered && (m_cityTool == ToolPopulation || m_cityTool == ToolDirection)) dl.addCircle(gui::mousePos(), brush * m_cityZoom, khy::ui::rgba(255, 255, 255, 220), 48, 2.0f);
        dl.popClipRect();
        // The mouse.
        const bool inMap = std::fabs(world.x) <= half && std::fabs(world.y) <= half;
        if (hovered && inMap) {
            if (m_cityTool == ToolPopulation && gui::isMouseDown(khy::MouseButton::Left)) {
                m_city.paintPopulation(world, brush, (gui::keyShift() ? -1.0f : 1.0f) * m_cityAmount * gui::deltaTime() * 4.0f);
                m_cityDirty = true;
                m_cityLabel = "paint population";
            } else if (m_cityTool == ToolDirection && gui::isMouseDown(khy::MouseButton::Left)) {
                if (m_cityHaveLast && glm::length(world - m_cityLastPaint) * m_cityZoom > 4.0f) {
                    const glm::vec2 d = world - m_cityLastPaint;
                    m_city.paintDirection(world, brush, std::atan2(d.y, d.x));
                    m_cityLastPaint = world;
                    m_cityDirty = true;
                    m_cityLabel = "paint direction";
                } else if (!m_cityHaveLast) {
                    m_cityLastPaint = world;
                    m_cityHaveLast = true;
                }
            } else if (m_cityTool == ToolCentre && gui::isMouseClicked(khy::MouseButton::Left)) {
                if (gui::keyShift()) m_city.removeCentre(world, 14.0f / m_cityZoom);
                else m_city.addCentre(world);
                changed = true;
                m_cityLabel = "centre";
            } else if (m_cityTool == ToolCentre && gui::isMouseClicked(khy::MouseButton::Right)) {
                changed |= m_city.removeCentre(world, 14.0f / m_cityZoom);
                m_cityLabel = "remove centre";
            } else if (m_cityTool == ToolRoad) {
                if (gui::isMouseClicked(khy::MouseButton::Left)) {
                    m_cityDragNode = m_city.nodeAt(world, 10.0f / m_cityZoom);
                    m_cityDragRoad = m_cityDragNode < 0;
                    m_cityRoadFrom = world;
                } else if (gui::isMouseClicked(khy::MouseButton::Right)) {
                    changed |= m_city.removeRoadAt(world, 6.0f / m_cityZoom);
                    m_cityLabel = "remove road";
                }
            } else if (m_cityTool == ToolStyle && gui::isMouseClicked(khy::MouseButton::Left)) {
                m_citySel = m_city.blockAt(world);
            }
        }
        if (m_cityTool == ToolRoad && active) {
            if (m_cityDragNode >= 0 && gui::isMouseDragging(khy::MouseButton::Left, 2.0f)) {
                m_city.moveNode(m_cityDragNode, world);
                m_cityDirty = true;
                m_cityLabel = "move road node";
            }
        }
        if (!gui::isMouseDown(khy::MouseButton::Left)) {
            if (m_cityDragRoad) {
                if (glm::length(world - m_cityRoadFrom) * m_cityZoom > 8.0f) {
                    m_city.addRoad(m_cityRoadFrom, world, 10.0f / m_cityZoom);
                    changed = true;
                    m_cityLabel = "add road";
                }
                m_cityDragRoad = false;
            }
            m_cityDragNode = -1;
            m_cityHaveLast = false;
        }
    }
    gui::endChild();
    if (m_cityControls) {
        ui::splitNext();
        settingsColumn();
        ui::endSplit();
    }
    if (changed) {
        m_cityDirty = true;
        cityCommit(m_cityLabel.c_str());
    } else if (m_cityDirty && !gui::isMouseDown(khy::MouseButton::Left) && !gui::isAnyItemActive()) {
        cityCommit(m_cityLabel.c_str()); // a stroke or a drag ended
    }
    gui::end();
}

} // namespace khy
