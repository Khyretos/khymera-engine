#version 450
#extension GL_GOOGLE_include_directive : require
// Screen-space fluid, pass 3: rebuild the liquid surface from the blurred
// depth — position from depth + inverse projection, normal from depth
// differences (the smaller of the two one-sided differences, so edges
// don't smear) — then light it: diffuse, sun glint, Fresnel sky reflection
// and incandescent glow. Writes real depth so the scene occludes it.
layout(location = 0) in vec2 ndc;
layout(location = 0) out vec4 outColor;

#include "lighting_ubo.glsl"
layout(set = 1, binding = 0) uniform sampler2D fluidDepth;
layout(set = 1, binding = 1) uniform sampler2D fluidColor;
layout(push_constant) uniform PC { mat4 invProj; mat4 invView; } pc;

#include "glow.glsl"

#include "fluid_normal.glsl"
vec3 srgbToLinear(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c)); }

void main() {
    vec2 uv = ndc * 0.5 + 0.5;
    float z = texture(fluidDepth, uv).r;
    if (z <= 0.0) discard;
    vec2 texel = 1.0 / vec2(textureSize(fluidDepth, 0));
    vec3 P = fluidViewPosAt(uv, z);
    // One pixel apart, as before (the ice look is OK'd); fluid_normal.glsl
    // only stops a lone speck from turning NaN.
    vec3 Nview = fluidViewNormal(uv, P, z, texel, 1.0);   // faces the camera
    vec3 N = normalize(mat3(pc.invView) * Nview);
    vec3 Pw = (pc.invView * vec4(P, 1.0)).xyz;
    vec4 clip = lighting.viewProj * vec4(Pw, 1.0);
    gl_FragDepth = clip.z / clip.w;

    vec4 c = texture(fluidColor, uv);
    vec3 albedo = srgbToLinear(c.rgb);
    vec3 V = normalize(lighting.cameraPos.xyz - Pw);
    vec3 L = normalize(-lighting.lights[0].directionOrPosition.xyz);
    vec3 sun = lighting.lights[0].colorIntensity.rgb * lighting.lights[0].colorIntensity.a;
    float ndl = max(dot(N, L), 0.0);
    vec3 H = normalize(L + V);
    float spec = pow(max(dot(N, H), 0.0), 120.0);
    float fresnel = 0.03 + 0.97 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    vec3 sky = mix(vec3(0.35, 0.4, 0.45), vec3(0.6, 0.7, 0.8), clamp(reflect(-V, N).y * 0.5 + 0.5, 0.0, 1.0));
    vec3 color = albedo * (lighting.ambient.rgb + sun * ndl * 0.8) + sun * spec * 0.6;
    color = mix(color, sky, fresnel * 0.5);
    color = applyFog(color, Pw);
    outColor = vec4(color + glowColor(c.a), 1.0);
}
