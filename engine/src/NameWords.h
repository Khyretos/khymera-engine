#pragma once

// An asset name's words, for the rules that read what a prop is from its name (Breakables.cpp, PropMaterials.cpp).

#include <cctype>
#include <initializer_list>
#include <string>
#include <vector>

namespace kke::name_words {

// The words of a name, lower case: "SM_Prop_WoodenCrate_01" -> sm, prop, wooden, crate (underscores, spaces,
// dashes, dots, digits and camel case split it). Only the file name: ".../POLYGON_Town/SM_Prop_Crate_01.fbx".
inline std::vector<std::string> words(const std::string& name) {
    const size_t slash = name.find_last_of("/\\");
    std::string base = slash == std::string::npos ? name : name.substr(slash + 1);
    const size_t dot = base.rfind('.');
    if (dot != std::string::npos && dot > 0) base.resize(dot);
    std::vector<std::string> out;
    std::string w;
    auto flush = [&] {
        if (!w.empty()) out.push_back(w);
        w.clear();
    };
    for (size_t i = 0; i < base.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(base[i]);
        if (!std::isalpha(c)) {
            flush();
            continue;
        }
        // camelCase: a capital after a lower-case letter starts a word.
        if (std::isupper(c) && i > 0 && std::islower(static_cast<unsigned char>(base[i - 1]))) flush();
        w.push_back(static_cast<char>(std::tolower(c)));
    }
    flush();
    return out;
}

// A word "is" a keyword: the same, its plural, or (long keywords) starting with it.
inline bool matches(const std::string& word, const char* keyword) {
    const std::string k(keyword);
    if (word == k || word == k + "s" || word == k + "es") return true;
    return k.size() >= 5 && word.rfind(k, 0) == 0;
}

template <typename Keywords> bool any(const std::vector<std::string>& ws, const Keywords& keywords) {
    for (const std::string& w : ws)
        for (const char* k : keywords)
            if (matches(w, k)) return true;
    return false;
}

inline bool any(const std::vector<std::string>& ws, std::initializer_list<const char*> keywords) {
    return any<std::initializer_list<const char*>>(ws, keywords);
}

} // namespace kke::name_words
