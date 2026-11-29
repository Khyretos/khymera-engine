#include "khy/modules/DebugDrawModule.h"

#include "khy/Application.h"

#include <cmath>
#include <algorithm>

namespace khy {

void DebugDrawModule::init(Application& app) {
    m_app = &app;
    PipelineConfig config;
    config.cullMode = rhi::CullMode::None;
    config.pushConstantRange = { rhi::kVertex, 0, sizeof(glm::mat4) };
    config.depthWriteEnable = false;
    m_pipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/debug.vert.spv", "shaders/debug.frag.spv", config);
    config.depthTestEnable = false;
    m_pipelineOnTop = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/debug.vert.spv", "shaders/debug.frag.spv", config);
}

void DebugDrawModule::update(const UpdateContext&) {
    m_lines[0].clear();
    m_lines[1].clear();
}

void DebugDrawModule::line(const glm::vec3& a, const glm::vec3& b, const glm::vec3& color, float thickness, bool onTop) {
    m_lines[onTop ? 1 : 0].push_back({ a, b, color, thickness });
}

void DebugDrawModule::box(const glm::vec3& mn, const glm::vec3& mx, const glm::vec3& color, float thickness, bool onTop) {
    box(glm::mat4(1.0f), mn, mx, color, thickness, onTop);
}

void DebugDrawModule::box(const glm::mat4& t, const glm::vec3& mn, const glm::vec3& mx, const glm::vec3& color, float thickness, bool onTop) {
    glm::vec3 c[8];
    for (int i = 0; i < 8; ++i) {
        glm::vec3 p((i & 1) ? mx.x : mn.x, (i & 2) ? mx.y : mn.y, (i & 4) ? mx.z : mn.z);
        c[i] = glm::vec3(t * glm::vec4(p, 1.0f));
    }
    const int e[12][2] = { {0,1},{2,3},{4,5},{6,7},{0,2},{1,3},{4,6},{5,7},{0,4},{1,5},{2,6},{3,7} };
    for (auto& edge : e) line(c[edge[0]], c[edge[1]], color, thickness, onTop);
}

void DebugDrawModule::gridXZ(const glm::vec3& center, float halfSize, float step, const glm::vec3& color, float thickness) {
    if (step <= 0.0f) return;
    int n = static_cast<int>(halfSize / step);
    for (int i = -n; i <= n; ++i) {
        float o = static_cast<float>(i) * step;
        line(center + glm::vec3(o, 0, -halfSize), center + glm::vec3(o, 0, halfSize), color, thickness);
        line(center + glm::vec3(-halfSize, 0, o), center + glm::vec3(halfSize, 0, o), color, thickness);
    }
}

void DebugDrawModule::cross(const glm::vec3& p, float s, const glm::vec3& color, bool onTop) {
    line(p - glm::vec3(s, 0, 0), p + glm::vec3(s, 0, 0), color, 0.02f, onTop);
    line(p - glm::vec3(0, s, 0), p + glm::vec3(0, s, 0), color, 0.02f, onTop);
    line(p - glm::vec3(0, 0, s), p + glm::vec3(0, 0, s), color, 0.02f, onTop);
}

void DebugDrawModule::capsule(const glm::vec3& a, const glm::vec3& b, float radius, const glm::vec3& color, float thickness, bool onTop) {
    constexpr int kSides = 12;
    glm::vec3 axis = b - a;
    const float len = glm::length(axis);
    axis = len > 1e-6f ? axis / len : glm::vec3(0, 1, 0);
    // Two directions across the axis.
    const glm::vec3 side = glm::normalize(std::abs(axis.y) < 0.9f ? glm::cross(axis, glm::vec3(0, 1, 0)) : glm::cross(axis, glm::vec3(1, 0, 0)));
    const glm::vec3 other = glm::cross(axis, side);
    auto around = [&](float t) { return side * (std::cos(t) * radius) + other * (std::sin(t) * radius); };
    constexpr float kTau = 6.28318531f;
    for (int i = 0; i < kSides; ++i) {
        const float t0 = kTau * static_cast<float>(i) / kSides, t1 = kTau * static_cast<float>(i + 1) / kSides;
        for (const glm::vec3& c : { a, (a + b) * 0.5f, b }) line(c + around(t0), c + around(t1), color, thickness, onTop);
    }
    for (int k = 0; k < 4; ++k) {
        const glm::vec3 r = around(kTau * static_cast<float>(k) / 4.0f);
        line(a + r, b + r, color, thickness, onTop);
    }
    // End caps: half rings over each end, in the two planes along the axis.
    for (const glm::vec3& across : { side, other }) {
        for (int end = 0; end < 2; ++end) {
            const glm::vec3 c = end ? b : a, out = end ? axis : -axis;
            constexpr float kHalf = static_cast<float>(kSides) / 2.0f; // the cap is half a circle
            for (int i = 0; i < kSides / 2; ++i) {
                const float t0 = 3.14159265f * static_cast<float>(i) / kHalf, t1 = 3.14159265f * static_cast<float>(i + 1) / kHalf;
                line(c + (across * std::cos(t0) + out * std::sin(t0)) * radius, c + (across * std::cos(t1) + out * std::sin(t1)) * radius, color,
                     thickness, onTop);
            }
        }
    }
}

void DebugDrawModule::render(const RenderContext& ctx) {
    size_t total = m_lines[0].size() + m_lines[1].size();
    if (total == 0) return;
    // Expand every line into a quad facing the camera.
    m_scratch.clear();
    m_scratch.reserve(total * 6);
    for (int layer = 0; layer < 2; ++layer) {
        for (const Line& l : m_lines[layer]) {
            glm::vec3 d = l.b - l.a;
            glm::vec3 toCam = ctx.cameraPos - (l.a + l.b) * 0.5f;
            glm::vec3 side = glm::cross(d, toCam);
            float len = glm::length(side);
            side = len > 1e-8f ? side / len * (l.thickness * 0.5f) : glm::vec3(l.thickness * 0.5f, 0, 0);
            Vertex v0{ l.a - side, l.color, glm::vec3(0, 1, 0), { 0, 0 } }, v1{ l.a + side, l.color, glm::vec3(0, 1, 0), { 0, 0 } };
            Vertex v2{ l.b + side, l.color, glm::vec3(0, 1, 0), { 0, 0 } }, v3{ l.b - side, l.color, glm::vec3(0, 1, 0), { 0, 0 } };
            m_scratch.insert(m_scratch.end(), { v0, v1, v2, v0, v2, v3 });
        }
    }
    const uint32_t f = ctx.frameIndex;
    auto& buffer = m_buffers[std::min(ctx.viewIndex, kMaxViews - 1)][f];
    size_t& capacity = m_capacity[std::min(ctx.viewIndex, kMaxViews - 1)][f];
    if (capacity < m_scratch.size()) {
        capacity = std::max<size_t>(m_scratch.size() * 3 / 2, 1024);
        buffer = m_app->gpu().createBuffer({ capacity * sizeof(Vertex), rhi::kVertexBuffer, rhi::Memory::Upload });
    }
    buffer->upload(m_scratch.data(), m_scratch.size() * sizeof(Vertex));
    glm::mat4 viewProj = ctx.proj * ctx.view;
    const rhi::BufferRef vb = buffer->ref();
    uint32_t first = 0;
    for (int layer = 0; layer < 2; ++layer) {
        uint32_t count = static_cast<uint32_t>(m_lines[layer].size() * 6);
        if (count) {
            Pipeline& p = layer == 0 ? *m_pipeline : *m_pipelineOnTop;
            p.bind(*ctx.list);
            ctx.list->pushConstants(p, rhi::kVertex, 0, sizeof(glm::mat4), &viewProj);
            ctx.list->bindVertexBuffer(0, vb, 0);
            ctx.list->draw(count, 1, first, 0);
        }
        first += count;
    }
}

} // namespace khy
