#pragma once

// Writing KD's carry and cart state to JSON and reading it back (G898): the hot library keeps the held piece, the barrow
// and its load across a reload of its code (src/hot/KdGameplay.cpp, docs/HOT_RELOAD.md). A field the old build didn't
// write is missing, and the new one keeps its own default for it; a field the new build no longer has is ignored.

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json.hpp>

#include <cstdint>
#include <utility>
#include <vector>

namespace kdhot {

// One value under `key`: numbers, flags and ids as themselves, vectors as [x, y, z], turns as [w, x, y, z].
inline void put(nlohmann::json& j, const char* key, float v) { j[key] = v; }
inline void put(nlohmann::json& j, const char* key, int v) { j[key] = v; }
inline void put(nlohmann::json& j, const char* key, bool v) { j[key] = v; }
inline void put(nlohmann::json& j, const char* key, uint32_t v) { j[key] = v; }
inline void put(nlohmann::json& j, const char* key, const glm::vec3& v) { j[key] = { v.x, v.y, v.z }; }
inline void put(nlohmann::json& j, const char* key, const glm::quat& q) { j[key] = { q.w, q.x, q.y, q.z }; }
inline void put(nlohmann::json& j, const char* key, const std::vector<uint32_t>& v) { j[key] = v; }

// Reads `key` back into `v` when it is there with the right type; otherwise `v` keeps what it had.
inline void take(const nlohmann::json& j, const char* key, float& v) {
    auto it = j.find(key);
    if (it != j.end() && it->is_number()) v = it->get<float>();
}
inline void take(const nlohmann::json& j, const char* key, int& v) {
    auto it = j.find(key);
    if (it != j.end() && it->is_number_integer()) v = it->get<int>();
}
inline void take(const nlohmann::json& j, const char* key, bool& v) {
    auto it = j.find(key);
    if (it != j.end() && it->is_boolean()) v = it->get<bool>();
}
inline void take(const nlohmann::json& j, const char* key, uint32_t& v) {
    auto it = j.find(key);
    if (it != j.end() && it->is_number_unsigned()) v = it->get<uint32_t>();
}
inline void take(const nlohmann::json& j, const char* key, glm::vec3& v) {
    auto it = j.find(key);
    if (it == j.end() || !it->is_array() || it->size() != 3) return;
    for (int i = 0; i < 3; ++i)
        if (!(*it)[size_t(i)].is_number()) return;
    v = glm::vec3((*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>());
}
inline void take(const nlohmann::json& j, const char* key, glm::quat& q) {
    auto it = j.find(key);
    if (it == j.end() || !it->is_array() || it->size() != 4) return;
    for (int i = 0; i < 4; ++i)
        if (!(*it)[size_t(i)].is_number()) return;
    q = glm::quat((*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>(), (*it)[3].get<float>());
}
inline void take(const nlohmann::json& j, const char* key, std::vector<uint32_t>& v) {
    auto it = j.find(key);
    if (it == j.end() || !it->is_array()) return;
    std::vector<uint32_t> out;
    for (const nlohmann::json& e : *it) {
        if (!e.is_number_unsigned()) return;
        out.push_back(e.get<uint32_t>());
    }
    v = std::move(out);
}

// A tunable (a public field Lua sets with carry.tune / cart.tune) is written only when it differs from the old build's
// own default: one a script set is kept across the reload, and a default changed in the new code shows at once.
template <class T> void putTuned(nlohmann::json& j, const char* key, const T& v, const T& fresh) {
    if (!(v == fresh)) put(j, key, v);
}

} // namespace kdhot
