// Row "mesh and textured-card particle kinds": fx particles drawn as a pack's models or pictures.
//
// A particle effect layer may name a model ("model": a leaf, a shard, one of POLYGON_Particle_FX's FX
// meshes) or a picture ("texture": a pack's smoke or spark sheet on a card that faces the camera). The
// library hands each such layer a ParticleSim::Look; here each look is loaded once through the same
// lookup as models.load (loadAsset) and the packs' pictures (resolveTexture), and every particle that
// carries it is drawn as one copy from a pool of model copies, moved, turned, sized, tinted and faded
// the way the particle is. Once a look loads, khy::ParticleEffects leaves its particles out; a look
// that can't load (a public build has no paid art) is left to ParticleEffects, which draws the
// particles as their kind (a flake card, a smoke puff), so an effect never goes missing.
#include "khy/modules/ScriptModule.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/ModelAsset.h"
#include "khy/ParticleEffects.h"
#include "khy/modules/ModelModule.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace khy {

namespace {

// The most copies drawn at once (KHY_FX_MESH_MAX, default 512): past it, the rest of this frame's
// particles with a look are not drawn (their look is drawn as models, so ParticleEffects skips them too).
size_t fxMeshMax() {
    static const size_t max = [] {
        const char* v = dev::env("KHY_FX_MESH_MAX");
        const long n = v && *v ? std::strtol(v, nullptr, 10) : 512;
        return static_cast<size_t>(std::clamp<long>(n, 0, 65536));
    }();
    return max;
}

// A 1 x 1 m card in the XY plane facing +Z, the picture upright on it; both sides drawn.
ModelData fxCard(const std::string& picture) {
    ModelData d;
    d.sourcePath = "fx-card:" + picture;
    ModelMaterial m;
    m.name = "fx card";
    m.albedoTexture = picture;
    m.albedoTextureOriginal = picture;
    m.roughness = 1.0f;
    m.alphaTest = true; // the picture's clear parts are holes (and so in its shadow)
    d.materials.push_back(m);
    ModelMesh mesh;
    mesh.name = "card";
    const glm::vec2 corners[4] = { { -0.5f, -0.5f }, { 0.5f, -0.5f }, { 0.5f, 0.5f }, { -0.5f, 0.5f } };
    for (const glm::vec2& c : corners) {
        ModelVertex v;
        v.position = glm::vec3(c, 0.0f);
        v.normal = glm::vec3(0.0f, 0.0f, 1.0f);
        v.uv = glm::vec2(c.x + 0.5f, 0.5f - c.y);
        mesh.vertices.push_back(v);
    }
    mesh.indices = { 0, 1, 2, 0, 2, 3 };
    makeTwoSided(mesh);
    d.meshes.push_back(std::move(mesh));
    d.boundsMin = glm::vec3(-0.5f, -0.5f, 0.0f);
    d.boundsMax = glm::vec3(0.5f, 0.5f, 0.0f);
    return d;
}

} // namespace

void ScriptModule::syncFxLooks() {
    ParticleSim& sim = m_fxEffects->sim();
    const std::vector<ParticleSim::Look>& looks = sim.looks();
    if (looks.empty() || !m_app) return;
    auto* models = m_app->getModule<ModelModule>();
    if (!models) return;
    if (m_fxLooks.size() < looks.size()) m_fxLooks.resize(looks.size());
    for (FxLookSlot& s : m_fxLooks) s.used = 0;

    const glm::vec3 eye = m_app->camera().position;
    const size_t budget = fxMeshMax();
    size_t drawn = 0;
    for (const ParticleSim::Particle& p : sim.particles()) {
        if (!p.look || p.look > m_fxLooks.size()) continue;
        FxLookSlot& slot = m_fxLooks[p.look - 1];
        if (!slot.tried) {
            // Once per look: a model through the packs (as models.load), or a picture made into a card.
            slot.tried = true;
            const ParticleSim::Look& look = looks[p.look - 1];
            std::string why;
            if (!look.model.empty()) {
                slot.model = loadAsset(look.model, &why);
                if (slot.model && !look.texture.empty()) {
                    slot.textureOverride = resolveTexture(look.texture);
                    if (slot.textureOverride.empty())
                        log::get("Particles")->warn("effect picture '{}' not found: '{}' keeps its own", look.texture, look.model);
                }
            } else {
                const std::string file = resolveTexture(look.texture);
                if (file.empty()) {
                    why = "not found in the game's folder or the packs";
                } else {
                    const std::string key = "fx-card:" + file;
                    slot.model = models->find(key);
                    if (!slot.model) slot.model = models->add(fxCard(file), key);
                    slot.card = slot.model != 0;
                }
            }
            if (const ModelData* d = slot.model ? models->model(slot.model) : nullptr) {
                slot.center = (d->boundsMin + d->boundsMax) * 0.5f;
                const glm::vec3 size = d->boundsMax - d->boundsMin;
                slot.extent = std::max({ size.x, size.y, size.z, 1e-3f });
            }
            sim.setLookDrawn(p.look, slot.model != 0);
            const std::string name = look.model.empty() ? look.texture : look.model;
            if (slot.model) log::get("Particles")->info("effect look '{}' drawn as {}", name, slot.card ? "a card" : "a model");
            else log::get("Particles")->info("effect look '{}' not loaded ({}): drawn as the particle's kind", name, why.empty() ? "no such asset" : why);
        }
        if (!slot.model || drawn >= budget) continue;

        glm::vec3 color;
        float fade = 1.0f, radius = p.radius;
        m_fxEffects->lookNow(p, color, fade, radius);
        glm::mat4 m(1.0f);
        if (slot.card) {
            // Faces the camera, turned by the particle's angle; a flake card thins as it tumbles.
            glm::vec3 forward = eye - p.position;
            const float d = glm::length(forward);
            forward = d > 1e-4f ? forward / d : glm::vec3(0.0f, 0.0f, 1.0f);
            const glm::vec3 helper = std::fabs(forward.y) > 0.99f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
            const glm::vec3 right = glm::normalize(glm::cross(helper, forward));
            const glm::vec3 up = glm::cross(forward, right);
            m[0] = glm::vec4(right, 0.0f);
            m[1] = glm::vec4(up, 0.0f);
            m[2] = glm::vec4(forward, 0.0f);
            m[3] = glm::vec4(p.position, 1.0f);
            m = glm::rotate(m, p.angle, glm::vec3(0.0f, 0.0f, 1.0f));
            const float across = p.kind == ParticleSim::Kind::Flake ? std::max(0.08f, std::fabs(std::cos(p.flipAngle))) : 1.0f;
            m = glm::scale(m, glm::vec3(2.0f * radius * across, 2.0f * radius, 2.0f * radius));
        } else {
            // A model tumbles as a flake does: turned about up by its angle, over by its flip.
            m = glm::translate(m, p.position);
            m = glm::rotate(m, p.angle, glm::vec3(0.0f, 1.0f, 0.0f));
            m = glm::rotate(m, p.flipAngle, glm::vec3(1.0f, 0.0f, 0.0f));
            m = glm::scale(m, glm::vec3(2.0f * radius / slot.extent));
            m = glm::translate(m, -slot.center);
        }

        if (slot.used == slot.pool.size()) {
            const ModelModule::InstanceId id = models->spawn(slot.model, m);
            if (!id) continue;
            models->setPointShadowCaster(id, false); // a cloud of small pieces in every lamp's shadow map costs more than it shows
            models->setSeeThrough(id, false);
            if (!slot.textureOverride.empty()) models->setTextureOverride(id, slot.textureOverride);
            models->setGroup(id, "Particle copies"); // the editor's Scene tree keeps them together, named for what they are
            models->setName(id, "effect particle " + std::to_string(slot.pool.size() + 1));
            slot.pool.push_back(id);
        }
        const ModelModule::InstanceId id = slot.pool[slot.used++];
        models->setTransform(id, m);
        models->setVisible(id, true);
        models->setTint(id, color);
        const float opacity = std::clamp(p.opacity * fade, 0.0f, 1.0f);
        models->setOpacity(id, opacity >= 0.995f ? 1.0f : opacity); // solid copies stay in the opaque pass
        ++drawn;
    }
    for (FxLookSlot& s : m_fxLooks)
        for (size_t i = s.used; i < s.pool.size(); ++i) models->setVisible(s.pool[i], false);
}

void ScriptModule::clearFxLooks() {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (models)
        for (FxLookSlot& s : m_fxLooks)
            for (ModelModule::InstanceId id : s.pool) models->remove(id);
    m_fxLooks.clear();
}

} // namespace khy
