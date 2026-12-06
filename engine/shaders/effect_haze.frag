#version 450
#extension GL_GOOGLE_include_directive : require
// Task 203: heat haze over a flame (khy::ParticleEffects::FlameLook::haze). Drawn before the
// flames, on a card over each tongue (effect_quad.glsl's flame card, made taller and wider), it
// shows the scene behind (khy::BehindPass, lighting_ubo.glsl behindImage) a few pixels off, pushed
// about by the same rising noise as the flame, strongest just above it and gone at the card's rim.
// Screen-space refraction by a noise offset: the usual way heat shimmer is drawn (e.g. GPU Gems 2,
// ch. 19, "Generic Refraction Simulation", Tiago Sousa; reimplemented here). Nothing is drawn where
// the frame has no behind image (lighting.behind.w = 0).
layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec4 fragParams; // y = strength 0..1
layout(location = 2) in vec2 fragUV;
layout(location = 3) in vec3 fragWorld;
layout(location = 4) in vec2 fragExtra;
layout(location = 5) in vec3 fragFlame;
layout(location = 0) out vec4 outColor;

#include "lighting_ubo.glsl"
#include "effect_flame.glsl"

void main() {
#ifdef KHY_GL_TIER
    discard;
#else
    if (lighting.behind.w < 0.5) discard;
    float v = fragUV.y * 0.5 + 0.5;
    // Strongest in the middle, just over the flame; nothing at the rim or the very bottom.
    float mask = (1.0 - fragUV.x * fragUV.x) * smoothstep(0.0, 0.3, v) * (1.0 - smoothstep(0.55, 1.0, v));
    mask *= clamp(fragParams.y, 0.0, 1.0);
    if (mask < 0.004) discard;
    float phase = fragFlame.x * 1.3;
    vec2 n = vec2(flameTurbulence(fragUV * 1.8, phase), flameTurbulence(fragUV * 1.8 + vec2(3.7, 1.9), phase)) - 0.5;
    // In pixels: a fraction of the card's width on screen, so far flames shimmer as much as near ones look.
    // 0.12 of the card, up to 16 px (203b: at 0.06 / 10 px a wall torch's shimmer was under a pixel).
    float cardPixels = 1.0 / max(fwidth(fragUV.x), 1e-4);
    vec2 offset = n * mask * min(cardPixels * 0.12, 16.0);
    vec2 size = lighting.behind.yz;
    vec2 here = gl_FragCoord.xy / size;
    vec2 there = here + offset / size;
    vec4 bent = texture(behindImage, there);
    // Never pull in something nearer than the flame (a hand in front of it would smear).
    float flameDistance = length(fragWorld - lighting.cameraPos.xyz);
    if (bent.a > 0.0 && bent.a < flameDistance) bent = texture(behindImage, here);
    outColor = vec4(bent.rgb, smoothstep(0.0, 0.35, mask));
#endif
}
