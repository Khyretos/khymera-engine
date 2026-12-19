#include "khy/Thumbnails.h"

#include "khy/AnimRig.h"
#include "khy/Platform.h"
#include "khy/ToneMap.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/packing.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <locale>
#include <sstream>
#include <system_error>

namespace khy {

namespace {
// Bump when thumbnails are framed or lit differently: old cache files
// stop matching and are made again.
constexpr uint32_t kThumbnailVersion = 2; // 2: skinned models drawn in their rest pose

uint64_t fnv1a(const void* data, size_t n, uint64_t h = 0xcbf29ce484222325ull) {
    const auto* p = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < n; ++i) {
        h ^= p[i];
        h *= 0x100000001b3ull;
    }
    return h;
}

std::string envOr(const char* name) {
    const char* v = std::getenv(name);
    return v && *v ? std::string(v) : std::string();
}
} // namespace

std::string defaultThumbnailCacheRoot() {
    if (std::string v = envOr("KHY_THUMBNAIL_CACHE"); !v.empty()) return v;
    if (std::string v = platform::userCacheDir(); !v.empty()) return v + "/khymera-engine/thumbnails";
    return {};
}

std::string sanitizePackFolder(const std::string& pack) {
    std::string out;
    for (char c : pack) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == ' ';
        out += ok ? c : '_';
    }
    // Never "", "." or "..": always a real folder of its own.
    if (out.empty() || out.find_first_not_of('_') == std::string::npos) out = "_pack" + out;
    return out;
}

std::string thumbnailBoxText(const glm::vec3& lo, const glm::vec3& hi) {
    std::ostringstream out;
    out.imbue(std::locale::classic()); // a point, whatever the player's language writes
    out.precision(6);
    out << lo.x << ' ' << lo.y << ' ' << lo.z << ' ' << hi.x << ' ' << hi.y << ' ' << hi.z;
    return out.str();
}

bool readThumbnailBox(const std::string& text, glm::vec3& lo, glm::vec3& hi) {
    std::istringstream in(text);
    in.imbue(std::locale::classic());
    glm::vec3 a(0.0f), b(0.0f);
    if (!(in >> a.x >> a.y >> a.z >> b.x >> b.y >> b.z)) return false;
    for (int i = 0; i < 3; ++i)
        if (!std::isfinite(a[i]) || !std::isfinite(b[i]) || a[i] > b[i]) return false;
    lo = a;
    hi = b;
    return true;
}

std::string thumbnailCacheFile(const std::string& root, const std::string& pack, const std::string& assetPath) {
    if (root.empty()) return {};
    namespace fs = std::filesystem;
    std::error_code ec;
    const uintmax_t size = fs::file_size(assetPath, ec);
    if (ec) return {};
    const auto mtime = fs::last_write_time(assetPath, ec);
    if (ec) return {};
    const int64_t ticks = static_cast<int64_t>(mtime.time_since_epoch().count());
    uint64_t h = fnv1a(assetPath.data(), assetPath.size());
    h = fnv1a(&size, sizeof(size), h);
    h = fnv1a(&ticks, sizeof(ticks), h);
    h = fnv1a(&kThumbnailVersion, sizeof(kThumbnailVersion), h);
    char name[32];
    std::snprintf(name, sizeof(name), "%016llx.png", static_cast<unsigned long long>(h));
    return (fs::path(root) / sanitizePackFolder(pack) / name).string();
}

glm::mat4 thumbnailFraming(const glm::vec3& boundsMin, const glm::vec3& boundsMax) {
    glm::vec3 lo = glm::min(boundsMin, boundsMax), hi = glm::max(boundsMin, boundsMax);
    if (!std::isfinite(lo.x + lo.y + lo.z + hi.x + hi.y + hi.z)) lo = hi = glm::vec3(0.0f);
    const glm::vec3 centre = (lo + hi) * 0.5f;
    const float radius = glm::length(hi - lo) * 0.5f;
    const float s = radius > 1e-6f ? 1.0f / radius : 1.0f;
    return glm::scale(glm::mat4(1.0f), glm::vec3(s)) * glm::translate(glm::mat4(1.0f), -centre);
}

glm::vec3 thumbnailCameraPosition() {
    // Models face +Z (Synty, glTF): from the front, a little right and above.
    constexpr float kFov = glm::radians(30.0f);
    const float distance = 1.0f / std::sin(kFov * 0.5f) * 1.02f; // the unit sphere just fits
    return glm::normalize(glm::vec3(0.55f, 0.45f, 1.0f)) * distance;
}

ModelData posedPortraitModel(const ModelData& source, const std::vector<glm::mat4>& boneWorld) {
    ModelData out;
    out.sourcePath = source.sourcePath;
    out.materials = source.materials;
    const glm::vec3 fwd = modelForward(source);
    const glm::mat4 turn = glm::rotate(glm::mat4(1.0f), -std::atan2(fwd.x, fwd.z), glm::vec3(0.0f, 1.0f, 0.0f));
    const bool posed = !boneWorld.empty() && boneWorld.size() == source.bones.size();
    std::vector<glm::mat4> skin;
    if (posed) {
        skin.resize(boneWorld.size());
        for (size_t b = 0; b < boneWorld.size(); ++b) skin[b] = boneWorld[b] * source.bones[b].inverseBind;
    }
    glm::vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
    out.meshes.reserve(source.meshes.size());
    for (const ModelMesh& m : source.meshes) {
        ModelMesh copy;
        copy.name = m.name;
        copy.foliage = m.foliage;
        copy.indices = m.indices;
        copy.material = m.material;
        copy.vertices.reserve(m.vertices.size());
        for (const ModelVertex& v : m.vertices) {
            glm::mat4 at = turn;
            if (m.skinned && posed) {
                glm::mat4 blend(0.0f);
                float total = 0.0f;
                for (int k = 0; k < 4; ++k) {
                    const float w = v.weights[k];
                    if (w <= 0.0f || v.joints[k] >= skin.size()) continue;
                    blend += skin[v.joints[k]] * w;
                    total += w;
                }
                if (total > 1e-6f) at = turn * (blend / total);
            }
            ModelVertex o = v;
            o.position = glm::vec3(at * glm::vec4(v.position, 1.0f));
            const glm::vec3 n = glm::mat3(at) * v.normal;
            o.normal = glm::dot(n, n) > 1e-12f ? glm::normalize(n) : v.normal;
            o.joints = glm::uvec4(0u);
            o.weights = glm::vec4(0.0f);
            lo = glm::min(lo, o.position);
            hi = glm::max(hi, o.position);
            copy.vertices.push_back(o);
        }
        out.meshes.push_back(std::move(copy));
    }
    if (lo.x <= hi.x) {
        out.boundsMin = lo;
        out.boundsMax = hi;
    }
    return out;
}

void addPortraitPart(ModelData& posed, const ModelData& body, const ModelData& item, const glm::mat4& inBody,
                     const std::vector<glm::mat4>& itemBones) {
    const glm::vec3 fwd = modelForward(body);
    const glm::mat4 turn = glm::rotate(glm::mat4(1.0f), -std::atan2(fwd.x, fwd.z), glm::vec3(0.0f, 1.0f, 0.0f));
    const bool skinPosed = !itemBones.empty() && itemBones.size() == item.bones.size();
    std::vector<glm::mat4> skin;
    if (skinPosed) {
        skin.resize(itemBones.size());
        for (size_t b = 0; b < itemBones.size(); ++b) skin[b] = itemBones[b] * item.bones[b].inverseBind;
    }
    const uint32_t firstMaterial = static_cast<uint32_t>(posed.materials.size());
    posed.materials.insert(posed.materials.end(), item.materials.begin(), item.materials.end());
    glm::vec3 lo = posed.boundsMin, hi = posed.boundsMax;
    for (const ModelMesh& m : item.meshes) {
        ModelMesh copy;
        copy.name = m.name;
        copy.foliage = m.foliage;
        copy.indices = m.indices;
        copy.material = m.material + firstMaterial;
        copy.vertices.reserve(m.vertices.size());
        for (const ModelVertex& v : m.vertices) {
            glm::mat4 at = turn * inBody;
            if (m.skinned && skinPosed) {
                glm::mat4 blend(0.0f);
                float total = 0.0f;
                for (int k = 0; k < 4; ++k) {
                    const float w = v.weights[k];
                    if (w <= 0.0f || v.joints[k] >= skin.size()) continue;
                    blend += skin[v.joints[k]] * w;
                    total += w;
                }
                if (total > 1e-6f) at = turn * inBody * (blend / total);
            }
            ModelVertex o = v;
            o.position = glm::vec3(at * glm::vec4(v.position, 1.0f));
            const glm::vec3 n = glm::mat3(at) * v.normal;
            o.normal = glm::dot(n, n) > 1e-12f ? glm::normalize(n) : v.normal;
            o.joints = glm::uvec4(0u);
            o.weights = glm::vec4(0.0f);
            lo = glm::min(lo, o.position);
            hi = glm::max(hi, o.position);
            copy.vertices.push_back(o);
        }
        posed.meshes.push_back(std::move(copy));
    }
    if (lo.x <= hi.x) {
        posed.boundsMin = lo;
        posed.boundsMax = hi;
    }
}

glm::mat4 thumbnailView() { return glm::lookAt(thumbnailCameraPosition(), glm::vec3(0.0f), glm::vec3(0, 1, 0)); }

glm::mat4 thumbnailProj() {
    glm::mat4 p = glm::perspective(glm::radians(30.0f), 1.0f, 0.1f, 20.0f);
    p[1][1] *= -1.0f;
    return p;
}

ThumbnailSlots::ThumbnailSlots(int capacity) : m_slots(size_t(std::max(1, capacity))) {}

int ThumbnailSlots::find(const std::string& key) const {
    auto it = m_byKey.find(key);
    return it == m_byKey.end() ? -1 : it->second;
}

void ThumbnailSlots::touch(int slot, uint64_t frame) {
    if (slot >= 0 && slot < capacity()) m_slots[size_t(slot)].lastUsed = std::max(m_slots[size_t(slot)].lastUsed, frame);
}

int ThumbnailSlots::acquire(const std::string& key, uint64_t frame, std::string* evicted) {
    if (evicted) evicted->clear();
    if (int s = find(key); s >= 0) {
        touch(s, frame);
        return s;
    }
    int best = -1;
    for (int i = 0; i < capacity(); ++i) {
        const Slot& s = m_slots[size_t(i)];
        if (!s.taken) {
            best = i;
            break;
        }
        if (s.lastUsed >= frame) continue; // on screen now
        if (best < 0 || s.lastUsed < m_slots[size_t(best)].lastUsed) best = i;
    }
    if (best < 0) return -1;
    Slot& s = m_slots[size_t(best)];
    if (s.taken) {
        if (evicted) *evicted = s.key;
        m_byKey.erase(s.key);
    }
    s.key = key;
    s.taken = true;
    s.lastUsed = frame;
    m_byKey[key] = best;
    return best;
}

void ThumbnailSlots::release(const std::string& key) {
    auto it = m_byKey.find(key);
    if (it == m_byKey.end()) return;
    m_slots[size_t(it->second)] = Slot{};
    m_byKey.erase(it);
}

ThumbnailTileRect thumbnailTileRect(int slot, int atlasSize, int tile) {
    ThumbnailTileRect r;
    const int perRow = std::max(1, atlasSize / std::max(1, tile));
    r.x = (slot % perRow) * tile;
    r.y = (slot / perRow) * tile;
    const float inv = 1.0f / float(std::max(1, atlasSize));
    r.uv0 = glm::vec2(float(r.x), float(r.y)) * inv;
    r.uv1 = glm::vec2(float(r.x + tile), float(r.y + tile)) * inv;
    return r;
}

void thumbnailToDisplay(const uint16_t* rgbaHalf, size_t pixels, const PostParams& post, uint8_t* rgbaOut) {
    auto byte = [](float v) { return static_cast<uint8_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    auto encode = [](float v) { return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f; };
    for (size_t i = 0; i < pixels; ++i) {
        const uint16_t* in = rgbaHalf + 4 * i;
        const glm::vec3 scene(glm::unpackHalf1x16(in[0]), glm::unpackHalf1x16(in[1]), glm::unpackHalf1x16(in[2]));
        const glm::vec3 shown = toneMapCpu(glm::max(scene, glm::vec3(0.0f)), post);
        uint8_t* out = rgbaOut + 4 * i;
        for (int c = 0; c < 3; ++c) out[c] = byte(encode(std::clamp(shown[c], 0.0f, 1.0f)));
        out[3] = byte(glm::unpackHalf1x16(in[3]));
    }
}

std::string thumbnailsUnavailableWhy(const ThumbnailFormatSupport& s) {
    std::string missing;
    auto add = [&](bool ok, const char* what) {
        if (ok) return;
        if (!missing.empty()) missing += ", ";
        missing += what;
    };
    add(s.sceneDrawn, "drawing into the scene's HDR colour format");
    add(s.sceneCopiedOut, "copying out of the scene's HDR colour format");
    add(s.atlasCopiedIn, "copying into the RGBA8 atlas");
    add(s.atlasSampled, "sampling the RGBA8 atlas");
    return missing.empty() ? std::string() : "no thumbnails: this GPU can't do " + missing;
}

} // namespace khy
