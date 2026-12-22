// The editor's 2D panel (task 67, docs/EDITOR.md "The 2D panel"): the tilemaps a game's scripts made with twod.tilemap
// and twod.tiled, edited on a flat map. Tools: Paint (left button; right button erases), Erase, Fill (flood the same
// tile), Rect (drag a box), Pick (take the tile under the mouse), Move (drag the objects of a Tiled object layer, lights and sprites; right button deletes an object) Add (a point object) and Shape (draw a static physics shape: box, circle or polygon). The palette is the atlas the layer draws with; Solid
// says whether a tile stops bodies. Lights, sprites and occluders the scripts made show as marks on the map. Every
// stroke, fill and rectangle is one undo step. Save writes tilemap_edits.json in the game's scripts folder, and the
// same layer (same script, same order) gets its tiles back the next run.
//
// Test steps (nobody has to click): KHY_EDITOR_2D_STEPS=step,step,... runs one step every 10 frames through the same
// calls the mouse uses: layer:N (the Nth tilemap layer), tile:n, tool:paint|erase|fill|rect|pick, paint:x:y, erase:x:y,
// fill:x:y, rect:x1:y1:x2:y2 (cells, y up, from the lower left), solid:on|off (for the tile picked), marks:on|off,
// lightmove:N:x:y, spritemove:N:x:y, objsel:name, objmove:name:x:y (cells), objdel:name, objadd:name:x:y, shapebox:x1:y1:x2:y2, shapecircle:x:y:r, shapepoly:x_y:x_y:x_y, shapedel:N, ruleadd:p.p.p.p.p.p.p.p.p:out, ruleclear, rulesopen (opens the rules list), rulesapply, rulessave, rulesload, controls:on|off (off leaves the map alone in the window, for pictures), undo, redo, save, fit.
#include "khy/Isolation.h"
#include "khy/modules/EditorModule.h"
#include "khy/Index.h"
#include "khy/Parse.h"

#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Log.h"
#include "khy/AutoTile.h"
#include "khy/ScriptTwoD.h"
#include "khy/modules/ScriptModule.h"

#include "khy/Gui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <sstream>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;

namespace {

enum Tool { ToolPaint, ToolErase, ToolFill, ToolRect, ToolPick, ToolMove, ToolAdd, ToolShape, ToolCount };
const char* const kToolNames[ToolCount] = { "paint", "erase", "fill", "rect", "pick", "move", "add", "shape" }; // step names
const char* const kToolLabels[ToolCount] = { "Paint", "Erase", "Fill", "Rect", "Pick", "Move", "Add", "Shape" }; // as shown
const char* const kShapeNames[3] = { "box", "circle", "polygon" };

// A colour for a tile id: the same id is always the same colour, neighbours differ.
uint32_t tileColour(int tile, int alpha = 255) {
    const float h = std::fmod(float(tile) * 0.381966f, 1.0f);
    const float s = 0.55f, v = 0.85f;
    float r = 0, g = 0, b = 0;
    gui::hsvToRgb(h, s, v, r, g, b);
    return khy::ui::rgba(uint32_t(int(r * 255)), uint32_t(int(g * 255)), uint32_t(int(b * 255)), uint32_t(alpha));
}

} // namespace

bool EditorModule::showTwoD() {
    m_showTwoD = true;
    openView(Workspace::Scene, editor_windows::kTwoD);
    focusWindow(editor_windows::kTwoD); // a bottom tab: bring it to the front
    return true;
}

ScriptTwoD* EditorModule::scriptTwoD() const {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    return scripts ? scripts->twod() : nullptr;
}

void EditorModule::twodBegin() {
    ScriptTwoD* t = scriptTwoD();
    Tilemap* m = t ? t->editableMap(m_twodMap) : nullptr;
    if (!m || m_twodHaveSnap) return;
    m_twodSnap.assign(size_t(m->width()) * size_t(m->height()), 0);
    for (int y = 0; y < m->height(); ++y)
        for (int x = 0; x < m->width(); ++x) m_twodSnap[khy::toIndex(y * m->width() + x)] = m->at(x, y);
    m_twodHaveSnap = true;
}

void EditorModule::twodCommit(const char* label) {
    ScriptTwoD* t = scriptTwoD();
    Tilemap* m = t ? t->editableMap(m_twodMap) : nullptr;
    if (!m || !m_twodHaveSnap) return;
    m_twodHaveSnap = false;
    std::vector<uint16_t> after(m_twodSnap.size(), 0);
    for (int y = 0; y < m->height(); ++y)
        for (int x = 0; x < m->width(); ++x) after[khy::toIndex(y * m->width() + x)] = m->at(x, y);
    if (after == m_twodSnap) return; // nothing changed: no undo step
    const int id = m_twodMap, w = m->width();
    auto put = [this, id, w](std::vector<uint16_t> tiles) {
        return [this, id, w, movedTiles = std::move(tiles)] {
            ScriptTwoD* tw = scriptTwoD();
            Tilemap* mm = tw ? tw->editableMap(id) : nullptr;
            if (!mm || mm->width() != w) return;
            for (size_t i = 0; i < movedTiles.size(); ++i) mm->set(int(i % size_t(w)), int(i / size_t(w)), movedTiles[i]);
        };
    };
    pushUnsaved({ std::string("2D: ") + label, put(m_twodSnap), put(std::move(after)) }, &m_twodUnsaved);
}

bool EditorModule::twodPaint(int x, int y, uint16_t tile) {
    ScriptTwoD* t = scriptTwoD();
    Tilemap* m = t ? t->editableMap(m_twodMap) : nullptr;
    if (!m || x < 0 || y < 0 || x >= m->width() || y >= m->height() || m->at(x, y) == tile) return false;
    twodBegin();
    m->set(x, y, tile);
    return true;
}

bool EditorModule::twodFill(int x, int y, uint16_t tile) {
    ScriptTwoD* t = scriptTwoD();
    Tilemap* m = t ? t->editableMap(m_twodMap) : nullptr;
    if (!m || x < 0 || y < 0 || x >= m->width() || y >= m->height()) return false;
    const uint16_t from = m->at(x, y);
    if (from == tile) return false;
    twodBegin();
    std::vector<glm::ivec2> todo{ { x, y } };
    while (!todo.empty()) {
        const glm::ivec2 c = todo.back();
        todo.pop_back();
        if (c.x < 0 || c.y < 0 || c.x >= m->width() || c.y >= m->height() || m->at(c.x, c.y) != from) continue;
        m->set(c.x, c.y, tile);
        todo.push_back({ c.x + 1, c.y });
        todo.push_back({ c.x - 1, c.y });
        todo.push_back({ c.x, c.y + 1 });
        todo.push_back({ c.x, c.y - 1 });
    }
    return true;
}

bool EditorModule::twodRect(int x0, int y0, int x1, int y1, uint16_t tile) {
    bool any = false;
    for (int y = std::min(y0, y1); y <= std::max(y0, y1); ++y)
        for (int x = std::min(x0, x1); x <= std::max(x0, x1); ++x) any |= twodPaint(x, y, tile);
    return any;
}

bool EditorModule::twodSave(std::string* message) {
    ScriptTwoD* t = scriptTwoD();
    std::string where, err;
    if (!t || !t->saveMapEdits(&where, &err)) {
        if (message) *message = "2D not saved: " + (t ? err : std::string("there is no 2D world"));
        return false;
    }
    std::string projectWhere;
    if (!t->projectAtlases().empty() && !t->saveProject(&projectWhere, &err)) { // the tilemaps made in this panel
        if (message) *message = "2D not saved: " + err;
        return false;
    }
    m_twodUnsaved = false;
    if (message) *message = "Saved the tiles to " + where + (projectWhere.empty() ? std::string() : " and the project's tilemaps to " + projectWhere);
    return true;
}

// Auto-tile rules (khy/AutoTile.h): Apply runs them over the picked layer and writes the result into it, one undo step.
bool EditorModule::twodRulesApply() {
    ScriptTwoD* t = scriptTwoD();
    Tilemap* m = t ? t->editableMap(m_twodMap) : nullptr;
    if (!m || m_twodRules.empty()) {
        m_twodMsg = m_twodRules.empty() ? "No rules yet: add one" : "No layer to apply the rules to";
        return false;
    }
    const Tilemap before = *m;
    twodBegin();
    const int changed = autotile::applyAll(before, *m, m_twodRules);
    twodCommit("auto-tile");
    m_twodMsg = "Auto-tile: " + std::to_string(changed) + " cells changed";
    return true;
}

bool EditorModule::twodRulesSave(std::string* message) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const std::filesystem::path file = std::filesystem::path(scripts ? scripts->scriptsDir() : ".") / "autotile_rules.json";
    khy::isolation::ofstream out(file);
    if (!out) {
        if (message) *message = "Rules not saved: cannot write " + file.string();
        return false;
    }
    out << autotile::rulesToJson(m_twodRules);
    if (message) *message = "Saved " + std::to_string(m_twodRules.size()) + " rules to " + file.string();
    return true;
}

bool EditorModule::twodRulesLoad(std::string* message) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const std::filesystem::path file = std::filesystem::path(scripts ? scripts->scriptsDir() : ".") / "autotile_rules.json";
    std::ifstream in(file);
    if (!in) {
        if (message) *message = "No saved rules yet";
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    std::vector<autotile::Rule> rules;
    std::string err;
    if (!autotile::rulesFromJson(ss.str(), rules, &err)) {
        if (message) *message = "Rules not loaded: " + err;
        return false;
    }
    m_twodRules = std::move(rules);
    m_twodRule = -1;
    if (message) *message = "Loaded " + std::to_string(m_twodRules.size()) + " rules from " + file.string();
    return true;
}

// Object edits (Tiled object layers): each is one undo step.
void EditorModule::twodObjectMoved(size_t index, const glm::vec2& from, const glm::vec2& to) {
    const auto at = [this, index](glm::vec2 p) {
        return [this, index, p] {
            if (ScriptTwoD* t = scriptTwoD()) t->moveObject(index, p);
        };
    };
    pushUnsaved({ "2D: move object", at(from), at(to) }, &m_twodUnsaved);
    m_twodMsg = "Moved an object; Save writes it, the game gets it on its next run";
}

void EditorModule::twodMarkMoved(const std::string& kind, int id, const glm::vec2& from, const glm::vec2& to) {
    const auto at = [this, kind, id](glm::vec2 p) {
        return [this, kind, id, p] {
            if (ScriptTwoD* t = scriptTwoD()) t->moveMark(kind, id, p);
        };
    };
    pushUnsaved({ "2D: move " + kind, at(from), at(to) }, &m_twodUnsaved);
    m_twodMsg = "Moved a " + kind + "; Save writes it, the script's next run puts it there";
}

// Static physics shapes drawn in the panel (ScriptTwoD::addShape): each is one undo step.
bool EditorModule::twodShapeAdd(const std::string& type, const glm::vec2& position, const glm::vec2& size, float radius, const std::vector<glm::vec2>& points) {
    ScriptTwoD* t = scriptTwoD();
    std::string source;
    for (const auto& m : t ? t->mapInfos() : std::vector<ScriptTwoD::MapInfo>{})
        if (m.id == m_twodMap) source = m.source;
    if (!t || source.empty()) return false;
    ScriptTwoD::ShapeMark m;
    m.source = source;
    m.type = type;
    m.position = position;
    m.size = size;
    m.radius = radius;
    m.points = points;
    const int index = t->addShape(m);
    if (index < 0) {
        m_twodMsg = "That shape can't be made (a polygon needs 3 to 8 points that are not in a line)";
        return false;
    }
    m_twodShape = index;
    const auto set = [this, index](bool gone) {
        return [this, index, gone] {
            if (ScriptTwoD* tw = scriptTwoD()) tw->deleteShape(size_t(index), gone);
        };
    };
    pushUnsaved({ "2D: draw " + type, set(true), set(false) }, &m_twodUnsaved);
    m_twodMsg = "Added a static " + type + "; Save writes it, every run of the game has it";
    return true;
}

void EditorModule::twodShapeDelete(size_t index) {
    ScriptTwoD* t = scriptTwoD();
    if (!t || !t->deleteShape(index, true)) return;
    const auto set = [this, index](bool gone) {
        return [this, index, gone] {
            if (ScriptTwoD* tw = scriptTwoD()) tw->deleteShape(index, gone);
        };
    };
    pushUnsaved({ "2D: delete shape", set(false), set(true) }, &m_twodUnsaved);
    if (m_twodShape == int(index)) m_twodShape = -1;
    m_twodMsg = "Deleted a shape; Save writes it";
}

void EditorModule::twodShapeMoved(size_t index, const glm::vec2& from, const glm::vec2& to) {
    const auto at = [this, index](glm::vec2 p) {
        return [this, index, p] {
            if (ScriptTwoD* t = scriptTwoD()) t->moveShape(index, p);
        };
    };
    pushUnsaved({ "2D: move shape", at(from), at(to) }, &m_twodUnsaved);
}

void EditorModule::twodObjectDelete(size_t index) {
    ScriptTwoD* t = scriptTwoD();
    if (!t || !t->deleteObject(index, true)) return;
    const auto set = [this, index](bool gone) {
        return [this, index, gone] {
            if (ScriptTwoD* tw = scriptTwoD()) tw->deleteObject(index, gone);
        };
    };
    pushUnsaved({ "2D: delete object", set(false), set(true) }, &m_twodUnsaved);
    if (m_twodObject == int(index)) m_twodObject = -1;
    m_twodMsg = "Deleted an object; Save writes it";
}

void EditorModule::twodObjectAdd(const std::string& name, const glm::vec2& world) {
    ScriptTwoD* t = scriptTwoD();
    if (!t || t->objects().empty()) {
        m_twodMsg = "No object layer in this map to add to";
        return;
    }
    const std::string file = t->objects().front().file;
    const int index = t->addObject(file, name, "marker", world);
    if (index < 0) return;
    m_twodObject = index;
    const auto set = [this, index](bool gone) {
        return [this, index, gone] {
            if (ScriptTwoD* tw = scriptTwoD()) tw->deleteObject(size_t(index), gone);
        };
    };
    pushUnsaved({ "2D: add object", set(true), set(false) }, &m_twodUnsaved);
    m_twodMsg = "Added '" + name + "'; Save writes it";
}

void EditorModule::twodStep(const std::string& step) {
    std::vector<std::string> f;
    {
        std::stringstream ss(step);
        std::string part;
        while (std::getline(ss, part, ':')) f.push_back(part);
    }
    if (f.empty()) return;
    ScriptTwoD* t = scriptTwoD();
    auto num = [&](size_t i) { return i < f.size() ? khy::toInt(f[i].c_str()) : 0; };
    const std::string& cmd = f[0];
    const std::vector<ScriptTwoD::MapInfo> maps = t ? t->mapInfos() : std::vector<ScriptTwoD::MapInfo>{};
    if (cmd == "layer") {
        const size_t n = size_t(std::max(0, num(1)));
        if (n < maps.size()) {
            m_twodMap = maps[n].id;
            m_twodFitted = false;
        }
    } else if (cmd == "tile") {
        m_twodTile = std::max(1, num(1));
    } else if (cmd == "tool" && f.size() > 1) {
        for (int i = 0; i < ToolCount; ++i)
            if (f[1] == kToolNames[i]) m_twodTool = i;
    } else if (cmd == "paint") {
        twodPaint(num(1), num(2), uint16_t(m_twodTile));
        twodCommit("paint");
    } else if (cmd == "erase") {
        twodPaint(num(1), num(2), 0);
        twodCommit("erase");
    } else if (cmd == "fill") {
        twodFill(num(1), num(2), uint16_t(m_twodTile));
        twodCommit("fill");
    } else if (cmd == "rect") {
        twodRect(num(1), num(2), num(3), num(4), uint16_t(m_twodTile));
        twodCommit("rectangle");
    } else if (cmd == "solid" && t) {
        if (Tilemap* m = t->editableMap(m_twodMap)) {
            const bool was = m->solid(uint16_t(m_twodTile)), now = f.size() < 2 || f[1] != "off";
            if (was != now) {
                m->setSolid(uint16_t(m_twodTile), now);
                const int id = m_twodMap, tile = m_twodTile;
                auto flag = [this, id, tile](bool v) {
                    return [this, id, tile, v] {
                        if (ScriptTwoD* tw = scriptTwoD())
                            if (Tilemap* mm = tw->editableMap(id)) mm->setSolid(uint16_t(tile), v);
                    };
                };
                pushUnsaved({ "2D: solid tile", flag(was), flag(now) }, &m_twodUnsaved);
            }
        }
    } else if ((cmd == "shapebox" || cmd == "shapecircle" || cmd == "shapepoly" || cmd == "shapedel") && t) {
        // shapebox:x1:y1:x2:y2, shapecircle:x:y:r (cells), shapepoly:x_y:x_y:x_y..., shapedel:N (the Nth shape, from 0).
        float ts = 1.0f;
        glm::vec2 origin(0.0f);
        for (const auto& m : maps)
            if (m.id == m_twodMap) {
                ts = m.tileSize > 0.0f ? m.tileSize : 1.0f;
                origin = m.origin;
            }
        const auto numf = [&](size_t i) { return i < f.size() ? khy::toFloat(f[i].c_str()) : 0.0f; };
        const auto world = [&](float x, float y) { return origin + glm::vec2(x, y) * ts; };
        if (cmd == "shapebox") {
            const glm::vec2 a = world(numf(1), numf(2)), b = world(numf(3), numf(4));
            twodShapeAdd("box", (a + b) * 0.5f, glm::abs(b - a), 0.5f, {});
        } else if (cmd == "shapecircle") {
            twodShapeAdd("circle", world(numf(1), numf(2)), glm::vec2(1.0f), numf(3) * ts, {});
        } else if (cmd == "shapepoly") {
            std::vector<glm::vec2> pts;
            for (size_t i = 1; i < f.size(); ++i) {
                const size_t u = f[i].find('_');
                if (u != std::string::npos) pts.push_back(world(khy::toFloat(f[i].substr(0, u).c_str()), khy::toFloat(f[i].substr(u + 1).c_str())));
            }
            glm::vec2 c(0.0f);
            for (const glm::vec2& p : pts) c += p;
            if (!pts.empty()) c /= float(pts.size());
            for (glm::vec2& p : pts) p -= c;
            twodShapeAdd("polygon", c, glm::vec2(1.0f), 0.5f, pts);
        } else {
            twodShapeDelete(size_t(std::max(0, num(1))));
        }
    } else if (cmd == "ruleadd" && f.size() > 2) {
        // ruleadd:p.p.p.p.p.p.p.p.p:out - nine pattern numbers (tile id, -1 any, 0 empty, -2 not empty), the row above first; out is the tile to show.
        autotile::Rule r;
        std::stringstream ps(f[1]);
        std::string one;
        size_t n = 0;
        while (std::getline(ps, one, '.') && n < 9) r.pattern[n++] = khy::toInt(one.c_str());
        r.out = uint16_t(std::max(0, num(2)));
        m_twodRules.push_back(r);
        m_twodRule = int(m_twodRules.size()) - 1;
    } else if (cmd == "rulesopen") {
        m_twodRulesOpen = true;
    } else if (cmd == "ruleclear") {
        m_twodRules.clear();
        m_twodRule = -1;
    } else if (cmd == "rulesapply") {
        twodRulesApply();
    } else if (cmd == "rulessave") {
        twodRulesSave(&m_twodMsg);
    } else if (cmd == "rulesload") {
        twodRulesLoad(&m_twodMsg);
    } else if ((cmd == "lightmove" || cmd == "spritemove") && t && f.size() > 3) {
        // lightmove:N:x:y / spritemove:N:x:y: the Nth light or sprite (from 0), to the cell x, y.
        float ts = 1.0f;
        glm::vec2 origin(0.0f);
        for (const auto& m : maps)
            if (m.id == m_twodMap) {
                ts = m.tileSize > 0.0f ? m.tileSize : 1.0f;
                origin = m.origin;
            }
        const std::string kind = cmd == "lightmove" ? "light" : "sprite";
        const glm::vec2 world = origin + glm::vec2(khy::toFloat(f[2].c_str()), khy::toFloat(f[3].c_str())) * ts;
        int n = num(1);
        for (const ScriptTwoD::Mark& mk : t->marks())
            if (mk.kind == kind && n-- == 0) {
                const glm::vec2 from = mk.position;
                if (t->moveMark(kind, mk.id, world)) twodMarkMoved(kind, mk.id, from, world);
                else m_twodMsg = "That " + kind + " cannot be moved (it follows a body)";
            }
    } else if ((cmd == "objsel" || cmd == "objmove" || cmd == "objdel" || cmd == "objadd") && t && f.size() > 1) {
        float ts = 1.0f;
        glm::vec2 origin(0.0f);
        for (const auto& m : maps)
            if (m.id == m_twodMap) {
                ts = m.tileSize > 0.0f ? m.tileSize : 1.0f;
                origin = m.origin;
            }
        const auto numf = [&](size_t i) { return i < f.size() ? khy::toFloat(f[i].c_str()) : 0.0f; };
        const glm::vec2 world = origin + glm::vec2(numf(2), numf(3)) * ts;
        if (cmd == "objadd") {
            twodObjectAdd(f[1], world);
        } else {
            size_t found = SIZE_MAX;
            for (size_t i = 0; i < t->objects().size(); ++i)
                if (!t->objects()[i].deleted && t->objects()[i].name == f[1]) found = i;
            if (found == SIZE_MAX) {
                m_twodMsg = "No object named " + f[1];
            } else if (cmd == "objsel") {
                m_twodObject = int(found);
            } else if (cmd == "objdel") {
                twodObjectDelete(found);
            } else {
                m_twodObject = int(found);
                const glm::vec2 from = t->objects()[found].position;
                if (t->moveObject(found, world)) twodObjectMoved(found, from, world);
            }
        }
    } else if (cmd == "marks") {
        m_twodMarks = f.size() < 2 || f[1] != "off";
    } else if (cmd == "picture") {
        m_twodPicture = f.size() < 2 || f[1] != "off";
    } else if (cmd == "controls") {
        m_twodControls = f.size() < 2 || f[1] != "off";
    } else if (cmd == "undo") {
        undo();
    } else if (cmd == "redo") {
        redo();
    } else if (cmd == "save") {
        twodSave(&m_twodMsg);
    } else if (cmd == "fit") {
        m_twodFitted = false;
    } else {
        log::get(name())->warn("KHY_EDITOR_2D_STEPS: unknown step '{}'", cmd);
    }
}

void EditorModule::twodTick() {
    // The 2D layer (a project's dungeon, a script's tilemaps) shows in the scene view's part of the window, not behind the panels.
    if (ScriptTwoD* tw = scriptTwoD(); tw && m_app) {
        const glm::uvec2 frame = m_app->frameSize();
        if (frame.x > 0 && frame.y > 0 && m_sceneRect.w > 0.0f && m_sceneRect.h > 0.0f)
            tw->setViewRect({ m_sceneRect.x / float(frame.x), m_sceneRect.y / float(frame.y), m_sceneRect.w / float(frame.x), m_sceneRect.h / float(frame.y) });
    }
    if (!m_twodHookRead) {
        m_twodHookRead = true;
        if (const char* h = dev::env("KHY_EDITOR_2D_STEPS"); h && *h) {
            const std::string all = h;
            size_t from = 0;
            while (from <= all.size()) {
                const size_t comma = all.find(',', from);
                const std::string one = all.substr(from, comma == std::string::npos ? std::string::npos : comma - from);
                if (!one.empty()) m_twodSteps.push_back(one);
                if (comma == std::string::npos) break;
                from = comma + 1;
            }
            m_showTwoD = true;
            m_twodStepWait = 30;
        }
    }
    if (!m_twodSteps.empty() && m_open && scriptTwoD() && !scriptTwoD()->mapInfos().empty() && m_twodStepWait-- <= 0) {
        m_twodStepWait = 10;
        openView(Workspace::Scene, editor_windows::kTwoD);
        focusWindow(editor_windows::kTwoD);
        const std::string step = m_twodSteps.front();
        m_twodSteps.erase(m_twodSteps.begin());
        twodStep(step);
    }
}

void EditorModule::twodPanel() {
    if (!m_showTwoD) return;
    const std::string title = std::string(ui::utf8(tb::LayoutGrid).s) + "  2D" + editor_windows::kTwoD;
    if (!gui::begin(title.c_str(), &m_showTwoD)) {
        gui::end();
        return;
    }
    ScriptTwoD* t = scriptTwoD();
    const std::vector<ScriptTwoD::MapInfo> maps = t ? t->mapInfos() : std::vector<ScriptTwoD::MapInfo>{};
    if (maps.empty()) {
        // Short, so the tools below stay on screen in a low bottom panel: a beginner starts right here.
        ui::hint("No tilemap yet. Add a tile picture, then make a new tilemap or a dungeon. (A script can make one too: twod.tilemap or twod.tiled.)");
        twodTools();
        gui::end();
        return;
    }
    const ScriptTwoD::MapInfo* info = nullptr;
    for (const auto& m : maps)
        if (m.id == m_twodMap) info = &m;
    if (!info) {
        info = &maps.front();
        m_twodMap = info->id;
        m_twodFitted = false;
    }
    Tilemap* map = t->editableMap(m_twodMap);
    static const std::vector<uint32_t> kNoColours;
    const std::vector<uint32_t>& atlasColours = m_twodPicture ? t->tileColours(info->id) : kNoColours;
    const auto look = [&atlasColours](int tile, int alpha) -> uint32_t { // the atlas picture's average colour of the cell, else the number's colour
        if (tile >= 1 && size_t(tile) <= atlasColours.size() && atlasColours[size_t(tile - 1)]) return (atlasColours[size_t(tile - 1)] & 0x00FFFFFFu) | (uint32_t(alpha) << 24);
        return tileColour(tile, alpha);
    };
    // The atlas picture itself once the game has drawn the layer (gui::texture of its atlas): the cell's part of it.
    const auto picture = [&](int tile) -> ScriptTwoD::TilePicture {
        return m_twodPicture && tile >= 1 ? t->tilePicture(info->id, tile - 1) : ScriptTwoD::TilePicture{};
    };
    if (m_twodControls) {
        // Layer and tools.
        const float fsz = gui::fontSize();
        ui::inlineLabel("Layer");
        gui::setNextItemWidth(fsz * 14.5f);
        char cur[160];
        std::snprintf(cur, sizeof(cur), "Layer %d: %d x %d, %s", info->id, info->width, info->height, info->atlas.empty() ? "no atlas" : info->atlas.c_str());
        if (gui::beginCombo("##twodlayer", cur)) {
            for (const auto& m : maps) {
                char row[160];
                std::snprintf(row, sizeof(row), "Layer %d: %d x %d, %s", m.id, m.width, m.height, m.atlas.empty() ? "no atlas" : m.atlas.c_str());
                if (gui::selectable(row, m.id == m_twodMap)) {
                    m_twodMap = m.id;
                    m_twodFitted = false;
                }
            }
            gui::endCombo();
        }
        ui::itemTip("Which tilemap layer to edit.");
        for (int i = 0; i < ToolCount; ++i) {
            ui::sameLineIfFits(fsz * 5.5f);
            if (gui::radioButton(kToolLabels[i], m_twodTool == i)) m_twodTool = i;
        }
        ui::tip("Paint: left button paints, right button erases. Erase. Fill: flood the tiles of the same kind. Rect: drag a box. Pick: take the tile under the mouse. Middle button drags the view, the wheel zooms.");
        ui::sameLineIfFits(fsz * 6.0f);
        gui::checkbox("Picture", &m_twodPicture);
        ui::itemTip("Paint each tile in the average colour of its cell in the atlas picture, so the map looks like the tileset. Off: one colour per tile number.");
        ui::sameLineIfFits(fsz * 6.0f);
        gui::checkbox("Marks", &m_twodMarks);
        ui::itemTip("Show the lights (with their reach), sprites and occluders the scripts made.");
        // The same buttons as every other panel: icon and name, Save last (docs/editor-ui-guidelines.md rule 4).
        ui::sameLineIfFits(fsz * 5.5f);
        bool reshaped = false; // undo or redo may add or remove a tilemap: the pointers taken above would be stale
        if (ui::button(tb::ArrowBackUp, "Undo", "Takes the last change back.")) {
            undo();
            reshaped = true;
        }
        ui::sameLineIfFits(fsz * 5.5f);
        if (ui::button(tb::ArrowForwardUp, "Redo", "Puts back what Undo took.")) {
            redo();
            reshaped = true;
        }
        ui::sameLineIfFits(fsz * 5.0f);
        if (ui::button(tb::Maximize, "Fit", "Fits the whole map in the view.")) m_twodFitted = false;
        ui::sameLineIfFits(fsz * 5.5f);
        if (ui::button(tb::DeviceFloppy, "Save", "Keeps your work: the tilemaps made here go to twod_project.json in the project, and every layer's tiles to tilemap_edits.json in the scripts folder. The next run puts them back."))
            twodSave(&m_twodMsg);
        if (reshaped) {
            gui::end();
            return;
        }
        // The palette: the atlas cells.
        const int cells = std::max(1, info->columns * info->rows);
        ui::inlineLabel("Tile");
        // Big enough to tell the tiles apart by their picture (a brick from a coin), not only by their colour.
        const float cell = std::round(fsz * 2.2f);
        for (int tile = 1; tile <= cells; ++tile) {
            if (tile > 1) ui::sameLineIfFits(cell + fsz * 0.2f);
            gui::pushId(tile);
            const glm::vec4 col = gui::toVec4(look(tile, 255));
            if (gui::colorButton("##tile", col, gui::ColorEditFlags::NoTooltip | gui::ColorEditFlags::NoAlpha, glm::vec2(cell, cell))) m_twodTile = tile;
            if (const ScriptTwoD::TilePicture pic = picture(tile); pic.texture)
                gui::windowDrawList().addImage(pic.texture, gui::itemRectMin(), gui::itemRectMax(), glm::vec2(pic.uv.x, pic.uv.y), glm::vec2(pic.uv.z, pic.uv.w));
            if (m_twodTile == tile) gui::windowDrawList().addRect(gui::itemRectMin(), gui::itemRectMax(), khy::ui::rgba(255, 255, 255, 255), 0.0f, 2.0f);
            if (gui::isItemHovered()) gui::setTooltip("Tile %d (atlas cell %d)%s", tile, tile - 1, map->solid(uint16_t(tile)) ? ", solid" : "");
            gui::popId();
        }
        bool solid = map->solid(uint16_t(m_twodTile));
        ui::sameLineIfFits(fsz * 6.0f);
        if (gui::checkbox("Solid", &solid)) twodStep(solid ? "solid:on" : "solid:off");
        ui::itemTip("Whether the picked tile stops bodies. Changing it is one undo step.");
        m_twodRulesOpen = false; // the section is open by default: the rulesopen step needs nothing more
        char rulesSummary[32];
        std::snprintf(rulesSummary, sizeof rulesSummary, "%zu", m_twodRules.size());
        if (ui::section(tb::RulerMeasure, "Auto-tile rules", true, "Rules that choose each cell's tile from the 3x3 around it.", rulesSummary)) {
            ui::hintf("Each rule looks at the 3x3 around a cell; the first that fits gives the tile. Click a square: any, empty, not empty, the picked tile.");
            int remove = -1;
            for (size_t i = 0; i < m_twodRules.size(); ++i) {
                autotile::Rule& r = m_twodRules[i];
                gui::pushId(int(i));
                gui::beginGroup();
                for (int row = 0; row < 3; ++row) {
                    for (int col = 0; col < 3; ++col) {
                        int32_t& v = r.pattern[khy::toIndex(row * 3 + col)];
                        char label[24];
                        std::snprintf(label, sizeof(label), "%s##c%d", v == autotile::kAny ? "*" : v == autotile::kEmpty ? "." : v == autotile::kNotEmpty ? "#" : std::to_string(v).c_str(), row * 3 + col);
                        if (col) gui::sameLine();
                        if (gui::smallButton(label)) v = v == autotile::kAny ? autotile::kEmpty : v == autotile::kEmpty ? autotile::kNotEmpty : v == autotile::kNotEmpty ? int32_t(m_twodTile) : autotile::kAny;
                    }
                }
                gui::endGroup();
                gui::sameLine();
                gui::beginGroup();
                int out = int(r.out);
                ui::inlineLabel("Shows");
                gui::setNextItemWidth(gui::fontSize() * 6.0f);
                if (gui::inputInt("##shows", &out)) r.out = uint16_t(std::clamp(out, 0, 65535));
                if (gui::smallButton("Shows picked")) r.out = uint16_t(m_twodTile);
                gui::sameLine();
                if (gui::smallButton("Remove")) remove = int(i);
                gui::endGroup();
                gui::popId();
            }
            if (remove >= 0) m_twodRules.erase(m_twodRules.begin() + remove);
            if (ui::button(tb::Plus, "Add rule", "A new rule: any around, shows tile 0 until you set it.")) m_twodRules.push_back({});
            ui::sameLineIfFits(fsz * 9.0f);
            if (ui::button(tb::PlayerPlay, "Apply to layer", "Runs the rules over the picked layer and writes the result into its tiles. One undo step.")) twodRulesApply();
            ui::sameLineIfFits(fsz * 7.0f);
            if (ui::button(tb::DeviceFloppy, "Save rules", "Writes the rules to autotile_rules.json in the game's scripts folder; Load rules reads them back.")) twodRulesSave(&m_twodMsg);
            ui::sameLineIfFits(fsz * 7.0f);
            if (ui::button(tb::FolderOpen, "Load rules", "Reads the saved rules back, in place of these.")) twodRulesLoad(&m_twodMsg);
            ui::endSection();
        }
        if (m_twodTool == ToolShape) {
            gui::textDisabled("shape:");
            for (int i = 0; i < 3; ++i) {
                gui::sameLine();
                if (gui::radioButton(kShapeNames[i], m_twodShapeMode == i)) m_twodShapeMode = i;
            }
            gui::sameLine();
            gui::textDisabled(m_twodShapeMode == 2 ? "left button adds a point, right button closes it (3 to 8 points)" : m_twodShapeMode == 1 ? "drag from the centre out" : "drag a corner to the opposite corner");
        }
        if (!m_twodMsg.empty()) gui::textDisabled("%s", m_twodMsg.c_str());
    }
    // The map.
    if (ui::section(tb::FilePlus, "Tile pictures, tilemaps and dungeons", false, "Add a tile picture (a Kenney sheet), make a new empty tilemap to paint, or make a whole dungeon.")) {
        const bool changed = twodTools();
        ui::endSection();
        if (changed) { // a map came or went: the pointers taken above may be stale, so draw the rest next frame
            gui::end();
            return;
        }
    }
    gui::beginChild("##twodmap", glm::vec2(0, std::max(100.0f, gui::contentRegionAvail().y - 4.0f)), true, gui::WindowFlags::NoScrollbar | gui::WindowFlags::NoScrollWithMouse);
    {
        gui::DrawList dl = gui::windowDrawList();
        const glm::vec2 p0 = gui::cursorScreenPos(), size = gui::contentRegionAvail();
        const float w = float(info->width), h = float(info->height);
        if (!m_twodFitted || m_twodFitFrames < 10) {
            m_twodZoom = std::clamp(std::min(size.x / w, size.y / h) * 0.96f, 2.0f, 80.0f);
            m_twodView = glm::vec2(w * 0.5f, h * 0.5f);
            m_twodFitted = true;
            ++m_twodFitFrames;
        }
        const glm::vec2 mid(p0.x + size.x * 0.5f, p0.y + size.y * 0.5f);
        auto toScreen = [&](const glm::vec2& c) { return glm::vec2(mid.x + (c.x - m_twodView.x) * m_twodZoom, mid.y - (c.y - m_twodView.y) * m_twodZoom); };
        auto toCell = [&](const glm::vec2& s) { return glm::vec2((s.x - mid.x) / m_twodZoom + m_twodView.x, -(s.y - mid.y) / m_twodZoom + m_twodView.y); };
        gui::invisibleButton("##twodcanvas", size, gui::ButtonFlags::MouseButtonLeft | gui::ButtonFlags::MouseButtonMiddle | gui::ButtonFlags::MouseButtonRight);
        const bool hovered = gui::isItemHovered();
        const glm::vec2 at = toCell(gui::mousePos());
        const glm::ivec2 cell(int(std::floor(at.x)), int(std::floor(at.y)));
        if (hovered && gui::mouseWheel() != 0.0f) {
            const glm::vec2 before = toCell(gui::mousePos());
            m_twodZoom = std::clamp(m_twodZoom * (gui::mouseWheel() > 0 ? 1.15f : 1.0f / 1.15f), 1.0f, 120.0f);
            m_twodView += before - toCell(gui::mousePos());
        }
        if (hovered && gui::isMouseDragging(khy::MouseButton::Middle)) m_twodView += glm::vec2(-gui::mouseDelta().x, gui::mouseDelta().y) / m_twodZoom;
        dl.pushClipRect(p0, glm::vec2(p0.x + size.x, p0.y + size.y), true);
        dl.addRectFilled(toScreen({ 0.0f, h }), toScreen({ w, 0.0f }), khy::ui::rgba(26, 28, 36, 255));
        for (int y = 0; y < info->height; ++y)
            for (int x = 0; x < info->width; ++x) {
                const uint16_t tile = map->at(x, y);
                const glm::vec2 a = toScreen({ float(x), float(y + 1) }), b = toScreen({ float(x + 1), float(y) });
                if (tile) {
                    if (const ScriptTwoD::TilePicture pic = picture(tile); pic.texture) // the cell's picture; not solid: faded
                        dl.addImage(pic.texture, a, b, glm::vec2(pic.uv.x, pic.uv.y), glm::vec2(pic.uv.z, pic.uv.w),
                                    map->solid(tile) ? 0xFFFFFFFFu : 0x96FFFFFFu);
                    else dl.addRectFilled(a, b, look(tile, map->solid(tile) ? 255 : 150));
                    if (map->oneWay(tile)) dl.addLine(a, glm::vec2(b.x, a.y), khy::ui::rgba(255, 255, 255, 255), 2.0f);
                    if (m_twodZoom >= 14.0f) {
                        char n[8];
                        std::snprintf(n, sizeof(n), "%d", int(tile));
                        dl.addText(glm::vec2(a.x + 2, a.y + 1), khy::ui::rgba(20, 20, 30, 255), n);
                    }
                }
                if (m_twodZoom >= 6.0f) dl.addRect(a, b, khy::ui::rgba(255, 255, 255, 18));
            }
        // Lights, sprites and occluders, in cells.
        if (m_twodMarks) {
            const float ts = std::max(info->tileSize, 0.0001f);
            auto cellOf = [&](const glm::vec2& wp) { return (wp - info->origin) / ts; };
            for (const ScriptTwoD::Mark& mk : t->marks()) {
                const glm::vec2 c = toScreen(cellOf(mk.position));
                if (mk.kind == "light") {
                    dl.addCircle(c, std::max(3.0f, mk.radius / ts * m_twodZoom), khy::ui::rgba(255, 220, 120, 90), 48, 1.5f);
                    dl.addCircleFilled(c, 5.0f, khy::ui::rgba(255, 220, 120, 255));
                } else if (mk.kind == "sprite") {
                    const float r = std::max(3.0f, mk.radius / ts * m_twodZoom);
                    dl.addRect(glm::vec2(c.x - r, c.y - r), glm::vec2(c.x + r, c.y + r), khy::ui::rgba(110, 220, 255, 255), 0.0f, 2.0f);
                } else {
                    dl.addCircleFilled(c, 4.0f, khy::ui::rgba(255, 120, 200, 255));
                }
            }
        }
        // Objects of Tiled object layers: points, boxes, ellipses (orange; the picked one white).
        if (m_twodMarks) {
            const float ts = std::max(info->tileSize, 0.0001f);
            const std::vector<ScriptTwoD::ObjectMark>& objs = t->objects();
            for (size_t i = 0; i < objs.size(); ++i) {
                const ScriptTwoD::ObjectMark& o = objs[i];
                if (o.deleted) continue;
                const glm::vec2 c = toScreen((o.position - info->origin) / ts);
                const uint32_t col = int(i) == m_twodObject ? khy::ui::rgba(255, 255, 255, 255) : khy::ui::rgba(255, 150, 40, 255);
                if (o.point || (o.size.x <= 0.0f && o.size.y <= 0.0f)) {
                    dl.addCircleFilled(c, 5.0f, col);
                    dl.addCircle(c, 8.0f, col, 16, 1.5f);
                } else {
                    const glm::vec2 half = o.size / ts * m_twodZoom * 0.5f;
                    if (o.ellipse) dl.addCircle(c, std::max(half.x, half.y), col, 32, 2.0f);
                    else dl.addRect(glm::vec2(c.x - half.x, c.y - half.y), glm::vec2(c.x + half.x, c.y + half.y), col, 0.0f, 2.0f);
                }
                if (m_twodZoom >= 8.0f && !o.name.empty()) dl.addText(glm::vec2(c.x + 9.0f, c.y - 6.0f), col, o.name.c_str());
            }
            // Move: grab the nearest object under the mouse; right button deletes it. Add: a click puts a point object there.
            const bool moving = m_twodTool == ToolMove;
            if (hovered && moving && gui::isMouseClicked(khy::MouseButton::Left)) {
                int best = -1;
                float bestD = 14.0f;
                const glm::vec2 m = gui::mousePos();
                for (size_t i = 0; i < objs.size(); ++i) {
                    if (objs[i].deleted) continue;
                    const glm::vec2 c = toScreen((objs[i].position - info->origin) / ts);
                    float d = glm::length(c - m);
                    const glm::vec2 half = objs[i].size / ts * m_twodZoom * 0.5f;
                    if (!objs[i].point && std::abs(m.x - c.x) <= half.x && std::abs(m.y - c.y) <= half.y) d = 0.0f; // inside its box
                    if (d < bestD) {
                        bestD = d;
                        best = int(i);
                    }
                }
                m_twodObject = best;
                m_twodGrab = best >= 0;
                if (best >= 0) m_twodGrabFrom = objs[size_t(best)].position;
                m_twodMarkGrab = false;
                if (best < 0) { // no object there: a light or a sprite
                    float bestM = 12.0f;
                    for (const ScriptTwoD::Mark& mk : t->marks()) {
                        if (!mk.movable) continue;
                        const float d = glm::length(toScreen((mk.position - info->origin) / ts) - m);
                        if (d < bestM) {
                            bestM = d;
                            m_twodMarkGrab = true;
                            m_twodMarkKind = mk.kind;
                            m_twodMarkId = mk.id;
                            m_twodMarkFrom = mk.position;
                        }
                    }
                }
            }
            if (m_twodMarkGrab) {
                if (gui::isMouseDown(khy::MouseButton::Left)) {
                    t->moveMark(m_twodMarkKind, m_twodMarkId, info->origin + at * ts);
                } else {
                    m_twodMarkGrab = false;
                    for (const ScriptTwoD::Mark& mk : t->marks())
                        if (mk.kind == m_twodMarkKind && mk.id == m_twodMarkId && mk.position != m_twodMarkFrom) twodMarkMoved(mk.kind, mk.id, m_twodMarkFrom, mk.position);
                }
            }
            if (hovered && moving && gui::isMouseClicked(khy::MouseButton::Right) && m_twodObject >= 0) twodObjectDelete(size_t(m_twodObject));
            if (m_twodGrab) {
                if (gui::isMouseDown(khy::MouseButton::Left)) {
                    if (m_twodObject >= 0) t->moveObject(size_t(m_twodObject), info->origin + at * ts);
                } else {
                    m_twodGrab = false;
                    if (m_twodObject >= 0 && t->objects()[size_t(m_twodObject)].position != m_twodGrabFrom) twodObjectMoved(size_t(m_twodObject), m_twodGrabFrom, t->objects()[size_t(m_twodObject)].position);
                }
            }
            if (hovered && m_twodTool == ToolAdd && gui::isMouseClicked(khy::MouseButton::Left)) twodObjectAdd("marker " + std::to_string(objs.size() + 1), info->origin + at * ts);
        }
        // Static physics shapes (green): drawn with the shape tool, dragged with move (right button deletes).
        {
            const float ts = std::max(info->tileSize, 0.0001f);
            const auto toS = [&](const glm::vec2& wp) { return toScreen((wp - info->origin) / ts); };
            const auto snap = [&](const glm::vec2& cellPos) { return info->origin + glm::round(cellPos * 4.0f) / 4.0f * ts; }; // a quarter cell
            const std::vector<ScriptTwoD::ShapeMark>& shapes = t->shapes();
            for (size_t i = 0; i < shapes.size(); ++i) {
                const ScriptTwoD::ShapeMark& sh = shapes[i];
                if (sh.deleted) continue;
                const uint32_t col = int(i) == m_twodShape ? khy::ui::rgba(255, 255, 255, 255) : khy::ui::rgba(110, 235, 130, 255);
                const glm::vec2 c = toS(sh.position);
                if (sh.type == "circle") {
                    dl.addCircle(c, sh.radius / ts * m_twodZoom, col, 40, 2.0f);
                } else if (sh.type == "polygon") {
                    for (size_t k = 0; k < sh.points.size(); ++k) dl.addLine(toS(sh.position + sh.points[k]), toS(sh.position + sh.points[(k + 1) % sh.points.size()]), col, 2.0f);
                } else {
                    const glm::vec2 half = sh.size / ts * m_twodZoom * 0.5f;
                    dl.addRect(glm::vec2(c.x - half.x, c.y - half.y), glm::vec2(c.x + half.x, c.y + half.y), col, 0.0f, 2.0f);
                }
                dl.addCircleFilled(c, 3.0f, col);
            }
            if (m_twodTool == ToolShape) {
                const glm::vec2 here = snap(at);
                if (m_twodShapeMode == 2) {
                    for (size_t k = 0; k < m_twodPoly.size(); ++k) {
                        dl.addCircleFilled(toS(m_twodPoly[k]), 4.0f, khy::ui::rgba(255, 230, 140, 255));
                        if (k) dl.addLine(toS(m_twodPoly[k - 1]), toS(m_twodPoly[k]), khy::ui::rgba(255, 230, 140, 255), 2.0f);
                    }
                    if (!m_twodPoly.empty()) dl.addLine(toS(m_twodPoly.back()), toS(here), khy::ui::rgba(255, 230, 140, 120), 1.5f);
                    if (hovered && gui::isMouseClicked(khy::MouseButton::Left)) m_twodPoly.push_back(here);
                    if (hovered && gui::isMouseClicked(khy::MouseButton::Right)) { // close it (3 to 8 points), or drop what was drawn
                        if (m_twodPoly.size() >= 3 && m_twodPoly.size() <= 8) {
                            glm::vec2 c(0.0f);
                            for (const glm::vec2& p : m_twodPoly) c += p;
                            c /= float(m_twodPoly.size());
                            std::vector<glm::vec2> rel;
                            rel.reserve(m_twodPoly.size());
                            for (const glm::vec2& p : m_twodPoly) rel.push_back(p - c);
                            twodShapeAdd("polygon", c, glm::vec2(1.0f), 0.5f, rel);
                        }
                        m_twodPoly.clear();
                    }
                } else {
                    if (hovered && gui::isMouseClicked(khy::MouseButton::Left)) {
                        m_twodShapeDrag = true;
                        m_twodShapeFrom = here;
                    }
                    if (m_twodShapeDrag) {
                        if (m_twodShapeMode == 1) dl.addCircle(toS(m_twodShapeFrom), glm::length(here - m_twodShapeFrom) / ts * m_twodZoom, khy::ui::rgba(255, 230, 140, 255), 40, 2.0f);
                        else dl.addRect(glm::min(toS(m_twodShapeFrom), toS(here)), glm::max(toS(m_twodShapeFrom), toS(here)), khy::ui::rgba(255, 230, 140, 255), 0.0f, 2.0f);
                        if (!gui::isMouseDown(khy::MouseButton::Left)) {
                            m_twodShapeDrag = false;
                            if (m_twodShapeMode == 1) {
                                if (const float r = glm::length(here - m_twodShapeFrom); r > 0.0f) twodShapeAdd("circle", m_twodShapeFrom, glm::vec2(1.0f), r, {});
                            } else if (const glm::vec2 sizeHere = glm::abs(here - m_twodShapeFrom); sizeHere.x > 0.0f && sizeHere.y > 0.0f) {
                                twodShapeAdd("box", (here + m_twodShapeFrom) * 0.5f, sizeHere, 0.5f, {});
                            }
                        }
                    }
                }
            } else {
                m_twodShapeDrag = false;
                m_twodPoly.clear();
            }
            // Move: grab a shape by its centre when no object, light or sprite is under the mouse; right button deletes the picked shape.
            if (m_twodTool == ToolMove) {
                if (hovered && gui::isMouseClicked(khy::MouseButton::Left) && m_twodObject < 0 && !m_twodMarkGrab) {
                    int best = -1;
                    float bestD = 14.0f;
                    for (size_t i = 0; i < shapes.size(); ++i) {
                        if (shapes[i].deleted) continue;
                        const float d = glm::length(toS(shapes[i].position) - gui::mousePos());
                        if (d < bestD) {
                            bestD = d;
                            best = int(i);
                        }
                    }
                    m_twodShape = best;
                    m_twodShapeGrab = best >= 0;
                    if (best >= 0) m_twodShapeFrom = shapes[size_t(best)].position;
                } else if (hovered && gui::isMouseClicked(khy::MouseButton::Left)) {
                    m_twodShape = -1;
                }
                if (m_twodShapeGrab && m_twodShape >= 0) {
                    if (gui::isMouseDown(khy::MouseButton::Left)) {
                        t->moveShape(size_t(m_twodShape), snap(at));
                    } else {
                        m_twodShapeGrab = false;
                        const glm::vec2 to = t->shapes()[size_t(m_twodShape)].position;
                        if (to != m_twodShapeFrom) twodShapeMoved(size_t(m_twodShape), m_twodShapeFrom, to);
                    }
                }
                if (hovered && gui::isMouseClicked(khy::MouseButton::Right) && m_twodShape >= 0 && m_twodObject < 0) twodShapeDelete(size_t(m_twodShape));
            }
        }
        // The cell under the mouse and the rectangle being dragged.
        const bool inMap = cell.x >= 0 && cell.y >= 0 && cell.x < info->width && cell.y < info->height;
        if (hovered && inMap) dl.addRect(toScreen({ float(cell.x), float(cell.y + 1) }), toScreen({ float(cell.x + 1), float(cell.y) }), khy::ui::rgba(255, 255, 255, 255), 0.0f, 2.0f);
        if (m_twodDragRect) {
            const glm::ivec2 lo = glm::min(m_twodRectFrom, cell), hi = glm::max(m_twodRectFrom, cell);
            dl.addRect(toScreen({ float(lo.x), float(hi.y + 1) }), toScreen({ float(hi.x + 1), float(lo.y) }), khy::ui::rgba(255, 230, 140, 255), 0.0f, 2.0f);
        }
        dl.popClipRect();
        // The mouse.
        const uint16_t tile = uint16_t(m_twodTile);
        if (hovered && inMap) {
            const bool left = gui::isMouseDown(khy::MouseButton::Left), right = gui::isMouseDown(khy::MouseButton::Right);
            if ((m_twodTool == ToolPaint || m_twodTool == ToolErase) && (left || right)) {
                if (twodPaint(cell.x, cell.y, (m_twodTool == ToolErase || right) ? uint16_t(0) : tile)) m_twodLabel = (m_twodTool == ToolErase || right) ? "erase" : "paint";
                m_twodStroke = true;
            } else if (m_twodTool == ToolFill && gui::isMouseClicked(khy::MouseButton::Left)) {
                if (twodFill(cell.x, cell.y, tile)) twodCommit("fill");
            } else if (m_twodTool == ToolPick && gui::isMouseClicked(khy::MouseButton::Left)) {
                if (map->at(cell.x, cell.y)) m_twodTile = map->at(cell.x, cell.y);
            } else if (m_twodTool == ToolRect && gui::isMouseClicked(khy::MouseButton::Left)) {
                m_twodDragRect = true;
                m_twodRectFrom = cell;
            }
        }
        if (!gui::isMouseDown(khy::MouseButton::Left) && !gui::isMouseDown(khy::MouseButton::Right)) {
            if (m_twodDragRect) {
                m_twodDragRect = false;
                const glm::ivec2 c = glm::clamp(cell, glm::ivec2(0), glm::ivec2(info->width - 1, info->height - 1));
                twodRect(m_twodRectFrom.x, m_twodRectFrom.y, c.x, c.y, tile);
                twodCommit("rectangle");
            }
            if (m_twodStroke) {
                m_twodStroke = false;
                twodCommit(m_twodLabel.empty() ? "paint" : m_twodLabel.c_str());
            }
        }
    }
    gui::endChild();
    gui::end();
}

} // namespace khy
