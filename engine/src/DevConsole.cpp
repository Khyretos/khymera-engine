#include "khy/DevConsole.h"

#include <algorithm>
#include <cstdlib>
#include <exception>
#include <iterator>

namespace khy {

DevConsole& DevConsole::get() {
    static DevConsole console;
    return console;
}

void DevConsole::add(const std::string& name, const std::string& help, Fn fn, const std::string& owner) {
    if (name.empty() || name.find(' ') != std::string::npos || !fn) return;
    m_commands[name] = Command{ name, help, owner, std::move(fn) };
}

void DevConsole::remove(const std::string& name) { m_commands.erase(name); }

void DevConsole::addScenario(const std::string& name, const std::string& help, Fn start, const std::string& owner) {
    if (name.empty() || name.find(' ') != std::string::npos || !start) return;
    m_scenarios[name] = Scenario{ name, help, owner, std::move(start) };
}

DevConsole::ScenarioRun DevConsole::parseScenarioRun(const std::vector<std::string>& args) {
    ScenarioRun r;
    bool timed = false;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (i == 0) {
            const size_t colon = a.find(':');
            r.name = a.substr(0, colon);
            if (colon != std::string::npos) {
                char* end = nullptr;
                const double s = std::strtod(a.c_str() + colon + 1, &end);
                if (end && *end == '\0' && s > 0.0) { r.seconds = s; timed = true; }
            }
            continue;
        }
        if (a == "capped") {
            r.capped = true;
            continue;
        }
        char* end = nullptr;
        const double s = std::strtod(a.c_str(), &end);
        if (!timed && !a.empty() && end && *end == '\0' && s > 0.0) {
            r.seconds = s;
            timed = true;
            continue;
        }
        r.words.push_back(a);
    }
    r.seconds = std::clamp(r.seconds, 1.0, 600.0);
    return r;
}

namespace {
template <class Map, class Pred>
void eraseIf(Map& map, Pred drop) {
    for (auto it = map.begin(); it != map.end();) it = drop(it->second.owner) ? map.erase(it) : std::next(it);
}
} // namespace

void DevConsole::removeOwner(const std::string& owner) {
    const auto same = [&](const std::string& o) { return o == owner; };
    eraseIf(m_commands, same);
    eraseIf(m_scenarios, same);
}

void DevConsole::removeOwnersStartingWith(const std::string& prefix) {
    const auto starts = [&](const std::string& o) { return o.compare(0, prefix.size(), prefix) == 0; };
    eraseIf(m_commands, starts);
    eraseIf(m_scenarios, starts);
}

std::vector<std::string> DevConsole::split(const std::string& line) {
    std::vector<std::string> out;
    std::string word;
    bool quoted = false, any = false;
    for (char c : line) {
        if (c == '"') {
            quoted = !quoted;
            any = true;
        } else if ((c == ' ' || c == '\t') && !quoted) {
            if (any) out.push_back(word);
            word.clear();
            any = false;
        } else {
            word += c;
            any = true;
        }
    }
    if (any) out.push_back(word);
    return out;
}

void DevConsole::print(const std::string& text) {
    size_t start = 0;
    while (start <= text.size()) {
        const size_t end = text.find('\n', start);
        m_log.push_back(text.substr(start, end == std::string::npos ? std::string::npos : end - start));
        ++m_printed;
        if (end == std::string::npos) break;
        start = end + 1;
    }
    while (m_log.size() > kMaxLog) m_log.pop_front();
}

std::string DevConsole::run(const std::string& typed) {
    const size_t a = typed.find_first_not_of(" \t");
    const size_t b = typed.find_last_not_of(" \t");
    const std::string line = a == std::string::npos ? std::string() : typed.substr(a, b - a + 1);
    const std::vector<std::string> words = split(line);
    m_historyAt = static_cast<int>(m_history.size());
    if (words.empty()) return {};
    if (m_history.empty() || m_history.back() != line) m_history.push_back(line);
    if (m_history.size() > 100) m_history.erase(m_history.begin());
    m_historyAt = static_cast<int>(m_history.size());
    print("> " + line);
    const auto it = m_commands.find(words[0]);
    std::string said;
    if (it == m_commands.end()) {
        said = "No command '" + words[0] + "'. Type help for the list.";
    } else {
        const std::string outer = m_rest;
        const size_t gap = line.find_first_of(" \t");
        const size_t from = gap == std::string::npos ? std::string::npos : line.find_first_not_of(" \t", gap);
        m_rest = from == std::string::npos ? std::string() : line.substr(from);
        try {
            said = it->second.fn(std::vector<std::string>(words.begin() + 1, words.end()));
        } catch (const std::exception& e) {
            said = words[0] + " failed: " + e.what();
        }
        m_rest = outer;
    }
    if (!said.empty()) print(said);
    return said;
}

std::vector<std::string> DevConsole::complete(const std::string& prefix) const {
    std::vector<std::string> out;
    for (const auto& [name, c] : m_commands)
        if (name.compare(0, prefix.size(), prefix) == 0) out.push_back(name);
    return out;
}

std::string DevConsole::completeLine(const std::string& line) const {
    if (line.find(' ') != std::string::npos) return line; // past the name: nothing to finish
    const std::vector<std::string> all = complete(line);
    if (all.empty()) return line;
    if (all.size() == 1) return all[0] + " ";
    std::string common = all[0];
    for (const std::string& s : all) {
        size_t n = 0;
        while (n < common.size() && n < s.size() && common[n] == s[n]) ++n;
        common.resize(n);
    }
    return common.size() > line.size() ? common : line;
}

std::string DevConsole::historyStep(int direction) {
    if (m_history.empty()) return {};
    m_historyAt = std::clamp(m_historyAt + direction, 0, static_cast<int>(m_history.size()));
    return m_historyAt < static_cast<int>(m_history.size()) ? m_history[static_cast<size_t>(m_historyAt)] : std::string();
}

bool DevConsole::flag(const std::string& name) const {
    const auto it = m_flags.find(name);
    return it != m_flags.end() && it->second;
}

void DevConsole::setFlag(const std::string& name, bool on) {
    if (flag(name) == on && m_flags.count(name)) return;
    m_flags[name] = on;
    if (m_onFlag) m_onFlag(name, on);
}

} // namespace khy
