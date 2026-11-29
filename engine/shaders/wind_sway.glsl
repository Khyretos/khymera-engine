// Wind sway for instanced foliage (ENG-F79, khy::ModelModule::setSway /
// setWind): how far a vertex of an instance bends with the wind. Only
// horizontal, growing with the vertex's height above the
// instance's base, so roots and trunks stay put and tips move most; each
// instance has its own phase (from where it stands) so a field doesn't wave
// in lockstep. `wind` = (x, z towards, m/s, seconds); `sway` 0 = rigid.
// khy::windSwayOffset is the CPU mirror (tests).
vec3 windSway(vec3 localPos, mat4 model, float sway, vec4 wind) {
    if (sway <= 0.0 || wind.z <= 0.0) return vec3(0.0);
    float scaleY = length(model[1].xyz);
    float h = max(localPos.y * scaleY, 0.0);
    vec3 base = model[3].xyz;
    float phase = dot(base.xz, vec2(0.37, 0.53));
    float t = wind.w;
    // A steady lean plus two waves and a slow gust: reads as moving air, not a metronome.
    float wave = 0.55 + 0.30 * sin(t * 1.9 + phase) + 0.15 * sin(t * 4.7 + phase * 2.3);
    float gust = 0.75 + 0.25 * sin(t * 0.37 + phase * 0.11);
    float bend = sway * wind.z * 0.05 * h * min(h, 1.0) * wave * gust; // grass bends from its root, a tree mostly in its crown
    vec2 dir = wind.xy;
    return vec3(dir.x, 0.0, dir.y) * min(bend, 0.3 * h + 0.05);
}
