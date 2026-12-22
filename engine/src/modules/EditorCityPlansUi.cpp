// The City plans window (task 158-9b): the inside walls of the buildings a host module keeps (khy/BlueprintHost.h; the
// crowd town's houses and flats) drawn from above in the town's own frame, each building's plan turned by its yaw
// where it stands. Click a wall to take it out (click it again to bring it back), Shift+click makes a doorway; every
// change is saved at once for that building and can be undone. Rebuild makes the town again with the edits laid
// over its plans.
//
// Test steps (nobody has to click): KHY_EDITOR_CITYPLANS_STEPS=step,step,... runs one step every 10 frames through
// the same functions the mouse uses. Steps: fit, storey:N, remove:<id>:<key>, door:<id>:<key>, restore:<id>:<key>,
// removefirst (the first wall of the first building), rebuild, walk (the walk check on), walkscene (its grid in the scene too).

#include "EditorWindows.h"
#include "khy/Parse.h"
#include "khy/Application.h"
#include "khy/BlueprintHost.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"
#include "khy/Log.h"
#include "khy/modules/DebugDrawModule.h"
#include "khy/modules/EditorModule.h"
#include "khy/Index.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace khy {
namespace tb = ui::icons::tb;

struct CityPlansState {
    glm::vec2 view{ 0.0f }; // the world point in the canvas middle (x, z)
    float zoom = 1.0f;      // pixels a metre
    bool fitted = false;
    int storey = 0;
    std::string note;
    std::string hovered; // "<id>:<key>" of the wall under the mouse
    glm::vec2 downAt{ 0.0f };
    bool down = false;
    bool hookRead = false;
    std::vector<std::string> steps;
    int stepWait = 0;
    // Task 156m: the walk check of the storey shown (khy/WalkReach.h, through BlueprintHost::blueprintWalk): the green
    // walk grid over the plans, and over the models in the scene when walkScene is on.
    bool walk = false, walkScene = false;
    int walkStorey = -1;
    struct Shown {
        int id = 0;
        BlueprintWalk w;
        walkreach::Result r;
    };
    std::vector<Shown> walks;
    int walkTargets = 0, walkUnreached = 0, walkHosts = 0;
};

namespace {

BlueprintHost* findHost(Application* app) {
    if (!app) return nullptr;
    for (Module* m : app->modules())
        if (auto* h = dynamic_cast<BlueprintHost*>(m)) return h;
    return nullptr;
}

const BlueprintBuilding* buildingById(const std::vector<BlueprintBuilding>& all, int id) {
    for (const BlueprintBuilding& b : all)
        if (b.id == id) return &b;
    return nullptr;
}

// A plan point (x, z on its floor) in the world.
glm::vec3 walkToWorld(const BlueprintWalk& w, glm::vec2 p, float up = 0.0f) {
    return glm::vec3(w.toWorld * glm::vec4(p.x, up, p.y, 1.0f));
}

// Runs of one kind of square along each row of a result: each(row, firstCol, lastCol + 1).
template <typename F>
void walkRuns(const walkreach::Result& r, walkreach::Cell kind, F&& each) {
    for (int j = 0; j < r.rows; ++j)
        for (int i = 0; i < r.cols;) {
            if (r.cells[khy::toIndex(i + j * r.cols)] != kind) {
                ++i;
                continue;
            }
            const int from = i;
            while (i < r.cols && r.cells[khy::toIndex(i + j * r.cols)] == kind) ++i;
            each(j, from, i);
        }
}

// The walk check of every building's storey `storey`.
void walkAll(CityPlansState& st, BlueprintHost& host, const std::vector<BlueprintBuilding>& all, int storey) {
    st.walks.clear();
    st.walkTargets = st.walkUnreached = st.walkHosts = 0;
    st.walkStorey = storey;
    for (const BlueprintBuilding& b : all) {
        CityPlansState::Shown s;
        s.id = b.id;
        if (!host.blueprintWalk(b.id, storey, s.w)) continue;
        s.r = walkreach::check(s.w.plan, s.w.targets);
        st.walkTargets += int(s.w.targets.size());
        st.walkUnreached += s.r.unreached;
        ++st.walkHosts;
        st.walks.push_back(std::move(s));
    }
}

} // namespace

bool EditorModule::showCityPlans() {
    openView(Workspace::Graph, editor_windows::kCityPlans);
    m_showCityPlans = true;
    focusWindow(editor_windows::kCityPlans);
    return true;
}

// One change to one building's edits, saved at once and undoable. False (and why) when it did nothing.
bool EditorModule::cityPlansChange(int id, const std::string& key, blueprint::Change change) {
    BlueprintHost* host = findHost(m_app);
    if (!host) return false;
    const std::vector<BlueprintBuilding> all = host->blueprintBuildings();
    const BlueprintBuilding* b = buildingById(all, id);
    if (!b) {
        m_cityPlans->note = "No building " + std::to_string(id) + ".";
        return false;
    }
    const blueprint::Edits before = b->edits;
    blueprint::Edits after = before;
    std::string why;
    if (!blueprint::edit(b->doc, after, key, change, &why)) {
        m_cityPlans->note = why;
        return false;
    }
    if (!host->setBlueprintEdits(id, after, &why)) {
        m_cityPlans->note = why;
        return false;
    }
    m_cityPlans->note = std::string(blueprint::changeName(change)) + " " + key + " of " + b->name + ": saved in " + b->file + ". Rebuild to see it in the town.";
    m_undo.push({ "city plan: " + std::string(blueprint::changeName(change)) + " " + key,
                  [this, id, before] {
                      if (BlueprintHost* h = findHost(m_app)) h->setBlueprintEdits(id, before);
                  },
                  [this, id, after] {
                      if (BlueprintHost* h = findHost(m_app)) h->setBlueprintEdits(id, after);
                  } });
    return true;
}

void EditorModule::cityPlansStep(const std::string& cmd) {
    BlueprintHost* host = findHost(m_app);
    if (!host) return;
    std::vector<std::string> f;
    for (size_t from = 0; from <= cmd.size();) {
        const size_t colon = cmd.find(':', from);
        f.push_back(cmd.substr(from, colon == std::string::npos ? std::string::npos : colon - from));
        if (colon == std::string::npos) break;
        from = colon + 1;
    }
    // A key has colons in it ("e:0:3,4:n"): everything after the id.
    auto keyOf = [&](size_t first) {
        std::string k;
        for (size_t i = first; i < f.size(); ++i) k += (k.empty() ? "" : ":") + f[i];
        return k;
    };
    CityPlansState& st = *m_cityPlans;
    if (cmd == "fit") {
        st.fitted = false;
    } else if (f[0] == "storey" && f.size() > 1) {
        st.storey = khy::toInt(f[1].c_str());
    } else if ((f[0] == "remove" || f[0] == "door" || f[0] == "restore") && f.size() > 2) {
        const blueprint::Change c = f[0] == "remove" ? blueprint::Change::Remove : f[0] == "door" ? blueprint::Change::Door : blueprint::Change::Restore;
        cityPlansChange(khy::toInt(f[1].c_str()), keyOf(2), c);
    } else if (cmd == "removefirst") {
        for (const BlueprintBuilding& b : host->blueprintBuildings())
            for (const blueprint::Edge& e : b.doc.edges)
                if (e.kind == blueprint::EdgeKind::Wall && e.storey == st.storey) {
                    cityPlansChange(b.id, e.key(), blueprint::Change::Remove);
                    return;
                }
    } else if (cmd == "rebuild") {
        std::string why;
        st.note = host->rebuildBlueprintWorld(&why) ? "The town is made again with the edits laid over its plans." : why;
        st.walkStorey = -1;
    } else if (cmd == "walk") {
        st.walk = true; st.walkStorey = -1;
    } else if (cmd == "walkscene") {
        st.walk = st.walkScene = true; st.walkStorey = -1;
    } else {
        log::get(name())->warn("KHY_EDITOR_CITYPLANS_STEPS: unknown step '{}'", cmd);
    }
}

void EditorModule::cityPlansTick() {
    if (!m_cityPlans) m_cityPlans = std::make_shared<CityPlansState>();
    CityPlansState& st = *m_cityPlans;
    if (!st.hookRead) {
        st.hookRead = true;
        if (const char* h = dev::env("KHY_EDITOR_CITYPLANS_STEPS"); h && *h) {
            const std::string all = h;
            for (size_t from = 0; from <= all.size();) {
                const size_t comma = all.find(',', from);
                const std::string one = all.substr(from, comma == std::string::npos ? std::string::npos : comma - from);
                if (!one.empty()) st.steps.push_back(one);
                if (comma == std::string::npos) break;
                from = comma + 1;
            }
            m_showCityPlans = true;
            st.stepWait = 30;
        }
    }
    BlueprintHost* host = findHost(m_app);
    if (!st.steps.empty() && m_open && host && !host->blueprintBuildings().empty() && st.stepWait-- <= 0) {
        st.stepWait = 10;
        showCityPlans();
        const std::string step = st.steps.front();
        st.steps.erase(st.steps.begin());
        cityPlansStep(step);
    }
    // Task 156m: the walk grid over the models in the scene: a green line along each row of squares the walker reaches,
    // a red one where the floor is free but out of reach, each target out of reach boxed orange.
    if (st.walk && st.walkScene && m_open && host) {
        if (st.walkStorey != st.storey) walkAll(st, *host, host->blueprintBuildings(), st.storey);
        auto* dd = m_app->getModule<DebugDrawModule>();
        if (!dd) return;
        const glm::vec3 green(0.2f, 0.95f, 0.35f), red(0.95f, 0.2f, 0.15f), orange(1.0f, 0.55f, 0.1f);
        int budget = 60000; // lines a frame: a whole town's storey is about 40,000
        for (const CityPlansState::Shown& s : st.walks) {
            const walkreach::Plan& p = s.w.plan;
            const float c = p.cell;
            auto row = [&](walkreach::Cell kind, const glm::vec3& col) {
                walkRuns(s.r, kind, [&](int j, int a, int b) {
                    if (--budget < 0) return;
                    const float z = p.bounds.min.y + (float(j) + 0.5f) * c;
                    dd->line(walkToWorld(s.w, { p.bounds.min.x + float(a) * c, z }, 0.04f), walkToWorld(s.w, { p.bounds.min.x + float(b) * c, z }, 0.04f), col, c * 0.45f);
                });
            };
            row(walkreach::Cell::Reached, green);
            row(walkreach::Cell::Free, red);
            for (size_t t = 0; t < s.r.targets.size() && t < s.w.targets.size(); ++t) {
                if (s.r.targets[t].covered) continue;
                const walkreach::Rect& a = s.w.targets[t].area;
                const glm::vec3 q[4] = { walkToWorld(s.w, a.min, 0.06f), walkToWorld(s.w, { a.max.x, a.min.y }, 0.06f), walkToWorld(s.w, a.max, 0.06f),
                                         walkToWorld(s.w, { a.min.x, a.max.y }, 0.06f) };
                for (int k = 0; k < 4; ++k) dd->line(q[k], q[(k + 1) % 4], orange, 0.05f, true);
            }
        }
    }
}

void EditorModule::cityPlansPanel() {
    if (!m_showCityPlans) return;
    if (!m_cityPlans) m_cityPlans = std::make_shared<CityPlansState>();
    CityPlansState& st = *m_cityPlans;
    BlueprintHost* host = findHost(m_app);
    const std::string title = std::string(ui::utf8(tb::BoxModel2).s) + "  Building floor plans" + editor_windows::kCityPlans;
    if (!gui::begin(title.c_str(), &m_showCityPlans)) {
        gui::end();
        return;
    }
    if (!host) {
        ui::emptyState(tb::BoxModel2, "No town yet",
                       "City plans shows the inside walls of a generated town's buildings, seen from above. This game makes no town.");
        demoNote("crowd");
        gui::end();
        return;
    }
    const std::vector<BlueprintBuilding> all = host->blueprintBuildings();
    if (all.empty()) {
        ui::emptyState(tb::BoxModel2, "The town is not made yet", "The building plans appear here once the town has been made.");
        gui::end();
        return;
    }
    int storeys = 1, handEdits = 0;
    glm::vec2 lo(1e30f), hi(-1e30f);
    for (const BlueprintBuilding& b : all) {
        for (const blueprint::Edge& e : b.doc.edges) storeys = std::max(storeys, e.storey + 1);
        handEdits += int(b.edits.removed.size() + b.edits.edges.size());
        const glm::vec2 a = blueprintDocToWorld(b, glm::vec2(-1e-3f) - glm::vec2(float(b.doc.width), float(b.doc.height)) * b.doc.cell * 0.5f);
        const glm::vec2 c = blueprintDocToWorld(b, glm::vec2(float(b.doc.width), float(b.doc.height)) * b.doc.cell * 0.5f);
        lo = glm::min(lo, glm::min(a, c));
        hi = glm::max(hi, glm::max(a, c));
    }
    st.storey = std::clamp(st.storey, 0, storeys - 1);

    gui::text("%s: %zu buildings, %d hand edit%s.", host->blueprintTitle().c_str(), all.size(), handEdits, handEdits == 1 ? "" : "s");
    ui::inlineLabel("Storey");
    gui::setNextItemWidth(gui::fontSize() * 8.0f);
    gui::sliderInt("##cpStorey", &st.storey, 0, storeys - 1);
    ui::itemTip("Which storey's inside walls are drawn.");
    gui::sameLine();
    if (gui::button("Fit")) st.fitted = false;
    ui::itemTip("Frames every building.");
    gui::sameLine();
    if (gui::button("Rebuild town")) cityPlansStep("rebuild");
    ui::itemTip("Makes the town again with the saved edits laid over its plans: the walls you took out are gone, the doorways are in.");
    // Task 156m (Kees 2026-12-06: "a green grid ... you should be able to reach every spot in the house"): the walk check.
    gui::sameLine();
    if (gui::checkbox("Walk check", &st.walk)) st.walkStorey = -1;
    ui::itemTip("Walks a person's width (0.6 m) from each building's way in to every room and to every place a piece is used from "
                "(beside a bed, in front of a stove), on this storey: green where they get to, red where the floor is free but out of "
                "reach, orange around a room or a spot they cannot get to. The game's rules say what must be reached.");
    if (st.walk) {
        gui::sameLine();
        gui::checkbox("In the scene", &st.walkScene);
        ui::itemTip("Draws the same walk grid over the models in the scene, on this storey's floor.");
        if (st.walkStorey != st.storey) walkAll(st, *host, all, st.storey);
        if (st.walkHosts == 0) {
            gui::textDisabled("%s keeps no walk check for its buildings.", host->blueprintTitle().c_str());
        } else {
            const ui::Colour tone = st.walkUnreached == 0 ? ui::Colour::Good : ui::Colour::Bad;
            gui::textColored(gui::toVec4(ui::colour(tone)), "Storey %d: %d buildings walked, %d rooms and spots, %d out of reach.", st.storey, st.walkHosts, st.walkTargets,
                             st.walkUnreached);
            int listed = 0;
            for (const CityPlansState::Shown& s : st.walks)
                for (size_t t = 0; t < s.r.targets.size() && listed < 6; ++t)
                    if (!s.r.targets[t].covered) {
                        ++listed;
                        gui::bulletText("Building %d: %s %s, blocked by %s", s.id, s.r.targets[t].kind.c_str(), s.r.targets[t].id.c_str(),
                                        s.r.targets[t].blockedBy.empty() ? "?" : s.r.targets[t].blockedBy.c_str());
                    }
        }
    }
    gui::textDisabled("Click a wall: take it out, or bring it back. Shift+click: a doorway. Wheel zooms, middle or right drag pans.");
    if (!st.note.empty()) gui::textWrapped("%s", st.note.c_str());

    const glm::vec2 p0 = gui::cursorScreenPos();
    const glm::vec2 size = glm::max(gui::contentRegionAvail(), glm::vec2(40.0f));
    if (!st.fitted) {
        st.zoom = std::max(0.05f, std::min(size.x / std::max(hi.x - lo.x, 1.0f), size.y / std::max(hi.y - lo.y, 1.0f)) * 0.96f);
        st.view = (lo + hi) * 0.5f;
        st.fitted = true;
    }
    const glm::vec2 mid = p0 + size * 0.5f;
    auto toScreen = [&](glm::vec2 w) { return mid + (w - st.view) * st.zoom; };
    auto toWorld = [&](glm::vec2 s) { return (s - mid) / st.zoom + st.view; };
    gui::invisibleButton("##cpCanvas", size, gui::ButtonFlags::MouseButtonLeft | gui::ButtonFlags::MouseButtonMiddle | gui::ButtonFlags::MouseButtonRight);
    const bool hovered = gui::isItemHovered();
    if (hovered && gui::mouseWheel() != 0.0f) {
        const glm::vec2 before = toWorld(gui::mousePos());
        st.zoom = std::clamp(st.zoom * (gui::mouseWheel() > 0 ? 1.15f : 1.0f / 1.15f), 0.05f, 400.0f);
        st.view += before - toWorld(gui::mousePos());
    }
    if (hovered && (gui::isMouseDragging(MouseButton::Middle) || gui::isMouseDragging(MouseButton::Right))) st.view -= gui::mouseDelta() / st.zoom;

    // The wall under the mouse: the nearest building's wall place within reach of the point.
    st.hovered.clear();
    int hoverId = 0;
    std::string hoverKey;
    if (hovered) {
        const glm::vec2 w = toWorld(gui::mousePos());
        float best = 1e30f;
        for (const BlueprintBuilding& b : all) {
            const std::string key = blueprint::edgeKeyAt(b.doc, blueprintWorldToDoc(b, w), st.storey, 0.3f);
            if (key.empty()) continue;
            blueprint::Edge e;
            if (!blueprint::parseEdgeKey(key, e)) continue;
            glm::vec2 a, c;
            blueprint::edgeLine(b.doc, e, a, c);
            const glm::vec2 mid2 = blueprintDocToWorld(b, (a + c) * 0.5f);
            const float d = glm::length(mid2 - w);
            if (d < best) {
                best = d;
                hoverId = b.id;
                hoverKey = key;
            }
        }
        if (!hoverKey.empty()) st.hovered = std::to_string(hoverId) + ":" + hoverKey;
    }
    if (hovered && gui::isMouseClicked(MouseButton::Left)) {
        st.downAt = gui::mousePos();
        st.down = true;
    }
    const bool released = st.down && !gui::isMouseDown(MouseButton::Left);
    if (released) st.down = false;
    if (released && hovered && !hoverKey.empty() && glm::length(gui::mousePos() - st.downAt) < 4.0f) {
        const BlueprintBuilding* b = buildingById(all, hoverId);
        const int state = b ? blueprint::stateOf(b->doc, b->edits, hoverKey) : 1;
        if (gui::keyShift()) cityPlansChange(hoverId, hoverKey, blueprint::Change::Door);
        else cityPlansChange(hoverId, hoverKey, state == 0 ? blueprint::Change::Restore : blueprint::Change::Remove);
    }

    gui::DrawList dl = gui::windowDrawList();
    dl.pushClipRect(p0, p0 + size, true);
    dl.addRectFilled(p0, p0 + size, ui::srgb(0.04f, 0.05f, 0.08f, 1.0f));
    const uint32_t wallCol = ui::colour(ui::Colour::Mist), doorCol = ui::colour(ui::Colour::Warn), goneCol = ui::colour(ui::Colour::Bad), openCol = ui::colour(ui::Colour::Slate);
    for (const BlueprintBuilding& b : all) {
        // The outline of the plan's grid, so a building with no walls on this storey still shows where it stands.
        const glm::vec2 half = glm::vec2(float(b.doc.width), float(b.doc.height)) * b.doc.cell * 0.5f;
        const glm::vec2 corners[4] = { toScreen(blueprintDocToWorld(b, -half)), toScreen(blueprintDocToWorld(b, glm::vec2(half.x, -half.y))), toScreen(blueprintDocToWorld(b, half)),
                                       toScreen(blueprintDocToWorld(b, glm::vec2(-half.x, half.y))) };
        for (int i = 0; i < 4; ++i) dl.addLine(corners[i], corners[(i + 1) % 4], ui::rgba(255, 255, 255, 40), 1.0f);
        // The walls as they are now, then the taken-out ones dashed in red.
        const blueprint::Document now = blueprint::apply(b.doc, b.edits);
        for (const blueprint::Edge& e : now.edges) {
            if (e.storey != st.storey) continue;
            glm::vec2 a, c;
            blueprint::edgeLine(now, e, a, c);
            const bool hot = st.hovered == std::to_string(b.id) + ":" + e.key();
            const uint32_t col = e.kind == blueprint::EdgeKind::Door ? doorCol : e.kind == blueprint::EdgeKind::Open ? openCol : wallCol;
            dl.addLine(toScreen(blueprintDocToWorld(b, a)), toScreen(blueprintDocToWorld(b, c)), hot ? ui::colour(ui::Colour::Good) : col, hot ? 4.0f : 2.0f);
        }
        for (const std::string& key : b.edits.removed) {
            blueprint::Edge e;
            if (!blueprint::parseEdgeKey(key, e) || e.storey != st.storey) continue;
            glm::vec2 a, c;
            blueprint::edgeLine(b.doc, e, a, c);
            const glm::vec2 sa = toScreen(blueprintDocToWorld(b, a)), sc = toScreen(blueprintDocToWorld(b, c));
            const int n = std::max(1, int(glm::length(sc - sa) / 6.0f));
            for (int i = 0; i < n; i += 2) dl.addLine(sa + (sc - sa) * (float(i) / float(n)), sa + (sc - sa) * (std::min(1.0f, float(i + 1) / float(n))), goneCol, 2.0f);
            const bool hot = st.hovered == std::to_string(b.id) + ":" + key;
            if (hot) dl.addLine(sa, sc, ui::colour(ui::Colour::Good), 4.0f);
        }
    }
    if (st.walk) {
        const uint32_t reached = ui::rgba(60, 230, 100, 110), outOfReach = ui::rgba(240, 60, 40, 130), target = ui::rgba(255, 140, 30, 255);
        for (const CityPlansState::Shown& s : st.walks) {
            const walkreach::Plan& p = s.w.plan;
            const float c = p.cell;
            auto quad = [&](glm::vec2 a, glm::vec2 b, uint32_t col) {
                const glm::vec3 q0 = walkToWorld(s.w, a), q1 = walkToWorld(s.w, { b.x, a.y }), q2 = walkToWorld(s.w, b), q3 = walkToWorld(s.w, { a.x, b.y });
                dl.addQuadFilled(toScreen({ q0.x, q0.z }), toScreen({ q1.x, q1.z }), toScreen({ q2.x, q2.z }), toScreen({ q3.x, q3.z }), col);
            };
            auto runs = [&](walkreach::Cell kind, uint32_t col) {
                walkRuns(s.r, kind, [&](int j, int a, int b) {
                    quad({ p.bounds.min.x + float(a) * c, p.bounds.min.y + float(j) * c }, { p.bounds.min.x + float(b) * c, p.bounds.min.y + float(j + 1) * c }, col);
                });
            };
            runs(walkreach::Cell::Reached, reached);
            runs(walkreach::Cell::Free, outOfReach);
            for (size_t t = 0; t < s.r.targets.size() && t < s.w.targets.size(); ++t) {
                if (s.r.targets[t].covered) continue;
                const walkreach::Rect& a = s.w.targets[t].area;
                const glm::vec3 q[4] = { walkToWorld(s.w, a.min), walkToWorld(s.w, { a.max.x, a.min.y }), walkToWorld(s.w, a.max), walkToWorld(s.w, { a.min.x, a.max.y }) };
                for (int k = 0; k < 4; ++k) dl.addLine(toScreen({ q[k].x, q[k].z }), toScreen({ q[(k + 1) % 4].x, q[(k + 1) % 4].z }), target, 2.0f);
            }
            for (const glm::vec2& e : p.entrances) {
                const glm::vec3 w = walkToWorld(s.w, e);
                dl.addCircleFilled(toScreen({ w.x, w.z }), 3.0f, ui::rgba(255, 255, 255, 220));
            }
        }
    }
    dl.popClipRect();
    gui::end();
}

} // namespace khy
