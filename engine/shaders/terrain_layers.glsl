// The textured terrain's layers (ENG-F76, khy::TerrainLook), after Terrain3D
// (MIT): a control map holds each sample's four layer weights; every pixel
// looks up its weights there, samples each layer's texture where it shows,
// and blends them by height (the textures' alpha) so stones and tufts stand
// out of whatever surrounds them instead of fading into it. Steep ground is
// textured from the side as well (triplanar), so cliffs don't smear, and a
// second, larger and turned lookup faded in by slow noise hides the grid a
// repeating texture makes.
//
// Shared by terrain.frag (every pixel, every frame), terrain_vt_bake.frag
// (once per virtual texture page, ENG-F09) and terrain_vt.frag (its steep
// ground). The includer declares controlMap, layer0..3 and a push block `pc`
// that starts like khy::TerrainLook's TerrainPush. With TERRAIN_VERTEX_WEIGHTS defined the includer sets a global
// vec4 terrainVertexWeights instead of reading the control map. The push block:
//   vec4 area;    corner x, corner z, size in metres, samples per side
//   vec4 scale;   metres per repeat, per layer
//   vec4 tint[4]; rgb: multiplies the texture; w: roughness
//   vec4 options; x: height blend (0 = by weight only), y: triplanar on steep ground (1/0), z: detiling 0..1

// Smooth value noise about 0..1, for the detiling and the large-scale tone.
float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
float slowNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1, 0)), u.x), mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), u.x), u.y);
}

// Explicit gradients, so the lookups may sit in branches that differ per pixel.
// Lean terrain (graphics.leanShading, kLite bit 4096, G533): no detiling, the second, turned lookup that hides the repeat is not in
// the shader (one texture read a layer instead of two).
const bool kLeanTerrain = (kLite & 4096) != 0;

vec4 tileSample(sampler2D t, vec2 uv, vec2 dx, vec2 dy, float detile) {
    vec4 a = textureGrad(t, uv, dx, dy);
    if (detile < 0.01 || kLeanTerrain) return a;
    const mat2 turn = mat2(0.8, -0.6, 0.6, 0.8);
    const float grow = 0.37;
    vec4 b = textureGrad(t, turn * uv * grow + vec2(0.31, 0.17), turn * dx * grow, turn * dy * grow);
    return mix(a, b, detile);
}

vec4 layerSample(sampler2D t, float scale, vec3 p, vec3 dpx, vec3 dpy, vec3 side, float detile) {
    float inv = 1.0 / max(scale, 0.01);
    vec3 q = p * inv, qx = dpx * inv, qy = dpy * inv;
    vec4 c = vec4(0.0);
    if (side.y > 0.0) c += tileSample(t, q.xz, qx.xz, qy.xz, detile) * side.y;
    if (side.x > 0.0) c += tileSample(t, q.zy, qx.zy, qy.zy, detile) * side.x;
    if (side.z > 0.0) c += tileSample(t, q.xy, qx.xy, qy.xy, detile) * side.z;
    return c;
}

// The ground's colour (rgb) and roughness (a) at world position p with normal n;
// dpx and dpy: how p moves to the next pixel (or texel, when baking).
vec4 terrainSurface(vec3 p, vec3 n, vec3 dpx, vec3 dpy) {
    // The control map's texel centres sit on the samples.
#if defined(TERRAIN_VERTEX_WEIGHTS)
    // The weights come with the mesh, not from the control map (voxel_ground.frag: a voxel world's materials).
    vec4 w = terrainVertexWeights;
#elif defined(TERRAIN_CONTROL_GRADIENTS)
    vec2 cuv = ((p.xz - pc.area.xy) / pc.area.z * (pc.area.w - 1.0) + 0.5) / pc.area.w;
    // Gradients from dpx/dpy (what texture() takes from the pixel quad), so this may
    // run in a branch (terrain_vt.frag's steep ground) or with a texel's step (the bake).
    float toControl = (pc.area.w - 1.0) / (pc.area.z * pc.area.w);
    vec4 w = textureGrad(controlMap, cuv, dpx.xz * toControl, dpy.xz * toControl);
#else
    vec2 cuv = ((p.xz - pc.area.xy) / pc.area.z * (pc.area.w - 1.0) + 0.5) / pc.area.w;
    vec4 w = texture(controlMap, cuv);
#endif
    w /= max(dot(w, vec4(1.0)), 1e-4);

    // Which projections: from above only on gentle ground, the sides join in on steep ground.
    vec3 side = vec3(0.0, 1.0, 0.0);
    if (pc.options.y > 0.5) {
        side = pow(abs(n), vec3(6.0));
        side /= side.x + side.y + side.z;
        side = max(side - 0.02, 0.0);
        side /= side.x + side.y + side.z;
    }
    float detile = pc.options.z * smoothstep(0.25, 0.75, slowNoise(p.xz * 0.045));

    const float shown = 0.003;
    vec4 c0 = w.x > shown ? layerSample(layer0, pc.scale.x, p, dpx, dpy, side, detile) : vec4(0.0);
    vec4 c1 = w.y > shown ? layerSample(layer1, pc.scale.y, p, dpx, dpy, side, detile) : vec4(0.0);
    vec4 c2 = w.z > shown ? layerSample(layer2, pc.scale.z, p, dpx, dpy, side, detile) : vec4(0.0);
    vec4 c3 = w.w > shown ? layerSample(layer3, pc.scale.w, p, dpx, dpy, side, detile) : vec4(0.0);

    // Height blending: each layer's weight raised by its height; the
    // highest wins, the others show only within `depth` of it.
    vec4 b = w;
    if (pc.options.x > 0.0) {
        vec4 h = vec4(c0.a, c1.a, c2.a, c3.a);
        vec4 e = mix(vec4(-1.0), w + h * pc.options.x, greaterThan(w, vec4(shown)));
        const float depth = 0.2;
        float top = max(max(e.x, e.y), max(e.z, e.w)) - depth;
        b = max(e - top, 0.0);
    }
    b /= max(dot(b, vec4(1.0)), 1e-4);

    vec3 albedo = c0.rgb * pc.tint[0].rgb * b.x + c1.rgb * pc.tint[1].rgb * b.y + c2.rgb * pc.tint[2].rgb * b.z + c3.rgb * pc.tint[3].rgb * b.w;
    float roughness = dot(b, vec4(pc.tint[0].w, pc.tint[1].w, pc.tint[2].w, pc.tint[3].w));
    // A broad, slow change of tone, so a field reads as land and not as tiles.
    albedo *= mix(0.86, 1.1, slowNoise(p.xz * 0.012));
    return vec4(albedo, roughness);
}

// Ground made wet by a river or a lake (khy::Terrain::markWater, carried in the
// mesh's uv.y: 1 under the water, falling to 0 up the bank): darker and glossier,
// like soaked soil and stones, with a ragged edge instead of a line. `strength`
// is the player's water shore setting (0 = dry look, 1 = all of it).
vec4 wetGround(vec4 ground, float wet, vec3 p, float strength) {
    if (wet <= 0.0 || strength <= 0.0) return ground;
    float ragged = slowNoise(p.xz * 0.9) * 0.6 + slowNoise(p.xz * 3.7) * 0.4;
    float w = clamp(wet * 1.3 - (ragged - 0.5) * 0.5, 0.0, 1.0);
    w = w * w * (3.0 - 2.0 * w) * clamp(strength, 0.0, 1.0);
    // Soaked ground darkens and turns a little cooler; under the water (wet 1) it reads as a riverbed.
    vec3 soaked = ground.rgb * vec3(0.42, 0.45, 0.47);
    vec3 bed = mix(soaked, vec3(0.07, 0.075, 0.06), 0.35);
    ground.rgb = mix(ground.rgb, mix(soaked, bed, smoothstep(0.85, 1.0, wet)), w);
    ground.a = mix(ground.a, 0.16, w); // glossy: the sky shows in it
    return ground;
}
