#include "khy/Mesh.h"

#include <cmath>

namespace khy {

rhi::VertexBinding Vertex::bindingDescription() { return { 0, sizeof(Vertex), false }; }

std::array<rhi::VertexAttribute, 4> Vertex::attributeDescriptions() {
    return { { { 0, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(Vertex, position)) },
               { 1, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(Vertex, color)) },
               { 2, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(Vertex, normal)) },
               { 3, 0, rhi::VertexFormat::Float2, static_cast<uint32_t>(offsetof(Vertex, uv)) } } };
}

Mesh::Mesh(rhi::Device& device, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, Memory memory)
    : m_indexCount(static_cast<uint32_t>(indices.size())) {
    const rhi::Memory where = memory == Memory::DeviceLocal ? rhi::Memory::Device : rhi::Memory::Upload;
    m_vertexBuffer = device.createBuffer({ sizeof(Vertex) * vertices.size(), rhi::kVertexBuffer, where }, vertices.data());
    m_indexBuffer = device.createBuffer({ sizeof(uint32_t) * indices.size(), rhi::kIndexBuffer, where }, indices.data());
}

void Mesh::bind(rhi::CommandList& list) const {
    list.bindVertexBuffer(0, m_vertexBuffer->ref(), 0);
    list.bindIndexBuffer(m_indexBuffer->ref(), 0, rhi::IndexType::U32);
}

void Mesh::draw(rhi::CommandList& list) const { list.drawIndexed(m_indexCount, 1, 0, 0, 0); }

void Mesh::drawInstanced(rhi::CommandList& list, uint32_t instances, uint32_t firstInstance) const {
    list.drawIndexed(m_indexCount, instances, 0, 0, firstInstance);
}

namespace {
void cubeData(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
    // Each face gets its own 4 vertices (not shared) so every face can have a
    // distinct flat color — makes it immediately obvious on screen that this
    // is a cube rotating in 3D, not a flat quad. Not sharing vertices per-face
    // also means each face gets its own exact outward normal below, rather
    // than needing to average normals at shared corners the way a smooth-
    // shaded mesh would — the right approach for a cube, where every face is
    // meant to look flat, not rounded.
    const glm::vec3 red{1.0f, 0.2f, 0.2f};
    const glm::vec3 green{0.2f, 1.0f, 0.2f};
    const glm::vec3 blue{0.2f, 0.2f, 1.0f};
    const glm::vec3 yellow{1.0f, 1.0f, 0.2f};
    const glm::vec3 cyan{0.2f, 1.0f, 1.0f};
    const glm::vec3 magenta{1.0f, 0.2f, 1.0f};

    const glm::vec3 nPosZ{0.0f, 0.0f, 1.0f};
    const glm::vec3 nNegZ{0.0f, 0.0f, -1.0f};
    const glm::vec3 nPosX{1.0f, 0.0f, 0.0f};
    const glm::vec3 nNegX{-1.0f, 0.0f, 0.0f};
    const glm::vec3 nPosY{0.0f, 1.0f, 0.0f};
    const glm::vec3 nNegY{0.0f, -1.0f, 0.0f};

    vertices = {
        // +Z (front) - red
        {{-0.5f, -0.5f,  0.5f}, red, nPosZ, {0.0f, 0.0f}}, {{0.5f, -0.5f,  0.5f}, red, nPosZ, {1.0f, 0.0f}},
        {{ 0.5f,  0.5f,  0.5f}, red, nPosZ, {1.0f, 1.0f}}, {{-0.5f, 0.5f,  0.5f}, red, nPosZ, {0.0f, 1.0f}},
        // -Z (back) - green
        {{ 0.5f, -0.5f, -0.5f}, green, nNegZ, {0.0f, 0.0f}}, {{-0.5f, -0.5f, -0.5f}, green, nNegZ, {1.0f, 0.0f}},
        {{-0.5f,  0.5f, -0.5f}, green, nNegZ, {1.0f, 1.0f}}, {{ 0.5f,  0.5f, -0.5f}, green, nNegZ, {0.0f, 1.0f}},
        // +X (right) - blue
        {{0.5f, -0.5f,  0.5f}, blue, nPosX, {0.0f, 0.0f}}, {{0.5f, -0.5f, -0.5f}, blue, nPosX, {1.0f, 0.0f}},
        {{0.5f,  0.5f, -0.5f}, blue, nPosX, {1.0f, 1.0f}}, {{0.5f,  0.5f,  0.5f}, blue, nPosX, {0.0f, 1.0f}},
        // -X (left) - yellow
        {{-0.5f, -0.5f, -0.5f}, yellow, nNegX, {0.0f, 0.0f}}, {{-0.5f, -0.5f,  0.5f}, yellow, nNegX, {1.0f, 0.0f}},
        {{-0.5f,  0.5f,  0.5f}, yellow, nNegX, {1.0f, 1.0f}}, {{-0.5f,  0.5f, -0.5f}, yellow, nNegX, {0.0f, 1.0f}},
        // +Y (top) - cyan
        {{-0.5f, 0.5f,  0.5f}, cyan, nPosY, {0.0f, 0.0f}}, {{0.5f, 0.5f,  0.5f}, cyan, nPosY, {1.0f, 0.0f}},
        {{ 0.5f, 0.5f, -0.5f}, cyan, nPosY, {1.0f, 1.0f}}, {{-0.5f, 0.5f, -0.5f}, cyan, nPosY, {0.0f, 1.0f}},
        // -Y (bottom) - magenta
        {{-0.5f, -0.5f, -0.5f}, magenta, nNegY, {0.0f, 0.0f}}, {{0.5f, -0.5f, -0.5f}, magenta, nNegY, {1.0f, 0.0f}},
        {{ 0.5f, -0.5f,  0.5f}, magenta, nNegY, {1.0f, 1.0f}}, {{-0.5f, -0.5f,  0.5f}, magenta, nNegY, {0.0f, 1.0f}},
    };

    for (uint32_t face = 0; face < 6; ++face) {
        uint32_t base = face * 4;
        indices.push_back(base + 0);
        indices.push_back(base + 1);
        indices.push_back(base + 2);
        indices.push_back(base + 2);
        indices.push_back(base + 3);
        indices.push_back(base + 0);
    }

}
} // namespace

Mesh Mesh::createCube(rhi::Device& device) {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    cubeData(vertices, indices);
    return Mesh(device, vertices, indices);
}

void appendBox(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::mat4& transform, const glm::vec3& half, const glm::vec3& color) {
    const glm::vec3 normals[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    const glm::mat3 turn(transform);
    for (const glm::vec3& n : normals) {
        // Two axes across the face with u x w = n: the corners below go counter-clockwise seen from outside.
        const glm::vec3 u = std::abs(n.y) > 0.5f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
        const glm::vec3 w = glm::cross(n, u);
        const glm::vec3 out = glm::normalize(turn * n);
        const uint32_t base = static_cast<uint32_t>(vertices.size());
        for (const glm::vec2 k : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1) })
            vertices.push_back({ glm::vec3(transform * glm::vec4((n + u * k.x + w * k.y) * half, 1.0f)), color, out, glm::vec2(0.0f) });
        indices.insert(indices.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
    }
}

void appendBox(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& center, const glm::vec3& half, const glm::vec3& color) {
    glm::mat4 at(1.0f);
    at[3] = glm::vec4(center, 1.0f);
    appendBox(vertices, indices, at, half, color);
}

void appendBoxBetween(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& min, const glm::vec3& max, const glm::vec3& color) {
    appendBox(vertices, indices, (min + max) * 0.5f, (max - min) * 0.5f, color);
}

} // namespace khy
