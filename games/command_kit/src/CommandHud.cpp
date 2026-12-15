#include "CommandHud.h"

#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/RmlTextSafety.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/UiModule.h"
#include "khy/ui/Page.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace command_kit {

namespace {

std::string px(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.0fpx", static_cast<double>(v));
    return buf;
}

} // namespace

CommandHud::CommandHud(khy::Application& app) : m_app(app) {}

CommandHud::~CommandHud() = default;

namespace ui = khy::ui;

namespace {

ui::Value buttonsValue(const std::vector<CommandHud::ButtonView>& items) {
    ui::Value list = ui::Value::list();
    for (const auto& b : items) {
        ui::Value v = ui::Value::object();
        v["icon"] = b.icon; v["label"] = b.label; v["key"] = b.key; v["on"] = b.on;
        list.push(std::move(v));
    }
    return list;
}

ui::Value linesValue(const std::vector<CommandHud::LineView>& items) {
    ui::Value list = ui::Value::list();
    for (const auto& l : items) {
        ui::Value v = ui::Value::object();
        v["text"] = l.text; v["color"] = l.color;
        list.push(std::move(v));
    }
    return list;
}

ui::Value metersValue(const std::vector<CommandHud::MeterView>& items) {
    ui::Value list = ui::Value::list();
    for (const auto& m : items) {
        ui::Value v = ui::Value::object();
        v["icon"] = m.icon; v["label"] = m.label; v["width"] = m.width; v["color"] = m.color;
        list.push(std::move(v));
    }
    return list;
}

ui::Value itemsValue(const std::vector<CommandHud::Item>& items) {
    ui::Value list = ui::Value::list();
    for (const auto& it : items) {
        ui::Value v = ui::Value::object();
        v["icon"] = it.icon; v["label"] = it.label; v["left"] = it.left; v["top"] = it.top; v["picked"] = it.picked;
        list.push(std::move(v));
    }
    return list;
}

} // namespace

bool CommandHud::build(const std::string& title) {
    m_title = title;
    m_page = std::make_unique<ui::Page>(m_app, "cmd");
    for (const char* name : { "buttons", "lines", "meters", "items" }) m_page->declare(name, ui::Value::list());
    m_page->declare("title", m_title);
    for (const char* name : { "hint", "toast" }) m_page->declare(name, std::string());
    for (const char* name : { "box_left", "box_top", "box_width", "box_height", "wheel_left", "wheel_top" }) m_page->declare(name, "0px");
    for (const char* name : { "reticle", "box", "wheel_open" }) m_page->declare(name, false);
    m_page->on("press", [this](const ui::Args& args) {
        if (!args.empty() && onButton) onButton(args[0].asInt());
    });
    if (!m_page->load("ui/command_hud.rml")) {
        khy::log::get("CommandHud")->warn("could not load ui/command_hud.rml");
        return false;
    }
    m_page->show();
    return true;
}

bool CommandHud::touch() const {
    const khy::InputModule* in = m_app.getModule<khy::InputModule>();
    return in && in->promptStyle() == khy::PromptStyle::Touch;
}

std::string CommandHud::prompts(const std::string& text) const {
    const khy::InputModule* in = m_app.getModule<khy::InputModule>();
    return in ? in->promptText(text) : khy::escapeRmlText(text);
}

void CommandHud::setButtons(std::vector<Button> buttons) {
    std::vector<ButtonView> next;
    // On a touch screen the buttons are tapped themselves: no key under them.
    const bool fingers = touch();
    next.reserve(buttons.size());
    for (Button& b : buttons) next.push_back({ std::move(b.icon), std::move(b.label), fingers ? std::string() : prompts(b.key), b.on });
    bool same = next.size() == m_buttons.size();
    for (size_t i = 0; same && i < next.size(); ++i)
        same = next[i].icon == m_buttons[i].icon && next[i].label == m_buttons[i].label && next[i].key == m_buttons[i].key &&
               next[i].on == m_buttons[i].on;
    if (same) return;
    m_buttons = std::move(next);
    if (m_page) m_page->set("buttons", buttonsValue(m_buttons));
}

void CommandHud::setWheel(std::vector<WheelItem> items) { m_wheel = std::move(items); }

void CommandHud::setLines(std::vector<Line> lines) {
    std::vector<LineView> next;
    next.reserve(lines.size());
    for (Line& l : lines) next.push_back({ std::move(l.text), std::move(l.color) });
    bool same = next.size() == m_lines.size();
    for (size_t i = 0; same && i < next.size(); ++i) same = next[i].text == m_lines[i].text && next[i].color == m_lines[i].color;
    if (same) return;
    m_lines = std::move(next);
    if (m_page) m_page->set("lines", linesValue(m_lines));
}

void CommandHud::setMeters(const std::vector<Meter>& meters) {
    std::vector<MeterView> next;
    for (const Meter& m : meters) {
        // Whole percents: the bar only redraws when it really moves.
        const int pct = int(std::lround(std::clamp(m.value, 0.0f, 1.0f) * 100.0f));
        next.push_back({ m.icon, m.label, std::to_string(pct) + "%", m.color });
    }
    bool same = next.size() == m_meters.size();
    for (size_t i = 0; same && i < next.size(); ++i)
        same = next[i].icon == m_meters[i].icon && next[i].label == m_meters[i].label && next[i].width == m_meters[i].width &&
               next[i].color == m_meters[i].color;
    if (same) return;
    m_meters = std::move(next);
    if (m_page) m_page->set("meters", metersValue(m_meters));
}

void CommandHud::setHint(const std::string& text) {
    const std::string hint = prompts(text);
    if (hint == m_hint) return;
    m_hint = hint;
    if (m_page) m_page->set("hint", m_hint);
}

void CommandHud::toast(const std::string& text, float seconds) {
    m_toastLeft = seconds;
    if (text == m_toast) return;
    m_toast = text;
    if (m_page) m_page->set("toast", m_toast);
}

bool CommandHud::syncCover() {
    if (!m_page || !m_page->loaded()) return false;
    const auto* shell = m_app.getModule<khy::GameShellModule>();
    if (!shell) return false;
    const bool covered = shell->coversGame();
    if (covered == m_page->visible()) {
        if (covered) m_page->hide();
        else m_page->show();
    }
    return covered;
}

void CommandHud::update(const CommandInput::Frame& in, float dt) {
    if (!m_page || !m_page->loaded()) return;
    // G850: the game's menu (title, pause, settings) has the screen: the squad panel and the order buttons would show through its
    // see-through box on a phone (Platoon, 64bfb2a0a).
    if (syncCover()) return;
    // Window points -> the UI's pixels (the UI covers the screen's safe area).
    const khy::UiModule* ui = m_app.getModule<khy::UiModule>();
    const float scale = m_app.window().pixelsPerPoint();
    auto toUi = [&](glm::vec2 points) { return ui ? ui->toContext(points) : points * scale; };
    m_page->setClass("root", "touch", touch());
    auto set = [this](auto& field, const auto& value, const char* var) {
        if (field == value) return;
        field = value;
        m_page->set(var, field);
    };
    if (m_toastLeft > 0.0f) {
        m_toastLeft -= dt;
        if (m_toastLeft <= 0.0f) set(m_toast, std::string(), "toast");
    }
    set(m_reticle, in.reticle && !in.wheelOpen, "reticle");
    set(m_box, in.dragging, "box");
    if (in.dragging) {
        const glm::vec2 mn = toUi(glm::min(in.boxA, in.boxB)), mx = toUi(glm::max(in.boxA, in.boxB));
        set(m_boxLeft, px(mn.x), "box_left");
        set(m_boxTop, px(mn.y), "box_top");
        set(m_boxWidth, px(mx.x - mn.x), "box_width");
        set(m_boxHeight, px(mx.y - mn.y), "box_height");
    }
    set(m_wheelOpen, in.wheelOpen, "wheel_open");
    if (in.wheelOpen) {
        const glm::vec2 c = toUi(in.wheelCenter);
        set(m_wheelLeft, px(c.x), "wheel_left");
        set(m_wheelTop, px(c.y), "wheel_top");
        // Items on a ring around the centre (the wheel's own directions).
        khy::RadialMenu ring(static_cast<int>(m_wheel.size()));
        const float radius = 120.0f * scale;
        std::vector<Item> items;
        for (size_t i = 0; i < m_wheel.size(); ++i) {
            const glm::vec2 d = ring.direction(static_cast<int>(i)) * radius;
            items.push_back({ m_wheel[i].icon, m_wheel[i].label, px(d.x), px(d.y), static_cast<int>(i) == in.wheelPicked });
        }
        bool same = items.size() == m_items.size();
        for (size_t i = 0; same && i < items.size(); ++i)
            same = items[i].left == m_items[i].left && items[i].top == m_items[i].top && items[i].picked == m_items[i].picked &&
                   items[i].label == m_items[i].label;
        if (!same) {
            m_items = std::move(items);
            m_page->set("items", itemsValue(m_items));
        }
    }
}

float CommandHud::barTopPixels() const {
    if (!m_page || !m_page->loaded() || !m_page->has("bar")) return 0.0f;
    const khy::ui::Box b = m_page->box("bar");
    if (b.width <= 0.0f || b.height <= 0.0f) return 0.0f;
    const khy::UiModule* ui = m_app.getModule<khy::UiModule>();
    return b.y + (ui ? ui->frameOrigin().y : 0.0f); // the page's pixels start at the safe area
}

bool CommandHud::overButtons(const glm::vec2& points) { return m_page && m_page->over("bar", points.x, points.y); }

} // namespace command_kit
