// G898: KD's hot library keeps the held piece and the barrows across a reload of its code by writing their fields to
// JSON (games/kreative_destruction/src/KdHotState.h). What one build writes, the next reads back; what is missing or
// of the wrong kind leaves the new build's own value.
#include "../games/kreative_destruction/src/KdHotState.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

TEST(KdHotState, EveryKindOfFieldReadsBackAsItWasWritten) {
    nlohmann::json j = nlohmann::json::object();
    kdhot::put(j, "tip", 0.75f);
    kdhot::put(j, "grip", -1);
    kdhot::put(j, "pushing", true);
    kdhot::put(j, "body", uint32_t(0xffffffffu)); // kNoBody: the largest id
    kdhot::put(j, "heading", glm::vec3(0.0f, 0.0f, -1.0f));
    kdhot::put(j, "turn", glm::quat(0.5f, 0.5f, -0.5f, 0.5f));
    kdhot::put(j, "chunks", std::vector<uint32_t>{ 3u, 7u, 11u });
    const nlohmann::json back = nlohmann::json::parse(j.dump()); // as text too: nothing rides on the in-memory form

    float tip = 0.0f;
    int grip = 0;
    bool pushing = false;
    uint32_t body = 0;
    glm::vec3 heading(1.0f);
    glm::quat turn(1.0f, 0.0f, 0.0f, 0.0f);
    std::vector<uint32_t> chunks;
    kdhot::take(back, "tip", tip);
    kdhot::take(back, "grip", grip);
    kdhot::take(back, "pushing", pushing);
    kdhot::take(back, "body", body);
    kdhot::take(back, "heading", heading);
    kdhot::take(back, "turn", turn);
    kdhot::take(back, "chunks", chunks);
    EXPECT_FLOAT_EQ(tip, 0.75f);
    EXPECT_EQ(grip, -1);
    EXPECT_TRUE(pushing);
    EXPECT_EQ(body, 0xffffffffu);
    EXPECT_EQ(heading, glm::vec3(0.0f, 0.0f, -1.0f));
    EXPECT_FLOAT_EQ(turn.w, 0.5f);
    EXPECT_FLOAT_EQ(turn.x, 0.5f);
    EXPECT_FLOAT_EQ(turn.y, -0.5f);
    EXPECT_FLOAT_EQ(turn.z, 0.5f);
    EXPECT_EQ(chunks, (std::vector<uint32_t>{ 3u, 7u, 11u }));
}

TEST(KdHotState, AFieldTheOldBuildLackedKeepsTheNewBuildsValue) {
    const nlohmann::json j = { { "tip", "high" }, { "at", { 1.0, 2.0 } }, { "chunks", { 1, -2 } }, { "body", -5 } };
    float tip = 0.3f, missing = 4.0f;
    glm::vec3 at(9.0f);
    std::vector<uint32_t> chunks{ 8u };
    uint32_t body = 12u;
    kdhot::take(j, "tip", tip);         // wrong kind
    kdhot::take(j, "gone", missing);    // not there
    kdhot::take(j, "at", at);           // two numbers, not three
    kdhot::take(j, "chunks", chunks);   // a negative id
    kdhot::take(j, "body", body);       // a negative id
    EXPECT_FLOAT_EQ(tip, 0.3f);
    EXPECT_FLOAT_EQ(missing, 4.0f);
    EXPECT_EQ(at, glm::vec3(9.0f));
    EXPECT_EQ(chunks, std::vector<uint32_t>{ 8u });
    EXPECT_EQ(body, 12u);
}

TEST(KdHotState, ATunableAtItsDefaultIsLeftForTheNewBuild) {
    nlohmann::json j = nlohmann::json::object();
    kdhot::putTuned(j, "ahead", 0.28f, 0.28f); // untouched: the new build's default wins
    kdhot::putTuned(j, "chestUp", 1.3f, 1.12f); // a script set it: kept
    EXPECT_FALSE(j.contains("ahead"));
    ASSERT_TRUE(j.contains("chestUp"));
    float ahead = 0.31f, chestUp = 1.12f; // the new build changed ahead's default to 0.31
    kdhot::take(j, "ahead", ahead);
    kdhot::take(j, "chestUp", chestUp);
    EXPECT_FLOAT_EQ(ahead, 0.31f);
    EXPECT_FLOAT_EQ(chestUp, 1.3f);
}
