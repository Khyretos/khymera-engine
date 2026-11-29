#include "khy/SoundLibrary.h"

#include "khy/AssetCatalog.h"
#include "khy/DataFile.h"
#include "khy/Log.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <set>

namespace khy {

namespace {

// Folder names whose sounds must never be used or shipped, compared with
// case, spaces, dashes and underscores dropped. "SILENT HILL SFX" is a
// rip of a commercial game's sounds (TASKS.md task 145).
constexpr std::string_view kForbidden[] = { "silenthill" };

std::string squeeze(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (const char c : s) {
        const auto u = static_cast<unsigned char>(c);
        if (std::isalnum(u)) out.push_back(static_cast<char>(std::tolower(u)));
    }
    return out;
}

uint32_t mix(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

// Any number spelling ("0.900000" from YAML is text); a bad value throws
// datafile::BadValue, which load() turns into an error with file and line.
float number(const nlohmann::json& o, const char* key, float fallback) { return datafile::number<float>(o, key, fallback); }

} // namespace

std::string SoundLibrary::eventPart(std::string_view name) {
    std::string out;
    for (const char c : name) {
        const auto u = static_cast<unsigned char>(c);
        if (std::isalnum(u)) out.push_back(static_cast<char>(std::tolower(u)));
        else if (!out.empty() && out.back() != '_') out.push_back('_');
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}

bool SoundLibrary::isForbidden(std::string_view path) {
    const std::string s = squeeze(path);
    for (const std::string_view f : kForbidden)
        if (s.find(f) != std::string::npos) return true;
    return false;
}

void SoundLibrary::clear() {
    m_events.clear();
    m_packs.clear();
    m_last.clear();
    m_refused.clear();
    m_root.clear();
    m_file.clear();
}

bool SoundLibrary::load(const nlohmann::json& data, const std::filesystem::path& root, std::string* error, const std::filesystem::path& file) {
    clear();
    m_root = root;
    if (!data.is_object()) {
        if (error) *error = "a sound mapping is a map with 'events' (and 'packs')";
        return false;
    }
    if (const auto packs = data.find("packs"); packs != data.end() && packs->is_object()) {
        for (const auto& [name, p] : packs->items()) {
            Pack pack;
            if (p.is_object()) {
                pack.licence = datafile::text(p, "licence");
                pack.ship = datafile::text(p, "ship", "check");
                pack.credit = datafile::text(p, "credit");
                pack.note = datafile::text(p, "note");
            }
            m_packs[name] = pack;
        }
    }
    const auto events = data.find("events");
    if (events == data.end() || !events->is_object()) {
        if (error) *error = "the sound mapping has no 'events' map";
        return false;
    }
    auto readList = [this](const nlohmann::json& list, std::vector<std::string>& out) {
        if (!list.is_array()) return;
        for (const nlohmann::json& f : list) {
            if (!f.is_string()) continue;
            std::string path = f.get<std::string>();
            if (path.empty()) continue;
            if (isForbidden(path)) {
                m_refused.push_back(path);
                continue;
            }
            out.push_back(std::move(path));
        }
    };
    try {
        for (const auto& [name, e] : events->items()) {
            Event ev;
            if (e.is_array()) {
                readList(e, ev.files);
            } else if (e.is_object()) {
                if (const auto f = e.find("files"); f != e.end()) readList(*f, ev.files);
                if (const auto h = e.find("heavy"); h != e.end()) readList(*h, ev.heavy);
                ev.heavyFrom = std::clamp(number(e, "heavyFrom", ev.heavyFrom), 0.0f, 1.0f);
                ev.gain = std::clamp(number(e, "gain", ev.gain), 0.0f, 4.0f);
                ev.pitchJitter = std::clamp(number(e, "pitchJitter", ev.pitchJitter), 0.0f, 0.5f);
            }
            if (ev.files.empty() && !ev.heavy.empty()) std::swap(ev.files, ev.heavy);
            if (!ev.files.empty()) m_events[name] = std::move(ev);
        }
    } catch (const datafile::BadValue& bad) {
        const std::string why = datafile::describe(bad, data, file);
        clear();
        if (error) *error = why;
        return false;
    }
    for (const std::string& r : m_refused)
        log::get("Audio")->error("The sound mapping names '{}': sounds from that folder must never be used, so it is left out", r);
    return true;
}

bool SoundLibrary::loadFile(const std::filesystem::path& file, std::string* error) {
    nlohmann::json data;
    std::string why;
    if (!datafile::loadFile(file, data, &why)) {
        clear();
        if (error) *error = why;
        return false;
    }
    const bool ok = load(data, file.parent_path(), error, file);
    m_file = file.string();
    return ok;
}

std::string SoundLibrary::findMappingFile(const std::string& executableDir) {
    for (const char* name : { "sound_events.yaml", "sound_events.yml", "sound_events.json" }) {
        std::string f = findAssetFile("assets/sounds", name, { "KHY_SOUNDS_DIR" }, executableDir);
        std::error_code ec;
        if (!f.empty() && std::filesystem::is_regular_file(f, ec)) return f;
    }
    return {};
}

std::vector<std::string> SoundLibrary::allFiles() const {
    std::set<std::string> all;
    for (const auto& [name, e] : m_events) {
        all.insert(e.files.begin(), e.files.end());
        all.insert(e.heavy.begin(), e.heavy.end());
    }
    return { all.begin(), all.end() };
}

std::string SoundLibrary::packOf(std::string_view file) {
    const size_t slash = file.find_first_of("/\\");
    return std::string(slash == std::string_view::npos ? std::string_view{} : file.substr(0, slash));
}

std::vector<std::string> SoundLibrary::credits() const {
    std::set<std::string> lines;
    for (const std::string& f : allFiles()) {
        const auto it = m_packs.find(packOf(f));
        if (it != m_packs.end() && !it->second.credit.empty()) lines.insert(it->second.credit);
    }
    return { lines.begin(), lines.end() };
}

const SoundLibrary::Event* SoundLibrary::find(std::string_view event) const {
    std::string_view name = event;
    for (;;) {
        if (const auto it = m_events.find(name); it != m_events.end()) return &it->second;
        const size_t dot = name.rfind('.');
        if (dot == std::string_view::npos) return nullptr;
        name = name.substr(0, dot);
    }
}

SoundLibrary::Pick SoundLibrary::pick(std::string_view event, float intensity, uint32_t seed) {
    Pick out;
    const Event* e = find(event);
    if (!e) return out;
    const std::vector<std::string>& list = !e->heavy.empty() && intensity >= e->heavyFrom ? e->heavy : e->files;
    size_t index = 0;
    uint32_t r = 0;
    if (seed != 0) {
        r = mix(seed);
        index = r % list.size();
    } else {
        r = mix(m_sequence++);
        index = r % list.size();
        // Never the same file twice running: a step or a shot repeated
        // exactly is what makes game sound feel canned.
        const std::string key(event);
        auto [it, fresh] = m_last.try_emplace(key, index);
        if (!fresh) {
            if (list.size() > 1 && index == it->second) index = (index + 1 + (r >> 8) % (list.size() - 1)) % list.size();
            it->second = index;
        }
    }
    out.path = (m_root / list[index]).string();
    out.gain = e->gain;
    const float u = static_cast<float>(mix(r ^ 0x9E3779B9u) >> 8) * (1.0f / 16777216.0f); // 0..1
    out.pitch = 1.0f + e->pitchJitter * (u * 2.0f - 1.0f);
    return out;
}

} // namespace khy
