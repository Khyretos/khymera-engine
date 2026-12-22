// The editor's Process window (task 209f, docs/PROCESS.md "The editor"): a game's process diagram
// (khy/Process.h) drawn in our own shapes (circles for events, rounded boxes for steps, diamonds for
// gateways, a frame for an act), laid out by itself (khy/ProcessEdit.h), checked at every change (the
// bar is green when the game can be finished and red when it cannot, with the problem in plain words),
// and edited by adding, linking and removing nodes. While a game plays, the path travelled is
// ringed green and the tokens pulse. Kids mode: big shapes, few words, and a way that makes no sense
// is refused with the reason. The diagram is the truth; the places are only a view.
// Ideas from: OMG, "Business Process Model and Notation 2.0" (2011): which shape means event, task or
// gateway; no shape or code from a diagram library.
#include "khy/modules/EditorModule.h"

#include "EditorWindows.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"
#include "khy/Isolation.h"
#include "khy/ProcessEdit.h"
#include "khy/ProcessRun.h"
#include "khy/modules/ScriptModule.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
namespace tbf = ui::icons::tbf;

namespace {

// The window's own state (one editor a program).
struct PView {
    ProcessEdit edit;
    std::string scope;               // "" = the top; an Act's id = its inside
    std::string selected;            // the picked node
    std::string dragFrom;            // a way being drawn from this node
    int live = 0;                    // the running process shown (ScriptProcess id), 0 = none
    bool kids = false, fit = true, moved = false;
    glm::vec2 pan{ 0.0f, 0.0f };
    float zoom = 1.0f;
    glm::vec2 fitSize{ 0.0f, 0.0f };
    std::string refused;             // why the last way was refused
    int refusedFrames = 0;
    char path[512] = "process.gpmn.json";
    std::string project;             // the open project's folder: a path in the box is read and written from there (R7)
    std::string note;                // what the last Open or Save did
    ProcessKind addKind = ProcessKind::Timer;
    bool recover = false;            // the next way drawn is a Recover way
};

PView& state() {
    static PView v;
    return v;
}

const ProcessKind kAllKinds[] = {
    ProcessKind::Start, ProcessKind::Win, ProcessKind::Lose, ProcessKind::Area, ProcessKind::Collect, ProcessKind::Defeat, ProcessKind::Destroy,
    ProcessKind::Timer, ProcessKind::Message, ProcessKind::Do, ProcessKind::Generate, ProcessKind::Camera, ProcessKind::Rule, ProcessKind::Table,
    ProcessKind::Either, ProcessKind::All, ProcessKind::Any, ProcessKind::First, ProcessKind::Act, ProcessKind::Needs, ProcessKind::Loop,
};

// What a kids' game needs: the kinds worth showing to a child, in the order they are useful.
const ProcessKind kKidsKinds[] = { ProcessKind::Area, ProcessKind::Collect, ProcessKind::Defeat, ProcessKind::Destroy, ProcessKind::Timer,
                                   ProcessKind::Either, ProcessKind::All, ProcessKind::Win, ProcessKind::Lose };

ui::Icon iconOf(ProcessKind k) {
    switch (k) {
    case ProcessKind::Start: return tb::PlayerPlay;
    case ProcessKind::Win: return tb::Check;
    case ProcessKind::Lose: return tb::X;
    case ProcessKind::Area: return tb::MapPin;
    case ProcessKind::Collect: return tb::Package;
    case ProcessKind::Defeat: return tb::Target;
    case ProcessKind::Destroy: return tb::Flame;
    case ProcessKind::Timer: return tb::Stopwatch;
    case ProcessKind::Message: return tb::Mail;
    case ProcessKind::Do: return tb::MathFunction;
    case ProcessKind::Generate: return tb::Settings;
    case ProcessKind::Camera: return tb::Eye;
    case ProcessKind::Rule: return tb::Flag;
    case ProcessKind::Table: return tb::Table;
    case ProcessKind::Either: case ProcessKind::All: case ProcessKind::Any: case ProcessKind::First: return tb::GitMerge;
    case ProcessKind::Act: return tb::Hierarchy;
    case ProcessKind::Needs: return tb::Key;
    case ProcessKind::Loop: return tb::RefreshDot;
    }
    return tbf::Circle;
}

enum class Shape { Circle, Box, Diamond, Frame };

Shape shapeOf(ProcessKind k) {
    if (k == ProcessKind::Start || isEnd(k) || isEvent(k)) return Shape::Circle;
    if (isGateway(k)) return Shape::Diamond;
    if (k == ProcessKind::Act) return Shape::Frame;
    return Shape::Box;
}

// Colour by lane: the ends and the start green and red, events teal, steps blue, gateways orange, structure violet.
uint32_t colourOf(ProcessKind k) {
    switch (k) {
    case ProcessKind::Start: case ProcessKind::Win: return ui::colour(ui::Colour::Good, 0.9f);
    case ProcessKind::Lose: return ui::colour(ui::Colour::Bad, 0.9f);
    case ProcessKind::Act: case ProcessKind::Needs: case ProcessKind::Loop: return ui::colour(ui::Colour::Violet, 0.9f);
    default: break;
    }
    if (isEvent(k)) return ui::colour(ui::Colour::Teal, 0.9f);
    if (isGateway(k)) return ui::colour(ui::Colour::Orange, 0.9f);
    return ui::colour(ui::Colour::Periwinkle, 0.9f);
}

const char* word(ProcessKind k, bool kids) {
    if (!kids) return kindName(k);
    switch (k) {
    case ProcessKind::Area: return "Go somewhere";
    case ProcessKind::Collect: return "Get things";
    case ProcessKind::Defeat: return "Beat enemies";
    case ProcessKind::Destroy: return "Break things";
    case ProcessKind::Timer: return "Wait";
    case ProcessKind::Either: return "Choose";
    case ProcessKind::All: return "All of these";
    case ProcessKind::Win: return "Win";
    case ProcessKind::Lose: return "Lose";
    default: return kindName(k);
    }
}

// The nodes the problems are about: 2 an error, 1 a warning.
int troubleOf(ProcessEdit& e, const std::string& id) {
    int t = 0;
    for (const ProcessProblem& p : e.problems())
        if (p.node == id) t = std::max(t, p.severity == ProcessSeverity::Error ? 2 : 1);
    return t;
}

void refuse(PView& v, const std::string& why) {
    v.refused = why;
    v.refusedFrames = 240;
}

bool kindCombo(const char* label, ProcessKind& kind, bool kids, const char* tip) {
    bool changed = false;
    const bool open = gui::beginCombo(label, word(kind, kids));
    ui::tip(tip);
    if (open) {
        if (kids) {
            for (ProcessKind k : kKidsKinds)
                if (gui::selectable(word(k, true), k == kind)) { kind = k; changed = true; }
        } else {
            for (ProcessKind k : kAllKinds)
                if (gui::selectable(kindName(k), k == kind)) { kind = k; changed = true; }
        }
        gui::endCombo();
    }
    return changed;
}

// A way, drawn from the right of one shape to the left of the next, an arrow at the end; a Recover way is dashed red.
void drawWay(const gui::DrawList& dl, glm::vec2 a, glm::vec2 b, uint32_t col, float th, bool dashed, bool back) {
    const float dx = back ? std::max(40.0f, std::fabs(b.x - a.x) * 0.5f) : (b.x - a.x) * 0.5f;
    auto bez = [&](float t) {
        const float u = 1.0f - t;
        const glm::vec2 p1(a.x + dx, a.y), p2(b.x - dx, b.y);
        return glm::vec2(u * u * u * a.x + 3 * u * u * t * p1.x + 3 * u * t * t * p2.x + t * t * t * b.x,
                         u * u * u * a.y + 3 * u * u * t * p1.y + 3 * u * t * t * p2.y + t * t * t * b.y);
    };
    if (dashed) {
        const int steps = 24;
        for (int s = 0; s < steps; s += 2) dl.addLine(bez(static_cast<float>(s) / steps), bez(static_cast<float>(s + 1) / steps), col, th);
    } else {
        dl.addBezierCubic(a, glm::vec2(a.x + dx, a.y), glm::vec2(b.x - dx, b.y), b, col, th);
    }
    const float s = 6.0f + th * 1.5f;
    dl.addTriangleFilled(b, glm::vec2(b.x - s, b.y - s * 0.6f), glm::vec2(b.x - s, b.y + s * 0.6f), col);
}

void canvas(PView& v, const ProcessRun* run, glm::vec2 size) {
    gui::DrawList dl = gui::windowDrawList();
    const glm::vec2 o = gui::cursorScreenPos();
    gui::invisibleButton("##processCanvas", size, gui::ButtonFlags::MouseButtonLeft | gui::ButtonFlags::MouseButtonRight);
    ui::tip("The game as a diagram: what comes first is on the left. Click a node to pick it; drag from one node to another to join them; "
            "double-click an act to look inside; right-drag pans, the wheel zooms, Delete removes the picked node.");
    const bool hovered = gui::isItemHovered();
    dl.pushClipRect(o, glm::vec2(o.x + size.x, o.y + size.y), true);
    dl.addRectFilled(o, glm::vec2(o.x + size.x, o.y + size.y), ui::colour(ui::Colour::Night));

    const Process& p = v.edit.process();
    const ProcessDrawing d = layoutProcess(p, v.scope);
    const float big = v.kids ? 1.5f : 1.0f;
    const float fs = gui::fontSize();
    const float nodeW = fs * 8.0f * big, nodeH = fs * 2.6f * big;
    // BUG 218-30: a circle's words stand under it, so a row needs room for them (labels of circles one above the other overlapped).
    const float colW = nodeW * 1.45f, rowH = nodeH * 1.5f + fs * 1.8f * (v.kids ? 1.3f : 1.0f);
    const float contentW = static_cast<float>(std::max(1, d.layers)) * colW, contentH = std::max(1.0f, d.rows) * rowH;
    if (!v.fit && !v.moved && (std::fabs(size.x - v.fitSize.x) > 2.0f || std::fabs(size.y - v.fitSize.y) > 2.0f)) v.fit = true;
    if (v.fit) {
        v.fitSize = size;
        v.moved = false;
        v.zoom = std::clamp(std::min((size.x - fs * 2.0f) / contentW, (size.y - fs * 2.0f) / contentH), 0.15f, 1.4f);
        v.pan = glm::vec2((size.x - contentW * v.zoom) * 0.5f, (size.y - contentH * v.zoom) * 0.5f);
        v.fit = false;
    }
    if (hovered && gui::mouseWheel() != 0.0f) {
        const glm::vec2 m(gui::mousePos().x - o.x, gui::mousePos().y - o.y);
        const float z = std::clamp(v.zoom * std::pow(1.15f, gui::mouseWheel()), 0.15f, 3.0f);
        v.pan = glm::vec2(m.x - (m.x - v.pan.x) * z / v.zoom, m.y - (m.y - v.pan.y) * z / v.zoom);
        v.zoom = z;
        v.moved = true;
    }
    if (gui::isItemActive() && gui::isMouseDragging(khy::MouseButton::Right)) {
        v.moved = true;
        v.pan += glm::vec2(gui::mouseDelta().x, gui::mouseDelta().y);
    }
    const float z = v.zoom;
    auto at = [&](glm::vec2 cell) { return glm::vec2(o.x + v.pan.x + (cell.x * colW + colW * 0.5f) * z, o.y + v.pan.y + (cell.y * rowH + rowH * 0.5f) * z); };
    const float hh = nodeH * 0.5f * z;
    auto halfW = [&](ProcessKind k) {
        switch (shapeOf(k)) {
        case Shape::Circle: return hh;
        case Shape::Diamond: return hh * 1.25f;
        default: return nodeW * 0.5f * z;
        }
    };

    // Where the tokens are, and the path travelled (the live view).
    std::vector<std::string> tokens;
    if (run) tokens = run->tokens();
    const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(gui::time()) * 5.0f);

    // Ways first, so the shapes sit on top.
    for (size_t i = 0; i < p.edges.size(); ++i) {
        const ProcessEdge& e = p.edges[i];
        const auto a = d.pos.find(e.from), b = d.pos.find(e.to);
        if (a == d.pos.end() || b == d.pos.end()) continue;
        const ProcessNode* na = p.find(e.from);
        const ProcessNode* nb = p.find(e.to);
        glm::vec2 pa = at(a->second), pb = at(b->second);
        const bool back = b->second.x <= a->second.x;
        pa.x += halfW(na->kind);
        pb.x -= halfW(nb->kind);
        const bool onPath = run && std::find(run->path().begin(), run->path().end(), e.from) != run->path().end() &&
                            std::find(run->path().begin(), run->path().end(), e.to) != run->path().end();
        const bool pick = v.selected == e.from || v.selected == e.to;
        const uint32_t col = e.recover ? ui::colour(ui::Colour::Bad, 0.9f) : onPath ? ui::colour(ui::Colour::Good) : ui::colour(ui::Colour::Mist, pick ? 1.0f : 0.6f);
        drawWay(dl, pa, pb, col, (pick || onPath ? 2.6f : 1.6f) * std::max(0.7f, z) * big, e.recover, back);
        const std::string label = e.recover ? (e.on.empty() ? "any" : e.on) : e.when;
        if (!label.empty()) {
            const glm::vec2 mid((pa.x + pb.x) * 0.5f, (pa.y + pb.y) * 0.5f - fs * 0.9f * z);
            dl.addText(gui::font(), fs * std::clamp(z, 0.8f, 1.2f), mid, ui::colour(e.recover ? ui::Colour::Bad : ui::Colour::Muted), label.c_str());
        }
    }

    // Shapes.
    std::string hoverNode;
    const glm::vec2 mouse = gui::mousePos();
    gui::Font* font = gui::font();
    for (const auto& [id, cell] : d.pos) {
        const ProcessNode* node = p.find(id);
        if (!node) continue;
        const glm::vec2 c = at(cell);
        const float hw = halfW(node->kind);
        const glm::vec2 a(c.x - hw, c.y - hh), b(c.x + hw, c.y + hh);
        if (hovered && mouse.x >= a.x && mouse.x <= b.x && mouse.y >= a.y && mouse.y <= b.y) hoverNode = id;
        const Shape shape = shapeOf(node->kind);
        const uint32_t fill = colourOf(node->kind);
        const int trouble = troubleOf(v.edit, id);
        const uint32_t ring = trouble == 2 ? ui::colour(ui::Colour::Bad) : trouble == 1 ? ui::colour(ui::Colour::Warn) : ui::colour(ui::Colour::Mist, 0.5f);
        const float th = (trouble ? 3.0f : 1.5f) * std::max(0.7f, z) * big;
        auto outline = [&](float grow, uint32_t col, float t) {
            switch (shape) {
            case Shape::Circle: dl.addCircle(c, hh + grow, col, 32, t); break;
            case Shape::Diamond: {
                const glm::vec2 pts[4] = { { c.x - hw - grow, c.y }, { c.x, c.y - hh - grow }, { c.x + hw + grow, c.y }, { c.x, c.y + hh + grow } };
                dl.addPolyline(pts, 4, col, t, gui::DrawFlags::Closed);
                break;
            }
            default: dl.addRect(glm::vec2(a.x - grow, a.y - grow), glm::vec2(b.x + grow, b.y + grow), col, 5.0f * z + grow, t); break;
            }
        };
        switch (shape) {
        case Shape::Circle: dl.addCircleFilled(c, hh, fill, 32); break;
        case Shape::Diamond: {
            const glm::vec2 pts[4] = { { c.x - hw, c.y }, { c.x, c.y - hh }, { c.x + hw, c.y }, { c.x, c.y + hh } };
            dl.addConvexPolyFilled(pts, 4, fill);
            break;
        }
        case Shape::Frame:
            dl.addRectFilled(a, b, ui::colour(ui::Colour::Violet, 0.35f), 6.0f * z);
            dl.addRect(glm::vec2(a.x + 4 * z, a.y + 4 * z), glm::vec2(b.x - 4 * z, b.y - 4 * z), fill, 4.0f * z, 1.5f * std::max(0.7f, z));
            break;
        default: dl.addRectFilled(a, b, fill, 5.0f * z); break;
        }
        outline(0.0f, ring, th);
        const bool onPath = run && std::find(run->path().begin(), run->path().end(), id) != run->path().end();
        if (onPath) outline(3.0f, ui::colour(ui::Colour::Good, 0.9f), 2.0f);
        if (std::find(tokens.begin(), tokens.end(), id) != tokens.end()) outline(5.0f + 3.0f * pulse, ui::colour(ui::Colour::Warn, 0.6f + 0.4f * pulse), 3.0f);
        if (v.selected == id) outline(6.0f, ui::colour(ui::Colour::Cyan), 2.0f);

        // The words: the icon and the description, dark on the light shapes.
        const float textSize = fs * std::clamp(z * 1.2f, 0.8f, 1.4f) * (v.kids ? 1.3f : 1.0f);
        const float maxW = std::max(hw * 2.0f - 8.0f, 10.0f);
        const uint32_t ink = 0xFF101018u;
        const std::string icon = ui::utf8(iconOf(node->kind)).s;
        if (shape == Shape::Circle || shape == Shape::Diamond) {
            const glm::vec2 s = gui::fontTextSize(font, textSize * 1.3f, icon.c_str());
            dl.addText(font, textSize * 1.3f, glm::vec2(c.x - s.x * 0.5f, c.y - s.y * 0.5f), ink, icon.c_str());
            if (shape == Shape::Circle && !isEnd(node->kind) && node->kind != ProcessKind::Start && z > 0.35f) {
                std::string label = describeNode(*node, v.kids);
                while (label.size() > 3 && gui::fontTextSize(font, textSize, label.c_str()).x > nodeW * z * 1.1f) label = label.substr(0, label.size() - 3) + "..";
                const glm::vec2 ls = gui::fontTextSize(font, textSize, label.c_str());
                dl.addText(font, textSize, glm::vec2(c.x - ls.x * 0.5f, c.y + hh + 2.0f), ui::colour(ui::Colour::Mist), label.c_str());
            }
        } else {
            std::string label = describeNode(*node, v.kids);
            const std::string line = icon + " " + label;
            std::string shown = line;
            while (shown.size() > 4 && gui::fontTextSize(font, textSize, shown.c_str()).x > maxW) shown = shown.substr(0, shown.size() - 3) + "..";
            const glm::vec2 ts = gui::fontTextSize(font, textSize, shown.c_str());
            dl.addText(font, textSize, glm::vec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), ink, shown.c_str());
        }
    }

    // Picking, linking, entering an act.
    if (hovered && gui::isMouseClicked(khy::MouseButton::Left)) {
        v.dragFrom = hoverNode;
        v.selected = hoverNode;
    }
    if (hovered && gui::isMouseDoubleClicked(khy::MouseButton::Left) && !hoverNode.empty()) {
        const ProcessNode* n = p.find(hoverNode);
        if (n && n->kind == ProcessKind::Act) {
            v.scope = hoverNode;
            v.selected.clear();
            v.fit = true;
        }
    }
    if (!v.dragFrom.empty() && d.pos.count(v.dragFrom)) {
        if (gui::isMouseDown(khy::MouseButton::Left)) {
            if (gui::isMouseDragging(khy::MouseButton::Left)) {
                const glm::vec2 c = at(d.pos.at(v.dragFrom));
                dl.addLine(glm::vec2(c.x + halfW(p.find(v.dragFrom)->kind), c.y), mouse, v.recover ? ui::colour(ui::Colour::Bad) : ui::colour(ui::Colour::Cyan), 2.5f * big);
            }
        } else {
            if (!hoverNode.empty() && hoverNode != v.dragFrom) {
                const std::string why = v.edit.link(v.dragFrom, hoverNode, v.recover);
                if (!why.empty()) refuse(v, why);
            }
            v.dragFrom.clear();
        }
    } else {
        v.dragFrom.clear();
    }
    if (!hoverNode.empty()) {
        const ProcessNode* n = p.find(hoverNode);
        gui::setTooltip("%s (%s)", describeNode(*n, false).c_str(), kindName(n->kind));
    }
    if (v.refusedFrames > 0) {
        --v.refusedFrames;
        const float a = std::min(1.0f, static_cast<float>(v.refusedFrames) / 60.0f);
        const glm::vec2 pos(o.x + fs, o.y + size.y - fs * 4.2f);
        dl.addRectFilled(pos, glm::vec2(o.x + size.x - fs, pos.y + fs * 3.4f), ui::colour(ui::Colour::Bad, 0.85f * a), 6.0f);
        dl.addText(font, fs * (v.kids ? 1.4f : 1.0f), glm::vec2(pos.x + fs * 0.6f, pos.y + fs * 0.4f), ui::colour(ui::Colour::Mist, a), v.refused.c_str(), nullptr, size.x - fs * 3.2f);
    }
    if (run && !run->outcome().empty()) {
        const std::string text = run->outcome() == "win" ? "Won!" : "Lost";
        dl.addText(font, fs * 1.6f, glm::vec2(o.x + fs, o.y + fs * 0.6f), ui::colour(run->outcome() == "win" ? ui::Colour::Good : ui::Colour::Bad), text.c_str());
    }
    dl.popClipRect();
}

// What is wrong, in the validator's own plain words; a click picks the node it is about.
void problemsList(PView& v) {
    const std::vector<ProcessProblem>& problems = v.edit.problems();
    if (problems.empty()) {
        gui::textColored(gui::toVec4(ui::colour(ui::Colour::Good)), "%s", v.kids ? "All good: it can be finished!" : "No problems.");
        return;
    }
    for (size_t i = 0; i < problems.size(); ++i) {
        const ProcessProblem& pr = problems[i];
        gui::pushId(static_cast<int>(i));
        const bool error = pr.severity == ProcessSeverity::Error;
        ui::icon(error ? tb::CircleX : tb::AlertTriangle, ui::colour(error ? ui::Colour::Bad : ui::Colour::Warn));
        gui::sameLine();
        gui::beginGroup();
        gui::pushTextWrapPos(0.0f);
        gui::textUnformatted(pr.message.c_str());
        gui::popTextWrapPos();
        gui::endGroup();
        if (!pr.node.empty() && gui::isItemClicked()) {
            const ProcessNode* n = v.edit.process().find(pr.node);
            if (n && n->parent != v.scope) {
                v.scope = n->parent;
                v.fit = true;
            }
            v.selected = pr.node;
        }
        gui::separator();
        gui::popId();
    }
}

// The picked node: its settings by type, and its ways.
void pickedNode(PView& v) {
    const ProcessNode* n = v.edit.process().find(v.selected);
    if (!n) {
        gui::textDisabled("%s", v.kids ? "Tap a box to change it." : "Click a node to change it.");
        return;
    }
    const std::string id = n->id;
    const nlohmann::json settings = n->settings;
    gui::text("%s  %s", ui::utf8(iconOf(n->kind)).s, id.c_str());
    ui::itemTip("Its id: what the ways name.");
    if (ui::beginProps("##processProps")) {
        for (auto it = settings.begin(); it != settings.end(); ++it) {
            const std::string& key = it.key();
            if (key == "graph") continue; // a Needs group's dependency graph: the Dependencies window edits it
            ui::prop(key.c_str(), "A setting of this node (docs/PROCESS.md).");
            gui::pushId(key.c_str());
            if (it->is_number()) {
                double value = it->get<double>();
                if (gui::inputDouble("##v", &value, key == "seconds" ? 5.0 : 1.0, 10.0, "%g")) {
                    if (key == "seconds") value = std::max(0.5, value);
                    v.edit.setSetting(id, key, value);
                }
            } else if (it->is_string() && !v.kids) {
                std::string text = it->get<std::string>();
                if (gui::inputText("##v", text)) v.edit.setSetting(id, key, text);
            } else if (it->is_string()) {
                gui::textUnformatted(it->get<std::string>().empty() ? "(not set)" : it->get<std::string>().c_str());
            }
            gui::popId();
        }
        ui::endProps();
    }
    // Its ways, each with a button to take it away; a way out of a gateway or a loop can carry a condition.
    const Process& p = v.edit.process();
    for (size_t i = 0; i < p.edges.size(); ++i) {
        const ProcessEdge& e = p.edges[i];
        if (e.from != id && e.to != id) continue;
        gui::pushId(static_cast<int>(i));
        const bool x = ui::iconButton(tb::Trash, "##unlink", "Take this way away.");
        gui::sameLine();
        gui::text("%s %s %s%s", e.from.c_str(), e.recover ? "recovers to" : "to", e.to.c_str(), e.recover ? (" (" + (e.on.empty() ? std::string("any") : e.on) + ")").c_str() : "");
        if (!v.kids && !e.recover && e.from == id && (n->kind == ProcessKind::Either || n->kind == ProcessKind::Any || n->kind == ProcessKind::Loop)) {
            std::string when = e.when;
            gui::setNextItemWidth(-1.0f);
            if (gui::inputTextWithHint("##when", n->kind == ProcessKind::Loop ? "again or done" : "when: score >= 10 (empty = otherwise)", when)) v.edit.setWhen(i, when);
            ui::tip("The condition for this way. Either takes the first way whose condition holds, else the one with none; a loop's ways are 'again' and 'done'.");
        }
        gui::popId();
        if (x) {
            v.edit.unlink(i);
            return;
        }
    }
    if (ui::button(tb::Trash, "Remove", "Take this node and its ways out (Ctrl+Z puts it back).")) {
        v.edit.removeNode(id);
        v.selected.clear();
    }
}

// The path in the box, from the project's folder when it is relative (it was the program's own folder: the U3 sweep's
// "process.gpmn.json: can't write", refused as outside the project).
std::string inProject(const PView& v) {
    const std::filesystem::path p(v.path);
    if (p.is_absolute() || v.project.empty()) return v.path;
    return (std::filesystem::path(v.project) / p).string();
}

void openDiagram(PView& v) {
    std::string error;
    if (v.edit.open(inProject(v), &error)) {
        v.note = std::string("Opened ") + v.path;
        v.scope.clear();
        v.selected.clear();
        v.fit = true;
    } else {
        v.note = error;
    }
}

void saveDiagram(PView& v) {
    std::string error;
    const std::filesystem::path to = khy::isolation::saveTarget(v.project, v.path, &error);
    if (to.empty()) {
        v.note = error;
        return;
    }
    v.note = v.edit.save(to.string(), &error) ? std::string("Saved ") + v.path : error;
}

} // namespace

bool EditorModule::showProcess() {
    openView(Workspace::Graph, editor_windows::kProcess);
    m_showProcess = true;
    m_processPlace = true;
    focusWindow(editor_windows::kProcess);
    PView& v = state();
    if (const char* file = dev::env("KHY_PROCESS_FILE"); file && *file && v.note.empty()) {
        std::snprintf(v.path, sizeof v.path, "%s", file);
        openDiagram(v);
    }
    return true;
}

bool EditorModule::processUnsaved() const { return state().edit.changed(); }

bool EditorModule::processSave(std::string* message) {
    PView& v = state();
    if (auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr) v.project = scripts->projectFolder();
    saveDiagram(v);
    const bool ok = !v.edit.changed();
    if (message) *message = ok ? "Saved the game process to " + std::string(v.path) : "Game process not saved: " + v.note;
    return ok;
}

bool EditorModule::processAction(const char* action) {
    PView& v = state();
    if (auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr) v.project = scripts->projectFolder();
    const std::string a = action;
    showProcess();
    if (a == "new") {
        v.edit.reset();
        v.scope.clear();
        v.selected.clear();
        v.fit = true;
        return true;
    }
    if (a == "sampleGood" || a == "sampleBroken") {
        v.edit.sample(a == "sampleGood" ? "good" : "broken");
        v.scope.clear();
        v.selected.clear();
        v.fit = true;
        return true;
    }
    if (a == "open") { openDiagram(v); return v.note.rfind("Opened", 0) == 0; }
    if (a == "save") { saveDiagram(v); return v.note.rfind("Saved", 0) == 0; }
    if (a == "undo") return v.edit.undo();
    if (a == "redo") return v.edit.redo();
    if (a == "tidy") { v.edit.tidy(v.scope); v.fit = true; return true; }
    if (a == "kids") { v.kids = !v.kids; v.fit = true; return true; }
    if (a == "up") { v.scope.clear(); v.selected.clear(); v.fit = true; return true; }
    if (a == "fit") { v.fit = true; return true; }
    // "watch": the first process a script loaded, as the Watch list picks it (pictures and tests; it may not be loaded yet).
    if (a == "watch") {
        auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
        if (!scripts || scripts->processes().ids().empty()) return false;
        v.live = scripts->processes().ids().front();
        if (const Process* shown = scripts->processes().process(v.live)) {
            std::string why;
            if (!v.edit.load(shown->toJson(), &why)) log::get(name())->warn("the process could not be shown for editing: {}", why);
        }
        v.scope.clear();
        v.selected.clear();
        v.fit = true;
        return true;
    }
    return false;
}

void EditorModule::processPanel() {
    if (!m_showProcess) return;
    PView& v = state();
    if (auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr) v.project = scripts->projectFolder();
    if (m_processPlace) {
        // Big and in the middle: a diagram needs room, so it floats over the scene instead of docking in the bottom panel.
        const gui::Viewport* vp = gui::mainViewport();
        gui::setNextWindowPos(glm::vec2(vp->workPos.x + vp->workSize.x * 0.5f, vp->workPos.y + vp->workSize.y * 0.5f), gui::Cond::Always, glm::vec2(0.5f, 0.5f));
        gui::setNextWindowSize(glm::vec2(vp->workSize.x * 0.86f, vp->workSize.y * 0.84f), gui::Cond::Always);
        m_processPlace = false;
    }
    const std::string title = std::string(ui::utf8(tb::Bolt).s) + "  Game process: " + v.edit.process().name + (v.edit.changed() ? " *" : "") + editor_windows::kProcess;
    if (!gui::begin(title.c_str(), &m_showProcess)) {
        gui::end();
        return;
    }
    // The running processes the scripts loaded: pick one to watch it play (its diagram is copied here, its tokens drawn).
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const ProcessRun* run = nullptr;
    if (scripts && v.live != 0) {
        run = scripts->processes().run(v.live);
        if (!run) v.live = 0;
    }
    if (v.kids) gui::pushFont(nullptr, gui::style().fontSizeBase * 1.3f);
    const float fs = gui::fontSize();

    // ---- the bar
    {
        if (ui::button(tb::FilePlus, "New", "Start over with a small game: start, then win.")) processAction("new");
        gui::sameLine();
        gui::setNextItemWidth(fs * 8.0f);
        if (gui::beginCombo("##processSample", "Samples")) {
            if (gui::selectable("Good game", false)) processAction("sampleGood");
            if (gui::selectable("Broken game", false)) processAction("sampleBroken");
            gui::endCombo();
        }
        ui::tip("A sample to learn from: a good game (coins, an exit, a timer) and a broken one (a join that waits for a way that is never taken).");
        gui::sameLine();
        if (!v.kids) {
            gui::setNextItemWidth(fs * 14.0f);
            gui::inputText("##processPath", v.path, sizeof v.path);
            ui::tip("The file Open reads and Save writes: process.gpmn.json next to game.json.");
            gui::sameLine();
            // Greyed while no file is there yet (a new game), like the Dependencies panel's Open (U3 G92).
            std::error_code there;
            const bool exists = std::filesystem::is_regular_file(inProject(v), there);
            // G782: an empty path box read "no file at  yet" (the Dependencies panel's twin).
            const std::string why = v.path[0] == '\0' ? std::string("Greyed: the path box is empty. Type a path (process.gpmn.json), then Save writes it and Open reads it back.")
                                                     : std::string("Greyed: no file at ") + v.path + " yet. Save writes it there; then Open reads it back.";
            gui::beginDisabled(!exists);
            if (ui::iconButton(tb::FolderOpen, "##processOpen", exists ? "Open the file in the path box." : why.c_str())) openDiagram(v);
            gui::endDisabled();
            gui::sameLine();
        }
        if (ui::iconButton(tb::DeviceFloppy, "##processSave", "Save the diagram as JSON to the path box (Ctrl+S).")) saveDiagram(v);
        gui::sameLine();
        gui::beginDisabled(!v.edit.canUndo());
        if (ui::iconButton(tb::ArrowBackUp, "##processUndo", "Undo the last change (Ctrl+Z).")) v.edit.undo();
        gui::endDisabled();
        gui::sameLine();
        gui::beginDisabled(!v.edit.canRedo());
        if (ui::iconButton(tb::Reload, "##processRedo", "Redo (Ctrl+Y).")) v.edit.redo();
        gui::endDisabled();
        gui::sameLine();
        if (ui::iconButton(tb::LayoutDashboard, "##processTidy", "Put the nodes where the automatic layout wants them, and keep them there.")) processAction("tidy");
        gui::sameLine();
        if (ui::iconButton(tb::Maximize, "##processFit", "Fit the whole diagram in the view.")) v.fit = true;
        gui::sameLine();
        if (ui::toggle(tb::MoodSmile, "Kids", &v.kids, "Kids mode: big shapes, few words, and a way that makes no sense is refused with the reason.")) v.fit = true;
        if (!v.scope.empty()) {
            gui::sameLine();
            if (ui::button(tb::ArrowUp, ("Out of " + v.scope).c_str(), "Back to the whole game.")) processAction("up");
        }
        if (scripts && !scripts->processes().ids().empty()) {
            gui::sameLine();
            gui::setNextItemWidth(fs * 11.0f);
            const std::string current = v.live == 0 ? "Not watching" : "Watching " + std::to_string(v.live);
            if (gui::beginCombo("##processLive", current.c_str())) {
                if (gui::selectable("Not watching", v.live == 0)) v.live = 0;
                for (int id : scripts->processes().ids()) {
                    const std::string name = "Watch " + std::to_string(id) + "  " + scripts->processes().fileOf(id);
                    if (gui::selectable(name.c_str(), v.live == id)) {
                        v.live = id;
                        if (const Process* shown = scripts->processes().process(id)) {
                            std::string why;
                            if (!v.edit.load(shown->toJson(), &why)) log::get("Editor")->warn("the process could not be shown for editing: {}", why);
                        }
                        v.scope.clear();
                        v.selected.clear();
                        v.fit = true;
                    }
                }
                gui::endCombo();
            }
            ui::tip("Watch a game process that a script loaded (process.load): the path travelled is ringed green, the tokens pulse.");
        }
    }

    // ---- the check: one line, green or red
    {
        const bool ok = v.edit.finishable();
        const glm::vec2 pos = gui::cursorScreenPos();
        const float w = gui::contentRegionAvail().x, h = fs * 1.9f;
        gui::windowDrawList().addRectFilled(pos, glm::vec2(pos.x + w, pos.y + h), ui::colour(ok ? ui::Colour::Good : ui::Colour::Bad, 0.85f), 5.0f);
        std::string line;
        if (v.kids) line = ok ? "It can be finished!" : v.edit.firstError();
        else line = ok ? "Can be finished." : "Can't be finished: " + v.edit.firstError();
        // One line: a longer message is cut with dots (the whole of it is in the list on the right).
        while (line.size() > 4 && gui::fontTextSize(gui::font(), fs, line.c_str()).x > w - fs * 3.0f) line = line.substr(0, line.size() - 4) + "..";
        gui::setCursorScreenPos(glm::vec2(pos.x + fs * 0.6f, pos.y + (h - fs) * 0.5f));
        ui::icon(ok ? tbf::CircleCheck : tb::CircleX, ui::colour(ui::Colour::Mist));
        gui::sameLine();
        gui::textUnformatted(line.c_str());
        gui::setCursorScreenPos(glm::vec2(pos.x, pos.y + h + fs * 0.3f));
        gui::dummy(glm::vec2(w, 1.0f));
        ui::itemTip("The live check (khy::Process::validate): it runs on every change. Green: every path reaches an end and nothing gets stuck.");
    }

    // ---- the body: the diagram on the left, the problems, adding and the picked node on the right
    const glm::vec2 avail = gui::contentRegionAvail();
    const float side = std::max(fs * 18.0f, avail.x * (v.kids ? 0.28f : 0.24f));
    const glm::vec2 viewSize(std::max(100.0f, avail.x - side - fs * 0.5f), std::max(100.0f, avail.y - (v.note.empty() ? 0.0f : fs * 1.4f)));
    gui::beginChild("##processView", viewSize, false, gui::WindowFlags::NoScrollbar | gui::WindowFlags::NoScrollWithMouse);
    canvas(v, run, gui::contentRegionAvail());
    gui::endChild();
    gui::sameLine();
    gui::beginChild("##processSide", glm::vec2(0.0f, viewSize.y), true);
    {
        ui::Section sec(tb::Bug, v.kids ? "What's wrong" : "Problems", true, "What stops the game from being finished, in plain words. Click one to find its node.",
                        v.edit.finishable() ? "none" : "stuck");
        if (sec) problemsList(v);
    }
    {
        ui::Section sec(tb::Plus, v.kids ? "Make" : "Add and join", true, "Add a node; with a node picked, the new one is joined after it.");
        if (sec) {
            gui::setNextItemWidth(fs * 9.0f);
            kindCombo("##processAddKind", v.addKind, v.kids, "The kind of node Add makes.");
            gui::sameLine();
            if (ui::button(tb::Plus, "Add", "Add a node of this kind; with a node picked, the new one is joined after it.")) {
                std::string why;
                const std::string id = v.edit.addNode(v.addKind, v.scope, &why);
                if (id.empty()) {
                    refuse(v, why);
                } else {
                    if (!v.selected.empty()) {
                        const std::string join = v.edit.link(v.selected, id);
                        if (!join.empty()) refuse(v, join);
                    }
                    v.selected = id;
                    v.fit = true;
                }
            }
            if (!v.kids) {
                gui::checkbox("Next way is a Recover way", &v.recover);
                ui::tip("A Recover way is the other way out of a step when it fails (die, timeout, error): drawn dashed red.");
            }
        }
    }
    {
        ui::Section sec(tb::AdjustmentsHorizontal, v.kids ? "This one" : "Picked node", true, "The picked node's settings and ways.");
        if (sec) pickedNode(v);
    }
    gui::endChild();
    if (!v.note.empty()) gui::textDisabled("%s", v.note.c_str());

    // Keys while the window has focus.
    if (gui::isWindowFocused(gui::FocusedFlags::RootAndChildWindows) && !gui::wantTextInput()) {
        claimEditKeys(EditKeys::All);
        const bool ctrl = gui::keyCtrl();
        if (ctrl && gui::isKeyPressed(khy::Key::Z)) v.edit.undo();
        if (ctrl && gui::isKeyPressed(khy::Key::Y)) v.edit.redo();
        if (ctrl && gui::isKeyPressed(khy::Key::S)) saveDiagram(v);
        if (gui::isKeyPressed(khy::Key::Delete) && !v.selected.empty()) {
            v.edit.removeNode(v.selected);
            v.selected.clear();
        }
    }
    if (v.kids) gui::popFont();
    gui::end();
}

} // namespace khy
