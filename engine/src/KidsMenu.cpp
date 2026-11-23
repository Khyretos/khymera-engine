#include "kke/KidsMenu.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace kke {

bool menuInputFromName(const std::string& name, MenuInput& out) {
    static const std::pair<const char*, MenuInput> all[] = { { "up", MenuInput::Up },       { "down", MenuInput::Down },     { "left", MenuInput::Left },
                                                             { "right", MenuInput::Right }, { "accept", MenuInput::Accept }, { "back", MenuInput::Back } };
    for (const auto& [n, v] : all)
        if (name == n) {
            out = v;
            return true;
        }
    return false;
}

namespace {

GoalParam number(const char* key, const char* label, double min, double max, double step, double value) {
    GoalParam p;
    p.key = key;
    p.label = label;
    p.number = true;
    p.min = min;
    p.max = max;
    p.step = step;
    p.value = value;
    return p;
}
GoalParam pick(const char* key, const char* label, const char* kind) {
    GoalParam p;
    p.key = key;
    p.label = label;
    p.number = false;
    p.kind = kind;
    return p;
}

std::string text(const std::map<std::string, std::string>& m, const char* key, const char* fallback) {
    const auto it = m.find(key);
    return it == m.end() || it->second.empty() ? fallback : it->second;
}
double num(const std::map<std::string, double>& m, const char* key, double fallback) {
    const auto it = m.find(key);
    return it == m.end() ? fallback : it->second;
}

// Adds a node with settings, joined after `after` (when not empty); returns its id.
std::string add(ProcessEdit& e, ProcessKind kind, const std::vector<std::pair<const char*, nlohmann::json>>& settings, const std::string& after = {}) {
    const std::string id = e.addNode(kind);
    for (const auto& [k, v] : settings) e.setSetting(id, k, v);
    if (!after.empty()) e.link(after, id);
    return id;
}

} // namespace

const std::vector<Goal>& goals() {
    static const std::vector<Goal> list = {
        { "reach", "Reach the end", "Get to a place to win.", { pick("zone", "Where", "zone") } },
        { "race", "Race against the clock", "Reach the place before the time runs out.", { pick("zone", "Where", "zone"), number("seconds", "Time (seconds)", 10, 600, 10, 120) } },
        { "collect", "Collect things", "Get some things, then reach the place.",
          { pick("item", "What", "item"), number("count", "How many", 1, 100, 1, 5), pick("zone", "Then go to", "zone") } },
        { "destroy", "Break things", "Break a number of things to win.", { pick("set", "What", "set"), number("count", "How many", 1, 500, 1, 10) } },
        { "city", "Break the city", "Break part of the city before time runs out.",
          { pick("set", "What", "set"), number("percent", "How much (percent)", 10, 100, 10, 50), number("seconds", "Time (seconds)", 30, 900, 30, 180) } },
        { "defeat", "Beat all the enemies", "Beat every enemy to win.", { pick("group", "Who", "group") } },
        { "sandbox", "Just play", "No goal: play around, then finish when you like.", {} },
    };
    return list;
}

bool makeGoal(const std::string& id, const std::map<std::string, std::string>& names, const std::map<std::string, double>& numbers, ProcessEdit& e,
                std::string* error) {
    e.reset(id);
    e.unlink(0); // start -> win goes: the preset joins its own
    const std::string zone = text(names, "zone", "goal"), item = text(names, "item", "coin"), set = text(names, "set", "things"), group = text(names, "group", "enemies");
    if (id == "reach") {
        e.link("start", add(e, ProcessKind::Area, { { "zone", zone } }));
        e.link("area1", "win");
    } else if (id == "race") {
        const std::string race = add(e, ProcessKind::First, {}, "start");
        const std::string area = add(e, ProcessKind::Area, { { "zone", zone } }, race);
        e.link(area, "win");
        const std::string clock = add(e, ProcessKind::Timer, { { "seconds", num(numbers, "seconds", 120) } }, race);
        e.link(clock, add(e, ProcessKind::Lose, {}));
    } else if (id == "collect") {
        const std::string c = add(e, ProcessKind::Collect, { { "item", item }, { "count", num(numbers, "count", 5) } }, "start");
        const std::string a = add(e, ProcessKind::Area, { { "zone", zone } }, c);
        e.link(a, "win");
    } else if (id == "destroy") {
        const std::string d = add(e, ProcessKind::Destroy, { { "of", set }, { "count", num(numbers, "count", 10) } }, "start");
        e.link(d, "win");
    } else if (id == "city") {
        const std::string race = add(e, ProcessKind::First, {}, "start");
        const std::string d = add(e, ProcessKind::Destroy, { { "of", set }, { "percent", num(numbers, "percent", 50) } }, race);
        e.link(d, "win");
        const std::string clock = add(e, ProcessKind::Timer, { { "seconds", num(numbers, "seconds", 180) } }, race);
        e.link(clock, add(e, ProcessKind::Lose, {}));
    } else if (id == "defeat") {
        const std::string d = add(e, ProcessKind::Defeat, { { "group", group } }, "start");
        e.link(d, "win");
    } else if (id == "sandbox") {
        const std::string m = add(e, ProcessKind::Message, { { "name", "finish" } }, "start");
        e.link(m, "win");
    } else {
        if (error) *error = "there is no goal called '" + id + "'";
        return false;
    }
    return true;
}

KidsMenu::KidsMenu() { open(); }

void KidsMenu::setNames(const std::string& kind, std::vector<std::string> names) { m_names[kind] = std::move(names); }

void KidsMenu::open() {
    m_screen = Screen::Goals;
    m_goal = 0;
    m_focus = 0;
    m_message.clear();
    m_finishable = false;
    m_edit.reset();
}

std::vector<std::string> KidsMenu::names(const GoalParam& p) const {
    const auto it = m_names.find(p.kind);
    if (it != m_names.end() && !it->second.empty()) return it->second;
    static const std::map<std::string, std::string> defaults = { { "zone", "goal" }, { "item", "coin" }, { "set", "things" }, { "group", "enemies" } };
    const auto d = defaults.find(p.kind);
    return { d == defaults.end() ? std::string("thing") : d->second };
}

std::string KidsMenu::valueText(const GoalParam& p, size_t index) const {
    if (p.number) {
        char buf[48];
        std::snprintf(buf, sizeof buf, "%g", m_numbers[index]);
        return buf;
    }
    const std::vector<std::string> n = names(p);
    return n[std::min(m_choices[index], n.size() - 1)];
}

void KidsMenu::make() {
    const Goal& g = goals()[m_goal];
    std::map<std::string, std::string> nm;
    std::map<std::string, double> nu;
    for (size_t i = 0; i < g.params.size(); ++i) {
        if (g.params[i].number) nu[g.params[i].key] = m_numbers[i];
        else nm[g.params[i].key] = valueText(g.params[i], i);
    }
    std::string error;
    makeGoal(g.id, nm, nu, m_edit, &error);
    m_finishable = m_edit.finishable();
    m_message = m_finishable ? "It can be finished!" : m_edit.firstError();
}

bool KidsMenu::input(MenuInput in) {
    if (m_screen == Screen::Played) return false;
    const Goal& g = goals()[m_goal];
    auto rows = [&]() -> size_t {
        switch (m_screen) {
        case Screen::Goals: return goals().size();
        case Screen::Params: return g.params.size() + 1; // the params, then "Make it"
        default: return 3;                               // Play it, Change it, Start over
        }
    };
    const size_t n = rows();
    switch (in) {
    case MenuInput::Up:
        m_focus = (m_focus + n - 1) % n;
        return true;
    case MenuInput::Down:
        m_focus = (m_focus + 1) % n;
        return true;
    case MenuInput::Left:
    case MenuInput::Right: {
        if (m_screen != Screen::Params || m_focus >= g.params.size()) return false;
        const GoalParam& p = g.params[m_focus];
        const double dir = in == MenuInput::Right ? 1.0 : -1.0;
        if (p.number) {
            m_numbers[m_focus] = std::clamp(m_numbers[m_focus] + dir * p.step, p.min, p.max);
        } else {
            const size_t count = names(p).size();
            m_choices[m_focus] = (m_choices[m_focus] + count + (dir > 0 ? 1 : count - 1)) % count;
        }
        return true;
    }
    case MenuInput::Back:
        if (m_screen == Screen::Params) {
            m_screen = Screen::Goals;
            m_focus = m_goal;
            return true;
        }
        if (m_screen == Screen::Made) {
            m_screen = Screen::Params;
            m_focus = 0;
            return true;
        }
        return false;
    case MenuInput::Accept:
        if (m_screen == Screen::Goals) {
            m_goal = m_focus;
            const Goal& chosen = goals()[m_goal];
            m_numbers.assign(chosen.params.size(), 0.0);
            m_choices.assign(chosen.params.size(), 0);
            for (size_t i = 0; i < chosen.params.size(); ++i) m_numbers[i] = chosen.params[i].value;
            m_focus = 0;
            if (chosen.params.empty()) {
                make();
                m_screen = Screen::Made;
            } else {
                m_screen = Screen::Params;
            }
            return true;
        }
        if (m_screen == Screen::Params) {
            if (m_focus < g.params.size()) return input(MenuInput::Right); // accept on a row steps it on, so one button is enough
            make();
            m_screen = Screen::Made;
            m_focus = 0;
            return true;
        }
        // Made
        if (m_focus == 0) {
            m_finishable = m_edit.finishable(); // checked again: the diagram may have been changed since it was made
            m_message = m_finishable ? "It can be finished!" : m_edit.firstError();
            if (!m_finishable) return true;     // a game that cannot be finished is not played: the screen says why
            m_screen = Screen::Played;
        } else if (m_focus == 1) {
            m_screen = g.params.empty() ? Screen::Goals : Screen::Params;
            m_focus = 0;
        } else {
            open();
        }
        return true;
    }
    return false;
}

MenuView KidsMenu::view() const {
    MenuView v;
    const Goal& g = goals()[m_goal];
    switch (m_screen) {
    case Screen::Goals:
        v.title = "What is the goal?";
        v.hint = "Up and down to look, A to pick.";
        for (size_t i = 0; i < goals().size(); ++i) v.rows.push_back({ goals()[i].title, goals()[i].blurb, i == m_focus, false });
        break;
    case Screen::Params:
        v.title = g.title;
        v.hint = "Left and right to change, A on Make it, B to go back.";
        for (size_t i = 0; i < g.params.size(); ++i) v.rows.push_back({ g.params[i].label, valueText(g.params[i], i), i == m_focus, true });
        v.rows.push_back({ "Make it", "", m_focus == g.params.size(), false });
        break;
    case Screen::Made:
    case Screen::Played:
        v.title = g.title;
        v.hint = "Up and down, A to choose.";
        v.message = m_message;
        v.finishable = m_finishable;
        v.rows = { { "Play it", m_finishable ? "" : "(it cannot be finished yet)", m_focus == 0, false }, { "Change it", "", m_focus == 1, false }, { "Start over", "", m_focus == 2, false } };
        v.done = m_screen == Screen::Played;
        break;
    }
    v.focus = static_cast<int>(m_focus);
    return v;
}

} // namespace kke
