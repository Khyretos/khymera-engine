#include "khy/StylizedHuman.h"

#include <gtest/gtest.h>

// toonAvatar (docs/CHARACTER_CREATOR_PLAN.md section 3): the face is split
// from the body by bone, every mesh gets a toon material named for its part,
// shade colours are warmer and darker than the lit ones. Run on a made-up
// person of a few triangles.

namespace {

khy::ModelData fakePerson() {
    khy::ModelData m;
    for (const char* name : { "root", "spine05", "neck01", "head", "jaw" }) {
        khy::ModelBone b;
        b.name = name;
        b.parent = m.bones.empty() ? -1 : static_cast<int>(m.bones.size()) - 1;
        m.bones.push_back(b);
    }
    khy::ModelMaterial skin;
    skin.name = "Human_body";
    skin.baseColor = glm::vec3(0.6f, 0.4f, 0.3f);
    skin.albedoTexture = "skin.png";
    m.materials.push_back(skin);
    khy::ModelMaterial eye;
    eye.name = "Human_helper-l-eye";
    m.materials.push_back(eye);
    khy::ModelMesh body;
    body.name = "body";
    body.skinned = true;
    body.material = 0;
    auto vertex = [](uint32_t bone, float x) {
        khy::ModelVertex v;
        v.position = glm::vec3(x, 0.0f, 0.0f);
        v.joints = glm::uvec4(bone, 0, 0, 0);
        v.weights = glm::vec4(1.0f, 0.0f, 0.0f, 0.0f);
        return v;
    };
    for (uint32_t i = 0; i < 3; ++i) body.vertices.push_back(vertex(1, static_cast<float>(i))); // spine
    for (uint32_t i = 0; i < 3; ++i) body.vertices.push_back(vertex(3, static_cast<float>(i))); // head
    body.indices = { 0, 1, 2, 3, 4, 5, 0, 1, 3 }; // body, face, and one across the neck (stays body)
    m.meshes.push_back(body);
    khy::ModelMesh eyeMesh;
    eyeMesh.name = "helper-l-eye";
    eyeMesh.material = 1;
    eyeMesh.vertices = body.vertices;
    eyeMesh.indices = { 0, 1, 2 };
    m.meshes.push_back(eyeMesh);
    return m;
}

} // namespace

TEST(StylizedHuman, FaceBonesAreTheHeadAndFaceNotTheNeck) {
    EXPECT_TRUE(khy::isFaceBone("head"));
    EXPECT_TRUE(khy::isFaceBone("jaw"));
    EXPECT_TRUE(khy::isFaceBone("oris03"));
    EXPECT_TRUE(khy::isFaceBone("eye.L"));
    EXPECT_FALSE(khy::isFaceBone("neck01"));
    EXPECT_FALSE(khy::isFaceBone("spine05"));
}

TEST(StylizedHuman, ShadeIsDarkerAndWarmer) {
    const glm::vec3 lit(0.9f, 0.7f, 0.6f);
    for (float w : { 0.0f, 0.5f, 1.0f }) {
        const glm::vec3 s = khy::toonShadeColour(lit, w);
        EXPECT_LT(s.r, lit.r);
        EXPECT_LT(s.g, lit.g);
        EXPECT_LT(s.b, lit.b);
    }
    const glm::vec3 plain = khy::toonShadeColour(lit, 0.0f), warm = khy::toonShadeColour(lit, 1.0f);
    EXPECT_GT(warm.r / warm.g, plain.r / plain.g); // shade leans red
}

TEST(StylizedHuman, SplitsTheFaceFromTheBody) {
    const khy::VrmAvatar a = khy::toonAvatar(fakePerson());
    ASSERT_EQ(a.model.meshes.size(), 3u); // body, eye, face
    const khy::ModelMesh* body = nullptr;
    const khy::ModelMesh* face = nullptr;
    for (const khy::ModelMesh& m : a.model.meshes) {
        if (m.name == "body") body = &m;
        if (m.name == "face") face = &m;
    }
    ASSERT_NE(body, nullptr);
    ASSERT_NE(face, nullptr);
    EXPECT_EQ(face->indices.size(), 3u);
    EXPECT_EQ(body->indices.size(), 6u); // the spine triangle and the neck one
    EXPECT_NE(face->material, body->material);
}

TEST(StylizedHuman, EveryMeshHasAToonMaterialNamedForItsPart) {
    const khy::VrmAvatar a = khy::toonAvatar(fakePerson());
    ASSERT_EQ(a.toon.size(), a.model.materials.size());
    for (const khy::ModelMesh& m : a.model.meshes) {
        ASSERT_LT(m.material, a.model.materials.size());
        const std::string& n = a.model.materials[m.material].name;
        if (m.name == "face") {
            EXPECT_NE(n.find("Face"), std::string::npos); // the renderer reads names in capitals
            EXPECT_NE(n.find("SKIN"), std::string::npos);
        }
        if (m.name == "helper-l-eye") {
            EXPECT_NE(n.find("EYE"), std::string::npos);
        }
    }
    for (const khy::VrmToon& t : a.toon) {
        EXPECT_GE(t.shadeToony, 0.9f);
        EXPECT_LE(t.shadeColor.r, t.color.r);
    }
}

TEST(StylizedHuman, FlatSkinDropsTheScannedMaps) {
    khy::ToonStyle flat, scanned;
    scanned.flatSkin = false;
    const khy::VrmAvatar a = khy::toonAvatar(fakePerson(), flat), b = khy::toonAvatar(fakePerson(), scanned);
    const auto bodyToon = [](const khy::VrmAvatar& av) -> const khy::VrmToon& {
        for (const khy::ModelMesh& m : av.model.meshes)
            if (m.name == "body") return av.toon[m.material];
        return av.toon[0];
    };
    EXPECT_TRUE(bodyToon(a).mainTexture.empty());
    EXPECT_EQ(bodyToon(b).mainTexture, "skin.png");
}

TEST(StylizedHuman, AModelWithoutBonesIsToonShadedWhole) {
    khy::ModelData m = fakePerson();
    m.bones.clear();
    const khy::VrmAvatar a = khy::toonAvatar(m);
    EXPECT_EQ(a.model.meshes.size(), 2u); // nothing split
    EXPECT_EQ(a.toon.size(), 2u);
}
