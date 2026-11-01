#pragma once

#include "kke/LightProbes.h"
#include "kke/TriangleBvh.h"

#include <glm/glm.hpp>

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace kke {

struct ModelData;

// The level's own meshes for the light probe bake (ENG-F15): every
// triangle of the models placed, in world space, each with the colour of
// its surface (the material's base colour times its texture where the
// triangle sits, in linear light). Rays bounce off what players see, in
// its colours: a red carpet bleeds red. Skinned meshes (characters) are
// left out: they move, and their light would bake where they stood.
class ProbeMeshScene {
public:
    void add(const ModelData& model, const glm::mat4& world);
    void build();
    size_t triangles() const { return m_albedo.size(); }
    // The nearest triangle along the ray: its distance, normal and albedo.
    ProbeHit trace(const glm::vec3& origin, const glm::vec3& dir, float maxDistance) const;

private:
    struct Image {
        int width = 0, height = 0;
        std::vector<glm::vec3> linear; // texels in linear light
        glm::vec3 at(glm::vec2 uv) const;
    };
    const Image* image(const std::string& path);

    std::vector<glm::vec3> m_corners; // three per triangle
    std::vector<glm::vec3> m_albedo;  // one per triangle
    TriangleBvh m_bvh;
    std::unordered_map<std::string, std::unique_ptr<Image>> m_images; // by path; null when unreadable
};

} // namespace kke
