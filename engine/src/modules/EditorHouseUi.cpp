// The editor's House kit view (G433): the engine's house generator (khy/HouseKit.h) with every parameter it takes, the plan
// of each storey drawn from above (rooms, walls with their doors and windows, stairs, fixtures, the plot and the walk the
// livable check found), the check's report, and the parameters saved to <project>/houses/<name>.house.json, which
// house.plan{file = "<name>"} builds in the game.
#include "khy/Parse.h"
#include "khy/modules/EditorModule.h"
#include "EditorWindows.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"
#include "khy/HouseKit.h"
#include "khy/Log.h"
#include "khy/RuntimeFolder.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using namespace editor_windows;

struct HouseViewState {
    housekit::Params params;
    housekit::House house;
    std::vector<housekit::Route> routes;
    bool built = false;
    int storey = 0;        // the plan drawn: 0 the ground (with the plot), 1 upstairs ...
    bool showWalk = true;  // the walk-through's route on the plan
    char name[64] = "town1_row";
    std::string file, note;
    int focusFrames = 0;
    bool wasShown = false; // last frame: the panel opens big each time it is opened (below)
    // Changes by hand (G484): the rooms picked on the plan (a: clicked in, b: across its nearest wall) and their storey.
    std::string pickA, pickB;
    int pickStorey = -1;
    int kind = 0; // the kind combo's choice for the picked room
};

namespace {

std::string projectFolder() {
    const std::filesystem::path p = khy::currentProjectFolder();
    return p.empty() ? std::string() : p.string();
}

uint32_t roomColour(const std::string& kind) {
    if (kind == "living" || kind == "dining") return ui::colour(ui::Colour::Orange, 0.30f);
    if (kind == "kitchen" || kind == "utility") return ui::colour(ui::Colour::Warn, 0.30f);
    if (kind == "bedroom") return ui::colour(ui::Colour::Periwinkle, 0.32f);
    if (kind == "bath" || kind == "wc" || kind == "ensuite") return ui::colour(ui::Colour::Cyan, 0.32f);
    if (kind == "stair") return ui::colour(ui::Colour::Slate, 0.55f);
    if (kind == "study") return ui::colour(ui::Colour::Teal, 0.30f);
    if (kind == "attic") return ui::colour(ui::Colour::Periwinkle, 0.22f);
    return ui::colour(ui::Colour::Mist, 0.18f); // hall, landing
}

uint32_t areaColour(const std::string& kind) {
    if (kind == "garden" || kind == "front_garden") return ui::colour(ui::Colour::Good, 0.16f);
    if (kind == "pool") return ui::colour(ui::Colour::Cyan, 0.55f);
    if (kind == "street" || kind == "drive" || kind == "path" || kind == "brandgang" || kind == "terrace" || kind == "parking" || kind == "garage")
        return ui::colour(ui::Colour::Muted, 0.22f);
    return ui::colour(ui::Colour::Slate, 0.35f);
}

// The plan of one storey from above, north (+z, away from the street) up. A click on it picks the rooms there (G484).
void drawPlan(HouseViewState& v) {
    const housekit::House& h = v.house;
    const float fs = gui::fontSize();
    const housekit::Rect view = v.storey == 0 ? h.plot : housekit::Rect{ h.footprint.min - glm::vec2(1.0f), h.footprint.max + glm::vec2(1.0f) };
    const glm::vec2 size = view.max - view.min;
    const glm::vec2 room = gui::contentRegionAvail();
    const float scale = std::max(2.0f, std::min(std::max(fs * 12.0f, room.x) / size.x, std::max(fs * 12.0f, room.y - fs) / size.y));
    const glm::vec2 at = gui::cursorScreenPos();
    gui::invisibleButton("##housePlan", gui::Vec2(size.x * scale, size.y * scale));
    if (gui::isItemClicked()) {
        const gui::Vec2 m = gui::mousePos();
        const glm::vec2 q(view.min.x + (m.x - at.x) / scale, view.max.y - (m.y - at.y) / scale);
        if (housekit::roomsAt(h, v.storey, q, &v.pickA, &v.pickB)) v.pickStorey = v.storey;
        else v.pickStorey = -1;
    }
    gui::DrawList dl = gui::windowDrawList();
    auto P = [&](glm::vec2 p) { return glm::vec2(at.x + (p.x - view.min.x) * scale, at.y + (view.max.y - p.y) * scale); };
    auto R = [&](const housekit::Rect& r, uint32_t col, bool fill) {
        const glm::vec2 a = P({ r.min.x, r.max.y }), b = P({ r.max.x, r.min.y });
        if (fill) dl.addRectFilled(a, b, col);
        else dl.addRect(a, b, col);
    };
    dl.addRectFilled(P({ view.min.x, view.max.y }), P({ view.max.x, view.min.y }), ui::colour(ui::Colour::Night, 0.92f));
    if (v.storey == 0) {
        R(h.plot, ui::colour(ui::Colour::Slate, 0.15f), true); // the plot's ground where no area says otherwise
        for (const housekit::PlotArea& a : h.plotAreas) R(a.rect, areaColour(a.kind), true);
    }
    for (const housekit::Room& r : h.rooms) {
        if (r.storey != v.storey) continue;
        for (const housekit::Rect& q : r.rects) R(q, roomColour(r.kind), true);
    }
    // The picked rooms (in every home: an edit changes them all): the one clicked in orange, the one across its wall cyan.
    if (v.pickStorey == v.storey)
        for (const housekit::Room& r : h.rooms) {
            if (r.storey != v.storey) continue;
            const std::string name = r.id.substr(r.id.rfind('.') + 1);
            if (name != v.pickA && name != v.pickB) continue;
            for (const housekit::Rect& q : r.rects)
                R(housekit::Rect{ q.min + glm::vec2(0.12f), q.max - glm::vec2(0.12f) }, name == v.pickA ? ui::colour(ui::Colour::Orange) : ui::colour(ui::Colour::Cyan), false);
        }
    // Under an attic's slopes: the strips along the eaves lower than the headroom, hatched dark (no one stands there).
    if (h.attic && v.storey == h.storeys) {
        const float t = std::tan(glm::radians(h.params.roofPitch > 0.0f ? h.params.roofPitch : 45.0f));
        const float in = t > 1e-3f ? h.params.headroom / t : 1e3f;
        const housekit::Rect f = h.footprint;
        for (const housekit::Rect& low : { housekit::Rect{ f.min, { f.max.x, std::min(f.max.y, f.min.y + in) } },
                                           housekit::Rect{ { f.min.x, std::max(f.min.y, f.max.y - in) }, f.max } }) {
            R(low, ui::colour(ui::Colour::Night, 0.55f), true);
            for (int xStep = 0; low.min.x + float(xStep) * 0.5f < low.max.x; ++xStep) {
                const float x = low.min.x + float(xStep) * 0.5f;
                dl.addLine(P({ x, low.min.y }), P({ std::min(low.max.x, x + (low.max.y - low.min.y)), std::min(low.max.y, low.min.y + (low.max.x - x)) }), ui::colour(ui::Colour::Muted, 0.5f), 1.0f);
            }
        }
    }
    // An attic's own walls are the roof and the gables: each home's outline stands for them.
    if (h.attic && v.storey == h.storeys)
        for (const housekit::Rect& u : h.unitRects) R(u, ui::colour(ui::Colour::Mist), false);
    for (const housekit::Fixture& f : h.fixtures)
        if (f.storey == v.storey) R(f.box, ui::colour(ui::Colour::Lilac, 0.85f), true);
    // The car in each place for one (G483): filled when it fits, outlined red when it does not.
    if (v.storey == 0)
        for (const housekit::Bay& b : h.bays) R(b.car, b.fits ? ui::colour(ui::Colour::Info, 0.7f) : ui::colour(ui::Colour::Bad), b.fits);
    // Walls: each as a thick line, broken where it has a doorway (doors cyan across the gap, windows pale blue).
    for (const housekit::Wall& w : h.walls) {
        const bool plotWall = w.kind == housekit::Wall::Kind::Fence || w.kind == housekit::Wall::Kind::Shed || w.kind == housekit::Wall::Kind::Garage;
        if (plotWall ? v.storey != 0 : w.storey != v.storey) continue;
        const float L = w.length();
        if (L < 1e-4f) continue;
        const glm::vec2 d = (w.b - w.a) / L;
        const float px = std::max(1.0f, w.thickness * scale);
        const uint32_t col = w.kind == housekit::Wall::Kind::Rail ? ui::colour(ui::Colour::Warn) : plotWall ? ui::colour(ui::Colour::Teal) : ui::colour(ui::Colour::Mist);
        std::vector<housekit::Opening> ops = w.openings;
        std::sort(ops.begin(), ops.end(), [](const housekit::Opening& a, const housekit::Opening& b) { return a.at < b.at; });
        float s = 0.0f;
        for (const housekit::Opening& o : ops) {
            const float o0 = o.at - 0.5f * o.width, o1 = o.at + 0.5f * o.width;
            if (o.kind == housekit::Opening::Kind::Window) {
                dl.addLine(P(w.a + d * o0), P(w.a + d * o1), ui::colour(ui::Colour::Info), std::max(1.0f, px * 0.5f));
                continue;
            }
            dl.addLine(P(w.a + d * s), P(w.a + d * o0), col, px);
            dl.addLine(P(w.a + d * o0), P(w.a + d * o1), ui::colour(ui::Colour::Cyan, 0.5f), 1.0f);
            s = o1;
        }
        dl.addLine(P(w.a + d * s), P(w.b), col, px);
    }
    // The stairs' run (an arrow up the flight).
    for (const housekit::Stair& st : h.stairs) {
        if (st.fromStorey != v.storey && st.fromStorey + 1 != v.storey) continue;
        dl.addLine(P(st.bottom), P(st.top), ui::colour(ui::Colour::Warn), 2.0f);
        dl.addCircleFilled(P(st.top), 3.0f, ui::colour(ui::Colour::Warn));
    }
    if (v.showWalk)
        for (const housekit::Route& r : v.routes) {
            if (r.storey != v.storey) continue;
            for (size_t i = 1; i < r.path.size(); ++i) dl.addLine(P(r.path[i - 1]), P(r.path[i]), ui::colour(ui::Colour::Neon, 0.8f), 1.5f);
        }
    // Room names last (over fixtures, walls and the walk), centred in the room's biggest rect and left out where the name
    // does not fit, so two names never run into each other.
    for (const housekit::Room& r : h.rooms) {
        if (r.storey != v.storey) continue;
        const housekit::Rect* big = &r.rects.front();
        for (const housekit::Rect& q : r.rects)
            if (q.size().x * q.size().y > big->size().x * big->size().y) big = &q;
        const std::string label = r.id.substr(r.id.rfind('.') + 1);
        const gui::Vec2 ts = gui::calcTextSize(label.c_str());
        const glm::vec2 a = P({ big->min.x, big->max.y }), b = P({ big->max.x, big->min.y });
        if (ts.x + 4.0f > b.x - a.x || ts.y + 2.0f > b.y - a.y) continue;
        const glm::vec2 t0(0.5f * (a.x + b.x - ts.x), a.y + 2.0f);
        dl.addRectFilled(t0 - glm::vec2(2.0f, 0.0f), t0 + glm::vec2(ts.x + 2.0f, ts.y), ui::colour(ui::Colour::Night, 0.7f)); // readable over furniture
        dl.addText(t0, ui::colour(ui::Colour::Mist), label.c_str());
    }
    // A metre scale.
    const glm::vec2 s0 = at + glm::vec2(6.0f, size.y * scale - 10.0f);
    dl.addLine(s0, s0 + glm::vec2(5.0f * scale, 0.0f), ui::colour(ui::Colour::Mist), 2.0f);
    dl.addText(s0 + glm::vec2(5.0f * scale + 4.0f, -fs * 0.6f), ui::colour(ui::Colour::Muted), "5 m");
}

bool numberRow(const char* id, const char* label, const char* explanation, float* v, float speed, float lo, float hi, const char* fmt) {
    gui::setNextItemWidth(gui::fontSize() * 8.0f);
    const bool changed = gui::dragFloat(id, v, speed, lo, hi, fmt);
    gui::sameLine();
    gui::text("%s", label);
    ui::explain(label, explanation);
    return changed;
}

// A home's width or depth: 0 (from the seed) or a number in the type's range; anything else typed or dragged goes to the
// nearest of those, so the field always shows what is built.
bool sizeRow(const char* id, const char* label, const char* explanation, float* v, float lo, float hi) {
    const bool changed = numberRow(id, label, explanation, v, 0.05f, 0.0f, hi, *v <= 0.0f ? "auto" : "%.2f");
    *v = housekit::sizeField(*v, lo, hi);
    return changed;
}

void rebuild(HouseViewState& v) {
    v.house = housekit::generate(v.params);
    v.routes = housekit::routes(v.house);
    v.built = true;
    v.storey = std::clamp(v.storey, 0, v.house.levels() - 1);
}

// Adds an edit; a move of the same wall right after another adds to it (one line per wall moved, not one per click).
void addEdit(HouseViewState& v, housekit::Edit e) {
    std::vector<housekit::Edit>& list = v.params.edits;
    if (e.op == housekit::Edit::Op::Move && !list.empty()) {
        housekit::Edit& last = list.back();
        if (last.op == e.op && last.storey == e.storey && last.a == e.a && last.b == e.b) {
            last.by += e.by;
            if (std::abs(last.by) < 1e-3f) list.pop_back();
            return;
        }
    }
    list.push_back(std::move(e));
}

std::string editLine(const housekit::Edit& e) {
    char buf[160];
    switch (e.op) {
    case housekit::Edit::Op::Move: std::snprintf(buf, sizeof buf, "storey %d: %s grows %.2f m into %s", e.storey, (e.by >= 0 ? e.a : e.b).c_str(), static_cast<double>(std::abs(e.by)), (e.by >= 0 ? e.b : e.a).c_str()); break;
    case housekit::Edit::Op::Open: std::snprintf(buf, sizeof buf, "storey %d: %s open to %s", e.storey, e.a.c_str(), e.b.c_str()); break;
    case housekit::Edit::Op::Close: std::snprintf(buf, sizeof buf, "storey %d: wall between %s and %s", e.storey, e.a.c_str(), e.b.c_str()); break;
    case housekit::Edit::Op::Door: std::snprintf(buf, sizeof buf, "storey %d: door %s - %s", e.storey, e.a.c_str(), e.b.c_str()); break;
    case housekit::Edit::Op::NoDoor: std::snprintf(buf, sizeof buf, "storey %d: no door %s - %s", e.storey, e.a.c_str(), e.b.c_str()); break;
    case housekit::Edit::Op::Kind: std::snprintf(buf, sizeof buf, "storey %d: %s is a %s", e.storey, e.a.c_str(), e.kind.c_str()); break;
    }
    return buf;
}

// Changes by hand (G484): pick rooms on the plan, then a button changes the plan; every change is a line of the list,
// saved with the house, made again on each build (a new seed too).
void byHandSection(HouseViewState& v, bool* changed) {
    gui::separator();
    gui::text("Change by hand");
    ui::explain("Change by hand", "Click in a room on the plan, near the wall you want to change: that room (orange) and the one across the wall "
                                  "(cyan) are picked. The buttons change every home of the house alike. Each change is kept in the list below, "
                                  "saved with the house and made again when it is built (also with a new seed); the livable check runs after each.");
    const bool picked = v.pickStorey >= 0 && !v.pickA.empty();
    const bool two = picked && !v.pickB.empty();
    if (!picked) gui::textWrapped("Click a room on the plan.");
    else if (!two) gui::textWrapped("Picked: %s (storey %d), by an outside wall", v.pickA.c_str(), v.pickStorey);
    else gui::textWrapped("Picked: %s | %s (storey %d)", v.pickA.c_str(), v.pickB.c_str(), v.pickStorey);
    housekit::Edit e;
    e.storey = v.pickStorey;
    e.a = v.pickA;
    e.b = v.pickB;
    auto make = [&](housekit::Edit::Op op, float by = 0.0f) {
        e.op = op;
        e.by = by;
        addEdit(v, e);
        *changed = true;
    };
    gui::beginDisabled(!two);
    const std::string growA = "Grow " + v.pickA + " 10 cm##houseGrowA", growB = "Grow " + v.pickB + " 10 cm##houseGrowB";
    if (gui::button(growA.c_str())) make(housekit::Edit::Op::Move, 0.1f);
    ui::explain("Move the wall", "The wall between the picked rooms moves 10 cm: the whole straight wall, its doors with it. Not the stairwell's walls.");
    gui::sameLine();
    if (gui::button(growB.c_str())) make(housekit::Edit::Op::Move, -0.1f);
    if (gui::button("Open up##houseOpen")) make(housekit::Edit::Op::Open);
    ui::explain("Open up", "No wall between the two rooms: one open space (as an open kitchen).");
    gui::sameLine();
    if (gui::button("Wall between##houseClose")) make(housekit::Edit::Op::Close);
    ui::explain("Wall between", "A wall between two rooms that were open to each other. Give it a door, or the check finds a room no one reaches.");
    if (gui::button("Add door##houseDoor")) make(housekit::Edit::Op::Door);
    ui::explain("Add door", "A doorway (0.83 m) in the middle of the wall between the two rooms.");
    gui::sameLine();
    if (gui::button("Wall up doors##houseNoDoor")) make(housekit::Edit::Op::NoDoor);
    ui::explain("Wall up doors", "The doorways between the two rooms are walled up.");
    gui::endDisabled();
    static const char* const kinds[] = { "bedroom", "study", "living", "dining", "kitchen", "utility", "bath", "wc", "hall", "landing" };
    gui::beginDisabled(!picked);
    gui::setNextItemWidth(gui::fontSize() * 8.0f);
    gui::combo("##houseKind", &v.kind, kinds, static_cast<int>(sizeof kinds / sizeof kinds[0]));
    gui::sameLine();
    const std::string makeKind = "Make " + v.pickA + " this##houseKindSet";
    if (gui::button(makeKind.c_str())) {
        e.kind = kinds[std::clamp(v.kind, 0, 9)];
        make(housekit::Edit::Op::Kind);
    }
    ui::explain("Room kind", "What the clicked room is for: its colour, and what the livable check asks of it.");
    gui::endDisabled();
    std::vector<housekit::Edit>& list = v.params.edits;
    if (list.empty()) {
        gui::textWrapped("No changes by hand: the plan as generated.");
        return;
    }
    for (size_t i = 0; i < list.size(); ++i) gui::text("%zu. %s", i + 1, editLine(list[i]).c_str());
    if (gui::button("Undo last change##houseUndo")) {
        list.pop_back();
        *changed = true;
    }
    gui::sameLine();
    if (gui::button("Clear all##houseClear")) {
        list.clear();
        *changed = true;
    }
}

} // namespace

// KHY_EDITOR_RUN steps for the changes by hand (G484 proof: a PC run picks and presses without the mouse, then shoots):
// "house.pick=1:bedroom2:bedroom3" (storey, the room clicked in, the one across the wall), "house.grow=a" / "=b" (10 cm
// into the other), "house.open", "house.close", "house.door", "house.nodoor", "house.kind=study" (the first picked),
// "house.undo". Each builds the house again and logs the change and the livable check, as the panel's buttons do.
bool EditorModule::houseStep(const std::string& id) {
    HouseViewState& v = houseView();
    if (!v.built) rebuild(v);
    const std::string arg = id.find('=') == std::string::npos ? std::string() : id.substr(id.find('=') + 1);
    if (id.rfind("house.pick=", 0) == 0) {
        const size_t c1 = arg.find(':'), c2 = c1 == std::string::npos ? c1 : arg.find(':', c1 + 1);
        if (c1 == std::string::npos) return false;
        v.pickStorey = khy::toInt(arg.substr(0, c1).c_str());
        v.pickA = arg.substr(c1 + 1, c2 == std::string::npos ? std::string::npos : c2 - c1 - 1);
        v.pickB = c2 == std::string::npos ? std::string() : arg.substr(c2 + 1);
        v.storey = std::clamp(v.pickStorey, 0, v.house.levels() - 1);
        log::get("Editor")->info("house: picked {} | {} (storey {})", v.pickA, v.pickB, v.pickStorey);
        return true;
    }
    if (id == "house.undo") {
        if (v.params.edits.empty()) return false;
        v.params.edits.pop_back();
    } else {
        if (v.pickStorey < 0 || v.pickA.empty()) return false;
        housekit::Edit e;
        e.storey = v.pickStorey;
        e.a = v.pickA;
        e.b = v.pickB;
        if (id == "house.grow=a" || id == "house.grow=b") {
            e.op = housekit::Edit::Op::Move;
            e.by = id == "house.grow=a" ? 0.1f : -0.1f;
        } else if (id == "house.open") e.op = housekit::Edit::Op::Open;
        else if (id == "house.close") e.op = housekit::Edit::Op::Close;
        else if (id == "house.door") e.op = housekit::Edit::Op::Door;
        else if (id == "house.nodoor") e.op = housekit::Edit::Op::NoDoor;
        else if (id.rfind("house.kind=", 0) == 0) {
            e.op = housekit::Edit::Op::Kind;
            e.kind = arg;
        } else return false;
        if (e.op != housekit::Edit::Op::Kind && e.b.empty()) return false; // the buttons need two rooms
        addEdit(v, e);
    }
    rebuild(v);
    log::get("Editor")->info("house: {} -> {} change(s){}{}; livable {} of {} reached", id, v.params.edits.size(),
                             v.params.edits.empty() ? "" : ", last: ", v.params.edits.empty() ? std::string() : editLine(v.params.edits.back()),
                             v.house.report.targets - v.house.report.unreached, v.house.report.targets);
    return true;
}

HouseViewState& EditorModule::houseView() const {
    if (!m_houseView) m_houseView = std::make_shared<HouseViewState>();
    return *m_houseView;
}

void EditorModule::showHouse() {
    openView(Workspace::Scene);
    m_showHouse = true;
    houseView().focusFrames = 30;
    focusWindow(kHouse);
}

void EditorModule::housePanel() {
    HouseViewState& v = houseView();
    if (v.focusFrames > 0 && m_showHouse) {
        --v.focusFrames;
        focusWindow(kHouse);
    }
    if (!m_showHouse) {
        v.wasShown = false;
        return;
    }
    const std::string title = std::string(ui::utf8(tb::Home).s) + "  House kit" + kHouse;
    // Opened: a big window of its own over the right of the screen, the plan readable and the fields in sight (PC n125: it
    // opened in the short bottom dock, the plan tiny and the Livable line out of sight). It can be docked again by hand.
    if (!v.wasShown) {
        const gui::Viewport* vp = gui::mainViewport();
        gui::setNextWindowDockId(0);
        gui::setNextWindowPos(vp->workPos + gui::Vec2(vp->workSize.x * 0.30f, vp->workSize.y * 0.06f));
        gui::setNextWindowSize(gui::Vec2(vp->workSize.x * 0.66f, vp->workSize.y * 0.88f));
    }
    v.wasShown = true;
    if (!gui::begin(title.c_str(), &m_showHouse)) {
        gui::end();
        return;
    }
    const float fs = gui::fontSize();
    // Pictures and tests: KHY_EDITOR_HOUSE=row|semi|villa[:storey[:loft|attic|flat[:none|parking|garage]]] opens on that type
    // (and roof, and place for a car).
    static const char* pick = dev::env("KHY_EDITOR_HOUSE");
    if (pick && *pick) {
        const std::string s(pick);
        housekit::typeFromName(s.substr(0, s.find(':')), &v.params.type);
        if (s.find(':') != std::string::npos) v.storey = khy::toInt(s.c_str() + s.find(':') + 1);
        if (const size_t r = s.find(':', s.find(':') + 1); s.find(':') != std::string::npos && r != std::string::npos) {
            const size_t g = s.find(':', r + 1);
            housekit::roofFromName(s.substr(r + 1, g == std::string::npos ? std::string::npos : g - r - 1), &v.params.roof);
            if (g != std::string::npos) housekit::garageFromName(s.substr(g + 1), &v.params.garage);
        }
        std::snprintf(v.name, sizeof v.name, "town1_%s", housekit::typeName(v.params.type));
        v.built = false;
        pick = nullptr;
    }
    ui::hint("The engine's house generator: Dutch houses with real proportions, every wall, floor and roof in its layers (brick, cavity, "
             "inner leaf, plaster) joined by the joint library's joints, and the livable check: from the street a person walks to every "
             "room, stair, bed, toilet, shower, the garden, the shed and the brandgang. A game builds it with house.plan{file = \"<name>\"}.");
    // The file.
    gui::setNextItemWidth(fs * 10.0f);
    gui::inputText("##houseName", v.name, sizeof v.name);
    ui::explain("House name", "Saved as houses/<name>.house.json in the game's folder.");
    gui::sameLine();
    if (ui::button(tb::FolderOpen, "Open##house", "Reads houses/<name>.house.json from the game's folder.")) {
        std::string why;
        const std::string path = housekit::paramsPath(projectFolder(), v.name);
        housekit::Params p;
        if (housekit::loadParams(path, &p, &why)) {
            v.params = p;
            v.file = path;
            v.built = false;
            v.note = "Opened " + path;
        } else {
            v.note = why;
        }
    }
    gui::sameLine();
    if (ui::button(tb::DeviceFloppy, "Save##house", "Writes these parameters to houses/<name>.house.json in the game's folder; house.plan{file = \"<name>\"} builds them.")) {
        const std::string folder = projectFolder();
        if (folder.empty()) {
            v.note = "No game folder open";
        } else {
            std::string why;
            const std::string path = housekit::paramsPath(folder, v.name);
            if (housekit::saveParams(v.params, path, &why)) {
                v.file = path;
                v.note = "Saved " + path;
            } else {
                v.note = why;
            }
        }
    }
    if (!v.note.empty()) gui::textWrapped("%s", v.note.c_str());

    // Livable or not at the top, where a short panel still shows it (PC n125: it was under the fields, out of sight).
    if (v.built) {
        if (v.house.report.ok())
            gui::textColored(gui::Vec4(0.45f, 0.85f, 0.45f, 1.0f), "Livable: all %d places reached", v.house.report.targets);
        else
            gui::textColored(gui::Vec4(0.95f, 0.45f, 0.35f, 1.0f), "Not livable: %d of %d not reached", v.house.report.unreached, v.house.report.targets);
    }
    // Two columns: the parameters and the report on the left, the plan on the right.
    gui::beginChild("##houseLeft", gui::Vec2(fs * 24.0f, 0.0f));
    // The parameters: any change builds the house again (a few ms).
    housekit::Params& p = v.params;
    bool changed = false;
    static const char* const types[] = { "Row of rijtjeshuizen", "Twee-onder-een-kap", "Villa" };
    int type = static_cast<int>(p.type);
    gui::setNextItemWidth(fs * 12.0f);
    if (gui::combo("##houseType", &type, types, 3)) {
        p.type = static_cast<housekit::Type>(type);
        changed = true;
    }
    ui::explain("Type", "Row: homes side by side with party walls and a brandgang behind the gardens. Twee-onder-een-kap: two mirrored homes "
                        "under one roof, each with a drive and a shed. Villa: one big home on a plot of about 30 x 40 m with a pool.");
    if (p.type == housekit::Type::Row) {
        gui::setNextItemWidth(fs * 8.0f);
        changed |= gui::sliderInt("##houseUnits", &p.units, 1, 12);
        gui::sameLine();
        gui::text("Homes in the row");
        ui::explain("Homes in the row", "How many rijtjeshuizen stand side by side (Town 1: rows of 3). Every other one is mirrored so two halls share a party wall.");
    }
    int seed = static_cast<int>(p.seed);
    gui::setNextItemWidth(fs * 8.0f);
    if (gui::dragInt("##houseSeed", &seed, 1.0f, 0, 1000000)) {
        p.seed = static_cast<uint32_t>(std::max(0, seed));
        changed = true;
    }
    gui::sameLine();
    if (ui::button(tb::Refresh, "##houseNewSeed", "Generate: a new seed (new sizes within the type's range). The changes by hand stay and are made again.")) {
        p.seed = p.seed * 1103515245u + 12345u;
        p.seed %= 1000000u;
        changed = true;
    }
    gui::sameLine();
    gui::text("Seed");
    ui::explain("Seed", "Picks the sizes within the type's range (where width and depth are 0) and which way the first home faces.");
    // The type's range is the field's: a number outside it can't be typed in (PC n125: 4.00 shown, 4.80 built). 0 still
    // means "from the seed", so the field's lowest step goes from the range's start to 0.
    const housekit::SizeRange range = housekit::sizeRange(p.type);
    char wTip[200], dTip[200];
    std::snprintf(wTip, sizeof wTip, "0: from the seed (row 5.1-5.7, twee-onder-een-kap 7-8, villa 12-15 m). This type is built %.2f to %.2f m wide.",
                  double(range.widthLo), double(range.widthHi));
    std::snprintf(dTip, sizeof dTip, "0: from the seed (row 8.5-10, twee-onder-een-kap 9-11, villa about 0.85 of its width). This type is built %.2f to %.2f m deep.",
                  double(range.depthLo), double(range.depthHi));
    changed |= sizeRow("##houseW", "Width of a home (m)", wTip, &p.width, range.widthLo, range.widthHi);
    changed |= sizeRow("##houseD", "Depth of a home (m)", dTip, &p.depth, range.depthLo, range.depthHi);
    changed |= numberRow("##houseH", "Floor to floor (m)", "A storey's height from floor to floor; the clear height is this less the floor (2.9 - 0.25 = 2.65 m).", &p.storeyHeight, 0.01f, 2.4f, 3.6f, "%.2f");
    // The roof: what is under it (row and twee-onder-een-kap; a villa has a loft or a flat roof).
    {
        static const char* const roofs[] = { "Loft (no attic)", "Attic room (sloped ceiling)", "Flat roof (no attic)" };
        int roof = static_cast<int>(p.roof);
        gui::setNextItemWidth(fs * 15.0f);
        if (gui::combo("##houseRoof", &roof, roofs, 3)) {
            p.roof = static_cast<housekit::Roof>(roof);
            changed = true;
        }
        gui::sameLine();
        gui::text("Roof");
        ui::explain("Roof", "Loft: a gable roof over a closed loft (its floor is there; no stair up). Attic room: a fixed stair over the main one goes "
                            "up to a room under the roof, its ceiling the sloped roof; the livable check walks it where the ceiling is at least the "
                            "headroom high. Flat roof: no attic, a parapet round the roof. A villa builds a loft for Attic room.");
        if (p.roof == housekit::Roof::Attic)
            changed |= numberRow("##houseHeadroom", "Headroom (m)", "Where the attic's sloped ceiling is at least this high a person stands upright: the livable check walks only there "
                                                               "(the plan hatches the strips along the eaves that are lower).", &p.headroom, 0.01f, 1.5f, 2.6f, "%.2f");
    }
    // A place for a car (G483): a villa's at the end of its drive, a row's beside each end house.
    if (p.type != housekit::Type::Semi) {
        static const char* const garages[] = { "None", "Parking spot", "Garage" };
        int garage = static_cast<int>(p.garage);
        gui::setNextItemWidth(fs * 15.0f);
        if (gui::combo("##houseGarage", &garage, garages, 3)) {
            p.garage = static_cast<housekit::Garage>(garage);
            changed = true;
        }
        gui::sameLine();
        gui::text("Car");
        ui::explain("Car", "Villa: the drive ends beside the house in a parking spot or a small garage. Row: each end house gets one beside it, "
                           "its garden widened behind it. A twee-onder-een-kap keeps its drive and shed. The livable check says whether the car "
                           "fits (room to open its doors, the garage door, the walk past it to the garden door) and walks to its side.");
        if (p.garage != housekit::Garage::None) {
            changed |= numberRow("##houseCarL", "Car length (m)", "The car the spot or garage must hold (4.6: a family estate car).", &p.carLength, 0.05f, 3.0f, 6.0f, "%.2f");
            changed |= numberRow("##houseCarW", "Car width (m)", "Without its mirrors (1.9 for an estate car).", &p.carWidth, 0.05f, 1.4f, 2.5f, "%.2f");
        }
    }
    changed |= numberRow("##housePitch", "Roof pitch (deg)", "0: the type's (45 for row and twee-onder-een-kap, 35 for a villa).", &p.roofPitch, 0.5f, 0.0f, 60.0f, "%.1f");
    changed |= numberRow("##houseFront", "Front garden (m)", "0: the type's (row 3.5, twee-onder-een-kap 6, villa 8 m).", &p.frontGarden, 0.1f, 0.0f, 30.0f, "%.1f");
    changed |= numberRow("##houseBack", "Back garden (m)", "0: the type's (row 10, twee-onder-een-kap 12, villa 18 m).", &p.backGarden, 0.1f, 0.0f, 40.0f, "%.1f");
    if (p.type == housekit::Type::Row)
        changed |= numberRow("##houseGang", "Brandgang (m)", "The path behind a row's gardens (each garden has a gate to it); 2.4 m lets 2-3 people walk side by side; 0: none.", &p.brandgang, 0.05f, 0.0f, 4.0f, "%.2f");
    changed |= numberRow("##houseWalker", "Walker's half width (m)", "Half the width of the person the livable check walks (0.3: shoulders 0.6 m across).", &p.walkerRadius, 0.01f, 0.15f, 0.6f, "%.2f");

    if (changed || !v.built) rebuild(v);
    changed = false;
    const housekit::House& h = v.house;
    gui::separator();
    gui::textWrapped("%.2f x %.2f m a home, %zu home(s), %d storeys%s, %zu rooms, %zu walls, %zu pieces, %.1f t", double(h.width), double(h.depth), h.unitRects.size(), h.storeys,
              h.attic ? " and an attic" : "", h.rooms.size(), h.walls.size(), h.pieces.size(), double(h.mass / 1000.0f));
    // (The Livable line itself is at the top of the panel: shown twice it was noise, PC n128.)
    for (const std::string& l : h.report.lines) gui::textWrapped("  %s", l.c_str()); // wrapped: a long line ran under the plan (n138)
    byHandSection(v, &changed);
    if (changed) rebuild(v);
    gui::endChild();
    gui::sameLine();
    gui::beginChild("##houseRight", gui::Vec2(0.0f, 0.0f));
    for (int s = 0; s < h.levels(); ++s) {
        if (s) gui::sameLine();
        const std::string label = (s == 0 ? std::string("Ground floor and plot") : s >= h.storeys ? std::string("Attic") : "Storey " + std::to_string(s)) +
                                  "##houseStorey" + std::to_string(s);
        if (gui::radioButton(label.c_str(), v.storey == s)) v.storey = s;
    }
    gui::checkbox("Walk-through##houseWalk", &v.showWalk); // its own line: beside the storeys it ran off a narrow panel
    ui::explain("Walk-through", "The route a person takes: in at each front door, every room, outside, up the stairs, every room upstairs (house.plan's routes).");
    drawPlan(v);
    gui::endChild();
    gui::end();
}

} // namespace khy
