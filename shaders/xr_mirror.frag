#version 450

// The window while a VR headset plays (kke::Renderer::setHeadsetOutput):
// the eyes' image, then the overlay over it. Both are in the window's own
// format, so the colour is copied as it is; the overlay's is premultiplied.

layout(location = 0) in vec2 inUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D uImage;

layout(push_constant) uniform Push {
    float opaque; // 1: the eyes (alpha 1), 0: the overlay (its own alpha)
} push;

void main() {
    vec4 c = texture(uImage, inUv);
    outColor = push.opaque > 0.5 ? vec4(c.rgb, 1.0) : c;
}
