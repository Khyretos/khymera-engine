#ifndef KHY_EFFECT_FLAME_GLSL
#define KHY_EFFECT_FLAME_GLSL
// Task 203: one tongue of flame (khy::ParticleEffects, a glow with Particle::flame), shared by
// effect_glow.frag (its light) and effect_haze.frag (the air it heats). Procedural, no texture:
// a teardrop whose outline is torn by two octaves of value noise scrolling up through it, so
// each tongue flickers and licks upward on its own. Learned from (reimplemented, nothing copied):
// - the classic noise-distorted flame sprite: distort the sprite's coordinates with scrolling noise,
//   stronger toward the tip, and read a temperature from what is left (Inigo Quilez's articles on
//   value noise and domain warping, iquilezles.org/articles/morenoise and /warp);
// - colour from temperature as a hot body glows: white-yellow where hottest, through orange to a dull
//   red where it cools (black-body colour);
// - fire as a few large, soft, additively blended flame sprites instead of many small ones (GPU Gems 1,
//   ch. 6, "Fire in the 'Vulcan' Demo", Hubert Nguyen, NVIDIA 2004; it uses filmed flipbooks, we make
//   the moving shape with noise instead, so no texture and every part is a number).
//
// uv: the card, -1..1 across and from base (-1) to tip (1). look (the quad's fragFlame):
// x = phase (seconds of flicker so far, from the particle's seed and age), y = how torn the outline is
// (0..1), z = how white-hot the core is (0..1).

float flameHash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

// Smooth 0..1 value noise.
float flameNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = flameHash(i), b = flameHash(i + vec2(1, 0)), c = flameHash(i + vec2(0, 1)), d = flameHash(i + vec2(1, 1));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

// Two octaves rising through the card (the pattern moves up as phase grows).
float flameTurbulence(vec2 uv, float phase) {
    vec2 q = vec2(uv.x * 1.6, uv.y * 1.4 - phase * 2.2);
    return flameNoise(q * 1.7) * 0.65 + flameNoise(q * 3.9 + vec2(5.2, 1.3) - vec2(0.0, phase * 1.3)) * 0.35;
}

// How hot the flame is at uv, 0 (outside) .. 1 (the core).
float flameHeat(vec2 uv, vec3 look) {
    float v = uv.y * 0.5 + 0.5; // 0 at the base, 1 at the tip
    float n = flameTurbulence(uv, look.x);
    // Torn more toward the tip, where a real flame breaks up; the base stays round and steady.
    float x = uv.x + (n - 0.5) * look.y * (0.15 + 1.1 * v);
    // Teardrop: a round base, widest a fifth of the way up, narrowing to a point.
    float halfWidth = sqrt(clamp(v / 0.2, 0.0, 1.0)) * pow(max(1.0 - v, 0.0), 0.85);
    float across = 1.0 - abs(x) / max(halfWidth, 1e-3);
    // Cooler higher up, and the noise eats holes in the upper half (tongues pull apart).
    float heat = across * (1.0 - 0.45 * v) - max(n - 0.45, 0.0) * look.y * 0.9 * v;
    return clamp(heat, 0.0, 1.0);
}

// The light a tongue gives at uv (rgb), and how much of it there is (a, 0..1: its body times `fade`).
// `hot` (the particle's colour, linear HDR) is its middle; the core goes toward white-yellow by look.z,
// the rim toward deep red by `edge` (0..1). `fade`: the particle's.
vec4 flameLight(vec2 uv, vec3 look, vec3 hot, float edge, float fade) {
    float heat = flameHeat(uv, look);
    if (heat <= 0.0) return vec4(0.0);
    float peak = max(hot.r, max(hot.g, hot.b));
    // G887 r3 (Windows 40992f280: a blue magic flame read cream-white with a blue rim): the hot-body yellow core and
    // red rim are for fire's own colours. A cool flame (blue, green, violet: not much more red than blue) keeps its hue,
    // its core only brighter and a little whiter.
    float warm = clamp((hot.r - hot.b) / max(peak, 1e-4) * 2.0, 0.0, 1.0);
    vec3 hotCore = mix(hot * 1.6 + vec3(0.12 * peak), peak * vec3(1.7, 1.25, 0.55), warm);
    vec3 core = mix(hot, hotCore, clamp(look.z, 0.0, 1.0)); // hotter: brighter (and yellower for fire)
    vec3 rim = hot * mix(vec3(1.0), vec3(1.0, 0.22, 0.04), clamp(edge, 0.0, 1.0) * warm);
    vec3 color = mix(rim, core, smoothstep(0.35, 0.85, heat));
    // Soft all the way out: no hard outline, no dot.
    float body = smoothstep(0.0, 0.4, heat) * (0.3 + 0.7 * heat) * fade;
    return vec4(color * body, body);
}

#endif
