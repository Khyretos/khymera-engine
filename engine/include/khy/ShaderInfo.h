#pragma once
// What a GLSL shader takes, read from its source (the Material Editor's Shaders tab, docs/EDITOR.md): its stage, the
// files it includes, and every parameter with its set and binding: push constants and uniform blocks with their
// fields, storage buffers, samplers and images, inputs and outputs by location, and specialisation constants. Each
// one's trailing comment is kept as what it is for. Plain text work, no compiler: a declaration inside an #if branch
// is listed once per branch.
//
//   const khy::ShaderInfo info = khy::readShader(source, "model.frag");
//   for (const khy::ShaderParam& p : info.params) std::printf("%s %s set %d binding %d\n", p.kind.c_str(), p.name.c_str(), p.set, p.binding);
//
// Learned from (ideas only): Godot's shader editor, which lists a shader's uniforms as editable parameters
// (https://docs.godotengine.org/en/stable/tutorials/shaders/shader_reference/shading_language.html#uniforms), and
// Unity's shader Inspector, which shows a shader's properties (https://docs.unity3d.com/Manual/class-Shader.html).
#include <string>
#include <utility>
#include <vector>

namespace khy {

// One thing a shader takes.
struct ShaderParam {
    // "push constants", "uniform block", "storage buffer", "sampler", "image", "input", "output", "constant"
    std::string kind;
    std::string type; // "sampler2D", "vec3", the block's name
    std::string name; // the variable (a block's instance name, or the block's name when it has none)
    int set = -1, binding = -1, location = -1, constantId = -1; // -1: not given
    std::string format; // an image's format (rgba16f), a block's layout (std430)
    std::string value;  // a constant's default
    std::string note;   // the comment after it
    std::vector<std::pair<std::string, std::string>> fields; // a block's members: type, name
};

// A shader file read.
struct ShaderInfo {
    std::string stage;                 // vertex, fragment, compute, geometry, tessellation, mesh, task, include
    std::string version;               // #version's number ("" when none: an include)
    std::vector<std::string> includes; // #include "..." in order
    std::vector<ShaderParam> params;
};

// The stage a file name says ("include" for .glsl).
std::string shaderStage(const std::string& fileName);
// Reads `source` (a GLSL file's text) named `fileName`.
ShaderInfo readShader(const std::string& source, const std::string& fileName);

} // namespace khy
