#version 450
// The 2D toolkit's sprites and tiles (ENG-F19, khy::ScriptTwoD): already in
// world units; lit per pixel by the 2D lights in sprite2d.frag.
layout(location = 0) in vec2 inPos;
layout(location = 1) in vec2 inUv;
layout(location = 2) in vec4 inColor;
layout(location = 3) in vec4 inAxes; // the texture's right and up, in the world (turns and flips)
layout(location = 4) in float inMode; // 0 unlit, 1 lit, 2 lit with a normal map
layout(location = 0) out vec2 fragUv;
layout(location = 1) out vec4 fragColor;
layout(location = 2) out vec2 fragWorld;
layout(location = 3) out vec4 fragAxes;
layout(location = 4) flat out int fragMode;
layout(push_constant) uniform Push { mat4 viewProj; } push;

void main() {
    fragUv = inUv;
    fragColor = inColor;
    fragWorld = inPos;
    fragAxes = inAxes;
    fragMode = int(inMode + 0.5);
    gl_Position = push.viewProj * vec4(inPos, 0.0, 1.0);
}
