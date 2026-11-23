// The editor's Zones panel (task 98, docs/EDITOR.md "The Zones panel", docs/ZONES.md): every trigger area (kke/Zones.h)
// live, drawn in the scene view, with its size and place edited while the game runs. A zone a script makes (zone.add)
// keeps its name and the edit is saved by that name in zones.json; a zone made here exists with no script.
#include "kke/modules/EditorModule.h"

#include "EditorWindows.h"
#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/EditorIcons.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/EditorView.h"
#include "kke/Log.h"
#include "kke/modules/ScriptModule.h"

#include <glm/glm.hpp>
#include "kke/Gui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace kke {

namespace nf = ui::icons::nf;
using namespace editor_windows;

struct ZonesViewState {
    int picked = 0;
    bool dirty = false;
    bool showBoxes = true;
    bool visible = false;
    int added = 0;
    std::string want;   // KKE_EDITOR_ZONES: pick the first zone with this in its name
    int wantFrames = 0;
    int focusFrames = 0;
    std::vector<std::string> steps; // KKE_EDITOR_ZONES_STEP: add, sphere, capsule, move, grow, save, next
    size_t stepNext = 0;
    int stepWait = 0;
    bool stepsRead = false;
};

ZonesViewState& EditorModule::zonesView() const {
    if (!m_zonesView) m_zonesView = std::make_shared<ZonesViewState>();
    return *m_zonesView;
}

bool EditorModule::zonesDirty() const { return m_zonesView && m_zonesView->dirty; }

void EditorModule::showZones(const std::string& name) {
    openView(Workspace::Scene);
    m_showZones = true;
    zonesView().want = name.empty() ? "*" : name;
    zonesView().focusFrames = 30;
    focusWindow(kZones);
}

bool EditorModule::saveZones(std::string* message) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) {
        if (message) *message = "Zones not saved: this game runs no scripts.";
        return false;
    }
    const std::string file = scripts->scriptsDir() + "/zones.json";
    std::string why;
    const ZoneEdits& e = scripts->zones().edits();
    const bool ok = e.save(file, &why);
    const std::string msg = ok ? "Saved " + std::to_string(e.added.size()) + " zone(s) and " + std::to_string(e.changed.size()) + " change(s) to " + file
                               : "Zones not saved: " + why;
    if (ok) zonesView().dirty = false;
    log::get(name())->info("{}", msg);
    if (message) *message = msg;
    return ok;
}

namespace {

const char* kShapes[] = { "box", "sphere", "capsule" };

// A zone's lines in the world: a box's edges, a sphere's three rings, a capsule's rings and sides.
void zoneLines(const ZoneDesc& z, const std::function<void(const glm::vec3&, const glm::vec3&)>& line) {
    const glm::vec3 c = z.position;
    auto ring = [&](const glm::vec3& centre, const glm::vec3& u, const glm::vec3& v, float r) {
        glm::vec3 prev = centre + u * r;
        for (int i = 1; i <= 24; ++i) {
            const float a = float(i) * 6.2831853f / 24.0f;
            const glm::vec3 p = centre + (u * std::cos(a) + v * std::sin(a)) * r;
            line(prev, p);
            prev = p;
        }
    };
    const glm::vec3 X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
    switch (z.shape) {
    case ZoneDesc::Shape::Sphere:
        ring(c, X, Z, z.radius);
        ring(c, X, Y, z.radius);
        ring(c, Y, Z, z.radius);
        break;
    case ZoneDesc::Shape::Capsule: {
        const float half = std::max(z.height * 0.5f - z.radius, 0.0f);
        const glm::vec3 lo = c - Y * half, hi = c + Y * half;
        ring(lo, X, Z, z.radius);
        ring(hi, X, Z, z.radius);
        for (const glm::vec3& d : { X, Z, -X, -Z }) line(lo + d * z.radius, hi + d * z.radius);
        // round ends: half rings
        for (int s = 0; s < 2; ++s) {
            const glm::vec3 u = s ? Z : X;
            glm::vec3 pl = lo + u * z.radius, ph = hi + u * z.radius;
            for (int i = 1; i <= 12; ++i) {
                const float a = float(i) * 3.1415927f / 12.0f;
                const glm::vec3 nl = lo + u * (std::cos(a) * z.radius) - Y * (std::sin(a) * z.radius);
                const glm::vec3 nh = hi + u * (std::cos(a) * z.radius) + Y * (std::sin(a) * z.radius);
                line(pl, nl);
                line(ph, nh);
                pl = nl;
                ph = nh;
            }
        }
        break;
    }
    default: {
        const glm::vec3 h = z.size * 0.5f;
        const float cs = std::cos(z.yaw), sn = std::sin(z.yaw);
        auto corner = [&](int i) {
            const glm::vec3 l((i & 1) ? h.x : -h.x, (i & 2) ? h.y : -h.y, (i & 4) ? h.z : -h.z);
            return c + glm::vec3(l.x * cs + l.z * sn, l.y, -l.x * sn + l.z * cs);
        };
        for (int i = 0; i < 8; ++i)
            for (int bit : { 1, 2, 4 })
                if (!(i & bit)) line(corner(i), corner(i | bit));
        break;
    }
    }
}

} // namespace

// KKE_EDITOR_ZONES_STEP=add,sphere,capsule,next,move,grow,save: one every 90 frames once the game's scripts are up.
void EditorModule::zonesStep(ZonesViewState& v, ScriptModule& scripts) {
    if (!v.stepsRead) {
        v.stepsRead = true;
        if (const char* e = dev::env("KKE_EDITOR_ZONES_STEP")) {
            const std::string all = e;
            for (size_t a = 0, b; a < all.size(); a = b + 1) {
                b = all.find(',', a);
                if (b == std::string::npos) b = all.size();
                if (b > a) v.steps.push_back(all.substr(a, b - a));
            }
        }
    }
    if (v.stepNext >= v.steps.size() || m_openFrames < 3 || ++v.stepWait < 90) return;
    v.stepWait = 0;
    const std::string s = v.steps[v.stepNext++];
    ZoneSet& set = scripts.zones().set();
    auto addShape = [&](ZoneDesc::Shape shape) {
        ZoneDesc d;
        d.shape = shape;
        d.name = "zone " + std::to_string(++v.added);
        d.position = m_app->camera().target + glm::vec3(0.0f, 1.0f, 0.0f);
        d.size = glm::vec3(3.0f, 2.0f, 3.0f);
        d.radius = 1.5f;
        d.height = 3.0f;
        if (const int id = scripts.zones().addEditorZone(d)) {
            v.picked = id;
            v.dirty = true;
        }
    };
    if (s == "add") addShape(ZoneDesc::Shape::Box);
    else if (s == "sphere") addShape(ZoneDesc::Shape::Sphere);
    else if (s == "capsule") addShape(ZoneDesc::Shape::Capsule);
    else if (s == "next") {
        const std::vector<int> ids = set.ids();
        if (!ids.empty()) {
            auto it = std::upper_bound(ids.begin(), ids.end(), v.picked);
            v.picked = it == ids.end() ? ids.front() : *it;
        }
    } else if (s == "move" || s == "grow") {
        if (const ZoneDesc* d = set.get(v.picked)) {
            ZoneDesc n = *d;
            if (s == "move") n.position.x += 2.0f;
            else {
                n.size *= 1.5f;
                n.radius *= 1.5f;
                n.height *= 1.5f;
            }
            if (scripts.zones().changeZone(v.picked, n)) v.dirty = true;
        }
    } else if (s == "save") {
        saveZones();
    } else {
        log::get(name())->warn("KKE_EDITOR_ZONES_STEP: unknown step '{}' (add, sphere, capsule, next, move, grow, save)", s);
    }
}

void EditorModule::zonesPanel() {
    ZonesViewState& v = zonesView();
    if (v.focusFrames > 0 && m_showZones) {
        --v.focusFrames;
        focusWindow(kZones);
    }
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) {
        v.visible = false;
        if (!m_showZones) return;
    }
    ZoneSet* set = scripts ? &scripts->zones().set() : nullptr;
    if (set && v.picked != 0 && !set->get(v.picked)) v.picked = 0;
    if (set && v.picked == 0 && !set->ids().empty()) v.picked = set->ids().front();
    if (set && !v.want.empty() && m_openFrames >= 3) {
        for (int id : set->ids())
            if (v.want == "*" || set->get(id)->name.find(v.want) != std::string::npos) {
                v.picked = id;
                v.want.clear();
                break;
            }
        if (!v.want.empty() && ++v.wantFrames > 600) {
            log::get(name())->warn("Zones panel: no zone named like '{}' turned up", v.want);
            v.want.clear();
        }
    }
    if (scripts && m_showZones) zonesStep(v, *scripts);
    if (!m_showZones) {
        v.visible = false;
        return;
    }
    const std::string title = std::string(ui::utf8(nf::CodSymbolRuler).s) + "  Zones" + kZones;
    v.visible = gui::begin(title.c_str(), &m_showZones);
    if (!v.visible) {
        gui::end();
        return;
    }
    const float fs = gui::fontSize();
    if (!scripts || !set) {
        gui::textDisabled("This game runs no scripts, so it has no trigger areas.");
        gui::end();
        return;
    }
    ui::beginSplit("##zonesSplit", 22.0f, 0.5f);
    gui::beginChild("##zoneslist", glm::vec2(0.0f, 0.0f));
    ui::toggle(nf::CodSymbolRuler, "Draw##zones", &v.showBoxes, "Draw", "Draws every zone in the scene view: green when something is inside, blue when empty.");
    gui::sameLine();
    auto add = [&](ZoneDesc::Shape shape, const char* label, const char* tip) {
        if (!ui::button(nf::CodAdd, label, tip)) return;
        ZoneDesc d;
        d.shape = shape;
        d.name = "zone " + std::to_string(++v.added);
        d.position = m_app->camera().target + glm::vec3(0.0f, 1.0f, 0.0f);
        d.size = glm::vec3(3.0f, 2.0f, 3.0f);
        d.radius = 1.5f;
        d.height = 3.0f;
        if (const int id = scripts->zones().addEditorZone(d)) {
            v.picked = id;
            v.dirty = true;
        }
    };
    ui::sameLineIfFits(fs * 6.0f);
    add(ZoneDesc::Shape::Box, "Box", "A new box zone where the camera looks. It exists with no script and is saved in zones.json.");
    ui::sameLineIfFits(fs * 7.5f);
    add(ZoneDesc::Shape::Sphere, "Sphere", "A new sphere zone where the camera looks.");
    ui::sameLineIfFits(fs * 8.0f);
    add(ZoneDesc::Shape::Capsule, "Capsule", "A new upright capsule zone where the camera looks.");
    ui::sameLineIfFits(fs * 6.0f);
    gui::beginDisabled(!v.dirty);
    if (ui::button(nf::CodSave, "Save##zones", "Writes zones.json next to the game's scripts: the zones made here, and new places for a script's zones by name.")) saveZones();
    gui::endDisabled();
    if (!set->ids().empty() && gui::beginTable("##zones", 5, gui::TableFlags::RowBg | gui::TableFlags::ScrollY | gui::TableFlags::SizingStretchProp, glm::vec2(0.0f, gui::contentRegionAvail().y))) {
        gui::tableSetupScrollFreeze(0, 1);
        gui::tableSetupColumn("Zone", gui::TableColumnFlags::WidthStretch, 2.0f);
        gui::tableSetupColumn("Shape", gui::TableColumnFlags::WidthStretch, 1.0f);
        gui::tableSetupColumn("Made by", gui::TableColumnFlags::WidthStretch, 1.6f);
        gui::tableSetupColumn("Inside", gui::TableColumnFlags::WidthStretch, 0.8f);
        gui::tableSetupColumn("Entered", gui::TableColumnFlags::WidthStretch, 0.8f);
        gui::tableHeadersRow();
        for (int id : set->ids()) {
            const ZoneDesc* d = set->get(id);
            gui::tableNextRow();
            gui::pushId(id);
            gui::tableSetColumnIndex(0);
            const std::string label = d->name.empty() ? "zone #" + std::to_string(id) : d->name;
            if (ui::selectable(nf::CodSymbolRuler, (label + "##row").c_str(), id == v.picked, "Pick it: it shows in the scene and its size and place can be edited.")) v.picked = id;
            gui::tableSetColumnIndex(1);
            gui::textUnformatted(zoneShapeName(d->shape));
            gui::tableSetColumnIndex(2);
            const std::string src = scripts->zones().sourceOf(id);
            gui::textUnformatted(src.empty() ? "the editor" : src.c_str());
            gui::tableSetColumnIndex(3);
            gui::text("%zu", set->insideCount(id));
            gui::tableSetColumnIndex(4);
            gui::text("%llu", static_cast<unsigned long long>(scripts->zones().entered(id)));
            gui::popId();
        }
        gui::endTable();
    }
    gui::endChild();
    ui::splitNext();
    gui::beginChild("##zonespage", glm::vec2(0.0f, 0.0f));
    const ZoneDesc* cur = set->get(v.picked);
    if (!cur) {
        ui::emptyState(nf::CodSymbolRuler, "No zone yet", "A script makes one with zone.add{...}, or Box, Sphere and Capsule make one here.");
    } else {
        ZoneDesc d = *cur;
        bool changed = false;
        ui::heading(nf::CodSymbolRuler, d.name.empty() ? ("zone #" + std::to_string(v.picked)).c_str() : d.name.c_str());
        int shape = int(d.shape);
        if (ui::beginProps("##zoneProps")) {
            ui::prop("Shape", "Box, sphere or an upright capsule.");
            if (gui::combo("##zshape", &shape, kShapes, 3)) {
                d.shape = ZoneDesc::Shape(shape);
                changed = true;
            }
            ui::prop("Position", "The centre, in metres.");
            changed |= gui::dragFloat3("##zpos", &d.position.x, 0.05f);
            if (d.shape == ZoneDesc::Shape::Box) {
                ui::prop("Size", "Width, height and depth in metres, before the turn.");
                changed |= gui::dragFloat3("##zsize", &d.size.x, 0.05f, 0.05f, 1000.0f);
                float deg = d.yaw * 57.29578f;
                ui::prop("Turn", "Turned about the up axis.");
                if (gui::dragFloat("##zturn", &deg, 0.5f, -360.0f, 360.0f, "%.1f deg")) {
                    d.yaw = deg / 57.29578f;
                    changed = true;
                }
            } else {
                ui::prop("Radius", "In metres.");
                changed |= gui::dragFloat("##zradius", &d.radius, 0.02f, 0.05f, 500.0f);
                if (d.shape == ZoneDesc::Shape::Capsule) {
                    ui::prop("Height", "In metres.");
                    changed |= gui::dragFloat("##zheight", &d.height, 0.05f, 0.1f, 500.0f);
                }
            }
            char who[96];
            std::snprintf(who, sizeof who, "%s", d.who.c_str());
            const bool mine0 = scripts->zones().sourceOf(v.picked).empty();
            ui::prop("Counts", mine0 ? "Which kinds count: player, body, agent (space separated); empty is all." : "A script's zone keeps the filter its script gives it.");
            gui::beginDisabled(!mine0);
            if (gui::inputTextWithHint("##zcounts", "everything", who, sizeof who)) {
                d.who = who;
                changed = true;
            }
            gui::endDisabled();
            ui::endProps();
        }
        const bool mine = scripts->zones().sourceOf(v.picked).empty();
        if (changed) {
            d.radius = std::max(d.radius, 0.05f);
            if (scripts->zones().changeZone(v.picked, d)) v.dirty = true;
        }
        const auto in = set->inside(v.picked);
        const std::string inCount = std::to_string(in.size()) + (in.size() == 1 ? " thing" : " things");
        if (ui::section(nf::CodSymbolRuler, "Inside now", true, "What is in this zone right now.", inCount.c_str())) {
            if (in.empty()) gui::textDisabled("Nothing.");
            for (size_t i = 0; i < in.size() && i < 12; ++i) gui::bulletText("%s %u", in[i].first.c_str(), in[i].second);
            if (in.size() > 12) gui::textDisabled("and %zu more", in.size() - 12);
            ui::endSection();
        }
        if (mine) {
            gui::spacing();
            if (ui::button(nf::CodTrash, "Delete##zone", "Takes this zone away (it is saved gone with Save).")) {
                scripts->zones().removeZone(v.picked);
                v.picked = 0;
                v.dirty = true;
            }
        }
    }
    gui::endChild();
    ui::endSplit();
    gui::end();
}

// Every zone as lines in the scene view.
void EditorModule::zonesOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    if (!m_zonesView || !m_showZones || !m_zonesView->visible || !m_zonesView->showBoxes) return;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return;
    const ZoneSet& set = scripts->zones().set();
    for (int id : set.ids()) {
        const ZoneDesc* d = set.get(id);
        const bool busy = set.insideCount(id) > 0, picked = id == m_zonesView->picked;
        const uint32_t col = ui::colour(busy ? ui::Colour::Good : ui::Colour::Info, picked ? 1.0f : 0.6f);
        const float width = picked ? 2.5f : 1.5f;
        zoneLines(*d, [&](const glm::vec3& a, const glm::vec3& b) {
            glm::vec2 pa, pb;
            if (editor::projectSegment(viewProj, rect, a, b, pa, pb)) dl.addLine(glm::vec2(pa.x, pa.y), glm::vec2(pb.x, pb.y), col, width);
        });
        glm::vec2 at;
        if (picked && editor::projectPoint(viewProj, rect, d->position, at))
            dl.addText(glm::vec2(at.x + 6.0f, at.y - 8.0f), col, d->name.empty() ? "zone" : d->name.c_str());
    }
}

} // namespace kke
