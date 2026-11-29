#pragma once
// Material graph (task 220b, docs/MATERIAL_GRAPH.md): a surface's look built from nodes on the editor's node graph, in
// the way of Substance Designer, Blender's shader nodes or Unreal's material editor, saved as data and baked to the
// texture maps the engine's PBR shading already reads (albedo, normal, roughness, metallic, emission).
//
// A material graph is a khy::NodeGraph (the same file format, canvas and editing as the logic graphs, khy/NodeGraph.h)
// whose nodes come from matgraph::library(): patterns (noise, cells, bricks, checker), maths (mix, remap, maths, colour
// ramp) and one Material output. Instead of compiling to Lua it is evaluated for every texel of a square, tiling image:
// every pattern repeats exactly across the edge, so the maps tile on any mesh. Height becomes the normal map (its slope),
// and the output's `physical` names the 220 material (khy/MaterialLibrary.h: brick, steel, wood ...) the surface is, so
// one file says how a thing looks and what it is made of. Pure CPU, deterministic (every pattern is seeded): tested by
// itself (tests/test_material_graph.cpp).
//
// Saved as materials/<name>.matgraph.json (khy.graph JSON with "kind": "material"); bake() + writeMaps() write
// materials/<name>/ albedo.png, normal.png, roughness.png, metallic.png, emission.png, <name>.mtl (an OBJ material with
// the PBR extension keys, so any .obj can use the look) and preview.obj (a sphere and a cube with texture coordinates).
//
// Learned from (ideas only, no code copied): Ken Perlin, "Improving Noise" (SIGGRAPH 2002) for gradient noise and its
// fade curve; Steven Worley, "A Cellular Texture Basis Function" (SIGGRAPH 1996) for the cell pattern; the
// tileable-noise idea (wrapping the lattice at the period) as in Inigo Quilez's articles (iquilezles.org); Mark Jarzynski
// and Marc Olano, "Hash Functions for GPU Rendering" (JCGT 2020) for the PCG hash; the Sobel operator for normals from
// height, as in every normal-map tool; Wavefront MTL's PBR extension (Clara.io, 2015) for the .mtl keys.
#include "khy/NodeGraph.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace khy::matgraph {

// The node types a material graph uses ("mat:noise", "mat:output" ...): every one is a value node, its pins typed
// number (api_type::Number), colour (api_type::Vec, red green blue 0..1) or text.
const NodeLibrary& library();

// A new graph: a noise into a colour ramp into the output's colour, the noise as height too. `name` is the graph's name.
NodeGraph newGraph(const std::string& name);

// One node of a graph written as text (Lua's matgraph.bake{...}): the caller's name for it, its type ("bricks" or
// "mat:bricks") and its pins' typed values.
struct Part {
    std::string key, type;
    std::map<std::string, std::string> values;
};
// A graph from parts and wires ("bricks.mask -> tone.t"), laid out left to right by how far each part is from the
// output, so the editor shows it tidy. False with `error` on an unknown type or pin, or a wire that doesn't fit.
[[nodiscard]] bool fromParts(const std::string& name, const std::vector<Part>& parts, const std::vector<std::string>& wires, NodeGraph& out,
               std::string* error = nullptr);

// True when a khy.graph JSON text is a material graph ("kind": "material").
bool isMaterialGraph(const std::string& json);
// The graph's JSON with "kind": "material" (NodeGraph::toJson plus the kind).
std::string toJson(const NodeGraph& graph);

// What is wrong with a graph: no output or more than one, a node type it doesn't know, a link into nothing, a loop, a
// typed value that is not a number or a colour, an unknown op. Empty when it bakes.
std::vector<GraphIssue> check(const NodeGraph& graph);

// The baked maps, all `size` x `size`, tiling.
struct Maps {
    int size = 0;
    std::vector<uint8_t> albedo;    // RGBA, sRGB (the colours as typed), alpha 255
    std::vector<uint8_t> normal;    // RGBA, tangent space, OpenGL convention (+Y up), alpha 255
    std::vector<uint8_t> roughness; // RGBA grey (the engine reads the red channel)
    std::vector<uint8_t> metallic;  // RGBA grey
    std::vector<uint8_t> emission;  // RGBA, sRGB, alpha 255
    std::string physical;           // the 220 material it is made of ("" = not said)
    glm::vec3 averageColor{ 0.0f }; // the albedo's average (linear 0..1, as typed): a flat stand-in, the ray scene's colour
    float averageRoughness = 0.0f, averageMetallic = 0.0f;
    bool emits = false;             // some texel's emission is above black
};

// Evaluates the graph for every texel. Empty maps (size 0) with `error` when check() finds an error.
Maps bake(const NodeGraph& graph, int size, std::string* error = nullptr);

// One baked value at a point (u, v in 0..1): what bake() writes at the texel there, for the editor and tests.
struct Sample {
    glm::vec3 color{ 0.0f }, emission{ 0.0f };
    float roughness = 0.0f, metallic = 0.0f, height = 0.0f;
};
// Evaluates the output's inputs at (u, v). Zeroes when the graph doesn't check.
Sample sample(const NodeGraph& graph, float u, float v);

// The files writeMaps writes, by what they are.
struct Files {
    std::filesystem::path albedo, normal, roughness, metallic, emission, mtl, preview;
};
// Writes the maps of `name` into `folder` (made when missing): five PNGs, <name>.mtl and preview.obj. False with
// `error` when a file can't be written.
[[nodiscard]] bool writeMaps(const Maps& maps, const std::filesystem::path& folder, const std::string& name, Files* files, std::string* error);

} // namespace khy::matgraph
