// The Unity import demo's close-up of an animal's head (KKE_UNITY_CLOSE=1,
// demos/unity_import_demo/src/CloseUp.h, task 137c): the camera frames the head
// from outside the animal as it is posed, whatever its size, even when the
// file's rest pose is somewhere else entirely (polyperfect's elephant).

#include "CloseUp.h"

#include <gtest/gtest.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using kke_unity::closeUpDistance;
using kke_unity::findHead;
using kke_unity::findHeadBone;
using kke_unity::HeadFrame;

namespace {

// Bones of a four-legged animal `s` metres tall-ish, facing +Z.
enum Bone { Root, Body, Neck, Head, HeadEnd, Jaw, Count };

struct Animal {
    kke::ModelData model;
    std::vector<glm::mat4> bind; // where the bones were when the mesh was skinned (model space)
};

// A box of eight corners on one bone, given in model space at bind.
void addBox(kke::ModelMesh& mesh, int bone, const glm::vec3& lo, const glm::vec3& hi) {
    for (int i = 0; i < 8; ++i) {
        kke::ModelVertex v;
        v.position = glm::vec3((i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z);
        v.joints = glm::uvec4(static_cast<unsigned>(bone), 0u, 0u, 0u);
        v.weights = glm::vec4(1.0f, 0.0f, 0.0f, 0.0f);
        mesh.vertices.push_back(v);
    }
}

// The file rests every bone at the origin (a clip file saved mid-pose does
// worse): only the bind and the pose say where the animal is.
Animal makeAnimal(float s, const std::string& headName = "Head_M") {
    Animal a;
    const char* names[Count] = { "Root_M", "Spine1_M", "Neck_M", "", "HeadEnd_M", "Jaw_M" };
    const int parents[Count] = { -1, Root, Body, Neck, Head, Head };
    const glm::vec3 at[Count] = { { 0, 0, 0 }, { 0, 0.7f * s, 0 }, { 0, 1.0f * s, 0.8f * s }, { 0, 1.4f * s, 1.0f * s }, { 0, 1.5f * s, 1.3f * s }, { 0, 1.3f * s, 1.1f * s } };
    a.bind.resize(Count);
    for (int b = 0; b < Count; ++b) {
        kke::ModelBone bone;
        bone.name = b == Head ? headName : names[b];
        bone.parent = parents[b];
        a.bind[static_cast<size_t>(b)] = glm::translate(glm::mat4(1.0f), at[b]);
        bone.inverseBind = glm::inverse(a.bind[static_cast<size_t>(b)]);
        a.model.bones.push_back(bone); // localRest stays identity: rests elsewhere
    }
    kke::ModelMesh mesh;
    mesh.skinned = true;
    addBox(mesh, Body, glm::vec3(-0.3f, 0.4f, -0.8f) * s, glm::vec3(0.3f, 1.0f, 0.8f) * s);  // body
    addBox(mesh, Body, glm::vec3(-0.3f, 0.0f, -0.8f) * s, glm::vec3(0.3f, 0.4f, -0.6f) * s); // hind legs
    addBox(mesh, Body, glm::vec3(-0.3f, 0.0f, 0.6f) * s, glm::vec3(0.3f, 0.4f, 0.8f) * s);  // front legs
    addBox(mesh, Neck, glm::vec3(-0.12f, 0.9f, 0.7f) * s, glm::vec3(0.12f, 1.35f, 1.0f) * s);
    addBox(mesh, Head, glm::vec3(-0.15f, 1.3f, 0.95f) * s, glm::vec3(0.15f, 1.55f, 1.35f) * s);
    addBox(mesh, Jaw, glm::vec3(-0.1f, 1.2f, 1.05f) * s, glm::vec3(0.1f, 1.3f, 1.3f) * s);
    a.model.meshes.push_back(mesh);
    return a;
}

// The demo's camera: looking at the face from in front, `side` radians
// round, a little from above (UnityImportDemoModule::closeUpOnHead).
glm::vec3 backFor(float side, float pitch = -0.15f) {
    const float yaw = 3.14159265f + side; // the animal faces +Z
    return -glm::vec3(std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw));
}

bool inside(const glm::vec3& p, const glm::vec3& lo, const glm::vec3& hi) {
    return p.x > lo.x && p.y > lo.y && p.z > lo.z && p.x < hi.x && p.y < hi.y && p.z < hi.z;
}

} // namespace

TEST(UnityCloseUp, TheHeadBoneIsTheHeadNotItsEnd) {
    Animal a = makeAnimal(1.0f);
    EXPECT_EQ(findHeadBone(a.model), Head);
    a.model.bones[Head].name = "HeadTop"; // no plain head: none
    EXPECT_EQ(findHeadBone(a.model), -1);
    a.model.bones[Head].name = "Bip01 Head";
    EXPECT_EQ(findHeadBone(a.model), Head);
}

TEST(UnityCloseUp, TheHeadIsFoundWhereThePosePutsItNotWhereTheFileRests) {
    const Animal a = makeAnimal(1.0f);
    const HeadFrame h = findHead(a.model, a.bind, glm::vec3(0, 0, 1));
    ASSERT_TRUE(h.valid);
    EXPECT_EQ(h.bone, Head);
    // The head box: the skull on the head bone (not the neck, not the jaw under it).
    EXPECT_NEAR(h.centre.y, 1.425f, 0.01f);
    EXPECT_NEAR(h.centre.z, 1.15f, 0.01f);
    EXPECT_NEAR(h.bodyMax.z, 1.35f, 1e-4f);
    EXPECT_NEAR(h.bodyMin.y, 0.0f, 1e-4f);
    // The middle of the head rides on the head bone.
    const glm::vec3 back = glm::vec3(a.bind[Head] * glm::vec4(h.inBone, 1.0f));
    EXPECT_NEAR(glm::length(back - h.centre), 0.0f, 1e-4f);
}

TEST(UnityCloseUp, TheCameraStandsOutsideTheAnimalFromChickToElephant) {
    for (const float s : { 0.12f, 0.5f, 1.0f, 3.5f }) {
        const Animal a = makeAnimal(s);
        const HeadFrame h = findHead(a.model, a.bind, glm::vec3(0, 0, 1));
        ASSERT_TRUE(h.valid);
        for (const float side : { 0.6f, -0.6f, 1.0f, -1.0f, 0.0f, 1.4f, -1.4f }) {
            const glm::vec3 back = backFor(side);
            const float d = closeUpDistance(h, back);
            const glm::vec3 camera = h.centre + back * d;
            EXPECT_FALSE(inside(camera, h.bodyMin, h.bodyMax)) << "size " << s << " side " << side;
            EXPECT_GT(camera.y, 0.0f) << "under the ground: size " << s;
            // Close: the head fills a good part of the view, not the whole animal far away.
            EXPECT_GE(d, 1.4f * h.size - 1e-4f);
            EXPECT_LT(d, 1.6f * glm::length(h.bodyMax - h.bodyMin)) << "size " << s << " side " << side;
        }
    }
}

TEST(UnityCloseUp, AGrazingHeadIsFramedFromAboveTheGround) {
    Animal a = makeAnimal(1.0f);
    std::vector<glm::mat4> pose = a.bind;
    // Head down to the grass in front of the front legs.
    const glm::vec3 down(0.0f, -1.15f, 0.25f);
    for (const int b : { static_cast<int>(Head), static_cast<int>(HeadEnd), static_cast<int>(Jaw) })
        pose[static_cast<size_t>(b)] = glm::translate(glm::mat4(1.0f), down) * a.bind[static_cast<size_t>(b)];
    const HeadFrame h = findHead(a.model, pose, glm::vec3(0, 0, 1));
    ASSERT_TRUE(h.valid);
    EXPECT_LT(h.centre.y, 0.4f);
    const glm::vec3 back = backFor(0.6f);
    const glm::vec3 camera = h.centre + back * closeUpDistance(h, back);
    EXPECT_FALSE(inside(camera, h.bodyMin, h.bodyMax));
    EXPECT_GT(camera.y, h.centre.y);
}

TEST(UnityCloseUp, WithoutAHeadBoneTheTopFrontIsTheHead) {
    Animal a = makeAnimal(2.0f, "Bone_07");
    a.model.bones[Neck].name = "Bone_06";
    ASSERT_EQ(findHeadBone(a.model), -1);
    const HeadFrame h = findHead(a.model, a.bind, glm::vec3(0, 0, 1));
    ASSERT_TRUE(h.valid);
    EXPECT_EQ(h.bone, -1);
    EXPECT_GT(h.centre.z, 1.6f); // the front
    EXPECT_GT(h.centre.y, 2.0f); // the top half
    const glm::vec3 back = backFor(-0.6f);
    EXPECT_FALSE(inside(h.centre + back * closeUpDistance(h, back), h.bodyMin, h.bodyMax));
}

TEST(UnityCloseUp, NothingDrawnIsNoCloseUp) {
    kke::ModelData empty;
    EXPECT_FALSE(findHead(empty, {}, glm::vec3(0, 0, 1)).valid);
}

TEST(UnityCloseUp, AnElephantsEarsAndTrunkDoNotMakeItsHeadTheWholeAnimal) {
    // PC run of 137c: the elephant's "head" was 5.69 m across on a 6.33 m
    // animal and the camera stood 7.97 m out. Ears and trunk hang on bones
    // under the head; the skull is what the camera frames.
    Animal a = makeAnimal(2.0f);
    kke::ModelMesh& mesh = a.model.meshes.front();
    // Two big ears, wide and tall, and a trunk to the ground, all on the jaw (a bone under the head).
    addBox(mesh, Jaw, glm::vec3(-1.4f, 1.6f, 1.8f), glm::vec3(-0.3f, 3.2f, 2.2f));
    addBox(mesh, Jaw, glm::vec3(0.3f, 1.6f, 1.8f), glm::vec3(1.4f, 3.2f, 2.2f));
    addBox(mesh, Jaw, glm::vec3(-0.15f, 0.0f, 2.6f), glm::vec3(0.15f, 2.6f, 3.0f));
    const HeadFrame h = findHead(a.model, a.bind, glm::vec3(0, 0, 1));
    ASSERT_TRUE(h.valid);
    const float skull = glm::length(glm::vec3(0.3f, 0.25f, 0.4f) * 2.0f);
    EXPECT_NEAR(h.size, skull, 0.01f);
    const glm::vec3 back = backFor(0.6f);
    const float d = closeUpDistance(h, back);
    EXPECT_FALSE(inside(h.centre + back * d, h.bodyMin, h.bodyMax));
    EXPECT_LT(d, 0.5f * glm::length(h.bodyMax - h.bodyMin)); // a close-up, not the elephant from afar
}

TEST(UnityCloseUp, AHeadIsNeverMostOfTheAnimal) {
    // Everything skinned to the head bone (a blob of a rig): the head is capped.
    Animal a = makeAnimal(1.0f);
    for (kke::ModelVertex& v : a.model.meshes.front().vertices) v.joints.x = Head;
    const HeadFrame h = findHead(a.model, a.bind, glm::vec3(0, 0, 1));
    const float longest = std::max({ h.bodyMax.x - h.bodyMin.x, h.bodyMax.y - h.bodyMin.y, h.bodyMax.z - h.bodyMin.z });
    EXPECT_LE(h.size, kke_unity::kMaxHeadShare * longest + 1e-4f);
}

TEST(UnityCloseUp, ARatsHeadIsCloserThanTheOrbitCamerasUsualFloor) {
    const Animal a = makeAnimal(0.12f);
    const HeadFrame h = findHead(a.model, a.bind, glm::vec3(0, 0, 1));
    const float d = closeUpDistance(h, backFor(0.6f));
    EXPECT_LT(d, 0.5f);                          // the orbit camera's default floor, which framed the rat whole
    EXPECT_GE(d, kke_unity::kCloseMinDistance); // the demo lowers the floor to this
}

TEST(UnityCloseUp, TheCameraComesRoundToWhereTheFaceLooks) {
    // 137c round 2 on the PC: the camera came from the animal's walking way
    // turned 0.6 rad, and saw a body, a leg or the back of a rat. It now
    // stands out along where the snout points, even with the head turned.
    Animal a = makeAnimal(1.0f);
    std::vector<glm::mat4> pose = a.bind;
    const glm::vec3 pivot(0.0f, 1.4f, 1.0f);
    const glm::mat4 turnHead = glm::translate(glm::mat4(1.0f), pivot) * glm::rotate(glm::mat4(1.0f), 1.5707963f, glm::vec3(0, 1, 0)) *
                               glm::translate(glm::mat4(1.0f), -pivot);
    for (const int b : { static_cast<int>(Head), static_cast<int>(HeadEnd), static_cast<int>(Jaw) })
        pose[static_cast<size_t>(b)] = turnHead * a.bind[static_cast<size_t>(b)];
    const HeadFrame straight = findHead(a.model, a.bind, glm::vec3(0, 0, 1));
    EXPECT_NEAR(straight.facing.z, 1.0f, 1e-3f);
    const HeadFrame turned = findHead(a.model, pose, glm::vec3(0, 0, 1));
    EXPECT_NEAR(turned.facing.x, 1.0f, 1e-3f); // looking to its left (+X), not where it walks
    for (const HeadFrame* h : { &straight, &turned }) {
        const glm::vec3 back = kke_unity::closeUpBack(*h, 0.0f, -0.12f);
        EXPECT_GT(back.y, 0.0f); // from a little above
        const glm::vec3 camera = h->centre + back * closeUpDistance(*h, back);
        EXPECT_GT(glm::dot(camera - h->centre, h->facing), 0.0f); // in front of the face
        EXPECT_FALSE(inside(camera, h->bodyMin, h->bodyMax));
    }
}

TEST(UnityCloseUp, ARightHandPanelMovesTheHeadIntoTheRoomItLeaves) {
    HeadFrame h;
    h.valid = true;
    h.size = 1.0f;
    const float tanHalfWide = std::tan(0.5f * glm::radians(45.0f)) * 16.0f / 9.0f;
    // No panel: no change.
    const kke_unity::PanelRoom none = kke_unity::roomBesidePanel(h, 2.0f, 0.0f, tanHalfWide);
    EXPECT_FLOAT_EQ(none.aimRight, 0.0f);
    EXPECT_FLOAT_EQ(none.distance, 2.0f);
    // A panel over the right 30%: the head lands in the middle of the left 70%.
    const kke_unity::PanelRoom room = kke_unity::roomBesidePanel(h, 2.0f, 0.3f, tanHalfWide);
    const float viewWidth = 2.0f * room.distance * tanHalfWide;
    const float headOnScreen = 0.5f - room.aimRight / viewWidth; // 0 = left edge, 1 = right edge
    EXPECT_NEAR(headOnScreen, 0.35f, 1e-4f);
    // And it fits there.
    EXPECT_LE(h.size, 0.7f * viewWidth * kke_unity::kHeadInFreeWidth + 1e-4f);
    EXPECT_GE(room.distance, 2.0f);
}

// Task 137f: with the panel's real share (about 23% at 1280x720) the wolf's
// close-up (head 0.47 m, camera 0.66 m) needs no extra room; the 100% that
// screenShare() gave before layout pushed it out 2.8 times, to 1.87 m.
TEST(UnityCloseUp, TheRealPanelShareKeepsTheCloseUpClose) {
    HeadFrame h;
    h.valid = true;
    h.size = 0.47f;
    const float tanHalfWide = std::tan(0.5f * glm::radians(45.0f)) * 1280.0f / 720.0f;
    EXPECT_NEAR(kke_unity::roomBesidePanel(h, 0.66f, 0.23f, tanHalfWide).distance, 0.66f, 1e-4f);
    EXPECT_NEAR(kke_unity::roomBesidePanel(h, 0.66f, 1.0f, tanHalfWide).distance, 1.87f, 0.02f);
}
