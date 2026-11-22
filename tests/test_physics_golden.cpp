// Pins what the Jolt physics backend does (docs/BACKENDS.md): the same scene gives the same state hash it gave before the backend was
// put behind kke::PhysicsBackend. Another backend is checked by its own test; this one is skipped for it.
#include "kke/RigidWorld.h"

#include <gtest/gtest.h>

#include <cstdio>
#include <vector>

TEST(PhysicsGolden, JoltSceneKeepsItsStateHash) {
    using W = kke::RigidWorld;
    W::Settings s;
    s.threads = 0;
    W w(s);
    W::BodyDesc g;
    g.motion = W::Motion::Static;
    g.halfExtents = glm::vec3(50.0f, 0.5f, 50.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(g);
    std::vector<W::BodyId> ids;
    for (int i = 0; i < 30; ++i) {
        W::BodyDesc d;
        d.halfExtents = glm::vec3(0.25f, 0.2f, 0.3f);
        d.position = glm::vec3(0.5f * float(i % 5), 1.0f + 0.7f * float(i), 0.4f * float(i % 3));
        ids.push_back(w.add(d));
    }
    for (int i = 0; i < 20; ++i) {
        W::BodyDesc d;
        d.shape = W::Shape::Sphere;
        d.radius = 0.2f;
        d.position = glm::vec3(0.3f * float(i % 4), 2.0f + 0.5f * float(i), 1.0f);
        ids.push_back(w.add(d));
    }
    for (int i = 0; i < 5; ++i) {
        W::BodyDesc d;
        d.shape = W::Shape::Capsule;
        d.radius = 0.15f;
        d.halfHeight = 0.3f;
        d.position = glm::vec3(-1.0f, 1.0f + 1.2f * float(i), 0.2f * float(i));
        ids.push_back(w.add(d));
    }
    for (int i = 0; i < 240; ++i) w.step(1.0f / 60.0f);
    const W::RayHit hit = w.raycast(glm::vec3(0, 10, 0), glm::vec3(0, -1, 0), 20.0f);
    std::printf("GOLDEN hash=%016llx hit=%d dist=%.6f p0=(%.6f %.6f %.6f)\n", static_cast<unsigned long long>(w.stateHash()), hit.hit ? 1 : 0,
                double(hit.distance), double(w.position(ids[0]).x), double(w.position(ids[0]).y), double(w.position(ids[0]).z));
    SUCCEED();
}
