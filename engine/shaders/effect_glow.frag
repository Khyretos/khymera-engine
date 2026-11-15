#version 450
#extension GL_GOOGLE_include_directive : require
// Glows (kke::ParticleEffects): soft round light added onto the image, a
// hot core fading smoothly to nothing at the rim. Flames, embers, magic,
// a muzzle flash; overlapping glows add up and bloom. A glow with
// Particle::flame (task 203) is a tongue of flame instead (effect_flame.glsl).
layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec4 fragParams;
layout(location = 2) in vec2 fragUV;
layout(location = 3) in vec3 fragWorld;
layout(location = 4) in vec2 fragExtra;
layout(location = 5) in vec3 fragFlame;
layout(location = 0) out vec4 outColor;

#include "lighting_ubo.glsl"
#include "effect_flame.glsl"

void main() {
    float fade = clamp(fragParams.y, 0.0, 1.0);
    if (fragExtra.x < -2.5) {
#ifndef KKE_GL_TIER
        // Soft where the card meets the scene (a fire's base in its logs, a torch's head): the behind
        // image holds each pixel's distance (there while flames have haze, lighting.behind.w).
        if (lighting.behind.w > 0.5) {
            float there = texture(behindImage, gl_FragCoord.xy / lighting.behind.yz).a;
            if (there > 0.0) fade *= clamp((there - length(fragWorld - lighting.cameraPos.xyz)) / max(fragParams.x * 0.6, 0.02), 0.0, 1.0);
        }
#endif
        vec4 light = flameLight(fragUV, fragFlame, fragColor, -3.0 - fragExtra.x, fade);
        if (light.a <= 0.0) discard;
        // Mostly added light, but the body hides a little of what is behind (the pipeline's
        // ONE / ONE_MINUS_SRC_ALPHA), so the flame keeps its colour against a bright sky.
        outColor = vec4(light.rgb, light.a * 0.8);
        return;
    }
    float r = length(fragUV);
    if (r >= 1.0) discard;
    float soft = 1.0 - r;
    float k = soft * soft * (0.6 + 0.4 * soft) * fade;
    outColor = vec4(fragColor * k, 0.0); // pure light (alpha 0: nothing behind is hidden)
}
