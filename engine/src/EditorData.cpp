// The editor's Game data panel: a data file as Inspector rows (khy/EditorData.h).
#include "khy/EditorData.h"

#include "khy/DataFile.h"
#include "khy/GameData.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <system_error>
#include <utility>

namespace khy::editor {

namespace fs = std::filesystem;

namespace {

std::string dataPointerPart(const std::string& key) {
    std::string out;
    for (char c : key) {
        if (c == '~') out += "~0";
        else if (c == '/') out += "~1";
        else out += c;
    }
    return out;
}

// {"x", "y", "z"} numbers and nothing else: a Vec, as data.load reads it (ScriptVM::jsonIsVec; this file has no Lua).
bool dataIsVec(const nlohmann::json& j) {
    if (!j.is_object() || j.size() != 3) return false;
    for (const char* k : { "x", "y", "z" }) {
        const auto it = j.find(k);
        if (it == j.end() || !it->is_number()) return false;
    }
    return true;
}

// "// what" keys are notes for people (data.load leaves them out); "// price" next to "price" is that row's tip.
bool dataNote(const std::string& key) { return key.rfind("//", 0) == 0; }

// A float as a file wants it: 0.8, not 0.800000011920929 (the panel's values are floats).
double dataTidy(float v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.6g", double(v));
    return std::strtod(b, nullptr);
}

// A Float row's value as the file keeps it: always a decimal number (6.0 stays 6.0, so Lua still reads a float).
nlohmann::json dataNumberJson(float v) { return dataTidy(v); }

std::string dataLabel(std::string key) {
    std::replace(key.begin(), key.end(), '_', ' ');
    return key;
}

// What a list item is called in a section title: its "id" or "name" when it has one, else its place ("#2").
std::string dataItemName(const nlohmann::json& item, size_t index) {
    if (item.is_object())
        for (const char* field : { "id", "name" })
            if (const auto it = item.find(field); it != item.end() && it->is_string() && !it->get_ref<const std::string&>().empty())
                return it->get<std::string>();
    return "#" + std::to_string(index + 1);
}

// Splits a JSON pointer into its parts ("/a/b" -> a, b).
std::vector<std::string> dataParts(const std::string& pointer) {
    std::vector<std::string> out;
    size_t at = 0;
    while (at < pointer.size()) {
        const size_t next = pointer.find('/', at + 1);
        out.push_back(pointer.substr(at + 1, next == std::string::npos ? std::string::npos : next - at - 1));
        if (next == std::string::npos) break;
        at = next;
    }
    return out;
}

} // namespace

void DataEditor::State::fill() {
    full = doc;
    if (GameData::likesOn()) GameData::fillLikes(full);
}

const nlohmann::json* DataEditor::schemaFor(const nlohmann::json& schema, const std::string& pointer) {
    if (!schema.is_object()) return nullptr;
    if (const auto it = schema.find(schemaKey(pointer)); it != schema.end() && it->is_object()) return &*it;
    // Else the most exact key whose * stand for any part ("/vehicles/*/model" for "/vehicles/Roller/model").
    const std::vector<std::string> parts = dataParts(pointer);
    const nlohmann::json* best = nullptr;
    size_t bestStars = parts.size() + 1;
    for (const auto& [key, value] : schema.items()) {
        if (!value.is_object() || key.empty() || key[0] != '/') continue;
        const std::vector<std::string> pattern = dataParts(key);
        if (pattern.size() != parts.size()) continue;
        size_t stars = 0;
        bool match = true;
        for (size_t i = 0; i < parts.size() && match; ++i) {
            if (pattern[i] == "*") ++stars;
            else match = pattern[i] == parts[i];
        }
        if (match && stars < bestStars) {
            best = &value;
            bestStars = stars;
        }
    }
    return best;
}

std::string DataEditor::schemaKey(const std::string& pointer) {
    std::string out;
    size_t at = 0;
    while (at < pointer.size()) {
        const size_t next = pointer.find('/', at + 1);
        const std::string part = pointer.substr(at, next == std::string::npos ? std::string::npos : next - at); // "/2"
        const bool index = part.size() > 1 && std::all_of(part.begin() + 1, part.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
        out += index ? "/*" : part;
        if (next == std::string::npos) break;
        at = next;
    }
    return out;
}

bool DataEditor::open(GameData& store, const std::string& name, std::string* error) {
    auto st = std::make_shared<State>();
    st->store = &store;
    st->name = name;
    st->beforeFirstWrite = beforeFirstWrite;
    // Read here, not with store.load: that notes the file's time for the game's own watch, and a change the game has
    // not taken in yet must stay a change.
    if (!GameData::validName(name)) {
        if (error) *error = "'" + name + "' is not a data name";
        return false;
    }
    const fs::path full = store.dataFolder() / name;
    datafile::Loaded first;
    if (store.dataFolder().empty() || !datafile::load(full.parent_path(), full.filename().string(), first, error)) {
        m_state = std::move(st); // open but empty: refresh() reads it once it can be read (a half-saved file)
        return false;
    }
    st->doc = std::move(first.data);
    st->fill();
    std::error_code ec;
    st->time = fs::last_write_time(first.file, ec);
    const std::string schemaStem = full.filename().string() + ".schema";
    if (datafile::exists(full.parent_path(), schemaStem)) {
        datafile::Loaded loaded;
        std::string why;
        if (datafile::load(full.parent_path(), schemaStem, loaded, &why) && loaded.data.is_object()) st->schema = std::move(loaded.data);
    }
    m_state = std::move(st);
    return true;
}

bool DataEditor::refresh() {
    if (!m_state || !m_state->store) return false;
    std::error_code ec;
    const fs::path file = m_state->store->fileOf(m_state->name);
    const auto now = fs::last_write_time(file, ec);
    if (ec || now == m_state->time) return false;
    nlohmann::json doc;
    // (GameData::load notes the time for the game's own watch: reading here must not hide a change from the game, so
    // the panel reads the file directly)
    if (!datafile::loadFile(file, doc)) return false; // half written: try again next frame
    m_state->doc = std::move(doc);
    m_state->fill();
    m_state->time = now;
    return true;
}

std::vector<Prop> DataEditor::props(const std::string& under) const {
    std::vector<Prop> out;
    if (!m_state) return out;
    const std::shared_ptr<State> st = m_state;
    const std::string kept = "Saved in data/" + st->name + ".json at once; the running game takes it in (data.load).";

    auto write = [st](const std::string& pointer, const nlohmann::json& value) {
        try {
            st->doc[nlohmann::json::json_pointer(pointer)] = value;
            st->fill(); // (a change to an entry others are like shows in theirs too)
        } catch (const std::exception& e) {
            st->error = e.what();
            return;
        }
        if (!st->wrote) {
            st->wrote = true;
            if (st->beforeFirstWrite) st->beforeFirstWrite(st->store->fileOf(st->name));
        }
        std::string why;
        if (!st->store->set(st->name, pointer, value, &why)) {
            st->error = why;
            return;
        }
        st->error.clear();
        std::error_code ec;
        st->time = fs::last_write_time(st->store->fileOf(st->name), ec); // our own write: no reread
    };
    auto read = [st](const std::string& pointer) -> const nlohmann::json* { // (filled: a like entry shows its sibling's)
        const nlohmann::json::json_pointer p(pointer);
        return st->full.contains(p) ? &st->full.at(p) : nullptr;
    };

    auto leaf = [&](const std::string& section, const std::string& key, const std::string& pointer, const nlohmann::json& value,
                    const std::string& note, const std::string& like) {
        if (!under.empty() && pointer != under && pointer.rfind(under + "/", 0) != 0) return; // outside the part asked for
        const nlohmann::json* s = schemaFor(st->schema, pointer);
        auto field = [&](const char* k) -> const nlohmann::json* {
            if (!s) return nullptr;
            const auto it = s->find(k);
            return it == s->end() ? nullptr : &*it;
        };
        const std::string kind = field("kind") && field("kind")->is_string() ? field("kind")->get<std::string>() : std::string();
        Prop p;
        p.section = section;
        p.name = field("label") && field("label")->is_string() ? field("label")->get<std::string>() : dataLabel(key);
        p.tip = field("tip") && field("tip")->is_string() ? field("tip")->get<std::string>()
              : !note.empty()                             ? note
                                                          : ("In data/" + st->name + ".json at " + pointer + ".");
        if (!like.empty() && !st->doc.contains(nlohmann::json::json_pointer(pointer)))
            p.tip += " Now from '" + like + "' (this entry is like it); a change here makes it this entry's own.";
        p.unit = field("unit") && field("unit")->is_string() ? field("unit")->get<std::string>() : std::string();
        if (field("min") && field("min")->is_number()) p.min = field("min")->get<float>();
        if (field("max") && field("max")->is_number()) p.max = field("max")->get<float>();
        p.kept = kept;
        if (value.is_boolean()) {
            p.kind = PropKind::Bool;
            p.get = [read, pointer] { const nlohmann::json* v = read(pointer); return PropValue(v && v->is_boolean() && v->get<bool>()); };
            p.set = [write, pointer](const PropValue& v) { if (const bool* b = std::get_if<bool>(&v)) write(pointer, *b); };
            if (const nlohmann::json* d = field("default"); d && d->is_boolean()) p.reset = PropValue(d->get<bool>());
        } else if (value.is_number_integer() && kind != "angle") {
            p.kind = PropKind::Int;
            p.speed = 0.2f;
            p.get = [read, pointer] { const nlohmann::json* v = read(pointer); return PropValue(v && v->is_number() ? v->get<int>() : 0); };
            p.set = [write, pointer](const PropValue& v) {
                if (const int* i = std::get_if<int>(&v)) write(pointer, *i);
                else if (const float* f = std::get_if<float>(&v)) write(pointer, static_cast<long long>(std::lround(*f)));
            };
            if (const nlohmann::json* d = field("default"); d && d->is_number()) p.reset = PropValue(d->get<int>());
        } else if (value.is_number()) {
            p.kind = kind == "angle" ? PropKind::Angle : PropKind::Float;
            const float now = value.get<float>();
            p.speed = std::max(0.001f, std::abs(now) * 0.01f); // a hundredth of the value a pixel (0.001 for zero)
            p.get = [read, pointer] { const nlohmann::json* v = read(pointer); return PropValue(v && v->is_number() ? v->get<float>() : 0.0f); };
            p.set = [write, pointer](const PropValue& v) {
                if (const float* f = std::get_if<float>(&v)) write(pointer, dataNumberJson(*f));
                else if (const int* i = std::get_if<int>(&v)) write(pointer, *i);
            };
            if (const nlohmann::json* d = field("default"); d && d->is_number()) p.reset = PropValue(d->get<float>());
        } else if (value.is_string()) {
            p.kind = PropKind::Text;
            if (const nlohmann::json* c = field("choices"); c && c->is_array())
                for (const nlohmann::json& choice : *c)
                    if (choice.is_string()) p.choices.push_back(choice.get<std::string>());
            if (kind == "model") p.drop = "KHY_MODEL";
            else if (kind == "texture") p.drop = "KHY_TEXTURE";
            p.get = [read, pointer] { const nlohmann::json* v = read(pointer); return PropValue(v && v->is_string() ? v->get<std::string>() : std::string()); };
            p.set = [write, pointer](const PropValue& v) { if (const std::string* t = std::get_if<std::string>(&v)) write(pointer, *t); };
            if (const nlohmann::json* d = field("default"); d && d->is_string()) p.reset = PropValue(d->get<std::string>());
        } else if (dataIsVec(value)) {
            p.kind = kind == "colour" || kind == "color" ? PropKind::Colour : PropKind::Vec3;
            p.get = [read, pointer] {
                const nlohmann::json* v = read(pointer);
                if (!v || !dataIsVec(*v)) return PropValue(glm::vec3(0.0f));
                return PropValue(glm::vec3((*v)["x"].get<float>(), (*v)["y"].get<float>(), (*v)["z"].get<float>()));
            };
            p.set = [write, pointer](const PropValue& v) {
                if (const glm::vec3* g = std::get_if<glm::vec3>(&v))
                    write(pointer, nlohmann::json{ { "x", dataNumberJson(g->x) }, { "y", dataNumberJson(g->y) }, { "z", dataNumberJson(g->z) } });
            };
            if (const nlohmann::json* d = field("default"); d && dataIsVec(*d))
                p.reset = PropValue(glm::vec3((*d)["x"].get<float>(), (*d)["y"].get<float>(), (*d)["z"].get<float>()));
        } else {
            return; // null: nothing to edit
        }
        out.push_back(std::move(p));
    };

    // Depth first; a node's own values before the tables inside it, so a section's rows stay together.
    // `like`: the sibling the entry being walked is like ("" none), for the tip of the rows it gives.
    std::function<void(const nlohmann::json&, const std::string&, const std::string&, int, std::string)> walk =
        [&](const nlohmann::json& node, const std::string& pointer, const std::string& section, int depth, std::string like) {
            if (depth > 16) return;
            if (node.is_object())
                if (const auto l = node.find("like"); l != node.end() && l->is_string()) like = l->get<std::string>();
            std::vector<std::pair<std::string, const nlohmann::json*>> children; // (key, value) of tables inside
            if (node.is_object()) {
                for (const auto& [k, v] : node.items()) {
                    if (dataNote(k)) continue;
                    const std::string at = pointer + "/" + dataPointerPart(k);
                    if ((v.is_object() && !dataIsVec(v)) || v.is_array()) {
                        children.emplace_back(k, &v);
                        continue;
                    }
                    const auto n = node.find("// " + k);
                    leaf(section, k, at, v, n != node.end() && n->is_string() ? n->get<std::string>() : std::string(), like);
                }
                for (const auto& [k, v] : children)
                    walk(*v, pointer + "/" + dataPointerPart(k), section + " > " + dataLabel(k), depth + 1, like);
            } else if (node.is_array()) {
                for (size_t i = 0; i < node.size(); ++i) {
                    const nlohmann::json& v = node[i];
                    const std::string at = pointer + "/" + std::to_string(i);
                    if ((v.is_object() && !dataIsVec(v)) || v.is_array()) walk(v, at, section + " > " + dataItemName(v, i), depth + 1, std::string());
                    else leaf(section, "#" + std::to_string(i + 1), at, v, std::string(), like);
                }
            }
        };
    walk(st->full, "", st->name, 0, std::string());
    return out;
}

} // namespace khy::editor
