#version 450
// The 2D toolkit's sprites and tiles (ENG-F19, kke::ScriptTwoD): already in
// world units; lit per vertex on the CPU by the 2D lights.
layout(location = 0) in vec2 inPos;
layout(location = 1) in vec2 inUv;
layout(location = 2) in vec4 inColor;
layout(location = 0) out vec2 fragUv;
layout(location = 1) out vec4 fragColor;
layout(push_constant) uniform Push { mat4 viewProj; } push;

void main() {
    fragUv = inUv;
    fragColor = inColor;
    gl_Position = push.viewProj * vec4(inPos, 0.0, 1.0);
}
