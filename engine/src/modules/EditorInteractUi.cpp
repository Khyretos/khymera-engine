// Interactions in the editor (task 158-6, docs/EDITOR.md "Interactions").
//
// Kees: "per asset: tags (interactable, pickup, inventory item, garbage,
// sittable), a sit area, use zones, grab points with a hand shape and a ghost
// hand to preview the wrap; any shape works on any object." The inspector's
// Interactions section edits the picked model's asset entry in the game's
// interactions.json (khy/Interactions.h): every copy of that asset shares it.
// A shape picked there is what the gizmo moves; the scene view draws the
// shapes of the picked model, a grab point as a ghost hand closing round it.
#include "khy/Parse.h"
#include "khy/modules/EditorModule.h"

#include "khy/AnimRig.h"
#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/EditorView.h"
#include "khy/Interactions.h"
#include "khy/Log.h"
#include "khy/Picking.h"
#include "khy/Prefab.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ScriptModule.h"

#include "khy/Gui.h"


#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using Kind = EditorModule::Item::Kind;

namespace {

// Where a shape's frame hangs: the thing itself, or for a slot (G135) the bone it rides on, as the body stands now
// (slots.where's frame), so the overlay and the gizmo show a hip slot on the hip.
glm::mat4 shapeParent(ModelModule& models, uint32_t instance, const interact::Shape& s) {
    const glm::mat4 at = models.transform(instance);
    if (s.kind != interact::ShapeKind::Slot) return at;
    const ModelData* rig = models.model(models.instanceModel(instance));
    const int b = rig ? boneOfKey(*rig, s.bone) : -1;
    if (b < 0) return at;
    const std::vector<glm::mat4> bones = models.boneWorld(instance);
    return size_t(b) < bones.size() ? at * bones[size_t(b)] : at;
}

// A field being dragged changes the entry every frame; one undo step for the whole drag.
struct PendingEdit {
    bool active = false;
    std::string key;
    interact::Entry before;
};
PendingEdit g_pending;

constexpr float kPi = 3.14159265f;

ui::Icon kindIcon(interact::ShapeKind k) {
    switch (k) {
    case interact::ShapeKind::Grab: return tb::GripVertical;
    case interact::ShapeKind::Sit: return tb::Square;
    case interact::ShapeKind::Body: return tb::Shield;
    default: return tb::User;
    }
}

ui::Colour kindColour(interact::ShapeKind k) {
    switch (k) {
    case interact::ShapeKind::Grab: return ui::Colour::Orange;
    case interact::ShapeKind::Sit: return ui::Colour::Good;
    case interact::ShapeKind::Body: return ui::Colour::Warn;
    default: return ui::Colour::Cyan;
    }
}

const char* kindWhy(interact::ShapeKind k) {
    switch (k) {
    case interact::ShapeKind::Grab:
        return "Where a hand holds it, and how (the hand shape). Its centre sits on the handle's axis; the palm comes from the +z side. "
               "player.hold uses the first one; Lua: interact.points(inst, \"grab\").";
    case interact::ShapeKind::Sit:
        return "Where a body sits: a box, or a plane when its height is 0 (a seat, a bench, a crate's top). The sitter faces +z. "
               "Lua: interact.inside(inst, \"seat\", pos).";
    case interact::ShapeKind::Body:
        return "Its collider: a solid box the physics keeps where each copy stands, so it stops the player and things hit it. "
               "Moves with the copy. No code needed.";
    default:
        return "Where to stand to use it: a door's handle side, a lever's front, a chest's lid side. The user faces +z. "
               "Lua: interact.inside(inst, \"front\", pos).";
    }
}

const char* handLabel(interact::Hand h) {
    switch (h) {
    case interact::Hand::Pinch: return "Pinch";
    case interact::Hand::TwoHands: return "Two hands on the sides";
    case interact::Hand::ByLeg: return "By the leg";
    case interact::Hand::ByHandle: return "By the handle (hooked)";
    case interact::Hand::Trigger: return "Trigger finger (gun)";
    default: return "Power grip";
    }
}

const char* handsLabel(interact::Hands h) {
    switch (h) {
    case interact::Hands::Right: return "Right hand";
    case interact::Hands::Left: return "Left hand";
    case interact::Hands::Both: return "Both hands";
    default: return "Either hand";
    }
}

// The picked model's bounds in its own space (from its world box: right for models turned about up).
bool localBounds(ModelModule& models, uint32_t inst, glm::vec3& lo, glm::vec3& hi) {
    glm::vec3 wlo, whi;
    if (!models.instanceBounds(inst, wlo, whi)) return false;
    const glm::mat4 inv = glm::inverse(models.transform(inst));
    lo = glm::vec3(1e9f);
    hi = glm::vec3(-1e9f);
    for (int c = 0; c < 8; ++c) {
        const glm::vec3 p((c & 1) ? whi.x : wlo.x, (c & 2) ? whi.y : wlo.y, (c & 4) ? whi.z : wlo.z);
        const glm::vec3 q(inv * glm::vec4(p, 1.0f));
        lo = glm::min(lo, q);
        hi = glm::max(hi, q);
    }
    return true;
}

// Lines in 3D, drawn projected; a segment with an end behind the camera is left out.
struct Pen {
    gui::DrawList dl;
    const glm::mat4& viewProj;
    const glm::vec4& rect;
    void line(const glm::vec3& a, const glm::vec3& b, uint32_t col, float width) const {
        glm::vec2 pa, pb;
        if (editor::projectPoint(viewProj, rect, a, pa) && editor::projectPoint(viewProj, rect, b, pb))
            dl.addLine(glm::vec2(pa.x, pa.y), glm::vec2(pb.x, pb.y), col, width);
    }
    void strip(const std::vector<glm::vec3>& pts, uint32_t col, float width) const {
        for (size_t i = 1; i < pts.size(); ++i) line(pts[i - 1], pts[i], col, width);
    }
};

// A box (or a plane when half.y is 0) in a shape's frame.
void drawBox(const Pen& pen, const glm::mat4& frame, const glm::vec3& half, uint32_t col, float width) {
    auto at = [&](float x, float y, float z) { return glm::vec3(frame * glm::vec4(x * half.x, y * half.y, z * half.z, 1.0f)); };
    const float ys[2] = { -1.0f, 1.0f };
    const int layers = half.y > 0.0f ? 2 : 1;
    for (int l = 0; l < layers; ++l) {
        const float y = layers == 1 ? 0.0f : ys[l];
        pen.line(at(-1, y, -1), at(1, y, -1), col, width);
        pen.line(at(1, y, -1), at(1, y, 1), col, width);
        pen.line(at(1, y, 1), at(-1, y, 1), col, width);
        pen.line(at(-1, y, 1), at(-1, y, -1), col, width);
    }
    if (layers == 2)
        for (int c = 0; c < 4; ++c) pen.line(at((c & 1) ? 1 : -1, -1, (c & 2) ? 1 : -1), at((c & 1) ? 1 : -1, 1, (c & 2) ? 1 : -1), col, width);
    // Which way it faces (+z): an arrow from the middle of the front edge.
    const glm::vec3 front = at(0, 0, 1);
    const glm::vec3 fwd = glm::vec3(frame[2]);
    const float len = std::max(0.15f, half.z * 0.6f);
    const glm::vec3 tip = front + (glm::dot(fwd, fwd) > 1e-12f ? glm::normalize(fwd) : glm::vec3(0, 0, 1)) * len;
    pen.line(front, tip, col, width);
}

// The ghost hand: a palm and fingers closing round the grab point's axis
// (y) from the +z side, as far as the hand shape curls them. Sizes are an
// adult's hand: palm 9 cm long and 8 cm wide, fingers 8.5 cm.
void drawHand(const Pen& pen, const glm::mat4& frame, const interact::Shape& s, uint32_t col, float width,
              const std::vector<interact::GripBlock>& blocks = {}) {
    const interact::HandLook look = interact::handLook(s.hand);
    auto P = [&](const glm::vec3& v) { return glm::vec3(frame * glm::vec4(v, 1.0f)); };
    const float skin = 0.012f; // the middle of a finger lies this far off the surface
    if (look.mirrored) {
        // Two hands flat on the sides (x = +-half.x), fingers up, palms facing in.
        for (float side : { -1.0f, 1.0f }) {
            const float x = side * (std::max(s.halfSize.x, 0.02f) + skin * 0.5f);
            std::vector<glm::vec3> palm = { { x, -0.09f, -0.04f }, { x, -0.09f, 0.04f }, { x, 0.0f, 0.045f }, { x, 0.0f, -0.045f }, { x, -0.09f, -0.04f } };
            for (glm::vec3& p : palm) p = P(p);
            pen.strip(palm, col, width);
            for (int f = 0; f < 4; ++f) {
                const float z = -0.033f + 0.022f * float(f);
                const float lean = side * -0.012f * look.curl; // the finger tips press a little in
                pen.line(P({ x, 0.0f, z }), P({ x + lean, 0.08f - 0.006f * float(std::abs(f - 1)), z }), col, width);
            }
            pen.line(P({ x, -0.06f, 0.045f }), P({ x + side * -0.01f, -0.02f, 0.085f }), col, width); // the thumb, out to the front
        }
        return;
    }
    const float mirror = s.hands == interact::Hands::Left ? -1.0f : 1.0f; // a left hand wraps the other way
    const float R = std::max(s.halfSize.x, 0.006f) + skin;
    if (look.fingers <= 1) {
        // Pinch: thumb and index meet on the +z side.
        const glm::vec3 tip = P({ 0.0f, 0.0f, R });
        pen.line(P({ mirror * -0.07f, 0.03f, R + 0.05f }), P({ mirror * -0.025f, 0.012f, R + 0.02f }), col, width);
        pen.line(P({ mirror * -0.025f, 0.012f, R + 0.02f }), tip, col, width);
        pen.line(P({ mirror * -0.07f, -0.03f, R + 0.05f }), P({ mirror * -0.025f, -0.012f, R + 0.015f }), col, width);
        pen.line(P({ mirror * -0.025f, -0.012f, R + 0.015f }), tip, col, width);
        pen.line(P({ mirror * -0.07f, 0.03f, R + 0.05f }), P({ mirror * -0.16f, 0.0f, R + 0.07f }), col, width); // to the wrist
        pen.line(P({ mirror * -0.07f, -0.03f, R + 0.05f }), P({ mirror * -0.16f, 0.0f, R + 0.07f }), col, width);
        return;
    }
    // The palm lies on the +z side, from the wrist (at -x) to the knuckles (at the axis' +z point).
    const float span = 0.04f;
    std::vector<glm::vec3> palm = { P({ mirror * -0.09f, -span, R }), P({ 0.0f, -span, R }), P({ 0.0f, span, R }), P({ mirror * -0.09f, span, R }),
                                    P({ mirror * -0.09f, -span, R }) };
    pen.strip(palm, col, width);
    // Four fingers from the knuckles, wrapping round the axis as far as the curl (and their length) allows, stopping on a grip block.
    for (int f = 0; f < look.fingers; ++f) {
        std::vector<glm::vec3> pts = interact::ghostFinger(s, f, blocks);
        for (glm::vec3& p : pts) p = P(p);
        pen.strip(pts, col, width);
    }
    // The thumb: from the palm's top edge near the wrist, round the other way when it wraps.
    if (look.thumbWraps) {
        std::vector<glm::vec3> pts = interact::ghostFinger(s, -1, blocks);
        for (glm::vec3& p : pts) p = P(p);
        pen.strip(pts, col, width);
    } else {
        pen.line(P({ mirror * -0.06f, span, R }), P({ mirror * -0.02f, span + 0.035f, R + 0.02f }), col, width); // free, beside the hand
    }
}
} // namespace

// ---------------------------------------------------------------- the gizmo on a shape

namespace {
// "block:2" -> 2 (the third grip block); -1 when the name is a shape's.
int blockIndexOf(const std::string& name) {
    if (name.rfind("block:", 0) != 0) return -1;
    const std::string n = name.substr(6);
    return !n.empty() && std::all_of(n.begin(), n.end(), [](char c) { return c >= '0' && c <= '9'; }) ? khy::toInt(n.c_str()) : -1;
}
} // namespace

std::string EditorModule::colliderPartAt(uint32_t instance, const Ray& ray, std::string* first) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (first) first->clear();
    const interact::Entry* e = scripts && models ? scripts->interactionsOf(instance) : nullptr;
    if (!e) return {};
    const glm::mat4 at = models->transform(instance);
    std::string hit;
    float nearest = FLT_MAX;
    for (const interact::Shape& sh : e->shapes) {
        if (sh.kind != interact::ShapeKind::Body) continue;
        if (first && first->empty()) *first = sh.name;
        // The click's ray in the part's own space (its box is -half..half there), the hit back in the world for its distance.
        const glm::mat4 world = interact::shapeWorld(at, sh), toLocal = glm::inverse(world);
        const Ray local{ glm::vec3(toLocal * glm::vec4(ray.origin, 1.0f)), glm::vec3(toLocal * glm::vec4(ray.direction, 0.0f)) };
        const float t = rayAabb(local, -sh.halfSize, sh.halfSize);
        if (t < 0.0f) continue;
        const float d = glm::distance(ray.origin, glm::vec3(world * glm::vec4(local.at(t), 1.0f)));
        if (d < nearest) {
            nearest = d;
            hit = sh.name;
        }
    }
    return hit;
}

bool EditorModule::editColliders(uint32_t instance, const Ray* ray) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!scripts || !models || !models->instanceModel(instance)) return false;
    if (!m_hasSelection || m_selected.kind != Kind::Model || m_selected.id != instance) pickModelItem(instance);
    m_alsoPicked.clear();
    m_showInspector = true;
    ui::reveal("Physics"); // the section opens, scrolls into view and is outlined
    std::string first;
    const Ray none{ glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f) }; // no click: only its first part's name is asked for
    const std::string hit = colliderPartAt(instance, ray ? *ray : none, &first);
    if (first.empty()) {
        m_interShape.clear();
        m_status = m_selected.label + " is not solid yet: Inspector > Physics > Make it solid (Box, Convex or Exact). Then double-click it again "
                                      "to edit its colliders.";
        m_statusUntil = float(gui::time()) + 10.0f;
        return false;
    }
    const std::string part = ray && !hit.empty() ? hit : first;
    pickInteractShape(part);
    m_status = "Editing the colliders of " + m_selected.label + ": " + part +
               " picked. Drag its handles (W moves, E turns, R sizes); Inspector > Physics has its shape and numbers, + Box adds a part. "
               "Ctrl+Z takes a change back.";
    m_statusUntil = float(gui::time()) + 10.0f;
    return true;
}

bool EditorModule::pickInteractShape(const std::string& shape) {
    m_interShape = shape;
    m_interShapeOf = m_hasSelection ? m_selected.id : 0;
    if (!shape.empty()) m_prefabPart.clear();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const interact::Entry* e = scripts && m_hasSelection && m_selected.kind == Kind::Model ? scripts->interactionsOf(m_selected.id) : nullptr;
    if (const int b = blockIndexOf(shape); b >= 0) return e && size_t(b) < e->gripBlocks.size();
    frameSmallGrip(shape);
    return e && e->find(shape) >= 0;
}

void EditorModule::frameSmallGrip(const std::string& shape) {
    // b41 mouse test: at the default camera the ghost hand on a knife or a pistol was a few pixels.
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (shape.empty() || !scripts || !models || !m_hasSelection || m_selected.kind != Kind::Model) return;
    const interact::Entry* e = scripts->interactionsOf(m_selected.id);
    const int i = e ? e->find(shape) : -1;
    if (i < 0 || e->shapes[size_t(i)].kind != interact::ShapeKind::Grab) return;
    glm::vec3 lo(0.0f), hi(0.0f);
    models->instanceBounds(m_selected.id, lo, hi);
    const glm::vec3 size = hi - lo;
    if (std::max(size.x, std::max(size.y, size.z)) < 0.6f) frameSelection();
}

bool EditorModule::gizmoInteractShape(uint32_t instance, GizmoTarget& out) {
    if (m_interShape.empty() || m_interShapeOf != instance) return false;
    if (studioBoneGizmo(instance, out)) return true; // a body part the Studio is posing (EditorStudioUi.cpp)
    auto* scripts = m_app->getModule<ScriptModule>();
    auto* models = m_app->getModule<ModelModule>();
    if (!scripts || !models) return false;
    std::string key;
    const interact::Entry* e = scripts->interactionsOf(instance, &key);
    if (const int b = blockIndexOf(m_interShape); b >= 0) {
        // A grip block: moved and sized, never turned (it is a box in the item's own axes). The handles' scale is its half size.
        if (!e || size_t(b) >= e->gripBlocks.size()) return false;
        const interact::GripBlock& blk = e->gripBlocks[size_t(b)];
        out.matrix = models->transform(instance) * glm::translate(glm::mat4(1.0f), blk.centre) * glm::scale(glm::mat4(1.0f), blk.half);
        out.allowed = gui::gizmo::Translate | gui::gizmo::Scale;
        out.fallback = gui::gizmo::Translate;
        out.label = key + ": move grip block " + std::to_string(b + 1);
        out.set = [this, instance, key, b](const glm::mat4& world) {
            auto* s = m_app->getModule<ScriptModule>();
            auto* m = m_app->getModule<ModelModule>();
            const interact::Entry* cur = s ? s->interactions().get(key) : nullptr;
            if (!m || !cur || size_t(b) >= cur->gripBlocks.size()) return;
            interact::Entry next = *cur;
            const glm::mat4 local = glm::inverse(m->transform(instance)) * world;
            next.gripBlocks[size_t(b)].centre = glm::vec3(local[3]);
            next.gripBlocks[size_t(b)].half = glm::max(glm::vec3(glm::length(glm::vec3(local[0])), glm::length(glm::vec3(local[1])), glm::length(glm::vec3(local[2]))), glm::vec3(0.002f));
            s->interactions().put(key, next);
            m_interactDirty = true;
        };
        return true;
    }
    const int index = e ? e->find(m_interShape) : -1;
    if (index < 0) return false;
    if (e->shapes[size_t(index)].kind == interact::ShapeKind::Grab && studioHeldGizmo(instance, m_interShape, out)) return true;
    const bool collider = e->shapes[size_t(index)].kind == interact::ShapeKind::Body;
    out.matrix = interact::shapeWorld(shapeParent(*models, instance, e->shapes[size_t(index)]), e->shapes[size_t(index)]);
    // A collider is sized by the handles too (Kees 19 Dec: "simple boxes that I drag onto it"): the scale handles are its
    // half size, as a grip block's.
    if (collider) out.matrix = out.matrix * glm::scale(glm::mat4(1.0f), glm::max(e->shapes[size_t(index)].halfSize, glm::vec3(0.002f)));
    out.allowed = gui::gizmo::Translate | gui::gizmo::Rotate | (collider ? unsigned(gui::gizmo::Scale) : 0u);
    out.fallback = gui::gizmo::Translate;
    out.label = key + ": move " + m_interShape;
    const std::string shape = m_interShape;
    out.set = [this, instance, key, shape](const glm::mat4& world) {
        auto* s = m_app->getModule<ScriptModule>();
        auto* m = m_app->getModule<ModelModule>();
        const interact::Entry* cur = s ? s->interactions().get(key) : nullptr;
        const int i = cur ? cur->find(shape) : -1;
        if (!m || i < 0) return;
        interact::Entry next = *cur;
        interact::Shape& sh = next.shapes[size_t(i)];
        glm::mat4 local = glm::inverse(shapeParent(*m, instance, sh)) * world; // a slot: in its bone's space
        sh.position = glm::vec3(local[3]);
        glm::vec3 lens(1.0f);
        for (int c = 0; c < 3; ++c) {
            const float len = glm::length(glm::vec3(local[c]));
            lens[c] = len;
            if (len > 1e-6f) local[c] = glm::vec4(glm::vec3(local[c]) / len, 0.0f);
        }
        if (sh.kind == interact::ShapeKind::Body) sh.halfSize = glm::max(lens, glm::vec3(0.002f)); // the handles' scale is its half size
        // Shape::local turns by yaw, then pitch, then roll (as a prefab part): read the three back.
        const glm::vec3 fwd(local[2]);
        sh.rotationDegrees = glm::degrees(glm::vec3(std::asin(std::clamp(-fwd.y, -1.0f, 1.0f)), std::atan2(fwd.x, fwd.z), std::atan2(local[0].y, local[1].y)));
        s->interactions().put(key, next);
        m_interactDirty = true;
    };
    return true;
}

namespace {
// A collider as a wireframe in the scene view (Kees 19 Dec: "see the bounding boxes"): a box, a sphere's three rings,
// a capsule's rings and sides, or the model's own triangles for the convex and exact forms (its box past 6000 of them).
void drawCollider(const Pen& pen, const glm::mat4& copy, const glm::mat4& frame, const interact::Shape& s, const ModelData* data, uint32_t col, float width) {
    auto ring = [&](const glm::mat4& f, float r, int axis) {
        std::vector<glm::vec3> pts;
        for (int i = 0; i <= 32; ++i) {
            const float a = float(i) / 32.0f * 2.0f * kPi;
            glm::vec3 p(0.0f);
            p[(axis + 1) % 3] = std::cos(a) * r;
            p[(axis + 2) % 3] = std::sin(a) * r;
            pts.push_back(glm::vec3(f * glm::vec4(p, 1.0f)));
        }
        pen.strip(pts, col, width);
    };
    switch (s.bodyForm) {
    case interact::BodyForm::Sphere: {
        const float r = std::max({ s.halfSize.x, s.halfSize.y, s.halfSize.z });
        for (int axis = 0; axis < 3; ++axis) ring(frame, r, axis);
        return;
    }
    case interact::BodyForm::Capsule: {
        const float r = std::max(s.halfSize.x, s.halfSize.z), h = std::max(0.0f, s.halfSize.y - r);
        for (const float y : { -h, h }) ring(frame * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, y, 0.0f)), r, 1);
        for (const glm::vec3 side : { glm::vec3(r, 0, 0), glm::vec3(-r, 0, 0), glm::vec3(0, 0, r), glm::vec3(0, 0, -r) })
            pen.line(glm::vec3(frame * glm::vec4(side - glm::vec3(0.0f, h, 0.0f), 1.0f)), glm::vec3(frame * glm::vec4(side + glm::vec3(0.0f, h, 0.0f), 1.0f)), col, width);
        ring(frame, r, 0); // the ends' roundness, seen from the side
        ring(frame, r, 2);
        return;
    }
    case interact::BodyForm::Convex:
    case interact::BodyForm::Exact: {
        size_t triangles = 0;
        if (data)
            for (const ModelMesh& m : data->meshes) triangles += m.indices.size() / 3;
        if (data && triangles > 0 && triangles <= 6000) {
            for (const ModelMesh& m : data->meshes)
                for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
                    const glm::vec3 a(copy * glm::vec4(m.vertices[m.indices[i]].position, 1.0f));
                    const glm::vec3 b(copy * glm::vec4(m.vertices[m.indices[i + 1]].position, 1.0f));
                    const glm::vec3 c(copy * glm::vec4(m.vertices[m.indices[i + 2]].position, 1.0f));
                    pen.line(a, b, col, width * 0.6f);
                    pen.line(b, c, col, width * 0.6f);
                    pen.line(c, a, col, width * 0.6f);
                }
            return;
        }
        if (data) {
            const glm::vec3 lo = data->boundsMin, hi = data->boundsMax;
            drawBox(pen, copy * glm::translate(glm::mat4(1.0f), (lo + hi) * 0.5f), (hi - lo) * 0.5f, col, width);
            return;
        }
        break;
    }
    default:
        break;
    }
    drawBox(pen, frame, s.halfSize, col, width);
}
} // namespace

// ---------------------------------------------------------------- the shapes in the scene view

void EditorModule::interactOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    if (!m_hasSelection || m_selected.kind != Kind::Model) return;
    auto* scripts = m_app->getModule<ScriptModule>();
    auto* models = m_app->getModule<ModelModule>();
    const interact::Entry* e = scripts && models ? scripts->interactionsOf(m_selected.id) : nullptr;
    if (!e || (e->shapes.empty() && e->gripBlocks.empty())) return;
    const glm::mat4 at = models->transform(m_selected.id);
    const Pen pen{ dl, viewProj, rect };
    const float fs = gui::fontSize();
    for (size_t bi = 0; bi < e->gripBlocks.size(); ++bi) { // the blocks the fingers stop on
        const interact::GripBlock& b = e->gripBlocks[bi];
        const bool picked = m_interShapeOf == m_selected.id && m_interShape == "block:" + std::to_string(bi);
        drawBox(pen, at * glm::translate(glm::mat4(1.0f), b.centre), b.half, ui::srgb(0.95f, 0.85f, 0.75f, picked ? 1.0f : 0.8f), picked ? 2.5f : 1.5f);
    }
    for (const interact::Shape& s : e->shapes) {
        if (s.name.rfind(interact::kBoneRotationPrefix, 0) == 0) continue; // a bone rotation: the Studio's handles show it
        const glm::mat4 frame = interact::shapeWorld(s.kind == interact::ShapeKind::Slot ? shapeParent(*models, m_selected.id, s) : at, s);
        const bool picked = s.name == m_interShape && m_interShapeOf == m_selected.id;
        const uint32_t col = ui::colour(kindColour(s.kind), picked ? 1.0f : 0.7f);
        const float w = picked ? 2.5f : 1.5f;
        if (s.kind == interact::ShapeKind::Grab && studioHolds(m_selected.id)) {
            // Held by the Studio's copy (Place it in the hand): no ghost hand, the real hand is there. The grab point is the
            // palm socket now: a small marker with its axes (x red across the palm, y green along the grip, z blue out of it).
            const glm::vec3 o(frame[3]);
            const float l = 0.09f; // bigger than the hand's width, so it reads at a glance (BUILD 9 Dec 21:37)
            pen.line(o, glm::vec3(frame * glm::vec4(l, 0, 0, 1)), ui::srgb(0.89f, 0.29f, 0.26f, 1.0f), 4.0f);
            pen.line(o, glm::vec3(frame * glm::vec4(0, l, 0, 1)), ui::srgb(0.38f, 0.77f, 0.34f, 1.0f), 4.0f);
            pen.line(o, glm::vec3(frame * glm::vec4(0, 0, l, 1)), ui::srgb(0.27f, 0.53f, 0.94f, 1.0f), 4.0f);
            glm::vec2 c;
            if (editor::projectPoint(viewProj, rect, o, c)) {
                dl.addCircleFilled(glm::vec2(c.x, c.y), fs * 0.45f, ui::srgb(1.0f, 0.62f, 0.15f, 0.95f));
                dl.addText(glm::vec2(c.x + fs * 0.6f, c.y - fs * 0.5f), ui::srgb(1.0f, 0.62f, 0.15f, 1.0f), "palm");
            }
            continue;
        }
        if (s.kind == interact::ShapeKind::Grab) {
            drawHand(pen, frame, s, ui::srgb(0.95f, 0.85f, 0.75f, picked ? 0.95f : 0.65f), w, e->gripBlocks);
            // The handle the hand holds: its axis, as long as the shape.
            pen.line(glm::vec3(frame * glm::vec4(0, -s.halfSize.y, 0, 1)), glm::vec3(frame * glm::vec4(0, s.halfSize.y, 0, 1)), col, w);
        } else if (s.kind == interact::ShapeKind::Body) {
            drawCollider(pen, at, frame, s, models->model(models->instanceModel(m_selected.id)), col, w);
        } else {
            drawBox(pen, frame, s.halfSize, col, w);
        }
        glm::vec2 c;
        if (editor::projectPoint(viewProj, rect, glm::vec3(frame[3]), c)) {
            dl.addCircleFilled(glm::vec2(c.x, c.y), fs * 0.22f, col);
            dl.addText(glm::vec2(c.x + fs * 0.4f, c.y + fs * 0.1f), col, s.name.c_str());
        }
    }
}

// ---------------------------------------------------------------- tags, every copy or only this one (task 158-10)

bool EditorModule::putTags(uint32_t instance, bool thisCopy, const std::vector<std::string>* tags, std::string* why) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return false;
    std::string key;
    if (thisCopy) {
        const std::string copy = scripts->copyKey(instance);
        if (copy.empty()) {
            if (why) *why = "this copy has no key to file its own tags under (neither a generator nor a script placed it)";
            return false;
        }
        key = "copy:" + copy;
    } else {
        scripts->interactionsOf(instance, &key);
        if (key.empty()) {
            if (why) *why = "its file is in neither a pack nor the game's folder";
            return false;
        }
    }
    interact::Table& table = scripts->interactions();
    const interact::Entry* found = table.get(key);
    const interact::Entry before = found ? *found : interact::Entry{};
    interact::Entry after = before;
    if (thisCopy) after = tags ? interact::ownTagsEntry(*tags) : interact::Entry{}; // none: follows its asset again
    else after.tags = tags ? *tags : std::vector<std::string>{};
    auto apply = [this, key](const interact::Entry& e) {
        if (auto* s = m_app->getModule<ScriptModule>()) {
            s->interactions().put(key, e);
            m_interactDirty = true;
        }
    };
    apply(after);
    m_undo.push({ key + ": tags", [apply, before] { apply(before); }, [apply, after] { apply(after); } });
    return true;
}

// ---------------------------------------------------------------- the inspector's Interactions section

// ---------------------------------------------------------------- Physics: make a model solid (Kees 19 Dec 16:24 NL)
//
// "I click on the thing, I go to the inspector for the properties and be like, make it physical, and then make like the
// bounding boxes ... simple boxes that I drag onto it, or convex shapes where it does it automatically, or contact where
// it's the actual shape of the geometry." One section near the top of every model's Inspector: whether it is solid, one
// click to make it so (a box that fits, a convex hull, the exact shape), more parts to add, each part a row (click: its
// handles in the scene, W moves, E turns, R sizes), its wireframe in the scene view. Kept per asset in interactions.json
// ("body" shapes), so every copy has them, the ones a script places too (a Synty road tile), with no prefab.

namespace {
ui::Icon formIcon(interact::BodyForm f) {
    switch (f) {
    case interact::BodyForm::Sphere: return tb::Sphere;
    case interact::BodyForm::Capsule: return tb::Capsule;
    case interact::BodyForm::Convex: return tb::Polygon;
    case interact::BodyForm::Exact: return tb::ScanCube;
    default: return tb::Cube;
    }
}
const char* formLabel(interact::BodyForm f) {
    switch (f) {
    case interact::BodyForm::Sphere: return "Sphere";
    case interact::BodyForm::Capsule: return "Capsule";
    case interact::BodyForm::Convex: return "Convex (automatic)";
    case interact::BodyForm::Exact: return "Exact shape";
    default: return "Box";
    }
}
const char* formWhy(interact::BodyForm f) {
    switch (f) {
    case interact::BodyForm::Sphere: return "A ball: its size is its diameter. Round things, a boulder, a lamp's globe.";
    case interact::BodyForm::Capsule: return "A pill standing up: its width and height. Posts, poles, trunks, a barrel on its end.";
    case interact::BodyForm::Convex:
        return "Wraps the model's own points in one shape with no dents, worked out for you. Good for rocks, crates and props. A "
               "U-shape or an arch gets filled in: use boxes or Exact shape for those.";
    case interact::BodyForm::Exact:
        return "The model's own triangles: exactly what you see, dents and holes too. For things that stay put: a floor, a road "
               "tile, a ramp, stairs, a wall with a door hole. Costs more than a box.";
    default: return "A box: the cheapest and steadiest. Size it with the handles (R) or the numbers. Several boxes make an L or a table.";
    }
}
} // namespace

void EditorModule::physicsInspector(const Item& item) {
    auto* scripts = m_app->getModule<ScriptModule>();
    auto* models = m_app->getModule<ModelModule>();
    if (!scripts || !models || item.kind != Kind::Model) return;
    if (m_interShapeOf != item.id) {
        m_interShape.clear();
        m_interShapeOf = item.id;
    }
    std::string key;
    const interact::Entry* found = scripts->interactionsOf(item.id, &key);
    const interact::Entry empty;
    const interact::Entry& cur = found ? *found : empty;
    std::vector<size_t> bodies;
    for (size_t i = 0; i < cur.shapes.size(); ++i)
        if (cur.shapes[i].kind == interact::ShapeKind::Body) bodies.push_back(i);
    char summary[48];
    if (bodies.empty()) std::snprintf(summary, sizeof summary, "not solid");
    else std::snprintf(summary, sizeof summary, "solid, %zu %s", bodies.size(), bodies.size() == 1 ? "part" : "parts");
    ui::Section sec(tb::Shield, "Physics", true,
                    "Whether the player stands on it and bumps into it, and things land on it: its colliders. Kept per asset in "
                    "interactions.json, so every copy of it has them, also the copies a script places.",
                    summary);
    const bool makeGround = m_makeGround == item.id; // Kind > Static ground (row 35): done here even with the section closed
    if (!sec && !makeGround) return;
    // The file has a fault: say so here too, where "not solid" would otherwise be the only word (Physics 8).
    if (const std::string& fault = scripts->interactions().problem(); sec && !fault.empty())
        ui::message(ui::Colour::Bad, ("interactions.json has a fault, so these colliders may not be the file's: " + fault +
                                      ". Fix the file (the Problems panel names it); Save colliders waits until then.")
                                         .c_str());
    if (key.empty()) {
        if (makeGround) {
            m_makeGround = 0;
            m_status = "Not made ground: this model's file is in neither a pack nor the game's folder, so its collider could not be kept.";
            m_statusUntil = float(gui::time()) + 6.0f;
        }
        if (sec) ui::hint("This model's file is in neither a pack nor the game's folder: its colliders could not be kept.");
        return;
    }
    const float fs = gui::fontSize();
    auto change = [this, key](const interact::Entry& before, const interact::Entry& after, const std::string& what) {
        auto* s = m_app->getModule<ScriptModule>();
        if (!s) return;
        s->interactions().put(key, after);
        m_interactDirty = true;
        m_undo.push({ key + ": " + what,
                      [this, before, key] {
                          if (auto* sm = m_app->getModule<ScriptModule>()) {
                              sm->interactions().put(key, before);
                              m_interactDirty = true;
                          }
                      },
                      [this, after, key] {
                          if (auto* sm = m_app->getModule<ScriptModule>()) {
                              sm->interactions().put(key, after);
                              m_interactDirty = true;
                          }
                      } });
    };
    glm::vec3 lo(-0.5f, 0.0f, -0.5f), hi(0.5f, 1.0f, 0.5f);
    localBounds(*models, item.id, lo, hi);
    const bool character = !models->boneWorld(item.id).empty();
    // A new collider part of one form, fitted to the model's box.
    auto newPart = [&](const interact::Entry& in, interact::BodyForm form) {
        interact::Shape b;
        b.kind = interact::ShapeKind::Body;
        b.name = in.uniqueName(interact::defaultName(b.kind));
        interact::placeDefault(b, lo, hi, character);
        if (!character) b.halfSize = glm::max((hi - lo) * 0.5f, glm::vec3(0.01f)); // a tile or a wall: exactly its box, so it is walked on where it shows
        b.bodyForm = form;
        if (form == interact::BodyForm::Sphere) b.halfSize = glm::vec3(std::max({ b.halfSize.x, b.halfSize.y, b.halfSize.z }));
        return b;
    };
    if (makeGround) {
        m_makeGround = 0;
        interact::Entry next = cur;
        std::erase_if(next.shapes, [](const interact::Shape& sh) { return sh.kind == interact::ShapeKind::Body; });
        next.shapes.push_back(newPart(next, interact::BodyForm::Box));
        m_interShape = next.shapes.back().name;
        m_interShapeOf = item.id;
        change(cur, next, "static ground");
        m_status = "Static ground: a box fitted to every copy of " + key + ", walkable. Save (Ctrl+S) keeps it.";
        m_statusUntil = float(gui::time()) + 6.0f;
        return;
    }
    if (!sec) return;
    if (bodies.empty()) {
        ui::message(ui::Colour::Info, "Not solid: the player walks through it and things fall through it. Make it solid below: pick the shape that fits.");
    } else {
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled("Solid on every copy of %s. It stays where it is placed: the player walks on it and bumps into it.", key.c_str());
        gui::popTextWrapPos();
    }
    // One click: the whole collider as one part of this form (the parts there were go).
    ui::fieldLabel(bodies.empty() ? "Make it solid" : "Make it again as");
    for (const interact::BodyForm f : { interact::BodyForm::Box, interact::BodyForm::Convex, interact::BodyForm::Exact }) {
        if (f != interact::BodyForm::Box) ui::sameLineIfFits(ui::buttonWidth(formIcon(f), formLabel(f)));
        if (!ui::button(formIcon(f), formLabel(f), formWhy(f))) continue;
        // Already that, as one part: no second undo step that changes nothing (tester 19 Dec: a second click on Exact
        // shape, made because the first showed no change yet, left an undo step that "skipped": Ctrl+Z seemed to do
        // nothing once).
        if (f != interact::BodyForm::Box && bodies.size() == 1 && cur.shapes[bodies.front()].bodyForm == f) { // a Box again fits it afresh
            m_status = std::string("It is ") + formLabel(f) + " already: the lines in the view are its collider.";
            m_statusUntil = float(gui::time()) + 4.0f;
            return;
        }
        interact::Entry next = cur;
        std::erase_if(next.shapes, [](const interact::Shape& sh) { return sh.kind == interact::ShapeKind::Body; });
        next.shapes.push_back(newPart(next, f));
        m_interShape = next.shapes.back().name;
        m_interShapeOf = item.id;
        change(cur, next, std::string("solid as ") + formLabel(f));
        m_status = std::string("Solid: ") + formLabel(f) + " on every copy of " + key + ". Save (Ctrl+S) keeps it.";
        m_statusUntil = float(gui::time()) + 6.0f;
        return; // the rows below read the new entry next frame
    }
    // More parts: an L of boxes, a table's top and legs, a post's capsule beside a box.
    ui::fieldLabel("Add a part");
    for (const interact::BodyForm f : { interact::BodyForm::Box, interact::BodyForm::Sphere, interact::BodyForm::Capsule }) {
        const std::string label = std::string("+ ") + formLabel(f);
        if (f != interact::BodyForm::Box) ui::sameLineIfFits(ui::buttonWidth(formIcon(f), label.c_str()));
        if (!ui::button(formIcon(f), label.c_str(), formWhy(f))) continue;
        interact::Entry next = cur;
        next.shapes.push_back(newPart(next, f));
        m_interShape = next.shapes.back().name;
        m_interShapeOf = item.id;
        change(cur, next, std::string("add ") + formLabel(f));
        return;
    }
    if (!bodies.empty()) {
        ui::sameLineIfFits(ui::buttonWidth(tb::ShieldOff, "Not solid"));
        if (ui::button(tb::ShieldOff, "Not solid", "Takes every collider part off this asset: the player walks through every copy of it.")) {
            interact::Entry next = cur;
            std::erase_if(next.shapes, [](const interact::Shape& sh) { return sh.kind == interact::ShapeKind::Body; });
            if (m_interShapeOf == item.id) m_interShape.clear();
            change(cur, next, "not solid");
            return;
        }
    }
    // Its parts: click one for its handles in the scene (W moves, E turns, R sizes); double-click frames it too.
    for (const size_t i : bodies) {
        const interact::Shape& sh = cur.shapes[i];
        const bool picked = m_interShapeOf == item.id && m_interShape == sh.name;
        char row[160];
        const glm::vec3 size = sh.halfSize * 2.0f;
        if (sh.bodyForm == interact::BodyForm::Convex || sh.bodyForm == interact::BodyForm::Exact)
            std::snprintf(row, sizeof row, "%s  %s##part%zu", sh.name.c_str(), formLabel(sh.bodyForm), i);
        else
            std::snprintf(row, sizeof row, "%s  %s %.2f x %.2f x %.2f m##part%zu", sh.name.c_str(), formLabel(sh.bodyForm), double(size.x), double(size.y), double(size.z), i);
        ui::icon(formIcon(sh.bodyForm), ui::colour(ui::Colour::Warn, picked ? 1.0f : 0.7f));
        gui::sameLine();
        if (gui::selectable(row, picked, gui::SelectableFlags::AllowDoubleClick)) {
            pickInteractShape(sh.name); // its handles in the scene (gizmoInteractShape)
            m_interShapeOf = item.id;
            if (gui::isMouseDoubleClicked(khy::MouseButton::Left)) {
                frameSelection(); // the camera close on the model and its part
                m_status = "Editing " + sh.name + ": drag its handles in the scene. W moves, E turns, R sizes it. Ctrl+Z takes a drag back.";
                m_statusUntil = float(gui::time()) + 8.0f;
            }
        }
        ui::tip("Click: its handles in the scene (W moves, E turns, R sizes). Double-click: the camera goes to it too.");
        if (!picked) continue;
        // The picked part's numbers.
        gui::indent(fs * 1.2f);
        interact::Entry next = cur;
        interact::Shape& ns = next.shapes[i];
        bool edited = false;
        ui::fieldLabel("Shape");
        gui::setNextItemWidth(fs * 11.0f);
        if (gui::beginCombo("##partForm", formLabel(sh.bodyForm))) {
            for (int f = 0; f < int(interact::BodyForm::Count); ++f) {
                if (gui::selectable(formLabel(interact::BodyForm(f)), f == int(sh.bodyForm)) && f != int(sh.bodyForm)) {
                    ns.bodyForm = interact::BodyForm(f);
                    edited = true;
                }
                ui::explain(formLabel(interact::BodyForm(f)), formWhy(interact::BodyForm(f)));
            }
            gui::endCombo();
        }
        if (sh.bodyForm != interact::BodyForm::Convex && sh.bodyForm != interact::BodyForm::Exact) {
            ui::fieldLabel("Size (m)");
            float sz[3] = { size.x, size.y, size.z };
            gui::setNextItemWidth(-FLT_MIN);
            if (gui::dragFloat3("##partSize", sz, 0.01f, 0.01f, 500.0f, "%.2f")) {
                ns.halfSize = glm::max(glm::vec3(sz[0], sz[1], sz[2]) * 0.5f, glm::vec3(0.005f));
                edited = true;
            }
            ui::tip("Width, height and depth in metres (a sphere: its diameter is the largest; a capsule: width and height).");
            ui::fieldLabel("Middle (m)");
            float at[3] = { sh.position.x, sh.position.y, sh.position.z };
            gui::setNextItemWidth(-FLT_MIN);
            if (gui::dragFloat3("##partAt", at, 0.01f, 0.0f, 0.0f, "%.2f")) {
                ns.position = glm::vec3(at[0], at[1], at[2]);
                edited = true;
            }
            ui::tip("Where its middle is, in the model's own axes (from the model's origin).");
        }
        if (ui::button(tb::Trash, "Remove this part", "Takes this part off: the others stay.")) {
            next.shapes.erase(next.shapes.begin() + std::ptrdiff_t(i));
            m_interShape.clear();
            edited = true;
        }
        gui::unindent(fs * 1.2f);
        if (edited) {
            change(cur, next, "collider " + sh.name);
            return;
        }
    }
    // Falling and being pushed: a rigid body, which belongs to a prefab copy.
    gui::pushTextWrapPos(0.0f);
    gui::textDisabled("These parts stay put (a floor, a wall, a road). To make it fall and be pushed, give a copy placed in the editor "
                      "a rigid body: Components > + Add component > Rigid body.");
    gui::popTextWrapPos();
    gui::beginDisabled(!m_interactDirty);
    if (ui::button(tb::DeviceFloppy, "Save colliders", "Writes interactions.json now (Ctrl+S saves it too, with the rest).")) {
        std::string msg;
        saveInteractions(&msg);
        m_status = msg;
        m_statusUntil = float(gui::time()) + 5.0f;
    }
    gui::endDisabled();
}

void EditorModule::interactInspector(const Item& item) {
    auto* scripts = m_app->getModule<ScriptModule>();
    auto* models = m_app->getModule<ModelModule>();
    if (!scripts || !models || item.kind != Kind::Model) return;
    if (m_interShapeOf != item.id) {
        m_interShape.clear();
        m_interShapeOf = item.id;
    }
    const float fs = gui::fontSize();
    std::string key;
    const interact::Entry* found = scripts->interactionsOf(item.id, &key);
    interact::Table& table = scripts->interactions();
    // No extra gap: the sections stack like a drawer (Kees 2026-11-29), Section spaces itself.
    ui::Section sec(tb::PointerSearch, "Interactions", true, nullptr, m_interactDirty ? "not saved" : nullptr);
    ui::explain("Interactions", "What this thing is to the game (its tags) and where a body meets it: grab points with a hand shape, a sit area, "
                                "use zones. Kept per asset in the game's interactions.json, so every copy of it shares them. Any shape works on any "
                                "object: a square torch can be held like a box.");
    if (!sec) return;
    if (key.empty()) {
        ui::hintf("This model's file is in neither a pack nor the game's folder: its interactions could not be kept.");
        return;
    }
    gui::textDisabled("For every copy of");
    gui::sameLine();
    gui::textWrapped("%s", key.c_str());
    if (!table.problem().empty())
        ui::message(ui::Colour::Warn, ("interactions.json: " + table.problem()).c_str());
    const interact::Entry empty;
    const interact::Entry& cur = found ? *found : empty;
    // A prefab copy without its own entry shows its model's (found under the model's key): edits go there too.

    // One change: kept with one undo step.
    auto change = [this, scripts, key](const interact::Entry& before, const interact::Entry& after) {
        scripts->interactions().put(key, after);
        m_interactDirty = true;
        m_undo.push({ key + ": interactions",
                      [this, before, key] {
                          if (auto* s = m_app->getModule<ScriptModule>()) {
                              s->interactions().put(key, before);
                              m_interactDirty = true;
                          }
                      },
                      [this, after, key] {
                          if (auto* s = m_app->getModule<ScriptModule>()) {
                              s->interactions().put(key, after);
                              m_interactDirty = true;
                          }
                      } });
    };

    // Held in a hand: the three things a weapon or tool needs to sit right in a hand, all in one place. The same data
    // as the Assets view's "Which way it points" and "Where a hand holds it", and the shapes below.
    {
        struct HeldAxis {
            glm::vec3 dir;
            const char* name;
        };
        static constexpr HeldAxis kHeldAxes[] = { { { 1, 0, 0 }, "+X" }, { { -1, 0, 0 }, "-X" }, { { 0, 1, 0 }, "+Y" },
                                                  { { 0, -1, 0 }, "-Y" }, { { 0, 0, 1 }, "+Z" }, { { 0, 0, -1 }, "-Z" } };
        gui::spacing();
        gui::textDisabled("Held in a hand");
        ui::explain("Held in a hand", "For a weapon, a tool or a torch: which way its working end points, which side is its top, and where the palm goes. "
                                      "A hand that holds it back to front, or by the wrong end, is fixed here: set Points to (the blade tip, the muzzle, "
                                      "the axe head), then click Turn grip to match. The same settings are in the Assets view.");
        auto axisButtons = [&](const char* label, const glm::vec3& now, bool forward, const char* why) {
            gui::textDisabled("%s", label);
            ui::tip(why);
            for (const HeldAxis& a : kHeldAxes) {
                gui::sameLine();
                gui::pushId(a.name);
                gui::pushId(forward ? 1 : 2);
                const bool on = glm::length(now - a.dir) < 1e-3f;
                const uint32_t hue = ui::colour(std::abs(a.dir.x) > 0.5f ? ui::Colour::Bad : std::abs(a.dir.y) > 0.5f ? ui::Colour::Good : ui::Colour::Info);
                gui::pushStyleColor(gui::StyleColor::Text, on ? gui::colorU32(gui::StyleColor::Text) : hue);
                if (gui::selectable(a.name, on, 0, glm::vec2(fs * 1.8f, 0.0f))) {
                    interact::Entry next = cur;
                    (forward ? next.forward : next.up) = on ? glm::vec3(0.0f) : a.dir; // again: not set
                    change(cur, next);
                }
                gui::popStyleColor();
                gui::popId();
                gui::popId();
                ui::tip(why);
            }
        };
        axisButtons("Points to", cur.forward, true,
                    "The way it points in its own axes: a sword's blade tip, a gun's muzzle, an axe's head. Pick the arrow (X red, Y green, Z blue "
                    "in the scene) that runs along the working end. Click it again to clear.");
        axisButtons("Top", cur.up, false, "Its top in its own axes: the sights of a gun, the edge of a blade that faces up. Usually +Y.");
        const interact::Shape* grip = cur.firstOf(interact::ShapeKind::Grab);
        if (grip) {
            gui::textDisabled("Palm at");
            gui::sameLine();
            gui::text("%.2f %.2f %.2f m", double(grip->position.x), double(grip->position.y), double(grip->position.z));
            ui::tip("Where the middle of the palm goes: the first grab point. Pick it in the Shapes list below to move it with the gizmo; "
                    "the ghost hand shows how it holds.");
            const bool haveForward = cur.forward != glm::vec3(0.0f);
            gui::beginDisabled(!haveForward);
            if (ui::button(tb::ArrowsExchange, "Turn grip to match",
                           "Turns the first grab point so the hand's handle axis runs along Points to (the palm side comes from Top when it is set): "
                           "a weapon held back to front points the right way. Greyed out until Points to is set.")) {
                interact::Entry next = cur;
                const int i = next.find(grip->name);
                if (i >= 0) {
                    const glm::vec3 y = glm::normalize(cur.forward);
                    glm::vec3 z = cur.up != glm::vec3(0.0f) ? cur.up : (std::abs(y.y) > 0.9f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0));
                    z -= y * glm::dot(z, y);
                    if (glm::length(z) < 1e-3f) z = std::abs(y.y) > 0.9f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
                    z = glm::normalize(z);
                    const glm::vec3 x = glm::normalize(glm::cross(y, z));
                    glm::mat4 frame(1.0f);
                    frame[0] = glm::vec4(x, 0.0f);
                    frame[1] = glm::vec4(y, 0.0f);
                    frame[2] = glm::vec4(glm::cross(x, y), 0.0f);
                    next.shapes[size_t(i)].rotationDegrees = interact::turnOfFrame(frame);
                    change(cur, next);
                }
            }
            gui::endDisabled();
            gui::sameLine();
            if (ui::button(tb::Refresh, "Flip", "Turns the hand round 180 degrees along the palm: held by the other side, the working end pointing the other way."))
                if (const int i = cur.find(grip->name); i >= 0) {
                    interact::Entry next = cur;
                    interact::Shape& sh = next.shapes[size_t(i)];
                    sh.rotationDegrees = interact::turnOfFrame(sh.local() * glm::rotate(glm::mat4(1.0f), kPi, glm::vec3(0, 0, 1)));
                    change(cur, next);
                }
        } else {
            ui::hintf("No grab point yet: a hand would hold it by its middle. Add one under Shapes below.");
        }
        // For a weapon or a tool (its prefab's Kind, or a "weapon" or "tool" tag): which fingers close, and blocks they stop on.
        const std::string* prefabName = scripts->prefabOf(item.id);
        const prefab::Prefab* pf = prefabName ? scripts->prefabs().get(*prefabName) : nullptr;
        const bool weaponOrTool = cur.hasTag("weapon") || cur.hasTag("tool") || (pf && (pf->role == prefab::Role::Weapon || pf->role == prefab::Role::Tool));
        if (weaponOrTool && grip) {
            // Which fingers close is set in one place: the grip's own Hand box (b41 mouse test: a Grip list here and a Hand
            // box on the shape set the same thing). Here it shows, and Change picks the grip so its settings open with Hand first.
            gui::textDisabled("Hand");
            gui::sameLine();
            gui::text("%s", handLabel(grip->hand));
            ui::tip(interact::handLook(grip->hand).about);
            gui::sameLine();
            if (ui::button(tb::Pencil, "Change##hand", "Picks the grip: its settings open under Shapes with the Hand box first. Power: all four fingers, "
                                                       "for a handle. Pinch: thumb and index finger. Trigger: the index finger stays out along the frame.")) {
                m_interShape = grip->name;
                m_prefabPart.clear();
                frameSmallGrip(m_interShape);
            }
        }
        if (weaponOrTool) {
            gui::textDisabled("Grip blocks");
            ui::tip("Solid blocks the fingers stop on, for a grip that is not a round handle (a pistol's grip, a flat plate). Each block has a centre and "
                    "half sizes in the item's own space, in metres. They show in the scene view as boxes.");
            int remove = -1;
            for (size_t b = 0; b < cur.gripBlocks.size(); ++b) {
                gui::pushId(int(b));
                interact::Entry next = cur;
                interact::GripBlock& blk = next.gripBlocks[b];
                bool edited = false;
                gui::text("Block %d", int(b) + 1);
                gui::sameLine();
                const bool movedNow = m_interShapeOf == item.id && m_interShape == "block:" + std::to_string(b);
                if (ui::button(tb::ArrowsMove, movedNow ? "Moving" : "Move",
                               "Puts handles on this block in the scene view: drag the arrows to move it, the boxes (Scale tool, R) to size it. Ctrl+Z takes a drag back."))
                    pickInteractShape(movedNow ? std::string() : "block:" + std::to_string(b));
                gui::sameLine();
                if (ui::button(tb::Trash, "Remove", "Takes this block away.")) remove = int(b);
                gui::textDisabled("Centre");
                gui::sameLine();
                gui::setNextItemWidth(-1.0f);
                edited |= gui::dragFloat3("##gbc", &blk.centre.x, 0.002f, -5.0f, 5.0f, "%.3f m");
                ui::tip("Where the middle of the block is (x, y, z), in the item's own axes.");
                gui::textDisabled("Half size");
                gui::sameLine();
                gui::setNextItemWidth(-1.0f);
                edited |= gui::dragFloat3("##gbh", &blk.half.x, 0.002f, 0.002f, 5.0f, "%.3f m");
                ui::tip("Half the block's width, height and depth (x, y, z). Always above 0.");
                blk.half = glm::max(blk.half, glm::vec3(0.002f));
                if (edited) change(cur, next);
                gui::popId();
            }
            if (remove >= 0) {
                interact::Entry next = cur;
                next.gripBlocks.erase(next.gripBlocks.begin() + remove);
                if (blockIndexOf(m_interShape) >= 0) m_interShape.clear(); // the numbers shift: nothing picked
                change(cur, next);
            }
            if (ui::button(tb::Plus, "Add a grip block", "Adds a block at the palm (the first grab point, or the item's middle) that you can then move and size.")) {
                interact::Entry next = cur;
                interact::GripBlock blk;
                if (grip) blk.centre = grip->position;
                next.gripBlocks.push_back(blk);
                change(cur, next);
            }
        }
    }

    // Tags: the usual ones to click on and off, then any others it has, then a box for a new word. Every copy of the asset
    // shares them, or (Only this copy, task 158-10) this copy keeps its own list under "copy:<key>".
    gui::spacing();
    gui::textDisabled("Tags");
    ui::explain("Tags", "Words the game's rules read: pickup (it can be taken), inventory (it goes in the bag), garbage (it goes in a bin), sittable, "
                        "openable... Lua: interact.has(inst, \"pickup\"), interact.near(pos, 2, \"sittable\"); a generator's gen.place "
                        "ontag = { garbage = function(inst) ... end } runs for each placed piece with that tag.");
    const std::string copy = scripts->copyKey(item.id);
    bool ownTags = false;
    const std::vector<std::string> tagsNow = scripts->tagsOf(item.id, &ownTags);
    if (!copy.empty()) {
        bool only = ownTags;
        if (ui::toggle(tb::Pinned, "Only this copy", &only, "Only this copy",
                       "On: this copy keeps its own tags (a crate that is garbage here but not in the shop), filed under its copy key; a "
                       "generated piece's key is its generator, seed and placement, so the same seed tags the same piece again. Off: it "
                       "follows its asset's tags like every other copy.")) {
            putTags(item.id, true, only ? &tagsNow : nullptr); // on: starts from the tags it has now
            ownTags = only;
        }
        gui::sameLine();
        gui::textDisabled("%s", copy.c_str());
        ui::tip("This copy's key: generated pieces \"gen:<generator>/<seed>#<placement>\", script-placed ones \"<script>#<n>\".");
    }
    std::vector<std::string> shown = interact::suggestedTags();
    for (const std::string& t : tagsNow)
        if (std::find(shown.begin(), shown.end(), t) == shown.end()) shown.push_back(t);
    auto hasNow = [&tagsNow](const std::string& t) { return std::find(tagsNow.begin(), tagsNow.end(), t) != tagsNow.end(); };
    auto setTag = [&](const std::string& t, bool on) {
        std::vector<std::string> next = tagsNow;
        if (on) next.push_back(t);
        else next.erase(std::remove(next.begin(), next.end(), t), next.end());
        putTags(item.id, ownTags, &next);
    };
    float x = 0.0f;
    const float avail = gui::contentRegionAvail().x;
    for (const std::string& t : shown) {
        const bool on = hasNow(t);
        const float wdt = gui::calcTextSize(t.c_str()).x + gui::style().framePadding.x * 2.0f;
        if (x > 0.0f && x + wdt < avail) gui::sameLine();
        else x = 0.0f;
        x += wdt + gui::style().itemSpacing.x;
        // On: lit in the accent; off: the dim field colour, so the set ones read at a glance.
        gui::pushStyleColor(gui::StyleColor::Button, on ? gui::toVec4(ui::colour(ui::Colour::Neon, 0.85f)) : gui::styleColorVec4(gui::StyleColor::FrameBg));
        gui::pushStyleColor(gui::StyleColor::Text, on ? gui::toVec4(ui::colour(ui::Colour::Night)) : gui::styleColorVec4(gui::StyleColor::TextDisabled));
        const bool clicked = gui::button(t.c_str());
        gui::popStyleColor(2);
        if (clicked) setTag(t, !on);
        if (ownTags) ui::tip(on ? "On: click to take this tag off (this copy only)." : "Off: click to give it this tag (this copy only).");
        else ui::tip(on ? "On: click to take this tag off (every copy)." : "Off: click to give it this tag (every copy).");
    }
    static char newTag[64] = "";
    gui::setNextItemWidth(fs * 10.0f);
    if (gui::inputTextWithHint("##newtag", "another tag, Enter", newTag, sizeof newTag, gui::InputTextFlags::EnterReturnsTrue) && *newTag) {
        if (!hasNow(newTag) && std::string(newTag) != interact::kOwnTagsMarker) setTag(newTag, true);
        newTag[0] = 0;
    }
    ui::explain("New tag", "Any word your game's rules read (\"fuel\", \"key\", \"food\"). Enter adds it.");

    // The shapes: a row each (pick it: the gizmo moves it), the picked one's settings under the list.
    gui::spacing();
    gui::textDisabled("Shapes");
    ui::explain("Shapes", "Click a shape to move and turn it with the gizmo (click it again for the whole model). Grab points show a ghost hand "
                          "in the scene view, sit areas and use zones a box with an arrow for the way the body faces.");
    if (cur.shapes.empty()) gui::textDisabled("None yet: add one below.");
    int remove = -1;
    for (size_t i = 0; i < cur.shapes.size(); ++i) {
        const interact::Shape& s = cur.shapes[i];
        gui::pushId(int(1000 + i));
        ui::icon(kindIcon(s.kind), ui::colour(kindColour(s.kind)));
        gui::sameLine();
        const bool picked = m_interShape == s.name;
        char label[160];
        std::snprintf(label, sizeof label, "%s  (%s%s%s)", s.name.c_str(), interact::kindName(s.kind), s.kind == interact::ShapeKind::Grab ? ": " : "",
                      s.kind == interact::ShapeKind::Grab ? handLabel(s.hand) : "");
        if (gui::selectable(label, picked, 0, glm::vec2(gui::contentRegionAvail().x - fs * 1.8f, 0.0f))) {
            m_interShape = picked ? std::string() : s.name;
            if (!m_interShape.empty()) m_prefabPart.clear(); // one thing on the gizmo
            frameSmallGrip(m_interShape);
        }
        ui::explain(s.name.c_str(), kindWhy(s.kind));
        gui::sameLine();
        if (ui::iconButton(tb::Trash, "del", "Take this shape away (every copy).")) remove = int(i);
        gui::popId();
    }
    if (remove >= 0) {
        interact::Entry next = cur;
        if (m_interShape == next.shapes[size_t(remove)].name) m_interShape.clear();
        next.shapes.erase(next.shapes.begin() + remove);
        change(cur, next);
        return; // the entry moved: draw the rest next frame
    }

    if (const int index = cur.find(m_interShape); index >= 0) {
        const interact::Shape& s = cur.shapes[size_t(index)];
        gui::spacing();
        gui::separatorText(s.name.c_str());
        interact::Shape edit = s;
        bool changed = false;
        // A grip's Hand first, right under its name: below the three number rows it was out of sight in a short Inspector (b41).
        if (s.kind == interact::ShapeKind::Grab) {
            gui::setNextItemWidth(-fs * 5.0f);
            if (gui::beginCombo("Hand", handLabel(s.hand))) {
                for (int h = 0; h < int(interact::Hand::Count); ++h) {
                    if (gui::selectable(handLabel(interact::Hand(h)), int(s.hand) == h)) {
                        edit.hand = interact::Hand(h);
                        changed = true;
                    }
                    ui::tip(interact::handLook(interact::Hand(h)).about);
                }
                gui::endCombo();
            }
            ui::explain("Hand", interact::handLook(s.hand).about);
        }
        gui::setNextItemWidth(-1.0f);
        changed |= gui::dragFloat3("##ipos", &edit.position.x, 0.005f, -100.0f, 100.0f, "%.3f m");
        ui::explain("Place", "Its middle, in metres from the model's own origin (x right, y up, z forward). Or drag it with the gizmo.");
        gui::setNextItemWidth(-1.0f);
        changed |= gui::dragFloat3("##irot", &edit.rotationDegrees.x, 0.5f, -360.0f, 360.0f, "%.0f deg");
        ui::explain("Turn", s.kind == interact::ShapeKind::Grab ? "Pitch, yaw and roll: the handle runs along the shape's y, the palm comes from its +z."
                                                                 : "Pitch, yaw and roll: the body faces the shape's +z (the arrow).");
        gui::setNextItemWidth(-1.0f);
        changed |= gui::dragFloat3("##ihalf", &edit.halfSize.x, 0.002f, 0.0f, 20.0f, "%.3f m");
        ui::explain("Half size", s.kind == interact::ShapeKind::Grab ? "x: the handle's radius (where the palm sits), y: half the handle's length, z: unused."
                                 : s.kind == interact::ShapeKind::Sit ? "Half the seat's width, height and depth. Height 0: a plane (the seat's top)."
                                                                      : "Half the zone's width, height and depth: where a body stands to use it.");
        if (s.kind == interact::ShapeKind::Grab) {
            float roomMm = edit.fingerRoom * 1000.0f;
            gui::setNextItemWidth(-fs * 5.0f);
            if (gui::dragFloat("Finger room", &roomMm, 0.1f, 0.0f, 20.0f, "%.1f mm")) {
                edit.fingerRoom = std::clamp(roomMm, 0.0f, 20.0f) / 1000.0f;
                changed = true;
            }
            ui::explain("Finger room", "How loose the hand holds it: room between the closed fingers and the handle, in millimetres. "
                                       "0: the fingers close onto the handle. Raise it a little (1 to 3 mm) when fingers go into the handle; "
                                       "the ghost hand shows it, and the game uses it the next time the thing is picked up.");
        }
        gui::setNextItemWidth(-fs * 5.0f);
        if (gui::beginCombo("Who", handsLabel(s.hands))) {
            for (int h = 0; h < int(interact::Hands::Count); ++h)
                if (gui::selectable(handsLabel(interact::Hands(h)), int(s.hands) == h)) {
                    edit.hands = interact::Hands(h);
                    changed = true;
                }
            gui::endCombo();
        }
        ui::explain("Who", s.kind == interact::ShapeKind::Grab ? "Which hand holds it here: either, right, left, or both at once (a two-handed sword)."
                                                                : "A note for the game's rules (which side a body uses). Either: no rule.");
        char buf[128];
        std::snprintf(buf, sizeof buf, "%s", edit.name.c_str());
        ui::inlineLabel("Name");
        gui::setNextItemWidth(-FLT_MIN);
        if (gui::inputText("##shapeName", buf, sizeof buf, gui::InputTextFlags::EnterReturnsTrue) && *buf && cur.find(buf) < 0) {
            edit.name = buf;
            m_interShape = edit.name;
            changed = true;
        }
        ui::explain("Name", "What scripts call it (interact.inside(inst, name, pos)). Unique for this asset. Enter applies.");
        if (changed) {
            interact::Entry next = cur;
            next.shapes[size_t(index)] = edit;
            if (gui::isAnyItemActive()) { // still dragging: live, one undo step when it ends
                if (!g_pending.active) g_pending = { true, key, cur };
                table.put(key, next);
                m_interactDirty = true;
            } else {
                change(g_pending.active && g_pending.key == key ? g_pending.before : cur, next);
                g_pending.active = false;
            }
        }
    }
    if (g_pending.active && !gui::isAnyItemActive()) {
        if (const interact::Entry* now = table.get(g_pending.key)) change(g_pending.before, *now);
        g_pending.active = false;
        return;
    }

    // Add a shape where it usually belongs on a thing this size.
    gui::spacing();
    gui::textDisabled("Add");
    ui::explain("Add", "A new shape, placed where it usually goes on a thing this size (a grab point a third of the way up, a seat on top, "
                       "a use zone in front), picked so the gizmo can put it right.");
    static constexpr interact::ShapeKind kAdd[] = { interact::ShapeKind::Grab, interact::ShapeKind::Sit, interact::ShapeKind::Use,
                                                    interact::ShapeKind::Body };
    static constexpr const char* kAddLabel[] = { "Grab point", "Sit area", "Use zone", "Collider" };
    for (size_t i = 0; i < std::size(kAdd); ++i) {
        if (i) gui::sameLine();
        if (!ui::button(kindIcon(kAdd[i]), kAddLabel[i], kindWhy(kAdd[i]))) continue;
        interact::Entry next = cur;
        interact::Shape s;
        s.kind = kAdd[i];
        s.name = next.uniqueName(interact::defaultName(kAdd[i]));
        glm::vec3 lo(-0.25f, 0.0f, -0.25f), hi(0.25f, 0.5f, 0.25f);
        localBounds(*models, item.id, lo, hi);
        interact::placeDefault(s, lo, hi, !models->boneWorld(item.id).empty());
        next.shapes.push_back(s);
        m_interShape = s.name;
        m_prefabPart.clear();
        change(cur, next);
        break;
    }
    gui::spacing();
    gui::beginDisabled(!m_interactDirty);
    if (ui::button(tb::DeviceFloppy, "Save interactions", "Write interactions.json now (Ctrl+S saves it too, with the rest).")) {
        std::string msg;
        saveInteractions(&msg);
        m_status = msg;
        m_statusUntil = float(gui::time()) + 5.0f;
    }
    gui::endDisabled();
}

bool EditorModule::saveInteractions(std::string* message) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    std::string error, msg;
    bool ok = false;
    if (!scripts) {
        msg = "Interactions not saved: this game runs no scripts";
    } else if (scripts->interactions().save(&error)) {
        ok = true;
        m_interactDirty = false;
        // Named inside the game folder, as the Project panel shows it (the full path is the machine's business, and long).
        std::error_code ec;
        const std::filesystem::path file = scripts->interactions().file();
        const std::filesystem::path rel = std::filesystem::relative(file, scripts->projectFolder(), ec);
        const bool inside = !ec && !rel.empty() && *rel.begin() != "..";
        msg = "Saved interactions (" + std::to_string(scripts->interactions().all().size()) + " asset(s)) to " +
              (inside ? rel.generic_string() : file.string());
    } else {
        msg = "Interactions not saved: " + error;
    }
    log::get(name())->info("{}", msg);
    if (message) *message = msg;
    return ok;
}

} // namespace khy
