#pragma once

#include "khy/LightProbes.h"
#include "khy/TriangleBvh.h"

#include <glm/glm.hpp>

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace khy {

struct ModelData;

// The level's own meshes for the light probe bake (ENG-F15): every
// triangle of the models placed, each with the colour of its surface (the
// material's base colour times its texture where the triangle sits, in
// linear light). Rays bounce off what players see, in their colours: a red
// carpet bleeds red. Skinned meshes (characters) are left out: they move,
// and their light would bake where they stood.
//
// Instanced: each model's triangles are kept once, in its own space, with
// its own BVH, and a BVH over the placed copies' boxes leads a ray to
// them, so 18,000 scattered trees and flowers cost their 100 or so models'
// triangles, not 100 million (the biomes, ENG-F87). reuse() takes another
// scene's models, so gathering again after things moved builds only the
// copies' BVH.
class ProbeMeshScene {
public:
    // A copy of `model` placed at `world` (its BVH made once per model; a model with no triangles is left out).
    void add(const ModelData& model, const glm::mat4& world);
    // The models (BVHs and colours) of `other` are used again for the same ModelData.
    void reuse(const ProbeMeshScene& other);
    // The BVH over the copies' boxes; call after the last add, before trace.
    void build();
    // Triangles the rays can meet (every copy's), and those stored (each model's once).
    size_t triangles() const { return m_placedTriangles; }
    size_t storedTriangles() const;                              // (see triangles)
    size_t instances() const { return m_instances.size(); }     // copies added
    // The nearest triangle along the ray: its distance, normal and albedo. Const: any number of threads.
    ProbeHit trace(const glm::vec3& origin, const glm::vec3& dir, float maxDistance) const;

private:
    // A picture read for albedo, in linear light.
    struct Image {
        int width = 0, height = 0;
        std::vector<glm::vec3> linear; // texels in linear light
        glm::vec3 at(glm::vec2 uv) const; // nearest texel, repeating (white with no picture)
    };
    const Image* image(const std::string& path); // read once and kept; null when it can't be read

    // One model's triangles for the rays: its BVH, each triangle's albedo and glow, its box.
    struct Model {
        TriangleBvh bvh;
        std::vector<glm::vec3> albedo;   // one per triangle
        std::vector<glm::vec3> emissive; // one per triangle where any of its materials glows, else empty
        uint64_t materials = 0;          // what its materials said (colours, glow, maps) when made: made again if that changes
        glm::vec3 lo{0.0f}, hi{0.0f};  // its own space
    };
    // One placed copy: its model and where it stands.
    struct Instance {
        const Model* model = nullptr;
        glm::mat4 toModel{1.0f};
        glm::mat3 normalToWorld{1.0f};
        glm::vec3 lo{0.0f}, hi{0.0f}; // the world
    };
    // A node of the BVH over the copies.
    struct Node {
        glm::vec3 lo, hi;
        uint32_t first = 0; // leaf: first instance (in m_order); inner: left child (right = left + 1)
        uint32_t count = 0; // instances in a leaf; 0 for an inner node
    };
    std::shared_ptr<const Model> model(const ModelData& data); // made once per model, again when its materials change
    // Node `at` over copies first..first+count of m_order: a leaf at 2 or fewer, else split at the median of the longest axis.
    void buildNode(uint32_t at, uint32_t first, uint32_t count);

    std::unordered_map<const ModelData*, std::shared_ptr<const Model>> m_models;
    std::vector<Instance> m_instances;
    std::vector<uint32_t> m_order;
    std::vector<Node> m_nodes;
    size_t m_placedTriangles = 0;
    std::unordered_map<std::string, std::unique_ptr<Image>> m_images; // by path; null when unreadable
};

} // namespace khy
