#version 450
#extension GL_GOOGLE_include_directive : require
// The sky behind the scene (kke::SkyRenderer): a gradient with a sun
// disc and halo, or an equirectangular HDR image. Drawn at the far plane
// before anything else, then fogged like every lit surface (and tone
// mapped with them afterwards) so the horizon meets the ground's haze in
// the same colour.
layout(location = 0) in vec2 ndc;
layout(location = 0) out vec4 outColor;
layout(push_constant) uniform Sky { mat4 invViewProj; } pc;

#include "lighting_ubo.glsl"

layout(set = 1, binding = 0) uniform sampler2D skyImage;

vec3 imageSky(vec3 d) {
    // Turn the lookup by -yaw so the picture turns by +yaw (kke::Sky::yawDegrees,
    // kke::rotateYaw).
    float yaw = lighting.skyGround.a;
    float c = cos(yaw), s = -sin(yaw);
    vec3 r = vec3(c * d.x + s * d.z, d.y, -s * d.x + c * d.z);
    // kke::equirectUv. One level, sampled at its own size: no mips, so
    // there's no seam where u wraps from 1 back to 0.
    vec2 uv = vec2(0.5 + atan(r.x, -r.z) / (2.0 * 3.14159265), acos(clamp(r.y, -1.0, 1.0)) / 3.14159265);
    return textureLod(skyImage, uv, 0.0).rgb * lighting.sunGlow.a;
}

// ENG-F82: the night sky. A hash per cell of a grid over the sphere of
// directions puts at most one star in each; most cells stay empty.
float starHash(vec3 p) {
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.x + p.y) * p.z);
}

vec3 starfield(vec3 dir) {
    // Turn with the hour about a tilted pole (as the real sky turns about the pole star).
    float r = lighting.night.y;
    vec3 axis = normalize(vec3(0.0, 0.8, -0.6));
    vec3 d = dir * cos(r) + cross(axis, dir) * sin(r) + axis * dot(axis, dir) * (1.0 - cos(r));
    vec3 c = vec3(0.0);
    for (int layer = 0; layer < 2; ++layer) {
        float cells = layer == 0 ? 90.0 : 220.0; // a few bright stars, many faint ones
        vec3 p = d * cells;
        vec3 cell = floor(p);
        float h = starHash(cell + float(layer) * 17.0);
        float chance = layer == 0 ? 0.02 : 0.05;
        if (h < chance) {
            vec3 at = normalize((cell + 0.5 + 0.3 * (vec3(starHash(cell + 1.3), starHash(cell + 2.7), starHash(cell + 4.1)) - 0.5)) / cells);
            float size = (layer == 0 ? 4e-6 : 1.5e-6) * (0.6 + 0.8 * h / chance); // 1 - cos(angular radius): a pixel or two
            float glow = smoothstep(1.0 - size, 1.0, dot(d, at));
            float bright = (layer == 0 ? 3.0 : 0.9) * (0.4 + 0.6 * starHash(cell + 9.1));
            // Colour from blue-white to warm, as stars are.
            float t = starHash(cell + 5.5);
            vec3 tint = mix(vec3(0.75, 0.85, 1.0), vec3(1.0, 0.85, 0.65), t * t);
            c += tint * bright * glow;
        }
    }
    return c;
}

// The moon's disc, lit by its phase (0 new, 0.5 full), with soft grey seas.
vec3 moonDisc(vec3 dir, vec3 m, float cosRadius, float phase, float bright) {
    float cosA = dot(dir, m);
    if (cosA < cosRadius) return vec3(0.0);
    float radius = sqrt(max(1.0 - cosRadius * cosRadius, 1e-8));
    vec3 right = normalize(cross(m, abs(m.y) > 0.99 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0)));
    vec3 up = cross(right, m);
    vec3 off = dir - m * cosA;
    vec2 uv = vec2(dot(off, right), dot(off, up)) / radius;
    float r2 = dot(uv, uv);
    if (r2 > 1.0) return vec3(0.0);
    vec3 n = vec3(uv, sqrt(1.0 - r2)); // the sphere's normal, z towards us
    float a = phase * 6.2831853;
    vec3 sunOnMoon = vec3(sin(a), 0.0, -cos(a));
    float lit = smoothstep(-0.04, 0.06, dot(n, sunOnMoon));
    float seas = 0.82 + 0.18 * starHash(floor(vec3(uv * 5.0, 1.0)));
    float edge = smoothstep(1.0, 0.9, r2); // soft limb
    return vec3(1.0, 0.97, 0.9) * bright * 6.0 * (lit * seas + 0.004) * edge; // 0.004: a faint earthshine on the dark part
}

void main() {
    vec4 a = pc.invViewProj * vec4(ndc, 0.0, 1.0), b = pc.invViewProj * vec4(ndc, 1.0, 1.0);
    vec3 dir = normalize(b.xyz / b.w - a.xyz / a.w);
    vec3 c;
    if (skyKind() == 2) {
        c = imageSky(dir);
    } else {
        c = skyGradient(dir);
        float cosSun = dot(dir, sunDirection());
        // The disc, with an edge one pixel-ish soft so it isn't jagged.
        float edge = fwidth(cosSun) * 1.5 + 1e-6;
        // At night lights[0] is the moon (night.w < 0): drawn as the moon below, not as a sun.
        if (lighting.night.w >= 0.0) {
            c += lighting.sunDisc.rgb * smoothstep(lighting.sunDisc.a - edge, lighting.sunDisc.a, cosSun) * step(-0.02, dir.y);
            c += lighting.sunGlow.rgb * phaseHG(cosSun, 0.76) * smoothstep(-0.1, 0.05, dir.y); // the halo, gone below the horizon
        }
    }
    if (skyKind() == 1 && dir.y > 0.0) {
        // Stars and moon (ENG-F82): above the horizon, fading into its haze.
        float above = smoothstep(0.0, 0.12, dir.y);
        if (lighting.night.x > 0.0) c += starfield(dir) * lighting.night.x * above;
        if (lighting.moon.w > 0.0) c += moonDisc(dir, normalize(lighting.moon.xyz), abs(lighting.night.w), lighting.night.z, lighting.moon.w) * above;
    }
    c = fogAlong(c, lighting.cameraPos.xyz, dir, -1.0);
    outColor = vec4(c, 1.0);
}
