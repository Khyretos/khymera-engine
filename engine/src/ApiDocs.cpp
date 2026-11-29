#include "khy/ApiDocs.h"
#include "khy/Parse.h"

#include <functional>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstddef>
#include <map>
#include <utility>

#if KHY_ENABLE_LUA
namespace khy {
struct EmbeddedFile {
    const char* name;
    const unsigned char* data;
    std::size_t size;
};
extern const EmbeddedFile kLuaCheckFiles[];
extern const std::size_t kLuaCheckFilesCount;
} // namespace khy
#endif

namespace khy::apidocs {
namespace {

using nlohmann::json;

nlohmann::json embeddedJson([[maybe_unused]] std::string_view name) {
#if KHY_ENABLE_LUA
    for (std::size_t i = 0; i < kLuaCheckFilesCount; ++i)
        if (name == kLuaCheckFiles[i].name) {
            const char* p = reinterpret_cast<const char*>(kLuaCheckFiles[i].data);
            return json::parse(p, p + kLuaCheckFiles[i].size, nullptr, false);
        }
#endif
    return json();
}

std::string str(const json& j, const char* key) {
    const auto it = j.find(key);
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}

std::vector<Param> params(const json& j, const char* key) {
    std::vector<Param> out;
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array()) return out;
    for (const json& p : *it) {
        Param x;
        x.name = str(p, "name");
        x.type = str(p, "type");
        x.doc = str(p, "doc");
        x.optional = p.value("optional", false);
        out.push_back(std::move(x));
    }
    return out;
}

std::vector<Where> wheres(const json& j, const char* key) {
    std::vector<Where> out;
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array()) return out;
    for (const json& w : *it) {
        Where x;
        if (w.is_string()) { // "engine/src/ScriptVM.cpp:106"
            const std::string s = w.get<std::string>();
            const size_t colon = s.rfind(':');
            x.path = colon == std::string::npos ? s : s.substr(0, colon);
            if (colon != std::string::npos) x.line = khy::toInt(s.c_str() + colon + 1);
        } else if (w.is_object()) {
            x.path = str(w, "path");
            x.line = w.value("line", 0);
        }
        if (!x.path.empty()) out.push_back(std::move(x));
    }
    return out;
}

std::string lower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = char(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

struct Index {
    std::vector<Entry> entries;
    std::vector<Recipe> recipes;
    std::map<std::string, size_t, std::less<>> byName;
    std::vector<std::string> haystack; // lower-case "name tip doc" per entry
    std::map<std::string, size_t, std::less<>> recipeByFile;
};

const Index& index() {
    static const Index idx = [] {
        Index x;
        const json api = embeddedJson("api.json");
        if (api.is_object()) {
            if (const auto t = api.find("tables"); t != api.end() && t->is_array())
                for (const json& table : *t) {
                    Entry tab;
                    tab.kind = Entry::Kind::Table;
                    tab.id = str(table, "id");
                    tab.table = tab.qualified = str(table, "name");
                    tab.tip = str(table, "tip");
                    tab.doc = str(table, "doc");
                    tab.signature = tab.qualified;
                    x.entries.push_back(std::move(tab));
                    if (const auto f = table.find("functions"); f != table.end() && f->is_array())
                        for (const json& fn : *f) {
                            Entry e;
                            e.id = str(fn, "id");
                            e.table = str(table, "name");
                            e.qualified = str(fn, "qualified");
                            e.signature = str(fn, "signature");
                            e.tip = str(fn, "tip");
                            e.doc = str(fn, "doc");
                            e.example = str(fn, "example");
                            e.stability = str(fn, "stability");
                            e.side = str(fn, "side");
                            e.params = params(fn, "params");
                            e.returns = params(fn, "returns");
                            if (const auto er = fn.find("errors"); er != fn.end() && er->is_array())
                                for (const json& s : *er)
                                    if (s.is_string()) e.errors.push_back(s.get<std::string>());
                            e.sources = wheres(fn, "sources");
                            e.examples = wheres(fn, "examples");
                            x.entries.push_back(std::move(e));
                        }
                }
            if (const auto h = api.find("hooks"); h != api.end() && h->is_array())
                for (const json& hook : *h) {
                    Entry e;
                    e.kind = Entry::Kind::Hook;
                    e.id = str(hook, "id");
                    e.qualified = str(hook, "name");
                    e.tip = str(hook, "tip");
                    e.doc = str(hook, "doc");
                    e.side = str(hook, "side");
                    e.params = params(hook, "args");
                    std::string sig = e.qualified + "(";
                    for (size_t i = 0; i < e.params.size(); ++i) sig += (i ? ", " : "") + e.params[i].name;
                    e.signature = sig + ")";
                    x.entries.push_back(std::move(e));
                }
        }
        const json ex = embeddedJson("examples.json");
        if (ex.is_object())
            if (const auto l = ex.find("examples"); l != ex.end() && l->is_array())
                for (const json& r : *l) {
                    Recipe c;
                    c.id = str(r, "id");
                    c.file = str(r, "file");
                    c.title = str(r, "title");
                    c.summary = str(r, "summary");
                    c.chapter = str(r, "chapter");
                    c.page = str(r, "page");
                    c.picture = str(r, "picture");
                    if (const auto f = r.find("functions"); f != r.end() && f->is_array())
                        for (const json& s : *f)
                            if (s.is_string()) c.functions.push_back(s.get<std::string>());
                    x.recipeByFile[c.file] = x.recipes.size();
                    x.recipes.push_back(std::move(c));
                }
        for (size_t i = 0; i < x.entries.size(); ++i) {
            const Entry& e = x.entries[i];
            x.byName.emplace(e.qualified, i); // tables, then functions: the first wins a clash (Vec the table, not Vec the function)
            x.haystack.push_back(lower(e.qualified + " " + e.tip + " " + e.doc));
        }
        return x;
    }();
    return idx;
}

} // namespace

const std::vector<Entry>& entries() { return index().entries; }
const std::vector<Recipe>& recipes() { return index().recipes; }

const Entry* find(std::string_view name) {
    const Index& x = index();
    if (const auto it = x.byName.find(name); it != x.byName.end()) return &x.entries[it->second];
    // A bare word that ends exactly one qualified name ("spawn" for play.spawn).
    const Entry* only = nullptr;
    for (const Entry& e : x.entries) {
        if (e.kind != Entry::Kind::Function || e.qualified.size() <= name.size() + 1) continue;
        const size_t cut = e.qualified.size() - name.size();
        if (e.qualified[cut - 1] == '.' && std::string_view(e.qualified).substr(cut) == name) {
            if (only) return nullptr;
            only = &e;
        }
    }
    return only;
}

std::vector<const Entry*> search(std::string_view words, size_t most) {
    const Index& x = index();
    std::vector<std::string> w;
    {
        const std::string l = lower(words);
        for (size_t a = 0, b; a < l.size(); a = b + 1) {
            b = l.find(' ', a);
            if (b == std::string::npos) b = l.size();
            if (b > a) w.push_back(l.substr(a, b - a));
        }
    }
    std::vector<std::pair<int, const Entry*>> hit;
    for (size_t i = 0; i < x.entries.size(); ++i) {
        const Entry& e = x.entries[i];
        const std::string name = lower(e.qualified), tip = lower(e.tip);
        int rank = 0;
        bool all = true;
        for (const std::string& s : w) {
            if (x.haystack[i].find(s) == std::string::npos) {
                all = false;
                break;
            }
            rank += name.rfind(s, 0) == 0 ? 0 : name.find(s) != std::string::npos ? 1 : tip.find(s) != std::string::npos ? 2 : 3;
        }
        if (!all) continue;
        hit.emplace_back(rank * 4 + (e.kind == Entry::Kind::Table ? 0 : 1), &e);
    }
    std::stable_sort(hit.begin(), hit.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<const Entry*> out;
    for (const auto& h : hit) {
        if (out.size() >= most) break;
        out.push_back(h.second);
    }
    return out;
}

const Recipe* recipeFor(std::string_view path) {
    const Index& x = index();
    if (const auto it = x.recipeByFile.find(path); it != x.recipeByFile.end()) return &x.recipes[it->second];
    return nullptr;
}

} // namespace khy::apidocs
