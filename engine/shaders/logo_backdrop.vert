#version 450

// Fullscreen triangle for the intro's backdrop, its fade and the load bar (kke::LogoIntro).
layout(location = 0) out vec2 outUV;

void main() {
    vec2 uv = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    outUV = uv;
    gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
}
