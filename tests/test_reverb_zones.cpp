// Authored reverb zones (ENG-F42, kke/ReverbZones.h).

#include "kke/ReverbZones.h"

#include <gtest/gtest.h>

using namespace kke;

TEST(ReverbZones, InsideReplacesAcrossTheFadeBlends) {
    ReverbZones zones;
    ReverbZone cave;
    cave.centre = glm::vec3(0.0f);
    cave.radius = 10.0f;
    cave.fade = 4.0f;
    ASSERT_TRUE(reverbPreset("cave", cave.params));
    const uint32_t id = zones.add(cave);
    const ReverbParams outdoors{ 0.3f, 0.6f, 0.0f, 0.0f };
    uint32_t in = 0;
    const ReverbParams inside = zones.apply(glm::vec3(3.0f, 0.0f, 0.0f), outdoors, &in);
    EXPECT_EQ(in, id);
    EXPECT_FLOAT_EQ(inside.rt60, cave.params.rt60);
    EXPECT_FLOAT_EQ(inside.wet, cave.params.wet);
    const ReverbParams edge = zones.apply(glm::vec3(12.0f, 0.0f, 0.0f), outdoors);
    EXPECT_FLOAT_EQ(edge.wet, cave.params.wet * 0.5f) << "halfway across the fade: half (smoothstep)";
    const ReverbParams far = zones.apply(glm::vec3(20.0f, 0.0f, 0.0f), outdoors, &in);
    EXPECT_EQ(in, 0u);
    EXPECT_FLOAT_EQ(far.wet, 0.0f);
    EXPECT_TRUE(zones.remove(id));
    EXPECT_FALSE(zones.remove(id));
}

TEST(ReverbZones, BoxesAndPriority) {
    ReverbZones zones;
    ReverbZone hall;
    hall.centre = glm::vec3(0.0f);
    hall.halfExtents = glm::vec3(20.0f, 5.0f, 20.0f);
    ASSERT_TRUE(reverbPreset("hall", hall.params));
    zones.add(hall);
    ReverbZone bath = hall;
    bath.halfExtents = glm::vec3(2.0f);
    bath.priority = 1;
    ASSERT_TRUE(reverbPreset("bathroom", bath.params));
    const uint32_t bathId = zones.add(bath);
    uint32_t in = 0;
    zones.apply(glm::vec3(1.0f, 0.0f, 1.0f), ReverbParams{}, &in);
    EXPECT_EQ(in, bathId) << "the small room inside the hall wins on priority";
    EXPECT_EQ(ReverbZones::weight(hall, glm::vec3(19.0f, 4.0f, -19.0f)), 1.0f) << "the box's corner is inside";
    ReverbParams p;
    EXPECT_FALSE(reverbPreset("disco", p));
    EXPECT_GE(reverbPresetNames().size(), 8u);
}
