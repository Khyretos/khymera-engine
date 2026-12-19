#version 450
// Credit: see shaders/translucent.glsl.
#extension GL_GOOGLE_include_directive : require
// Water spray (khy::FluidSprayRenderer, task 140): a drop in flight as a
// camera with a short shutter sees it, a soft streak, brightest at its head
// and fading to its tail, never a hard-edged ball. What it shows:
//   - the sky it reflects, most at grazing angles (Schlick's Fresnel on the
//     normal bulging out of the sprite),
//   - the sun it scatters forward (a Henyey-Greenstein lobe: spray between
//     the camera and the sun lights up, as it does at a real waterfall),
//   - the sun's glint off its front,
//   - where the water is torn into mist (fragExtra.y), a white haze lit by
//     the sun (shadowed) and the sky.
// Premultiplied alpha: the clear part adds light and hides a quarter of
// what is behind it, mist hides more. Soft falloff from the shape itself,
// no noise textures (docs/RENDERING_PRINCIPLES.md).
layout(location = 0) in vec3 fragColor;  // the mist's colour, sRGB
layout(location = 1) in vec4 fragParams; // radius, opacity, spin (0), w = how much a clear drop shows what it refracts (FluidSprayRenderer::Settings::refract)
layout(location = 2) in vec2 fragUV;     // across (x) and along (y: -1 tail .. 1 head); a round drop: the sprite
layout(location = 3) in vec3 fragWorld;
layout(location = 4) in vec2 fragExtra;  // y = mist 0..1
layout(location = 0) out vec4 outColor;

#include "pbr_common.glsl"

void main() {
    float across = clamp(1.0 - fragUV.x * fragUV.x, 0.0, 1.0);
    float along = clamp(1.0 - fragUV.y * fragUV.y, 0.0, 1.0);
    float body = across * across * along;
    float head = 0.45 + 0.55 * (fragUV.y * 0.5 + 0.5);
    // Thinned out right in front of the camera (a camera in the spray sees through it).
    float dist = length(lighting.cameraPos.xyz - fragWorld);
    float alpha = clamp(fragParams.y, 0.0, 1.0) * body * head * smoothstep(0.05, 0.35, dist);
    if (alpha < 1.0 / 512.0) discard;

    vec3 V = (lighting.cameraPos.xyz - fragWorld) / max(dist, 1e-4);
    vec3 right = normalize(cross(abs(V.y) > 0.99 ? vec3(1, 0, 0) : vec3(0, 1, 0), V));
    vec3 up = cross(V, right);
    vec2 p = fragUV * 0.9;
    vec3 N = normalize(right * p.x + up * p.y + V * sqrt(max(1.0 - dot(p, p), 0.05)));
    float NdotV = max(dot(N, V), 0.0);
    vec3 L = sunDirection();
    float shadow = (lighting.ambient.a > 0.5 ? computeShadow(lighting.lightViewProj * vec4(fragWorld, 1.0)) : 1.0) * cloudShadowAt(fragWorld);
    vec3 sun = lighting.lights[0].colorIntensity.rgb * max(lighting.lights[0].colorIntensity.a, 0.0) * shadow;

    // Clear water: the sky (Fresnel: water's F0 is 0.02), the sun through it and off it.
    float fresnel = 0.02 + 0.98 * pow(1.0 - NdotV, 5.0);
    vec3 sky = skyReflection(reflect(-V, N), 0.1);
    float forward = phaseHG(dot(-L, -V), 0.75); // light going on the way it came in, towards the camera
    vec3 H = normalize(L + V);
    float glint = distributionGGX(N, H, 0.18) * fresnelSchlick(max(dot(H, V), 0.0), vec3(0.02)).x;
    vec3 clearLight = sky * fresnel + sun * (0.12 * forward + 0.25 * glint * max(dot(N, L), 0.0));

    // Mist: tiny drops together scatter light everywhere (half-Lambert wrap, a little always through).
    float mist = clamp(fragExtra.y, 0.0, 1.0);
    vec3 albedo = srgbToLinear(fragColor);
    float wrap = dot(N, L) * 0.5 + 0.5;
    vec3 mistLight = albedo * (ambientIrradiance(N) + sun * (0.3 + 0.7 * wrap * wrap) / PI);

    // 140b: in front of a light wall a clear drop that only adds light and hides a quarter of the wall vanished. A real drop is a
    // lens: it shows what it bends towards (more of the ground and the sky than of the wall straight behind), and its rim bends
    // light from far off-axis, so it reads as a darker outline with a bright core. Its body shows the refracted environment
    // (darkened a little: absorbed and spread), and its cover grows towards the rim. refract 0 = the drop as before.
    float refr = clamp(fragParams.w, 0.0, 1.0);
    float rim = (1.0 - NdotV) * (1.0 - NdotV);
    vec3 T = refract(-V, N, 1.0 / 1.33);
    if (dot(T, T) < 1e-4) T = reflect(-V, N);
    clearLight += refr * skyReflection(T, 0.35) * 0.7 * (1.0 - fresnel);
    float coverClear = 0.25 + refr * (0.35 + 0.4 * rim);

    vec3 lit = mix(clearLight, mistLight + clearLight * 0.5, mist);
    lit = applyFog(lit, fragWorld);
    float cover = mix(coverClear, 0.85, mist);
    outColor = vec4(lit * alpha, alpha * cover);
}
