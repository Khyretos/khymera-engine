#version 450
// A trail's strip (engine/shaders/effect_trail.glsl): soft across its width, as
// premultiplied colour, so one shader serves light added onto the image
// (sparks, glows) and see-through trails (smoke).
layout(location = 0) in vec3 fragColor;
layout(location = 1) in float fragAlpha;
layout(location = 2) in float fragAcross;
layout(location = 0) out vec4 outColor;

void main() {
    float soft = 1.0 - fragAcross * fragAcross;
    float a = clamp(fragAlpha, 0.0, 1.0) * soft * soft;
    if (a <= 0.002) discard;
    outColor = vec4(fragColor * a, a);
}
