#version 450
#extension GL_GOOGLE_include_directive : require
// Screen-space fluid, clear water (kke::FluidSurfaceRenderer::drawWater, in
// renderTranslucent): the surface rebuilt from the blurred depth as
// fluid_composite.frag does, then what is behind it (kke::BehindPass)
// bent by its normal and dimmed per colour by the water it passes
// (Beer-Lambert), the water's own deep colour where it is thick, the sky
// reflected (Fresnel), the sun's glint, and foam. Without the behind image
// (refraction off, split screen) it blends over the scene instead.
layout(location = 0) in vec2 ndc;
layout(location = 0) out vec4 outColor;

#include "lighting_ubo.glsl"
layout(set = 1, binding = 0) uniform sampler2D fluidDepth;
layout(set = 1, binding = 1) uniform sampler2D fluidColor;
layout(set = 1, binding = 2) uniform sampler2D fluidThickness;
// invProj; the view's rotation to world by columns, w = absorption per
// metre (r, g, b); deep colour + refraction strength.
layout(push_constant) uniform PC { mat4 invProj; vec4 toWorld[3]; vec4 deepRefract; } pc;

vec3 viewPos(vec2 uv) {
    float z = texture(fluidDepth, uv).r;
    vec4 v = pc.invProj * vec4(uv * 2.0 - 1.0, 1.0, 1.0);
    vec3 dir = v.xyz / v.w;
    return dir / -dir.z * z;
}

vec3 srgbToLinear(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c)); }

void main() {
    vec2 uv = ndc * 0.5 + 0.5;
    float z = texture(fluidDepth, uv).r;
    if (z <= 0.0) discard;
    vec2 texel = 1.0 / vec2(textureSize(fluidDepth, 0));
    vec3 P = viewPos(uv);
    // The normal from depths 2 pixels apart (the nearer side, so a
    // silhouette doesn't bend it): one pixel apart, the last bit of noise in
    // the depth became a sparkle per pixel and the water read as grainy.
    vec2 tx = vec2(texel.x * 2.0, 0.0), ty = vec2(0.0, texel.y * 2.0);
    vec3 ddx = viewPos(uv + tx) - P, ddx2 = P - viewPos(uv - tx);
    vec3 ddy = viewPos(uv + ty) - P, ddy2 = P - viewPos(uv - ty);
    if (texture(fluidDepth, uv + tx).r <= 0.0) ddx = ddx2;
    if (texture(fluidDepth, uv - tx).r <= 0.0) ddx2 = ddx;
    if (texture(fluidDepth, uv + ty).r <= 0.0) ddy = ddy2;
    if (texture(fluidDepth, uv - ty).r <= 0.0) ddy2 = ddy;
    if (abs(ddx2.z) < abs(ddx.z)) ddx = ddx2;
    if (abs(ddy2.z) < abs(ddy.z)) ddy = ddy2;
    vec3 Nview = normalize(cross(ddx, ddy));
    if (Nview.z < 0.0) Nview = -Nview;
    mat3 toWorld = mat3(pc.toWorld[0].xyz, pc.toWorld[1].xyz, pc.toWorld[2].xyz);
    vec3 N = normalize(toWorld * Nview);
    vec3 Pw = toWorld * P + lighting.cameraPos.xyz;
    vec4 clip = lighting.viewProj * vec4(Pw, 1.0);
    gl_FragDepth = clip.z / clip.w;

    vec2 tf = texture(fluidThickness, uv).rg;
    float thick = max(tf.r, 0.0);
    // Foam over a small cross of pixels: one fast particle's splat alone
    // was a white dot (speckle on the water).
    float foamSum = tf.g * 2.0;
    for (int k = 0; k < 4; ++k) {
        vec2 o = vec2(k == 0 ? 3.0 : k == 1 ? -3.0 : 0.0, k == 2 ? 3.0 : k == 3 ? -3.0 : 0.0) * texel;
        foamSum += texture(fluidThickness, uv + o).g;
    }
    float foam = clamp(foamSum / 6.0 * 8.0, 0.0, 1.0); // 12 cm of churned water reads as white
    vec3 absorb = vec3(pc.toWorld[0].w, pc.toWorld[1].w, pc.toWorld[2].w);
    vec3 transmit = exp(-absorb * thick);
    vec3 V = normalize(lighting.cameraPos.xyz - Pw);
    float NdotV = clamp(dot(N, V), 0.0, 1.0);
    float fresnel = 0.02 + 0.98 * pow(1.0 - NdotV, 5.0);
    vec3 L = normalize(-lighting.lights[0].directionOrPosition.xyz);
    vec3 sun = lighting.lights[0].colorIntensity.rgb * lighting.lights[0].colorIntensity.a;
    vec3 H = normalize(L + V);
    float spec = pow(max(dot(N, H), 0.0), 400.0) * 3.0 + pow(max(dot(N, H), 0.0), 60.0) * 0.15;
    vec3 sky = skyReflection(reflect(-V, N), 0.04);
    // Light the water itself sends back: the deep colour, lit by the sky
    // and the sun, as much as the water isn't see-through.
    vec3 lightIn = lighting.ambient.rgb + sun * max(dot(N, L), 0.0) * 0.5 + ambientIrradiance(N);
    vec3 own = pc.deepRefract.rgb * lightIn * (1.0 - dot(transmit, vec3(1.0 / 3.0)));
    vec3 foamColor = lightIn * 0.8;
    // A tint (Particle::glow > 0 in clear water: dye, or warm and cold water
    // in the ice scene): what passes through takes the front particle's
    // colour, as much as its glow says. Plain water has glow 0: no change.
    vec4 front = texture(fluidColor, uv);
    vec3 tint = mix(vec3(1.0), srgbToLinear(front.rgb), clamp(front.a, 0.0, 1.0));

    float alpha;
    vec3 color;
    if (lighting.behind.x > 0.5) {
        // What's behind, bent: never something in front of the water.
        float surface = length(Pw - lighting.cameraPos.xyz);
        vec2 bent = uv - vec2(Nview.x, -Nview.y) * pc.deepRefract.w * min(thick, 1.0);
        vec2 at = uv;
        if (all(greaterThanEqual(bent, vec2(0.0))) && all(lessThanEqual(bent, vec2(1.0)))) {
            float there = texture(behindImage, bent).a;
            if (!(there > 0.0 && there < surface)) at = bent;
        }
        vec3 behind = texture(behindImage, at).rgb;
        color = (behind * transmit + own) * tint;
        alpha = 1.0;
    } else {
        color = own;
        alpha = 1.0 - dot(transmit, vec3(1.0 / 3.0));
        // Without the behind image the tint can't filter what's behind
        // (premultiplied blending only adds and dims), so tinted water
        // becomes partly opaque in its colour instead, lit like the water.
        float dye = clamp(front.a, 0.0, 1.0) * 0.8;
        color += srgbToLinear(front.rgb) * lightIn * 0.7 * dye * (1.0 - alpha);
        alpha += dye * (1.0 - alpha);
    }
    // Reflection and glint over the top (premultiplied: they add light).
    color = color * (1.0 - fresnel) + sky * fresnel + sun * spec;
    alpha = alpha * (1.0 - fresnel) + fresnel;
    color = mix(color, foamColor, foam);
    alpha = mix(alpha, 1.0, foam);
    color = applyFog(color, Pw);
    outColor = vec4(color, alpha);
}
