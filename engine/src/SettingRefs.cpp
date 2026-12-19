#include "khy/SettingRefs.h"

#include <nlohmann/json.hpp>

namespace khy {

const SettingRef* findSettingRef(const std::vector<SettingRef>& refs, const std::string& key) {
    for (const SettingRef& r : refs)
        if (r.key == key) return &r;
    return nullptr;
}

std::string settingRefsToJson(const std::vector<SettingRef>& refs) {
    nlohmann::ordered_json j = nlohmann::ordered_json::object();
    for (const SettingRef& r : refs) {
        if (r.number) j[r.key] = *r.number;
        else if (r.flag) j[r.key] = *r.flag;
        else if (r.whole) j[r.key] = *r.whole;
    }
    return j.dump(2) + "\n";
}

bool settingRefsFromJson(const std::string& text, const std::vector<SettingRef>& refs, std::string* skipped) {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object()) return false;
    std::string out;
    for (const auto& [key, value] : j.items()) {
        const SettingRef* r = findSettingRef(refs, key);
        const bool ok = r && ((r->number && value.is_number()) || (r->flag && value.is_boolean()) || (r->whole && value.is_number_integer()));
        if (!ok) {
            out += (out.empty() ? "" : ", ") + key;
            continue;
        }
        if (r->number) *r->number = value.get<float>();
        else if (r->flag) *r->flag = value.get<bool>();
        else *r->whole = value.get<int>();
    }
    if (skipped) *skipped = out;
    return true;
}

std::string mergeJsonObjects(const std::string& into, const std::string& more) {
    nlohmann::ordered_json a = into.empty() ? nlohmann::ordered_json::object() : nlohmann::ordered_json::parse(into, nullptr, false);
    const nlohmann::ordered_json b = more.empty() ? nlohmann::ordered_json::object() : nlohmann::ordered_json::parse(more, nullptr, false);
    if (!a.is_object() || !b.is_object()) return into;
    for (const auto& [key, value] : b.items()) a[key] = value;
    return a.dump(2) + "\n";
}

} // namespace khy
