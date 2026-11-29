#include "khy/StylizedHuman.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <string>
#include <string_view>

namespace khy {

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool has(const std::string& s, std::string_view part) { return s.find(part) != std::string::npos; }

float toSrgb(float linear) {
    linear = std::clamp(linear, 0.0f, 1.0f);
    return linear <= 0.0031308f ? 12.92f * linear : 1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f;
}

enum class Role { Skin, Eye, FacePart, Hair, Other };

Role roleOf(const std::string& meshName) {
    const std::string n = lower(meshName);
    if (has(n, "eye") || has(n, "iris") || has(n, "pupil")) return Role::Eye;
    if (has(n, "brow") || has(n, "lash") || has(n, "teeth") || has(n, "tongue")) return Role::FacePart;
    if (has(n, "hair") || has(n, "scalp")) return Role::Hair;
    if (n == "body" || n == "face") return Role::Skin;
    return Role::Other;
}

// The bone that carries a vertex the most.
int dominantBone(const ModelVertex& v) {
    int best = 0;
    for (int k = 1; k < 4; ++k)
        if (v.weights[k] > v.weights[best]) best = k;
    return v.weights[best] > 0.0f ? static_cast<int>(v.joints[best]) : -1;
}

} // namespace

glm::vec3 toonShadeColour(const glm::vec3& lit, float warmth) {
    warmth = std::clamp(warmth, 0.0f, 1.0f);
    // Darker everywhere; the warm factor drops blue most and green a little,
    // so a skin shade goes towards rose and a white shirt towards lilac-grey
    // instead of flat grey (how cel artists paint shade).
    const glm::vec3 plain(0.74f);
    const glm::vec3 warm(0.80f, 0.62f, 0.66f);
    return glm::clamp(lit * glm::mix(plain, warm, warmth), 0.0f, 1.0f);
}

bool isFaceBone(const std::string& name) {
    static constexpr std::array<std::string_view, 10> prefixes = { "head", "jaw", "special", "oris", "orbicularis",
                                                                    "levator", "risorius", "temporalis", "eye", "tongue" };
    return std::any_of(prefixes.begin(), prefixes.end(), [&](std::string_view p) { return name.compare(0, p.size(), p) == 0; });
}

VrmAvatar toonAvatar(const ModelData& person, const ToonStyle& style) {
    VrmAvatar avatar;
    avatar.model = person;
    ModelData& model = avatar.model;

    // Split the skin mesh into face and body by bone.
    if (!model.bones.empty()) {
        std::vector<char> face(model.bones.size(), 0);
        for (size_t b = 0; b < model.bones.size(); ++b) face[b] = isFaceBone(model.bones[b].name) ? 1 : 0;
        const size_t count = model.meshes.size();
        for (size_t m = 0; m < count; ++m) {
            if (model.meshes[m].name != "body" || !model.meshes[m].skinned) continue;
            ModelMesh body = model.meshes[m];
            ModelMesh faceMesh = body; // the same vertices, only the face's triangles
            body.indices.clear();
            faceMesh.indices.clear();
            faceMesh.name = "face";
            const auto isFace = [&](uint32_t i) {
                const int bone = dominantBone(model.meshes[m].vertices[i]);
                return bone >= 0 && static_cast<size_t>(bone) < face.size() && face[static_cast<size_t>(bone)];
            };
            const std::vector<uint32_t>& src = model.meshes[m].indices;
            for (size_t i = 0; i + 2 < src.size(); i += 3) {
                std::vector<uint32_t>& dst = isFace(src[i]) && isFace(src[i + 1]) && isFace(src[i + 2]) ? faceMesh.indices : body.indices;
                dst.insert(dst.end(), src.begin() + static_cast<std::ptrdiff_t>(i), src.begin() + static_cast<std::ptrdiff_t>(i) + 3);
            }
            // A body with no face triangles (a bake without a head) stays whole.
            if (faceMesh.indices.empty()) continue;
            model.meshes[m] = std::move(body);
            model.meshes.push_back(std::move(faceMesh));
        }
    }

    // One material per mesh, named for its part, and its toon settings.
    std::vector<ModelMaterial> materials;
    for (ModelMesh& mesh : model.meshes) {
        ModelMaterial mat = mesh.material < model.materials.size() ? model.materials[mesh.material] : ModelMaterial{};
        const Role role = roleOf(mesh.name);
        const bool isFace = mesh.name == "face";
        const std::string base = mat.name.empty() ? "Material" : mat.name;
        switch (role) {
        case Role::Eye: mat.name = base + "_EYE"; break;
        case Role::FacePart: mat.name = base + "_FACE_PART"; break;
        case Role::Hair: mat.name = base + "_HAIR"; break;
        case Role::Skin: mat.name = isFace ? "Human_Face_00_SKIN" : "Human_Body_00_SKIN"; break;
        default: break;
        }
        mesh.material = static_cast<uint32_t>(materials.size());
        materials.push_back(mat);
    }
    model.materials = std::move(materials);

    for (size_t i = 0; i < model.materials.size(); ++i) {
        const ModelMaterial& mat = model.materials[i];
        const std::string name = mat.name;
        const bool skin = has(name, "_SKIN") || has(name, "Human_Face") || has(name, "Human_Body");
        VrmToon t;
        t.color = glm::vec4(toSrgb(mat.baseColor.r), toSrgb(mat.baseColor.g), toSrgb(mat.baseColor.b), 1.0f);
        t.shadeColor = toonShadeColour(glm::vec3(t.color), style.shadeWarmth);
        t.shadeToony = style.shadeToony;
        t.shadeShift = style.shadeShift;
        t.receiveShadow = 1.0f;
        t.giIntensity = 0.1f;
        t.alpha = mat.alphaTest ? VrmToon::Alpha::Cutout : VrmToon::Alpha::Opaque;
        if (!(skin && style.flatSkin)) {
            t.mainTexture = mat.albedoTexture;
            t.normalTexture = mat.normalTexture;
        }
        t.emissionColor = mat.emissive;
        t.rimColor = glm::vec3(t.color) * style.rimStrength;
        t.rimFresnelPower = 3.0f;
        t.rimLightingMix = 0.7f;
        t.outlineWidth = style.outlineCm;
        t.outlineFixedColor = !style.shadedOutline;
        t.outlineColor = glm::vec3(t.shadeColor) * 0.35f;
        t.outlineLightingMix = 1.0f;
        avatar.toon.push_back(std::move(t));
    }

    for (const char* bone : { "head", "neck01", "spine05", "root" }) {
        const int b = model.findBone(bone);
        if (b < 0) continue;
        avatar.humanoid[std::string(bone) == "neck01" ? "neck" : std::string(bone) == "spine05" ? "chest" : bone] = b;
    }
    avatar.meta.title = "Slider-made person";
    return avatar;
}

} // namespace khy
