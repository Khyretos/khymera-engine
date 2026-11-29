#pragma once

#include "khy/Module.h"
#include "khy/Mesh.h"
#include "khy/Pipeline.h"

#include <memory>
#include <vector>

namespace khy_demo {

// A small lit scene behind the UI showcase — a floor and a ring of slowly
// turning blocks with different metallic/roughness values — so the
// settings screen's shadows, brightness and field-of-view changes have
// something visible to act on. Deliberately simple; the Synty-asset
// scene work replaces blocks with real props.
class BackdropModule : public khy::Module {
public:
    const char* name() const override { return "Backdrop"; }
    bool drawsOnGlTier() const override { return true; } // its drawing goes through the RHI the GL tier runs
    void init(khy::Application& app) override;
    void update(const khy::UpdateContext& ctx) override;
    void render(const khy::RenderContext& ctx) override;
    void renderShadow(const khy::ShadowRenderContext& ctx) override;

private:
    struct Block { glm::vec3 position; glm::vec3 scale; float metallic, roughness, spin; };
    std::unique_ptr<khy::Mesh> makeBox(khy::Application& app, glm::vec3 color);
    glm::mat4 blockMatrix(const Block& b) const;

    std::unique_ptr<khy::Pipeline> m_pipeline, m_shadowPipeline;
    std::vector<std::unique_ptr<khy::Mesh>> m_meshes; // [0] floor, then one per block
    std::vector<Block> m_blocks;
    float m_time = 0.0f;
};

} // namespace khy_demo
