#include "khy/Wires.h"
#include "khy/Isolation.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace khy {

using nlohmann::json;

std::string WireSet::toJson() const {
    json j;
    j["version"] = 1;
    j["wires"] = json::array();
    for (const Wire& w : wires) {
        json o;
        o["from"] = w.from;
        o["output"] = w.output;
        o["to"] = w.to;
        o["input"] = w.input;
        if (!w.arg.empty()) o["arg"] = w.arg;
        if (w.delay != 0.0f) o["delay"] = w.delay;
        if (w.once) o["once"] = true;
        j["wires"].push_back(o);
    }
    return j.dump(2) + "\n";
}

bool WireSet::fromJson(const std::string& text, std::string* error) {
    const json j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        if (error) *error = "not JSON, or not an object";
        return false;
    }
    std::vector<Wire> read;
    if (const auto it = j.find("wires"); it != j.end() && it->is_array())
        for (const json& o : *it) {
            if (!o.is_object()) continue;
            Wire w;
            w.from = o.value("from", std::string());
            w.output = o.value("output", std::string());
            w.to = o.value("to", std::string());
            w.input = o.value("input", std::string());
            w.arg = o.value("arg", std::string());
            w.delay = std::max(o.value("delay", 0.0f), 0.0f);
            w.once = o.value("once", false);
            if (w.from.empty() || w.output.empty() || w.to.empty() || w.input.empty()) continue; // not a whole wire
            read.push_back(std::move(w));
        }
    wires = std::move(read);
    return true;
}

bool WireSet::load(const std::string& file, std::string* error) {
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) {
        wires.clear();
        return true;
    }
    isolation::ifstream in(file, std::ios::binary);
    if (!in) {
        if (error) *error = "can't read " + file;
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    std::string why;
    if (!fromJson(ss.str(), &why)) {
        if (error) *error = file + ": " + why;
        return false;
    }
    return true;
}

bool WireSet::save(const std::string& file, std::string* error) const {
    const std::string tmp = file + ".tmp";
    {
        khy::isolation::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (error) *error = "can't write " + tmp;
            return false;
        }
        out << toJson();
        if (!out) {
            if (error) *error = "writing " + tmp + " failed";
            return false;
        }
    }
    std::error_code ec;
    khy::isolation::rename(tmp, file, ec);
    if (ec) {
        if (error) *error = "can't replace " + file + ": " + ec.message();
        return false;
    }
    return true;
}

namespace {
std::string quoted(const std::string& s) {
    std::string out = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}
} // namespace

std::string WireSet::toLua() const {
    std::string out = "-- wires.json, as Lua (khy/Wires.h): each wire listens to an output and sends an input.\n";
    for (const Wire& w : wires) {
        const std::string send = "wire.send(" + quoted(w.to) + ", " + quoted(w.input) + ", arg)";
        std::string body = send;
        if (w.delay > 0.0f) {
            std::ostringstream d;
            d << w.delay;
            body = "timer.Simple(" + d.str() + ", function() " + send + " end)";
        }
        out += "wire.on(" + quoted(w.from) + ", " + quoted(w.output) + ", function(arg)\n";
        if (!w.arg.empty()) out += "  arg = arg or " + quoted(w.arg) + "\n";
        out += "  " + body + "\n";
        out += w.once ? "end, { once = true })\n" : "end)\n";
    }
    return out;
}

void WireBus::setWires(WireSet wires) {
    m_wires = std::move(wires);
    m_queue.clear();
    m_spent.clear();
    m_sent.assign(m_wires.wires.size(), 0);
    m_last.assign(m_wires.wires.size(), -1.0);
}

void WireBus::addThing(WireThing thing, std::map<std::string, Handler> handlers) {
    const std::string name = thing.name;
    for (const auto& [input, h] : handlers)
        if (std::find(thing.inputs.begin(), thing.inputs.end(), input) == thing.inputs.end()) thing.inputs.push_back(input);
    m_things[name] = std::move(thing);
    m_handlers[name] = std::move(handlers);
}

bool WireBus::removeThing(const std::string& name) {
    m_handlers.erase(name);
    return m_things.erase(name) > 0;
}

void WireBus::removeFrom(const std::string& source) {
    if (source.empty()) return;
    for (auto it = m_things.begin(); it != m_things.end();) {
        if (it->second.source == source) {
            m_handlers.erase(it->first);
            it = m_things.erase(it);
        } else {
            ++it;
        }
    }
}

const WireThing* WireBus::thing(const std::string& name) const {
    const auto it = m_things.find(name);
    return it == m_things.end() ? nullptr : &it->second;
}

std::vector<std::string> WireBus::thingNames() const {
    std::vector<std::string> out;
    out.reserve(m_things.size());
    for (const auto& [name, t] : m_things) out.push_back(name);
    return out;
}

void WireBus::setPosition(const std::string& name, const glm::vec3& at) {
    if (const auto it = m_things.find(name); it != m_things.end()) {
        it->second.position = at;
        it->second.hasPosition = true;
    }
}

int WireBus::fire(const std::string& thing, const std::string& output, const std::string& arg) {
    if (observer) observer(thing, output);
    int started = 0;
    for (size_t i = 0; i < m_wires.wires.size(); ++i) {
        const Wire& w = m_wires.wires[i];
        if (w.from != thing || w.output != output || m_spent.count(i)) continue;
        ++started;
        if (w.delay > 0.0f) m_queue.push_back({ m_time + double(w.delay), i, 0, arg });
        else deliver(i, arg);
    }
    for (const Owned& o : m_owned) {
        if (o.wire.from != thing || o.wire.output != output || o.spent) continue;
        ++started;
        if (o.wire.delay > 0.0f) m_queue.push_back({ m_time + double(o.wire.delay), 0, o.id, arg });
        else deliverOwned(o.id, arg);
    }
    return started;
}

void WireBus::addOwned(const std::string& owner, const std::vector<Wire>& wires) {
    for (const Wire& w : wires) m_owned.push_back({ m_ownedNext++, owner, w, false });
}

void WireBus::removeOwned(const std::string& owner) {
    m_owned.erase(std::remove_if(m_owned.begin(), m_owned.end(), [&](const Owned& o) { return o.owner == owner; }), m_owned.end());
}

void WireBus::deliverOwned(uint64_t id, const std::string& arg) {
    for (Owned& o : m_owned)
        if (o.id == id) {
            if (o.wire.once && o.spent) return;
            o.spent = o.spent || o.wire.once;
            const Wire w = o.wire; // by value: a handler may remove the owner
            send(w.to, w.input, arg.empty() ? w.arg : arg, w.from, w.output);
            return;
        }
}

void WireBus::deliver(size_t index, const std::string& arg) {
    if (index >= m_wires.wires.size()) return; // the wires changed while it waited
    const Wire w = m_wires.wires[index]; // by value: a handler may edit the set
    if (w.once && !m_spent.insert(index).second) return;
    if (index >= m_sent.size()) {
        m_sent.resize(m_wires.wires.size(), 0);
        m_last.resize(m_wires.wires.size(), -1.0);
    }
    ++m_sent[index];
    m_last[index] = m_time;
    send(w.to, w.input, arg.empty() ? w.arg : arg, w.from, w.output);
}

bool WireBus::send(const std::string& thing, const std::string& input, const std::string& arg, const std::string& from, const std::string& output) {
    if (const auto t = m_handlers.find(thing); t != m_handlers.end())
        if (const auto h = t->second.find(input); h != t->second.end()) {
            Handler fn = h->second; // by value: it may remove the thing
            if (fn) fn(arg);
            return true;
        }
    return unhandled ? unhandled(thing, input, arg, from, output) : false;
}

void WireBus::update(float dt) {
    m_time += double(dt);
    if (m_queue.empty()) return;
    std::vector<Due> due, later;
    for (Due& d : m_queue) (d.at <= m_time ? due : later).push_back(std::move(d));
    m_queue = std::move(later);
    std::stable_sort(due.begin(), due.end(), [](const Due& a, const Due& b) { return a.at < b.at; });
    for (const Due& d : due) {
        if (d.owned) deliverOwned(d.owned, d.arg);
        else deliver(d.wire, d.arg);
    }
}

} // namespace khy
