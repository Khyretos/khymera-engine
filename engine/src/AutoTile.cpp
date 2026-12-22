#include "khy/AutoTile.h"
#include "khy/Index.h"
#include "khy/JsonRead.h"

#include <nlohmann/json.hpp>

#include <algorithm>

namespace khy::autotile {

namespace {

bool fits(int32_t want, uint16_t tile) {
    if (want == kAny) return true;
    if (want == kEmpty) return tile == 0;
    if (want == kNotEmpty) return tile != 0;
    return want > 0 && tile == want;
}

} // namespace

bool matches(const Tilemap& map, int x, int y, const Rule& rule) {
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 3; ++col)
            if (!fits(rule.pattern[khy::toIndex(row * 3 + col)], map.at(x + col - 1, y + 1 - row))) return false;
    return true;
}

uint16_t tileFor(const Tilemap& map, int x, int y, std::span<const Rule> rules) {
    for (const Rule& r : rules)
        if (matches(map, x, y, r)) return r.out;
    return map.at(x, y);
}

int apply(const Tilemap& source, Tilemap& out, std::span<const Rule> rules, Rect region) {
    const int x0 = std::max(0, region.x - 1), y0 = std::max(0, region.y - 1);
    const int x1 = std::min(source.width() - 1, region.x + region.w), y1 = std::min(source.height() - 1, region.y + region.h);
    int changed = 0;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const uint16_t tile = tileFor(source, x, y, rules);
            if (out.at(x, y) == tile) continue;
            out.set(x, y, tile);
            ++changed;
        }
    return changed;
}

int applyAll(const Tilemap& source, Tilemap& out, std::span<const Rule> rules) {
    return apply(source, out, rules, Rect{ 0, 0, source.width(), source.height() });
}

bool rulesFromJson(const std::string& text, std::vector<Rule>& out, std::string* error) try {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    const nlohmann::json doc = nlohmann::json::parse(text, nullptr, false);
    if (doc.is_discarded() || !doc.is_object() || !doc.contains("rules") || !doc["rules"].is_array()) return fail("expected {\"rules\": [...]}");
    std::vector<Rule> rules;
    for (const nlohmann::json& j : doc["rules"]) {
        if (!j.is_object() || !j.contains("pattern") || !j["pattern"].is_array() || j["pattern"].size() != 9) return fail("a rule needs a \"pattern\" of 9 numbers");
        Rule r;
        for (size_t i = 0; i < 9; ++i) {
            if (!j["pattern"][i].is_number_integer()) return fail("a pattern holds whole numbers");
            const int32_t v = j["pattern"][i].get<int32_t>();
            if (v < kNotEmpty || v > 65535) return fail("a pattern number is a tile id, -1 any, 0 empty or -2 not empty");
            r.pattern[i] = v;
        }
        if (!j.contains("out") || !j["out"].is_number_integer() || j["out"].get<int>() < 0 || j["out"].get<int>() > 65535) return fail("a rule needs an \"out\" tile id (0 to 65535)");
        r.out = uint16_t(j["out"].get<int>());
        rules.push_back(r);
    }
    out = std::move(rules);
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
}

std::string rulesToJson(std::span<const Rule> rules) {
    nlohmann::json list = nlohmann::json::array();
    for (const Rule& r : rules) list.push_back({ { "pattern", r.pattern }, { "out", r.out } });
    return nlohmann::json{ { "rules", list } }.dump(2);
}

} // namespace khy::autotile
