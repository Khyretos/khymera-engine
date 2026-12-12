#version 450
#extension GL_GOOGLE_include_directive : require
// Pass 2 of 2: adds the light the surface sends to the eye (blend ONE,
// ONE): reflections, light scattered inside the body, and light shining
// through it from behind. See translucent.glsl.
layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec3 fragNormalWorld;
layout(location = 2) in vec3 fragPosWorld;
layout(location = 3) in vec4 fragPosLightSpace;
layout(location = 4) in vec2 fragMetallicRoughness;
layout(location = 5) in vec2 fragUV;
layout(location = 0) out vec4 outColor;

#include "pbr_common.glsl"
#include "translucent.glsl"

void main() {
    vec3 tint = srgbToLinear(fragColor);
    float density = fragUV.x, milkiness = clamp(fragUV.y, 0.0, 1.0);
    float roughness = clamp(fragMetallicRoughness.y, 0.05, 0.95);
    vec3 N = normalize(fragNormalWorld);
    vec3 V = normalize(lighting.cameraPos.xyz - fragPosWorld);
    float NdotV = translucentNdotV(N, V);
    float F = translucentFresnel(NdotV);
    // A thin pane (drawGlass) scatters nothing and glows with nothing from
    // behind: what is behind it is already in the image (pass 1). It adds
    // its Fresnel reflection of the sky and the sun's highlight only.
    bool thin = translucentThin(fragMetallicRoughness.x);
    if (thin) F = translucentFresnel(max(dot(N, V), 0.0));
    vec3 T = translucentTransmittance(tint, density, milkiness, NdotV);
    // What doesn't pass straight through is scattered (coloured by the
    // body) or absorbed; milkier bodies scatter more of it back out.
    float scatter = thin ? 0.0 : (1.0 - (T.r + T.g + T.b) / 3.0) * mix(0.35, 0.9, milkiness);
    float shadow = (lighting.ambient.a > 0.5 ? computeShadow(fragPosLightSpace) : 1.0) * cloudShadowAt(fragPosWorld);

    vec3 body = lighting.ambient.rgb * tint * scatter;
    vec3 spec = vec3(0.0);
    for (int i = 0; i < MAX_LIGHTS; ++i) {
        float intensity = lighting.lights[i].colorIntensity.a;
        if (intensity <= 0.0) continue;
        vec3 radiance = lighting.lights[i].colorIntensity.rgb * intensity * lightFalloff(i, fragPosWorld);
        vec3 L = lighting.lights[i].directionOrPosition.w > 0.5 ? normalize(lighting.lights[i].directionOrPosition.xyz - fragPosWorld)
                                                               : normalize(-lighting.lights[i].directionOrPosition.xyz);
        float lit = i == 0 ? shadow : 1.0;
        // Wrapped diffuse: light scattered inside reaches round the side
        // a little, so the body never has a hard terminator.
        float wrap = max((dot(N, L) + 0.4) / 1.4, 0.0);
        body += tint * radiance * wrap * scatter * lit / PI * 2.0;
        // Light through the body toward the eye (a jelly held up to a lamp glows).
        float through = thin ? 0.0 : pow(max(dot(V, -L), 0.0), 5.0);
        body += tint * radiance * through * 0.35 * (1.0 - milkiness * 0.5);
        // Glossy surface highlight.
        vec3 H = normalize(V + L);
        float NdotL = max(dot(N, L), 0.0);
        float D = distributionGGX(N, H, roughness);
        float G = geometrySmith(N, V, L, roughness);
        float Fh = translucentFresnel(max(dot(H, V), 0.0));
        spec += D * G * Fh / (4.0 * NdotV * NdotL + 0.0001) * radiance * NdotL * lit;
    }
    // Reflection of the surroundings at the edges (a flat stand-in for an
    // environment map, as the opaque shader's ambient is).
    vec3 reflection = F * (lighting.ambient.rgb * 1.6 + vec3(0.06));
    // A pane mirrors the sky itself (the prefiltered map the opaque shader
    // reflects, khy::EnvMap), both of its faces: a window reads as glass.
    if (thin) reflection = 2.0 * F * skyReflection(reflect(-V, N), roughness);
    vec3 color = body + spec + reflection;
    // Decals on it (a bullet's crack in a pane, frost, a sticker): what
    // they lay on is lit as a matte surface and added. applyDecals mixes
    // toward each decal in turn, so run on black and on white the
    // difference is how much shows and the black run is their colour.
#ifndef KHY_GL_TIER // no decals on the GL tier (applyDecals, pbr_common.glsl: G520)
    {
        vec3 onBlack = vec3(0.0), onWhite = vec3(1.0);
        float r0 = roughness, r1 = roughness;
        applyDecals(onBlack, r0, fragPosWorld, N);
        if (onBlack != vec3(0.0) || r0 != roughness) {
            applyDecals(onWhite, r1, fragPosWorld, N);
            float cover = clamp(1.0 - (onWhite.g - onBlack.g), 0.0, 1.0);
            vec3 matte = lighting.ambient.rgb;
            for (int i = 0; i < MAX_LIGHTS; ++i) {
                float intensity = lighting.lights[i].colorIntensity.a;
                if (intensity <= 0.0) continue;
                vec3 L = lighting.lights[i].directionOrPosition.w > 0.5 ? normalize(lighting.lights[i].directionOrPosition.xyz - fragPosWorld)
                                                                       : normalize(-lighting.lights[i].directionOrPosition.xyz);
                matte += lighting.lights[i].colorIntensity.rgb * intensity * lightFalloff(i, fragPosWorld) * abs(dot(N, L)) * (i == 0 ? shadow : 1.0) / PI;
            }
            color = color * (1.0 - cover) + onBlack * matte;
        }
    }
#endif
    // Added over the absorbed background, so fog only fades it (the fog's
    // own colour is already on what's behind).
    vec3 toEye = fragPosWorld - lighting.cameraPos.xyz;
    color *= 1.0 - fogAmount(lighting.cameraPos.xyz, normalize(toEye), length(toEye));
    outColor = vec4(color, 1.0);
}
