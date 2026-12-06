// Credit: see khy/EditorShell.h.
// Joints in the scene (Kees 2026-12-06, coordinator: "show and select joints (nails, plaster) on a selected piece in the
// scene view"). Pick a breakable structure (a house, a shed) and every joint still holding it shows where it sits: a dot
// for a point joint (nail, screw, bracket, rebar), a square on the face for a surface joint (plaster, glue, mortar), in
// its type's colour. A click on a piece shows only that piece's joints; a click on a marker picks the joint, and the
// Inspector shows what it is, what holds it and the motion that undoes it. The joint types themselves are edited in
// Level > Joint types (EditorJointsUi.cpp); the joints come from khy::RigidBreakables (joints, jointAnchor).
#include "khy/modules/EditorModule.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/EditorView.h"
#include "khy/EditorWatch.h"
#include "khy/Gui.h"
#include "khy/Picking.h"
#include "khy/RigidBreakables.h"
#include "khy/ScriptBreakables.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using Kind = EditorModule::Item::Kind;

namespace {

// The breakable rows' ids (EditorWatchUi.cpp breakableRowId): a tag, the set's slot, the object.
constexpr uint32_t kBreakableTag = 0x40000000u;
bool breakableRow(uint32_t id) { return (id & 0xC0000000u) == kBreakableTag; }

// A type's colour: the same one in the scene and the Inspector, so a nail is always the same dot.
ui::Colour jointHue(const std::string& type) {
    if (type == "nail") return ui::Colour::Mist;
    if (type == "screw") return ui::Colour::Cyan;
    if (type == "bracket") return ui::Colour::Periwinkle;
    if (type == "rebar") return ui::Colour::Warn;
    if (type == "plaster") return ui::Colour::Lilac;
    if (type == "glue") return ui::Colour::Lime;
    if (type == "mortar") return ui::Colour::Orange;
    return ui::Colour::Neon; // a game's own type
}

std::string newtons(float n) {
    char b[32];
    if (n >= 10000.0f) std::snprintf(b, sizeof b, "%.1f kN", double(n / 1000.0f));
    else std::snprintf(b, sizeof b, "%.0f N", double(n));
    return b;
}

} // namespace

// The structure the selection is, and the set it lives in (a script's breakables: the ScriptModule's own, writable).
bool EditorModule::jointTarget(RigidBreakables*& rb, uint32_t& object) const {
    rb = nullptr;
    object = 0;
    if (!m_app || !m_hasSelection || m_selected.kind != Kind::Soft || !breakableRow(m_selected.id)) return false;
    auto* scripts = m_app->getModule<ScriptModule>();
    ScriptBreakables* own = scripts ? scripts->rigidBreakables() : nullptr;
    const uint32_t slot = (m_selected.id >> 24) & 0x3Fu;
    for (const editor::watch::Breakables& set : editor::watch::breakables())
        if (set.set && set.slot == slot && set.set == own) {
            rb = &own->rigid();
            object = m_selected.id & 0xFFFFFFu;
            return rb->has(object);
        }
    return false;
}

// After a click picked a structure: the piece under the click, so only its joints show (none: all of them).
void EditorModule::jointPartAt(float x, float y) {
    m_jointPart = UINT32_MAX;
    RigidBreakables* rb = nullptr;
    uint32_t object = 0;
    glm::mat4 view, proj;
    if (!jointTarget(rb, object) || !viewMatrices(view, proj)) return;
    auto* bodies = m_app->getModule<RigidBodyModule>();
    if (!bodies) return;
    const glm::vec2 local((x - m_sceneUi.x) / std::max(m_sceneUi.z, 1.0f), (y - m_sceneUi.y) / std::max(m_sceneUi.w, 1.0f));
    const Ray ray = screenToRay(local, glm::vec2(1.0f), view, proj);
    const RigidWorld::RayHit hit = bodies->world().raycast(ray.origin, ray.direction, 500.0f);
    if (hit.hit && rb->ownerOf(hit.body) == object) m_jointPart = rb->partOfBody(object, hit.body, hit.point);
}

void EditorModule::jointOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    RigidBreakables* rb = nullptr;
    uint32_t object = 0;
    if (!jointTarget(rb, object)) {
        m_pickedJoint = 0;
        return;
    }
    const std::vector<RigidBreakables::JointInfo> joints = rb->joints(object, m_jointPart);
    // Pictures and tests: KHY_EDITOR_JOINT=<n> picks the structure's n-th joint (from 1) once.
    static bool autoPicked = false;
    if (!autoPicked && !joints.empty())
        if (const char* want = dev::env("KHY_EDITOR_JOINT"); want && *want) {
            autoPicked = true;
            const size_t n = size_t(std::max(1, std::atoi(want)));
            if (n <= joints.size()) m_pickedJoint = joints[n - 1].id;
        }
    if (m_pickedJoint && std::none_of(joints.begin(), joints.end(), [&](const auto& j) { return j.id == m_pickedJoint; })) m_pickedJoint = 0;
    const float r = std::max(3.0f, gui::fontSize() * 0.28f);
    const glm::vec2 mouse = gui::mousePos();
    const RigidBreakables::JointInfo* under = nullptr;
    glm::vec2 underAt(0.0f);
    float best = r * 2.2f;
    for (const RigidBreakables::JointInfo& j : joints) {
        RigidBreakables::JointAnchor a;
        if (!rb->jointAnchor(j.id, a)) continue;
        glm::vec2 at;
        if (!editor::projectPoint(viewProj, rect, a.position, at)) continue;
        const bool picked = j.id == m_pickedJoint;
        const uint32_t hue = ui::colour(jointHue(j.type), picked ? 1.0f : 0.85f);
        if (j.surface) {
            // The face it covers, as a square on the face (its side from the area), its outline in the type's colour.
            const glm::vec3 n = glm::length(a.normal) > 0.5f ? glm::normalize(a.normal) : glm::vec3(0.0f, 1.0f, 0.0f);
            const glm::vec3 u = glm::normalize(std::abs(n.y) < 0.9f ? glm::cross(n, glm::vec3(0.0f, 1.0f, 0.0f)) : glm::cross(n, glm::vec3(1.0f, 0.0f, 0.0f)));
            const glm::vec3 v = glm::cross(n, u);
            const float half = 0.5f * std::clamp(std::sqrt(std::max(a.area, 0.0f)), 0.05f, 1.2f);
            glm::vec2 c[4];
            bool shown = true;
            const glm::vec3 corners[4] = { a.position + (u + v) * half, a.position + (u - v) * half, a.position - (u + v) * half, a.position - (u - v) * half };
            for (int i = 0; i < 4 && shown; ++i) shown = editor::projectPoint(viewProj, rect, corners[i], c[i]);
            if (shown) {
                dl.addQuadFilled(c[0], c[1], c[2], c[3], ui::colour(jointHue(j.type), picked ? 0.35f : 0.18f));
                dl.addQuad(c[0], c[1], c[2], c[3], hue, picked ? 2.5f : 1.5f);
            }
            dl.addRectFilled(at - glm::vec2(r * 0.8f), at + glm::vec2(r * 0.8f), hue);
        } else {
            dl.addCircleFilled(at, r, hue);
            dl.addCircle(at, r + 1.0f, ui::colour(ui::Colour::Night, 0.9f), 0, 1.5f);
        }
        if (picked) dl.addCircle(at, r * 2.0f, ui::colour(ui::Colour::Orange), 0, 2.0f);
        const float d = glm::length(at - mouse);
        if (d < best) {
            best = d;
            under = &j;
            underAt = at;
        }
    }
    if (!under) return;
    // Over a marker: it is a handle (the click picks the joint, not what lies behind it), with a tip that says what it is.
    m_overHandle = true;
    dl.addCircle(underAt, r * 1.8f, ui::colour(ui::Colour::Neon), 0, 1.5f);
    const JointType* type = rb->jointTypes().find(under->type);
    std::string tip = under->type + (under->count != 1.0f ? " x" + std::to_string(int(std::lround(under->count))) : std::string()) +
                      ": holds " + (under->surface ? "a face" : "parts " + std::to_string(under->partA + 1) + " and " + std::to_string(under->partB + 1));
    if (type) tip += "\nUndo: " + type->undo + (type->tool.empty() ? std::string() : " (" + type->tool + ")");
    tip += "\nClick to pick it.";
    gui::setTooltip("%s", tip.c_str());
    if (m_click && glm::length(*m_click - underAt) < r * 2.2f) {
        m_pickedJoint = under->id;
        m_click.reset(); // the structure stays picked
    }
}

void EditorModule::jointInspector() {
    RigidBreakables* rb = nullptr;
    uint32_t object = 0;
    if (!jointTarget(rb, object)) return;
    const std::vector<RigidBreakables::JointInfo> all = rb->joints(object);
    char summary[48];
    std::snprintf(summary, sizeof summary, "%zu holding", all.size());
    if (!ui::section(tb::Link, "Joints", true,
                     "What ties its parts together (nails, screws, plaster...), each shown where it sits in the scene: a dot for a "
                     "nail or screw, a square on the face for plaster or glue. Click a piece in the scene to see only its joints, "
                     "click a marker or a row to pick one. The types are edited in Level > Joint types.",
                     summary))
        return;
    if (all.empty()) {
        ui::emptyState(tb::Link, "No joints",
                       "A script ties parts with breakable.joint{type = \"nail\", a = 1, b = 2, pos = Vec(...)}; they show here and in "
                       "the scene.");
        ui::endSection();
        return;
    }
    if (m_jointPart != UINT32_MAX) {
        gui::textDisabled("Showing part %u's joints in the scene.", m_jointPart + 1);
        gui::sameLine();
        if (ui::button(tb::Eye, "Show all", "Show every joint of the structure in the scene again, not only this part's.")) m_jointPart = UINT32_MAX;
    }
    // One row per joint: its type in its colour, what it ties, how much it holds. A click picks it (and its marker).
    const size_t shown = std::min<size_t>(all.size(), 200);
    if (gui::beginTable("##joints", 3, gui::TableFlags::SizingStretchProp | gui::TableFlags::RowBg)) {
        gui::tableSetupColumn("##type", gui::TableColumnFlags::WidthStretch, 1.0f);
        gui::tableSetupColumn("##ties", gui::TableColumnFlags::WidthStretch, 1.0f);
        gui::tableSetupColumn("##holds", gui::TableColumnFlags::WidthStretch, 1.2f);
        for (size_t i = 0; i < shown; ++i) {
            const RigidBreakables::JointInfo& j = all[i];
            if (m_jointPart != UINT32_MAX && j.partA != m_jointPart && j.partB != m_jointPart) continue;
            gui::pushId(int(i));
            gui::tableNextRow();
            gui::tableNextColumn();
            gui::pushStyleColor(gui::StyleColor::Text, gui::toVec4(ui::colour(jointHue(j.type))));
            std::string name = j.type + (j.count != 1.0f ? " x" + std::to_string(int(std::lround(j.count))) : std::string());
            if (gui::selectable(name.c_str(), j.id == m_pickedJoint, gui::SelectableFlags::SpanAllColumns)) m_pickedJoint = j.id;
            gui::popStyleColor();
            gui::tableNextColumn();
            gui::text("parts %u + %u", j.partA + 1, j.partB + 1);
            gui::tableNextColumn();
            gui::textUnformatted((newtons(j.pull) + " pull").c_str());
            gui::popId();
        }
        gui::endTable();
    }
    if (shown < all.size()) gui::textDisabled("and %zu more (the first 200 are listed)", all.size() - shown);
    // The picked one: everything about it, and the two ways to let it go.
    RigidBreakables::JointInfo j;
    if (m_pickedJoint && rb->joint(m_pickedJoint, j)) {
        const JointType* type = rb->jointTypes().find(j.type);
        gui::separator();
        gui::text("%s, %s joint", j.type.c_str(), j.surface ? "surface" : "point");
        gui::textDisabled("Ties parts %u and %u%s.", j.partA + 1, j.partB + 1,
                          j.count != 1.0f ? (", " + std::to_string(int(std::lround(j.count))) + " of them").c_str() : "");
        gui::textDisabled("Holds %s against a pull, %s against sliding.", newtons(j.pull).c_str(), newtons(j.shear).c_str());
        RigidBreakables::JointAnchor a;
        if (rb->jointAnchor(j.id, a)) gui::textDisabled("At %.2f, %.2f, %.2f m.", double(a.position.x), double(a.position.y), double(a.position.z));
        const std::string motion = type ? type->undo : std::string("pull");
        const std::string how = "Lets it go the way the game does: the " + motion + " motion" +
                                (type && !type->tool.empty() ? " (" + type->tool + ")" : std::string()) + ". The parts fall if nothing else holds them.";
        if (ui::button(tb::Hammer, ("Undo (" + motion + ")").c_str(), how.c_str())) {
            rb->unjoint(j.id, motion);
            m_pickedJoint = 0;
        }
        gui::sameLine();
        if (ui::button(tb::Trash, "Remove", "Takes the joint away at once, whatever the motion (it says \"removed\" to the game). Not saved: the "
                                            "game's script makes its joints when it builds the structure.")) {
            rb->removeJoint(j.id);
            m_pickedJoint = 0;
        }
    }
    ui::endSection();
}

} // namespace khy
