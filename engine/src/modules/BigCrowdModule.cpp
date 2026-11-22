#include "kke/modules/BigCrowdModule.h"

// The bodies, the people and the calls games make. The GPU side (buffers, texture arrays, compute, indirect draws) is in
// engine/src/backends/render/vulkan/BigCrowdModuleVulkan.cpp.

#include "kke/Application.h"
#include "kke/ShadowMap.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <system_error>
#include <utility>

namespace kke {

namespace {
constexpr uint32_t kMaxBodies = 255; // the shader's 8 bits of body (BigCrowdModuleVulkan.cpp has the same)
} // namespace

// ---------------------------------------------------------------- bodies

std::vector<std::string> BigCrowdModule::variantsOf(const std::string& albedo) {
    namespace fs = std::filesystem;
    std::vector<std::string> out;
    if (albedo.empty()) return out;
    out.push_back(albedo);
    const fs::path path(albedo);
    const std::string stem = path.stem().string();
    // "<prefix>_NN_X": two digits and a capital letter at the end.
    const size_t n = stem.size();
    if (n < 5 || stem[n - 2] != '_' || stem[n - 5] != '_' || !std::isdigit(static_cast<unsigned char>(stem[n - 4])) ||
        !std::isdigit(static_cast<unsigned char>(stem[n - 3])) || !std::isupper(static_cast<unsigned char>(stem[n - 1])))
        return out;
    const std::string prefix = stem.substr(0, n - 4);
    std::error_code ec;
    std::vector<std::string> others;
    for (const fs::directory_entry& e : fs::directory_iterator(path.parent_path().empty() ? fs::path(".") : path.parent_path(), ec)) {
        if (!e.is_regular_file(ec) || e.path().extension() != path.extension()) continue;
        const std::string s = e.path().stem().string();
        if (s.size() != n || s.compare(0, prefix.size(), prefix) != 0 || s == stem) continue;
        if (s[n - 2] != '_' || !std::isdigit(static_cast<unsigned char>(s[n - 4])) || !std::isdigit(static_cast<unsigned char>(s[n - 3])) ||
            !std::isupper(static_cast<unsigned char>(s[n - 1])))
            continue;
        others.push_back(e.path().string());
    }
    std::sort(others.begin(), others.end());
    out.insert(out.end(), others.begin(), others.end());
    return out;
}

int BigCrowdModule::addBody(CrowdBodyBake bake, std::vector<std::string> variants) {
    if (m_bodies.size() >= kMaxBodies || bake.bones == 0 || bake.bones > 255 || bake.vertices.empty()) return -1;
    if (variants.empty()) variants = variantsOf(bake.albedo);
    if (variants.empty()) variants.push_back(""); // white
    if (variants.size() > 255) variants.resize(255);
    BodyEntry e;
    e.bake = std::move(bake);
    e.variants = std::move(variants);
    for (const std::string& v : e.variants) {
        auto it = std::find(m_layerPaths.begin(), m_layerPaths.end(), v);
        if (it == m_layerPaths.end()) {
            if (m_layerPaths.size() >= 255) { // the shader's 8 bits: share the first
                e.layers.push_back(0);
                continue;
            }
            m_layerPaths.push_back(v);
            it = m_layerPaths.end() - 1;
        }
        e.layers.push_back(static_cast<uint32_t>(it - m_layerPaths.begin()));
    }
    m_bodies.push_back(std::move(e));
    m_bodiesDirty = true;
    return static_cast<int>(m_bodies.size() - 1);
}

std::vector<uint32_t> BigCrowdModule::variantCounts() const {
    std::vector<uint32_t> out;
    out.reserve(m_bodies.size());
    for (const BodyEntry& b : m_bodies) out.push_back(static_cast<uint32_t>(b.layers.size()));
    return out;
}

void BigCrowdModule::clearBodies() {
    stop();
    waitGpu();
    destroyBodies();
    m_bodies.clear();
    m_layerPaths.clear();
    m_bodiesDirty = false;
}

void BigCrowdModule::stop() {
    m_count = 0;
    m_plane = false;
    m_uploadPending = false;
    m_upload.clear();
    m_culled = false;
}

void BigCrowdModule::setPeople(const std::vector<CrowdAgentGpu>& people) {
    m_plane = false;
    const uint32_t bodies = static_cast<uint32_t>(m_bodies.size());
    if (bodies == 0) {
        m_count = 0;
        return;
    }
    m_upload.resize(people.size());
    m_perBody.assign(bodies, 0);
    for (size_t i = 0; i < people.size(); ++i) {
        CrowdAgentGpu a = people[i];
        uint32_t body = a.look & 255u;
        if (body >= bodies) body = 0;
        const std::vector<uint32_t>& layers = m_bodies[body].layers;
        const uint32_t layer = layers.empty() ? 0u : layers[((a.look >> 8) & 255u) % layers.size()];
        a.look = (a.look & 0xFFFF0000u) | body | (layer << 8);
        m_upload[i] = a;
        ++m_perBody[body];
    }
    m_count = static_cast<uint32_t>(people.size());
    m_uploadPending = m_count > 0;
}

void BigCrowdModule::update(const UpdateContext& ctx) {
    m_simDt += ctx.dt;
    m_simTime += static_cast<double>(ctx.dt);
    m_stats.people = m_count;
    m_stats.gpuMoved = m_plane;
}

uint32_t BigCrowdModule::passCount() const { return m_app->frameViews().count * (1 + ShadowMap::kCascades); }

} // namespace kke
