#include "khy/Teams.h"
#include "khy/JsonRead.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace khy {

namespace {
bool sameWord(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    return true;
}
} // namespace

Teams::Teams() {
    m_palette = { { "Red", { 0.86f, 0.13f, 0.11f } },  { "Blue", { 0.12f, 0.34f, 0.92f } },   { "Green", { 0.2f, 0.72f, 0.3f } },
                  { "Yellow", { 0.98f, 0.8f, 0.15f } }, { "Orange", { 0.98f, 0.5f, 0.1f } },  { "Purple", { 0.55f, 0.28f, 0.85f } },
                  { "Pink", { 0.98f, 0.45f, 0.7f } },   { "Teal", { 0.1f, 0.7f, 0.7f } },     { "White", { 0.92f, 0.92f, 0.9f } },
                  { "Grey", { 0.22f, 0.22f, 0.24f } },  { "Black", { 0.08f, 0.08f, 0.09f } } };
    const char* ids[] = { "red", "blue", "green", "yellow", "orange", "purple", "pink", "teal" };
    for (int i = 0; i < 8; ++i) m_teams.push_back({ ids[i], i, 9 });
}

bool Teams::load(const nlohmann::json& j, std::string* why) try {
    auto fail = [&](const std::string& w) {
        if (why) *why = w;
        return false;
    };
    if (!j.is_object() || !j.contains("palette") || !j["palette"].is_array() || j["palette"].empty())
        return fail("teams: no \"palette\" list of colours");
    std::vector<TeamColour> palette;
    for (const nlohmann::json& c : j["palette"]) {
        if (!c.is_object() || !c.contains("name") || !c["name"].is_string()) return fail("teams: a palette colour without a \"name\"");
        const nlohmann::json& rgb = c.contains("rgb") ? c["rgb"] : nlohmann::json();
        if (!rgb.is_array() || rgb.size() != 3 || !rgb[0].is_number() || !rgb[1].is_number() || !rgb[2].is_number())
            return fail("teams: colour " + c["name"].get<std::string>() + ": \"rgb\" is not three numbers");
        palette.push_back({ c["name"].get<std::string>(),
                            glm::clamp(glm::vec3(rgb[0].get<float>(), rgb[1].get<float>(), rgb[2].get<float>()), 0.0f, 1.0f) });
    }
    Teams with = *this;
    with.m_palette = palette;
    std::vector<TeamDef> teams;
    if (j.contains("teams")) {
        if (!j["teams"].is_array() || j["teams"].empty()) return fail("teams: \"teams\" is not a list of teams");
        for (const nlohmann::json& t : j["teams"]) {
            if (!t.is_object() || !t.contains("id") || !t["id"].is_string()) return fail("teams: a team without an \"id\"");
            const std::string id = t["id"].get<std::string>();
            const std::string main = t.value("main", std::string()), trim = t.value("trim", std::string());
            const int m = with.colourIndex(main), r = with.colourIndex(trim);
            if (m < 0) return fail("teams: team " + id + ": main colour '" + main + "' is not in the palette");
            if (r < 0) return fail("teams: team " + id + ": trim colour '" + trim + "' is not in the palette");
            teams.push_back({ id, m, r });
        }
    } else {
        for (const TeamDef& t : m_teams) // the teams as they were, their colours by name in the new palette
            if (with.colourIndex(colourName(t.main)) >= 0 && with.colourIndex(colourName(t.trim)) >= 0)
                teams.push_back({ t.id, with.colourIndex(colourName(t.main)), with.colourIndex(colourName(t.trim)) });
        if (teams.empty()) return fail("teams: no \"teams\" list, and the palette lacks the default teams' colours");
    }
    m_palette = std::move(palette);
    m_teams = std::move(teams);
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(why, e);
}

int Teams::colourIndex(std::string_view name) const {
    for (size_t i = 0; i < m_palette.size(); ++i)
        if (sameWord(m_palette[i].name, name)) return static_cast<int>(i);
    return -1;
}

int Teams::teamIndex(std::string_view id) const {
    for (size_t i = 0; i < m_teams.size(); ++i)
        if (m_teams[i].id == id) return static_cast<int>(i);
    return -1;
}

glm::vec3 Teams::colour(int i) const {
    if (m_palette.empty()) return glm::vec3(0.5f);
    return m_palette[static_cast<size_t>(std::clamp(i, 0, static_cast<int>(m_palette.size()) - 1))].rgb;
}

const std::string& Teams::colourName(int i) const {
    static const std::string none;
    if (m_palette.empty()) return none;
    return m_palette[static_cast<size_t>(std::clamp(i, 0, static_cast<int>(m_palette.size()) - 1))].name;
}

std::vector<Teams::Pick> Teams::resolve(const std::vector<std::optional<Pick>>& picks) const {
    const int n = static_cast<int>(m_palette.size());
    std::vector<Pick> out;
    out.reserve(m_teams.size());
    for (size_t i = 0; i < m_teams.size(); ++i) {
        Pick p{ m_teams[i].main, m_teams[i].trim };
        const std::optional<Pick> pick = i < picks.size() ? picks[i] : std::nullopt;
        if (pick) p = { std::clamp((*pick)[0], 0, n - 1), std::clamp((*pick)[1], 0, n - 1) };
        out.push_back(p);
    }
    for (size_t i = 1; i < out.size(); ++i) {
        auto taken = [&](int c) {
            for (size_t k = 0; k < i; ++k)
                if (out[k][0] == c) return true;
            return false;
        };
        for (int step = 0; step < n && taken(out[i][0]); ++step) out[i][0] = (out[i][0] + 1) % n;
    }
    return out;
}

std::string Teams::hex(const glm::vec3& rgb, float scale) {
    auto b = [](float x) { return static_cast<int>(std::lround(std::clamp(x, 0.0f, 1.0f) * 255.0f)); };
    const glm::vec3 c = rgb * scale;
    char out[8];
    std::snprintf(out, sizeof out, "#%02x%02x%02x", b(c.x), b(c.y), b(c.z));
    return out;
}

} // namespace khy
