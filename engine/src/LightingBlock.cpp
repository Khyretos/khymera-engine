#include "khy/LightingBlock.h"
#include "LightingBlockData.h"
#include "khy/Parse.h"

#include <glm/gtc/packing.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace khy {

int Lighting::viewCutout(const glm::vec3& eye, int own) const {
    if (own >= 0 && own < int(cutouts.size()) && cutouts[size_t(own)].radius > 0.0f) return own;
    int best = -1;
    float nearest = 1e30f;
    for (int i = 0; i < int(cutouts.size()); ++i) {
        const CameraCutout& c = cutouts[size_t(i)];
        if (!(c.radius > 0.0f)) continue;
        const float d = glm::dot(c.point - eye, c.point - eye);
        if (d < nearest) { nearest = d; best = i; }
    }
    return best;
}

namespace lighting {


void composeShared(LightingUBOData& data, const Lighting& lighting, const glm::vec3& cameraPos, const glm::mat4& lightViewProj, const glm::mat4& viewProj,
                   const SkyEnvironment* sky, const glm::vec4* shadowTiles, const glm::vec4* cascadeScaleOffsets, const glm::mat4* pointViewProjs,
                   const glm::vec4* pointTiles, const SkyLife& life, float skyTime, int cutout) {
    // The camera cutout: the view's own player's (G614), else the one whose middle is nearest this view's camera.
    data.cutout = glm::vec4(0.0f);
    data.cutoutView = glm::vec4(0.0f);
    {
        const Lighting::Toon& t = lighting.toon;
        const float bands = t.bands >= 2 ? float(std::min(t.bands, 16)) : 0.0f;
        data.toon = glm::vec4(bands, std::clamp(t.softness, 0.0f, 1.0f), float(t.kinds & 7u), std::clamp(t.strength, 0.0f, 1.0f));
    }
    if (const int at = lighting.viewCutout(cameraPos, cutout); at >= 0) {
        const Lighting::CameraCutout& c = lighting.cutouts[size_t(at)];
        data.cutout = glm::vec4(c.point, c.radius);
        data.cutoutView = glm::vec4(std::clamp(c.screenShare, 0.0f, 1.0f), std::clamp(c.outside, 0.0f, 1.0f), std::clamp(c.inner, 0.0f, 1.0f),
                                   // w: 0 the old cut; the camera fade 1 + the rim's amount (camera_cutout.glsl)
                                   lighting.seeThroughBlend ? 1.0f + std::clamp(c.edge < 0.0f ? c.inner : c.edge, 0.0f, 1.0f) : 0.0f);
    }
    for (uint32_t c = 0; c < ShadowMap::kCascades; ++c) {
        data.shadowTiles[c] = shadowTiles ? shadowTiles[c] : glm::vec4(0.0f, 0.0f, 1.0f, 1.0f);
        data.cascadeScaleOffset[c] = cascadeScaleOffsets ? cascadeScaleOffsets[c] : glm::vec4(1.0f, 1.0f, 0.0f, 0.0f);
    }
    for (uint32_t f = 0; f < ShadowMap::kMaxPointShadows * ShadowMap::kPointFaces; ++f) {
        data.pointShadowTiles[f] = pointTiles ? pointTiles[f] : glm::vec4(0.0f, 0.0f, 1.0f, 1.0f);
        if (pointViewProjs) {
            data.pointShadowViewProj[f] = pointViewProjs[f];
        }
    }
    const std::array<int, Lighting::kMaxLights> slots = lighting.pointShadowSlots();
    const int rayLight = lighting.rayShadowLight();
    for (int i = 0; i < Lighting::kMaxLights; ++i) {
        const Light& src = lighting.lights[static_cast<size_t>(i)];
        GPULight& dst = data.lights[i];
        data.spotCones[i] = src.spotCone(); // G837: (0, 0, 0, 1) unless it is a spot, so every light passes the shaders' cone test
        if (!src.enabled) {
            dst.colorIntensity.a = 0.0f; // the shader's own "disabled" convention
            continue;
        }
        if (src.isDirectional) {
            dst.directionOrPosition = glm::vec4(src.direction, 0.0f);
        } else {
            dst.directionOrPosition = glm::vec4(src.position, 1.0f);
        }
        dst.colorIntensity = glm::vec4(src.color, src.intensity);
        // x = range (Light::falloffAt), y = its point-shadow slot, -1 when it has none or none is drawn this frame,
        // z = 1: its shadow comes from the shadow rays where they traced (Lighting::rayShadowLight).
        dst.params = glm::vec4(src.range, pointViewProjs ? static_cast<float>(slots[static_cast<size_t>(i)]) : -1.0f, i == rayLight ? 1.0f : 0.0f,
                               !src.isDirectional && src.inverseSquare ? 1.0f : 0.0f); // w = 1: inverse-square falloff
    }
    data.ambient = glm::vec4(lighting.ambientColor, lighting.shadowsEnabled ? 1.0f : 0.0f); // a = shadows on/off, read by cube.frag
    data.cameraPos = glm::vec4(cameraPos, 0.0f);
    data.lightViewProj = lightViewProj;
    data.viewProj = viewProj;

    SkySH flat;
    if (!sky) flat = SkySH::constant(lighting.ambientColor);
    const SkySH& sh = sky ? sky->ambient : flat;
    for (int i = 0; i < 9; ++i) data.ambientSH[i] = glm::vec4(sh.c[static_cast<size_t>(i)], 0.0f);
    if (sky) {
        // Shaders that take one ambient colour (translucent, fluid) get the average.
        data.ambient = glm::vec4(sky->ambientAverage, data.ambient.a);
        // Kind 3 (G398): the picture with the engine's clouds drawn over it (SkyLife::cloudsOverPicture; sky.frag skyHasClouds).
        data.skyZenith = glm::vec4(sky->zenith, skyKindForShader(sky->kind, life.cloudsOverPicture));
        data.skyHorizon = glm::vec4(sky->horizon, sky->horizonFalloff);
        data.skyGround = glm::vec4(sky->ground, sky->yawRadians);
        data.sunDisc = glm::vec4(sky->sunDisc, sky->sunCosRadius);
        data.sunGlow = glm::vec4(sky->sunGlow, sky->imageScale);
        data.fogColor = glm::vec4(sky->fogColor, 0.0f);
    } else {
        data.fogColor = glm::vec4(lighting.fog.color, 0.0f);
    }
    const Fog& f = lighting.fog;
    // KHY_FOG_SCALE=<x>: the fog's density times x for this run (0 = no fog): a proof switch to tell fog from a missing leaf (G109).
    static const float fogScale = [] {
        const char* e = std::getenv("KHY_FOG_SCALE");
        const float v = e && *e ? std::strtof(e, nullptr) : 1.0f;
        return std::isfinite(v) && v >= 0.0f ? v : 1.0f;
    }();
    if (f.enabled) data.fogColor.a = std::max(f.density, 0.0f) * fogScale;
    data.fogParams = glm::vec4(f.heightFalloff, f.height, std::clamp(f.maxOpacity, 0.0f, 1.0f), f.sunScatter);

    data.moon = glm::vec4(lighting.night.towardsMoon, lighting.night.moonBrightness);
    data.night = glm::vec4(lighting.night.stars, lighting.night.rotation, lighting.night.moonPhase,
                           std::cos(glm::radians(lighting.night.moonSizeDegrees * 0.5f)) * (lighting.night.keyIsMoon ? -1.0f : 1.0f));
    const size_t portals = std::min(lighting.portals.portals.size(), static_cast<size_t>(LightPortals::kMax));
    data.portalInfo = glm::vec4(static_cast<float>(portals), lighting.portals.leak, 0.0f, 0.0f);
    // w: the sky's fog distance (Fog::skyDistance), 0 = to infinity (also with no fog).
    data.weather = glm::vec4(lighting.weather.wetness, lighting.weather.snowCover, lighting.weather.clouds, f.enabled ? std::max(f.skyDistance, 0.0f) : 0.0f);
    // w: the volumetric clouds' amount (SkyLife::cloudVolume; 0 = the flat layer). Vulkan's LightingBuffer::update sets it
    // again (0 until their noise is bound); the GL tier keeps it for its cumulus heaps (G911, sky.frag cloudHeapsGl).
    const float volume = std::isfinite(life.cloudVolume) ? std::clamp(life.cloudVolume, 0.0f, 1.0f) : 0.0f;
    data.cloudLayer = glm::vec4(lighting.weather.cloudOffset, lighting.weather.cloudHeight, volume);
    data.skyLife = glm::vec4(life.twinkle, life.starColors, life.milkyWay, life.meteors);
    data.cloudLife = glm::vec4(lighting.weather.cloudMorph, life.cloudLight, life.cloudShadows, skyTime);
    data.cloudWind = glm::vec4(lighting.weather.wind, lighting.weather.flash, life.cloudMotion);
    auto unit = [](float v) { return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 1.0f; };
    data.cloudGlow = glm::vec4(std::isfinite(life.cloudGlow) ? std::clamp(life.cloudGlow, 0.0f, 2.0f) : 1.0f, unit(lighting.water.foam),
                               unit(lighting.water.shore), 0.0f);
    for (size_t i = 0; i < portals; ++i) {
        const LightPortal& p = lighting.portals.portals[i];
        // halfU x halfV must point into the room: the shader takes the normal from them.
        const bool flip = glm::dot(glm::cross(p.halfU, p.halfV), p.normal) < 0.0f;
        const glm::vec3 u = flip ? -p.halfU : p.halfU;
        data.portals[i * 5 + 0] = glm::vec4(p.center, p.intensity);
        data.portals[i * 5 + 1] = glm::vec4(u, p.tint.r);
        data.portals[i * 5 + 2] = glm::vec4(p.halfV, p.tint.g);
        data.portals[i * 5 + 3] = glm::vec4(p.roomMin, p.tint.b);
        data.portals[i * 5 + 4] = glm::vec4(p.roomMax, 0.0f);
    }
}


} // namespace lighting

using namespace lighting;

void foldManyLights(Lighting& lighting, const glm::vec3& eye) {
    struct Near {
        float gap, distance; // how far the eye is outside the light's reach, and from the light
        Light light;
    };
    std::vector<Near> found;
    std::vector<size_t> free; // key slots a point light may take
    const auto take = [&](const Light& l) {
        if (!l.enabled || l.isDirectional || l.intensity <= 0.0f) return;
        const float distance = glm::length(l.position - eye);
        const float range = l.range > 0.0f ? l.range : Lighting::kDefaultManyRange;
        found.push_back({ std::max(0.0f, distance - range), distance, l });
    };
    for (size_t i = 2; i < lighting.lights.size(); ++i) {
        Light& l = lighting.lights[i];
        if (l.enabled && l.isDirectional) continue;
        take(l);
        l.enabled = false;
        free.push_back(i);
    }
    for (const Light& l : lighting.manyLights) take(l);
    lighting.manyLights.clear();
    std::stable_sort(found.begin(), found.end(), [](const Near& a, const Near& b) { return a.gap != b.gap ? a.gap < b.gap : a.distance < b.distance; });
    for (size_t i = 0; i < std::min(free.size(), found.size()); ++i) lighting.lights[free[i]] = found[i].light;
}

std::vector<uint8_t> LightingBlock::compose(const Lighting& lighting, const glm::vec3& cameraPos, const glm::mat4& lightViewProj, const glm::mat4& viewProj,
                                             const SkyEnvironment* sky, uint32_t envLevels, const SkyLife& life, float skyTime,
                                             const glm::vec4* shadowTiles, const glm::vec4* cascadeScaleOffsets, const glm::mat4* pointViewProjs,
                                             const glm::vec4* pointTiles, int cutout) {
    LightingUBOData data{};
    composeShared(data, lighting, cameraPos, lightViewProj, viewProj, sky, shadowTiles, cascadeScaleOffsets, pointViewProjs, pointTiles, life, skyTime,
                  cutout);
    data.envMap = glm::vec4(envLevels > 1 ? static_cast<float>(envLevels - 1) : 0.0f, 0.0f, 0.0f, 0.0f);
    std::vector<uint8_t> bytes(sizeof(data));
    std::memcpy(bytes.data(), &data, sizeof(data));
    return bytes;
}

} // namespace khy
