// Credit: see khy/Wfc.h.
// The editor's Wave Function Collapse view (task 162, docs/WFC.md "In the
// editor"): every problem the game's scripts solved with wfc.solve or
// wfc.start, run again here one choice at a time so you watch the grid
// collapse: decided cells in their piece's colour and glyph, undecided ones
// shaded by how many pieces they can still be (dark = few), the last choice
// ringed. The pieces' weights, symmetries and sides can be changed and the
// grid run again with them, or with another seed; Copy as Lua gives the
// wfc.solve{...} table for the script. Nothing here changes the running
// game: it is a copy to try things on. The stepping keeps to a budget of
// a millisecond or two a frame, so the editor never hitches either.
#include "khy/modules/EditorModule.h"

#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/ScriptWfc.h"
#include "khy/Wfc.h"
#include "khy/WfcRecipe.h"
#include "khy/modules/ScriptModule.h"

#include "khy/Gui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;

struct WfcViewState {
    int pick = -1;               // which of the scripts' problems
    std::string pickedName;      // ... by name, so it stays picked when the list changes
    wfc::Recipe recipe;          // the copy being tried
    std::unique_ptr<wfc::Built> built;
    std::unique_ptr<wfc::Solver> solver;
    std::string error;
    bool playing = false;
    float stepsPerFrame = 4.0f;
    int layer = 0;   // a cube's layer shown
    int tile = 0;    // the piece whose neighbours are listed
    int lastCell = -1;
    bool edited = false;
    std::string copied; // "copied" note
    float copiedFor = 0.0f;
    float carry = 0.0f; // part of a step left from the frames before
};

namespace {

uint32_t tileColour(int tile) {
    // Spread round the hue circle, not too dark, not too bright, and never red: red means a
    // cell with no piece left.
    const float h = 0.1f + 0.8f * std::fmod(0.3f + static_cast<float>(tile) * 0.61803398875f, 1.0f);
    const float s = 0.55f, v = 0.85f;
    const float i = std::floor(h * 6.0f), f = h * 6.0f - i;
    const float p = v * (1 - s), q = v * (1 - f * s), t = v * (1 - (1 - f) * s);
    float r = v, g = t, b = p;
    switch (static_cast<int>(i) % 6) {
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    case 5: r = v; g = p; b = q; break;
    default: break;
    }
    return ui::srgb(r, g, b);
}

std::string joined(const std::vector<std::string>& v) {
    std::string s;
    for (size_t i = 0; i < v.size(); ++i) s += (i ? "," : "") + v[i];
    return s;
}
std::vector<std::string> split(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == ',' || c == ' ') {
            if (!cur.empty()) out.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

void rebuild(WfcViewState& v) {
    v.built = std::make_unique<wfc::Built>();
    v.solver.reset();
    v.error.clear();
    v.lastCell = -1;
    if (!wfc::build(v.recipe, *v.built, v.error)) {
        v.built.reset();
        v.playing = false;
        return;
    }
    const wfc::Problem& p = v.built->problem;
    v.solver = std::make_unique<wfc::Solver>(p.topology, p.rules, p.options);
    for (const auto& [c, t] : p.banned) v.solver->ban(c, t);
    for (const auto& [c, t] : p.fixed) v.solver->fix(c, t);
    if (!p.border.empty()) v.solver->restrictBorder(p.border);
    for (const auto& k : p.constraints) v.solver->addConstraint(k);
    v.layer = std::clamp(v.layer, 0, std::max(0, p.topology.depth() - 1));
}

// The grid as it is now: decided cells in their piece's colour with its glyph, undecided ones
// grey by how many pieces they can still be, the last choice ringed.
void drawGrid(WfcViewState& v) {
    const wfc::Solver& s = *v.solver;
    const wfc::Topology& g = s.topology();
    const bool hex = g.grid() == wfc::Grid::Hex;
    const int w = g.width(), h = g.height();
    const float avail = std::max(120.0f, gui::contentRegionAvail().x - 4.0f);
    const float across = static_cast<float>(w) + (hex ? static_cast<float>(h) * 0.5f : 0.0f);
    const float cell = std::clamp(avail / std::max(1.0f, across), 6.0f, 40.0f);
    const glm::vec2 origin = gui::cursorScreenPos();
    gui::DrawList dl = gui::windowDrawList();
    const int tiles = std::max(1, s.rules().tileCount());
    const auto* tileSet = v.built ? v.built->tiles.get() : nullptr;
    int hovered = -1;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int c = g.index(x, y, v.layer);
            if (!g.active(c)) continue;
            const float ox = origin.x + (static_cast<float>(x) + (hex ? static_cast<float>(h - 1 - y) * 0.5f : 0.0f)) * cell;
            const float oy = origin.y + static_cast<float>(y) * cell;
            const glm::vec2 a(ox + 1, oy + 1), b(ox + cell - 1, oy + cell - 1);
            const int t = s.decided(c);
            if (t >= 0) {
                const int colourOf = tileSet ? tileSet->variants()[static_cast<size_t>(t)].tile : t;
                dl.addRectFilled(a, b, tileColour(colourOf), cell * 0.15f);
                std::string glyph;
                if (v.built && !v.built->glyphs.empty()) glyph = v.built->glyphs[static_cast<size_t>(t)].substr(0, 1);
                else if (v.built && v.built->overlap) glyph = std::string(1, static_cast<char>(v.built->overlap->colourAt(t, 0, 0) & 0xffu));
                if (cell >= 12.0f && !glyph.empty()) {
                    const glm::vec2 sz = gui::calcTextSize(glyph.c_str());
                    dl.addText(glm::vec2(ox + (cell - sz.x) * 0.5f, oy + (cell - sz.y) * 0.5f), ui::rgba(20, 20, 24), glyph.c_str());
                }
            } else {
                const int n = s.possibleCount(c);
                const float k = n == 0 ? 0.0f : 0.15f + 0.6f * static_cast<float>(n) / static_cast<float>(tiles);
                dl.addRectFilled(a, b, n == 0 ? ui::rgba(200, 40, 40) : ui::srgb(k, k, k + 0.04f), cell * 0.15f);
                if (cell >= 18.0f) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "%d", n);
                    dl.addText(glm::vec2(ox + 3, oy + 2), ui::rgba(235, 235, 240, 160), buf);
                }
            }
            if (c == v.lastCell) dl.addRect(a, b, ui::rgba(255, 170, 40), cell * 0.15f, 2.0f);
            if (gui::isMouseHoveringRect(a, b)) hovered = c;
        }
    gui::dummy(glm::vec2(across * cell, static_cast<float>(h) * cell + 2.0f));
    if (hovered >= 0) {
        int x = 0, y = 0, z = 0;
        g.coords(hovered, x, y, z);
        std::string can;
        int shown = 0;
        for (int t = 0; t < s.rules().tileCount() && shown < 12; ++t)
            if (s.possible(hovered, t)) {
                can += (shown ? ", " : "") + s.rules().name(t);
                ++shown;
            }
        if (s.possibleCount(hovered) > shown) can += ", ...";
        gui::setTooltip("cell (%d, %d%s) - %d left: %s", x + 1, y + 1, g.grid() == wfc::Grid::Cube ? (", " + std::to_string(z + 1)).c_str() : "",
                          s.possibleCount(hovered), can.c_str());
    }
}

// The pieces: weight, symmetry and sides, changed on the copy.
bool tileTable(WfcViewState& v) {
    bool changed = false;
    if (!gui::beginTable("##wfcTiles", 5, gui::TableFlags::RowBg | gui::TableFlags::BordersInnerH | gui::TableFlags::SizingStretchProp)) return false;
    gui::tableSetupColumn("Piece");
    gui::tableSetupColumn("Glyph", gui::TableColumnFlags::WidthFixed, 40.0f);
    gui::tableSetupColumn("Weight", gui::TableColumnFlags::WidthFixed, 80.0f);
    gui::tableSetupColumn("Symmetry", gui::TableColumnFlags::WidthFixed, 100.0f);
    gui::tableSetupColumn("Sides (round: +x, +y, -x, -y ...)");
    gui::tableHeadersRow();
    static const char* const kSym[] = { "X", "half", "rotate", "rotateflip" };
    for (size_t i = 0; i < v.recipe.tiles.size(); ++i) {
        auto& t = v.recipe.tiles[i];
        gui::pushId(static_cast<int>(i));
        gui::tableNextRow();
        gui::tableNextColumn();
        const glm::vec2 p = gui::cursorScreenPos();
        const float hgt = gui::textLineHeight();
        gui::windowDrawList().addRectFilled(p, glm::vec2(p.x + hgt, p.y + hgt), tileColour(static_cast<int>(i)), 3.0f);
        gui::dummy(glm::vec2(hgt + 4, hgt));
        gui::sameLine();
        if (gui::selectable(t.def.name.c_str(), v.tile == static_cast<int>(i))) v.tile = static_cast<int>(i);
        ui::tip("Click to pick this piece: the list below shows which pieces may stand next to it.");
        gui::tableNextColumn();
        gui::textUnformatted(t.glyph.empty() ? t.def.name.substr(0, 1).c_str() : t.glyph.c_str());
        gui::tableNextColumn();
        float w = static_cast<float>(t.def.weight);
        gui::setNextItemWidth(-1);
        if (gui::dragFloat("##w", &w, 0.05f, 0.0f, 100.0f, "%.2f")) {
            t.def.weight = double(std::max(0.0f, w));
            changed = true;
        }
        ui::tip("How often this piece is chosen against the others: 2 is twice as often as 1, 0 never.");
        gui::tableNextColumn();
        int sym = static_cast<int>(t.def.symmetry);
        gui::setNextItemWidth(-1);
        if (gui::combo("##s", &sym, kSym, 4)) {
            t.def.symmetry = static_cast<wfc::Symmetry>(sym);
            changed = true;
        }
        ui::tip("Which turns of the piece are different pieces: none (looks the same every way), two, four, or all eight with mirrors.");
        gui::tableNextColumn();
        char buf[256];
        std::snprintf(buf, sizeof buf, "%s", joined(t.def.sides).c_str());
        gui::setNextItemWidth(-1);
        if (gui::inputText("##sides", buf, sizeof buf, gui::InputTextFlags::EnterReturnsTrue)) {
            t.def.sides = split(buf);
            changed = true;
        }
        ui::tip("Its sides' names (north, east, south, west...): two pieces fit where the touching sides have the same name. Enter applies.");
        gui::popId();
    }
    gui::endTable();
    return changed;
}

// What may sit next to the picked piece's first copy, per direction (from the built rules).
void neighbours(const WfcViewState& v) {
    if (!v.built || !v.built->tiles || v.tile < 0 || v.tile >= v.built->tiles->tileCount()) return;
    const wfc::TileSet& set = *v.built->tiles;
    const wfc::Rules& r = v.built->problem.rules;
    const int a = set.variantOf(v.tile, 0, false);
    gui::textDisabled("Next to %s (as drawn, before turning):", set.variantName(a).c_str());
    for (int d = 0; d < r.dirCount(); ++d) {
        std::string list;
        int n = 0;
        for (int b : r.compatible(d, a)) {
            if (n < 10) list += (n ? ", " : "") + set.variantName(b);
            ++n;
        }
        if (n > 10) list += ", ... (" + std::to_string(n) + ")";
        gui::bulletText("%s: %s", wfc::Topology::dirName(set.grid(), d), n ? list.c_str() : "nothing");
    }
}

} // namespace

WfcViewState& EditorModule::wfcView() const {
    if (!m_wfcView) m_wfcView = std::make_shared<WfcViewState>();
    return *m_wfcView;
}

bool EditorModule::showWfc() {
    openView(Workspace::Procedural, editor_windows::kWfc);
    m_showWfc = true;
    focusWindow(editor_windows::kWfc);
    return true;
}

void EditorModule::wfcPanel() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const std::vector<ScriptWfc::Kept> none;
    const auto& kept = scripts ? scripts->wfc().recipes() : none;
    // Opens by itself the first time a game solves one (the world builder demo); the command opens it any time.
    if (!kept.empty() && !m_wfcSeen) {
        m_wfcSeen = true;
        m_showWfc = true;
    }
    if (!m_showWfc) return;
    const std::string title = std::string(ui::utf8(tb::Brackets).s) + "  Wave Function Collapse" + editor_windows::kWfc;
    if (!gui::begin(title.c_str(), &m_showWfc)) {
        gui::end();
        return;
    }
    WfcViewState& v = wfcView();
    if (kept.empty()) {
        ui::emptyState(tb::Brackets, "No Wave Function Collapse yet",
                       "Wave Function Collapse fills a grid with pieces that fit their neighbours, to make a different dungeon or town "
                       "every time. A script runs it with wfc.solve; the grids it fills show here.");
        showMeHow("wfc.solve");
        gui::end();
        return;
    }
    // Which problem: kept by name, so a script that solves again (a new seed) keeps it picked.
    int pick = -1;
    for (size_t i = 0; i < kept.size(); ++i)
        if (kept[i].recipe.name == v.pickedName) pick = static_cast<int>(i);
    if (pick < 0) pick = static_cast<int>(kept.size()) - 1;
    gui::setNextItemWidth(gui::fontSize() * 14.5f);
    const bool problemsOpen = gui::beginCombo("Problem", kept[static_cast<size_t>(pick)].recipe.name.c_str());
    ui::tip("Which of the scripts' WFC levels this panel shows (every wfc.run made so far).");
    if (problemsOpen) {
        for (size_t i = 0; i < kept.size(); ++i)
            if (gui::selectable(kept[i].recipe.name.c_str(), static_cast<int>(i) == pick)) pick = static_cast<int>(i);
        gui::endCombo();
    }
    const wfc::Recipe& source = kept[static_cast<size_t>(pick)].recipe;
    // A new problem picked, or the script solved it again (a new seed) while nothing here was changed.
    if (pick != v.pick || source.name != v.pickedName || (!v.edited && !v.playing && source.options.seed != v.recipe.options.seed)) {
        v.pick = pick;
        v.pickedName = source.name;
        v.recipe = source;
        v.edited = false;
        v.playing = false;
        rebuild(v);
    }
    const wfc::Outcome& theirs = kept[static_cast<size_t>(pick)].last;
    gui::sameLine();
    gui::textDisabled("from %s: %s in %.2f ms, %d backtracks", source.source.c_str(), theirs.status == wfc::Status::Done ? "solved" : "failed",
                        theirs.stats.ms, theirs.stats.backtracks);

    // Seed and how it chooses.
    int seed = static_cast<int>(v.recipe.options.seed & 0x7fffffff);
    ui::fieldLabel("Seed");
    gui::setNextItemWidth(gui::fontSize() * 8.0f);
    if (gui::inputInt("##Seed", &seed)) {
        v.recipe.options.seed = static_cast<uint64_t>(std::max(0, seed));
        v.edited = true;
        rebuild(v);
    }
    ui::tip("The same seed makes the same level; - and + try the ones beside it.");
    gui::sameLine();
    if (gui::button("New seed")) {
        v.recipe.options.seed = splitmix64(v.recipe.options.seed) & 0x7fffffffull;
        v.edited = true;
        rebuild(v);
    }
    ui::tip("A random new seed: another level from the same pieces.");
    gui::sameLine();
    static const char* const kPick[] = { "lowest entropy", "fewest left", "scanline" };
    int how = static_cast<int>(v.recipe.options.pick);
    ui::fieldLabel("Next cell");
    gui::setNextItemWidth(gui::fontSize() * 8.5f);
    if (gui::combo("##Next cell", &how, kPick, 3)) {
        v.recipe.options.pick = static_cast<wfc::Pick>(how);
        v.edited = true;
        rebuild(v);
    }
    ui::tip("Which cell is decided next: the one with the fewest choices weighed (lowest entropy), the fewest left, or row by row.");
    gui::sameLine();
    if (gui::checkbox("Backtrack", &v.recipe.options.backtrack)) {
        v.edited = true;
        rebuild(v);
    }
    ui::tip("On: when a cell has no piece left, undo the last choices and try others. Off: start again from the top.");

    // Step, play, run, reset.
    if (gui::button(v.playing ? "Pause" : "Play")) v.playing = !v.playing;
    ui::tip("Watch it decide cell by cell, at the speed set on the right; again to pause.");
    gui::sameLine();
    if (gui::button("Step") && v.solver) {
        v.playing = false;
        v.solver->step();
    }
    ui::tip("Decide one more cell, and see what it took away from its neighbours.");
    gui::sameLine();
    if (gui::button("Run to the end") && v.solver) {
        v.playing = false;
        v.solver->runFor(250.0); // a quarter second at most; press again for more
    }
    ui::tip("Decide every cell now (a quarter second at most; press again for more).");
    gui::sameLine();
    if (gui::button("Reset")) {
        v.playing = false;
        rebuild(v);
    }
    ui::tip("Back to the start: every cell open again, same seed.");
    gui::sameLine();
    ui::inlineLabel("Choices a frame");
    gui::setNextItemWidth(gui::fontSize() * 9.5f);
    gui::sliderFloat("##choices a frame", &v.stepsPerFrame, 0.25f, 200.0f, "%.2f", gui::SliderFlags::Logarithmic);
    ui::tip("How fast Play goes: cells decided each frame (under 1: one every few frames).");
    if (v.solver && v.playing) {
        // Whole steps (and a fraction carried by frames), at most ~2 ms of a frame.
        float& carry = v.carry;
        carry += v.stepsPerFrame;
        const auto t0 = gui::time();
        while (carry >= 1.0f && v.solver->status() == wfc::Status::Running && (gui::time() - t0) < 0.002) {
            v.solver->step();
            carry -= 1.0f;
        }
        carry = std::min(carry, 1.0f);
        if (v.solver->status() != wfc::Status::Running) v.playing = false;
    }
    if (v.solver && !v.solver->order().empty()) v.lastCell = v.solver->order().back();

    if (!v.error.empty()) gui::textColored(glm::vec4(1.0f, 0.45f, 0.4f, 1.0f), "Can't build it: %s", v.error.c_str());
    if (v.solver) {
        const wfc::Stats& st = v.solver->stats();
        const char* status = v.solver->status() == wfc::Status::Done ? "done" : (v.solver->status() == wfc::Status::Failed ? "failed" : "running");
        int decided = 0;
        for (int c = 0; c < v.solver->topology().cellCount(); ++c) decided += v.solver->decided(c) >= 0;
        gui::textWrapped("%s - %d of %d cells decided, %d choices, %d backtracks, try %d, %.2f ms%s%s", status, decided, v.solver->topology().cellCount(),
                    st.decisions, st.backtracks, st.tries, st.ms, v.solver->failure().empty() ? "" : ": ", v.solver->failure().c_str());
        if (v.solver->topology().depth() > 1) {
            ui::fieldLabel("Layer");
            gui::setNextItemWidth(gui::fontSize() * 13.5f);
            gui::sliderInt("##Layer", &v.layer, 0, v.solver->topology().depth() - 1);
            ui::tip("Which layer of the 3D grid the map shows.");
        }
        drawGrid(v);
    }

    // The pieces (the tiled model) or the sample (the overlapping model).
    if (!v.recipe.overlap()) {
        const bool piecesOpen = gui::collapsingHeader("Pieces", gui::TreeNodeFlags::DefaultOpen);
        ui::tip("The pieces: how often each is chosen, its turns, its sides, and what may stand next to it.");
        if (piecesOpen) {
            if (tileTable(v)) {
                v.edited = true;
                rebuild(v);
            }
            neighbours(v);
        }
    } else {
        const bool sampleOpen = gui::collapsingHeader("Sample", gui::TreeNodeFlags::DefaultOpen);
        ui::tip("The small picture the level copies its patterns from.");
        if (sampleOpen) {
            for (const std::string& row : v.recipe.sample) gui::textUnformatted(row.c_str());
            gui::text("%d patterns of %d x %d", v.built && v.built->overlap ? v.built->overlap->patternCount() : 0, v.recipe.n, v.recipe.n);
        }
    }
    if (gui::button("Copy as Lua")) {
        gui::setClipboardText(wfc::toLua(v.recipe).c_str());
        v.copiedFor = 3.0f;
    }
    ui::tip("Copy the Lua that makes this level (wfc.run) with these pieces and settings, to paste into a script.");
    gui::sameLine();
    if (v.edited && gui::button("Back to the script's")) {
        v.recipe = source;
        v.edited = false;
        rebuild(v);
    }
    if (v.edited) ui::tip("Forget the changes made here: back to the recipe the script gave.");
    if (v.copiedFor > 0.0f) {
        v.copiedFor -= gui::deltaTime();
        gui::sameLine();
        gui::textDisabled("copied: paste it into the script");
    }
    gui::end();
}

} // namespace khy
