// kke_model_info <file> — what the engine sees in a model file: mesh
// parts, triangles, materials/textures, bones, animation clips (name,
// length). For checking a pack before building with it. --bones lists
// every bone with its parent and rest position; --parts lists
// every mesh part with its bounds (where a car's wheels are); --skin
// checks each skinned part's weights (a vertex no bone holds, a bone
// index past the skeleton: the shards that fly off a broken import);
// --scene shows what the FBX itself says (units, axes, nodes, mirrored
// nodes, blend shapes) before the engine converts it.
#include "kke/ModelAsset.h"
#include "kke/ModelShape.h"

#include <glm/glm.hpp>
#include <ufbx.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <exception>
#include <algorithm>

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: kke_model_info <model.fbx|.obj> [--bones] [--parts] [--skin] [--scene] [--islands]\n");
        return 2;
    }
    try {
        // Animation-only files (a clip pack, mocap) have bones and clips but
        // no mesh: show them instead of failing.
        kke::ModelLoadOptions options;
        options.allowNoMeshes = true;
        kke::ModelData m = kke::loadModel(argv[1], options);
        std::printf("%s\n  %zu mesh part(s), %zu triangles, %zu material(s), %zu bone(s), %zu animation(s)\n", argv[1], m.meshes.size(),
                    m.triangleCount(), m.materials.size(), m.bones.size(), m.animations.size());
        std::printf("  bounds (%.2f %.2f %.2f) .. (%.2f %.2f %.2f)\n", static_cast<double>(m.boundsMin.x), static_cast<double>(m.boundsMin.y), static_cast<double>(m.boundsMin.z), static_cast<double>(m.boundsMax.x), static_cast<double>(m.boundsMax.y),
                    static_cast<double>(m.boundsMax.z));
        for (const auto& mat : m.materials) std::printf("  material '%s' texture '%s'\n", mat.name.c_str(), mat.albedoTexture.c_str());
        bool bones = false, parts = false, skin = false, scene = false, islands = false;
        for (int a = 2; a < argc; ++a) {
            if (std::strcmp(argv[a], "--parts") == 0) parts = true;
            else if (std::strcmp(argv[a], "--skin") == 0) skin = true;
            else if (std::strcmp(argv[a], "--scene") == 0) scene = true;
            else if (std::strcmp(argv[a], "--islands") == 0) islands = true;
            else bones = true;
        }
        if (islands) { // the model's pieces (kke::modelIslands): a building's planks, trims and sheets
            const std::vector<kke::ModelIsland> isl = kke::modelIslands(m);
            std::printf("  %zu islands\n", isl.size());
            for (size_t i = 0; i < isl.size(); ++i) {
                const kke::ModelIsland& o = isl[i];
                std::printf("  island %zu: %zu tris, centre (%.3f %.3f %.3f), size %.3f x %.3f x %.3f, long axis (%.2f %.2f %.2f), thin axis (%.2f %.2f %.2f), uv (%.3f %.3f)\n",
                            i, o.triangles.size(), double(o.centre.x), double(o.centre.y), double(o.centre.z), double(o.half.x * 2), double(o.half.y * 2),
                            double(o.half.z * 2), double(o.axes[0].x), double(o.axes[0].y), double(o.axes[0].z), double(o.axes[2].x), double(o.axes[2].y),
                            double(o.axes[2].z), double(o.uv.x), double(o.uv.y));
            }
        }
        if (scene) {
            ufbx_load_opts opts{};
            opts.ignore_animation = true;
            opts.load_external_files = false;
            ufbx_error error;
            if (ufbx_scene* s = ufbx_load_file(argv[1], &opts, &error)) {
                size_t mirrored = 0, blendShapes = 0, skinned = 0, faces = 0;
                for (size_t i = 0; i < s->nodes.count; ++i) {
                    const ufbx_node* n = s->nodes.data[i];
                    if (n->node_to_world.m00 * (n->node_to_world.m11 * n->node_to_world.m22 - n->node_to_world.m12 * n->node_to_world.m21) -
                            n->node_to_world.m01 * (n->node_to_world.m10 * n->node_to_world.m22 - n->node_to_world.m12 * n->node_to_world.m20) +
                            n->node_to_world.m02 * (n->node_to_world.m10 * n->node_to_world.m21 - n->node_to_world.m11 * n->node_to_world.m20) <
                        0.0)
                        ++mirrored;
                }
                for (size_t i = 0; i < s->meshes.count; ++i) {
                    const ufbx_mesh* mesh = s->meshes.data[i];
                    faces += mesh->num_faces;
                    skinned += mesh->skin_deformers.count > 0 ? 1 : 0;
                    blendShapes += mesh->blend_deformers.count;
                }
                std::printf("  fbx: unit %.4f m (original %.4f m), up axis %d, front %d, %zu nodes (%zu mirrored), %zu meshes (%zu skinned, %zu faces), "
                            "%zu blend deformers, %zu skin clusters\n",
                            s->settings.unit_meters, s->settings.original_unit_meters, static_cast<int>(s->settings.axes.up),
                            static_cast<int>(s->settings.axes.front), s->nodes.count, mirrored, s->meshes.count, skinned, faces, blendShapes,
                            s->skin_clusters.count);
                for (size_t i = 0; i < s->nodes.count; ++i) {
                    const ufbx_node* n = s->nodes.data[i];
                    if (n->is_root || !n->parent || !n->parent->is_root) continue;
                    std::printf("  top node '%s' scale (%.3f %.3f %.3f)%s\n", n->name.data, n->local_transform.scale.x, n->local_transform.scale.y,
                                n->local_transform.scale.z, n->mesh ? " mesh" : "");
                }
                // Each skin's bind against the first skin that binds the same
                // bone: a part bound in another pose (spots, tusks) is off by this.
                std::map<const ufbx_node*, ufbx_matrix> firstBind;
                for (size_t i = 0; i < s->skin_deformers.count; ++i) {
                    const ufbx_skin_deformer* sk = s->skin_deformers.data[i];
                    double worst = 0.0;
                    for (size_t c = 0; c < sk->clusters.count; ++c) {
                        const ufbx_skin_cluster* cl = sk->clusters.data[c];
                        auto [it, first] = firstBind.try_emplace(cl->bone_node, cl->geometry_to_bone);
                        if (first) continue;
                        const ufbx_matrix& a = it->second;
                        const ufbx_matrix& b = cl->geometry_to_bone;
                        for (int k = 0; k < 12; ++k) worst = std::max(worst, std::abs(a.v[k] - b.v[k]) * (k >= 9 ? 1.0 : 100.0));
                    }
                    const ufbx_mesh* owner = nullptr;
                    for (size_t meshIndex = 0; meshIndex < s->meshes.count && !owner; ++meshIndex)
                        for (size_t d = 0; d < s->meshes.data[meshIndex]->skin_deformers.count; ++d)
                            if (s->meshes.data[meshIndex]->skin_deformers.data[d] == sk) owner = s->meshes.data[meshIndex];
                    std::printf("  skin bind of '%s': differs from the first bind of its bones by up to %.3f (file units; turns x100)\n",
                                owner && owner->instances.count ? owner->instances.data[0]->name.data : "?", worst);
                }
                ufbx_free_scene(s);
            } else {
                std::printf("  fbx: not read (%s)\n", error.description.data);
            }
        }
        if (skin)
            for (const kke::ModelMesh& mesh : m.meshes) {
                if (!mesh.skinned) {
                    std::printf("  skin '%s': not skinned\n", mesh.name.c_str());
                    continue;
                }
                size_t unheld = 0, past = 0, badSum = 0;
                unsigned maxJoint = 0;
                for (const kke::ModelVertex& v : mesh.vertices) {
                    const float sum = v.weights.x + v.weights.y + v.weights.z + v.weights.w;
                    if (sum < 1e-4f) ++unheld;
                    else if (std::abs(sum - 1.0f) > 0.01f) ++badSum;
                    for (int k = 0; k < 4; ++k)
                        if (v.weights[k] > 0.0f) {
                            maxJoint = std::max(maxJoint, v.joints[k]);
                            if (v.joints[k] >= m.bones.size()) ++past;
                        }
                }
                std::printf("  skin '%s': %zu vertices, %zu held by no bone, %zu weights not summing to 1, %zu past the skeleton, highest bone %u\n",
                            mesh.name.c_str(), mesh.vertices.size(), unheld, badSum, past, maxJoint);
            }
        if (bones) {
            const std::vector<glm::mat4> rest = kke::computeRestPose(m); // where each bone is in the rest pose (model space)
            for (size_t b = 0; b < m.bones.size(); ++b)
                std::printf("  bone %zu '%s' parent %d at (%.3f %.3f %.3f)\n", b, m.bones[b].name.c_str(), m.bones[b].parent, static_cast<double>(rest[b][3].x), static_cast<double>(rest[b][3].y),
                            static_cast<double>(rest[b][3].z));
        }
        if (parts)
            for (const kke::ModelMesh& mesh : m.meshes) {
                glm::vec3 mn(1e9f), mx(-1e9f);
                for (const kke::ModelVertex& v : mesh.vertices) {
                    mn = glm::min(mn, v.position);
                    mx = glm::max(mx, v.position);
                }
                std::printf("  part '%s' %zu tris, material %u, (%.2f %.2f %.2f) .. (%.2f %.2f %.2f)\n", mesh.name.c_str(), mesh.indices.size() / 3,
                            mesh.material, static_cast<double>(mn.x), static_cast<double>(mn.y), static_cast<double>(mn.z), static_cast<double>(mx.x), static_cast<double>(mx.y), static_cast<double>(mx.z));
            }
        if (std::FILE* list = std::fopen(kke::clipListPath(argv[1]).c_str(), "rb")) {
            std::fclose(list);
            std::printf("  clips cut by %s\n", kke::clipListPath(argv[1]).c_str());
        }
        for (const auto& a : m.animations) std::printf("  clip '%s' %.2f s\n", a.name.c_str(), static_cast<double>(a.duration));
    } catch (const std::exception& e) {
        std::printf("error: %s\n", e.what());
        return 1;
    }
    return 0;
}
