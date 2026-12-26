# khy/ShaderInfo.h

What a GLSL shader takes, read from its source (the Material Editor's Shaders tab, docs/EDITOR.md): its stage, the files it includes, and every parameter with its set and binding: push constants and uniform blocks with their fields, storage buffers, samplers and images, inputs and outputs by location, and specialisation constants. Each one's trailing comment is kept as what it is for. Plain text work, no compiler: a declaration inside an #if branch is listed once per branch.

- `struct ShaderParam`: One thing a shader takes.
- `struct ShaderInfo`: A shader file read.
- `std::string shaderStage(const std::string& fileName)`: The stage a file name says ("include" for .glsl).
- `ShaderInfo readShader(const std::string& source, const std::string& fileName)`: Reads `source` (a GLSL file's text) named `fileName`.
