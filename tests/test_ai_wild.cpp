// Emotions and the day (khy/ai/Emotion.h, docs/AI.md "Emotions and the day"):
// the forest species sleep at their time, feelings outlast what caused
// them, wolves howl at dusk and answer each other.
#include "khy/ai/AiWorld.h"
#include "khy/Steps.h"
#include "khy/ai/Emotion.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <cmath>
#include <string>
#include <vector>

using namespace khy::ai;

namespace {

void run(AiWorld& w, float seconds, std::vector<AiEvent>* events = nullptr, float dt = 1.0f / 30.0f) {
    for ([[maybe_unused]] const float t : khy::stepsBelow<float>(0.0f, seconds, dt)) {
        w.update(dt);
        std::vector<AiEvent> e = w.takeEvents();
        if (events) events->insert(events->end(), e.begin(), e.end());
    }
}

AiWorld forest(uint64_t seed = 7) {
    AiWorld w(seed);
    for (Species& s : forestSpecies()) w.defineSpecies(std::move(s));
    return w;
}

int count(const std::vector<AiEvent>& events, AiEvent::Kind kind, const std::string& action = {}) {
    int n = 0;
    for (const AiEvent& e : events)
        if (e.kind == kind && (action.empty() || e.action == action)) ++n;
    return n;
}

} // namespace

TEST(AiWild, EachActivityHasItsHours) {
    EXPECT_NEAR(activityAwake(Activity::Day, 12.0f), 1.0f, 1e-4f);
    EXPECT_NEAR(activityAwake(Activity::Day, 2.0f), 0.0f, 1e-4f);
    EXPECT_NEAR(activityAwake(Activity::Night, 2.0f), 1.0f, 1e-4f);
    EXPECT_NEAR(activityAwake(Activity::Night, 13.0f), 0.0f, 1e-4f);
    EXPECT_GT(activityAwake(Activity::Twilight, 6.0f), 0.95f);
    EXPECT_GT(activityAwake(Activity::Twilight, 19.5f), 0.95f);
    EXPECT_LT(activityAwake(Activity::Twilight, 13.0f), 0.1f);
    EXPECT_FLOAT_EQ(activityAwake(Activity::Always, 3.0f), 1.0f);
    EXPECT_NEAR(activityAwake(Activity::Day, 36.0f), 1.0f, 1e-4f); // round the clock
    Activity a;
    ASSERT_TRUE(activityFromName("crepuscular", a));
    EXPECT_EQ(a, Activity::Twilight);
    EXPECT_FALSE(activityFromName("sometimes", a));
}

TEST(AiWild, ADeerSleepsInItsDenAtNightAndGrazesByDay) {
    AiWorld w = forest();
    w.addPlace("deer_den", { 30.0f, 0.0f, 0.0f }, 2.0f);
    ASSERT_TRUE(w.addAgent(1, "deer", { 0.0f, 0.0f, 0.0f }));
    w.hour = 23.0f;
    run(w, 40.0f);
    const Agent* d = w.agent(1);
    ASSERT_TRUE(d);
    EXPECT_EQ(w.actionName(1), "sleep");
    EXPECT_EQ(d->anim, "sleep");
    EXPECT_LT(std::hypot(d->position.x - 30.0f, d->position.z), 9.0f); // within its herd's spread of the den
    w.hour = 12.0f;
    run(w, 5.0f);
    EXPECT_NE(w.actionName(1), "sleep");
    EXPECT_NE(w.agent(1)->anim, "sleep");
}

TEST(AiWild, ASleepingDeerDoesNotSeeButStillHears) {
    AiWorld w = forest();
    w.addPlace("deer_den", { 0.0f, 0.0f, 0.0f }, 3.0f);
    ASSERT_TRUE(w.addAgent(1, "deer", { 0.0f, 0.0f, 0.0f }));
    w.hour = 2.0f;
    run(w, 5.0f);
    ASSERT_EQ(w.agent(1)->anim, "sleep");
    // A still wolf 20 m off: seen by a deer awake, not by one asleep.
    ASSERT_TRUE(w.addActor(2, "wolf", { 20.0f, 0.0f, 0.0f }));
    run(w, 3.0f);
    EXPECT_EQ(w.actionName(1), "sleep");
    // A loud snap close by wakes it, and it runs.
    w.makeNoise({ { 6.0f, 0.0f, 0.0f }, 30.0f, 2, 0 });
    w.setTransform(2, { 8.0f, 0.0f, 0.0f }, { -6.0f, 0.0f, 0.0f }, -90.0f);
    run(w, 2.0f);
    EXPECT_EQ(w.actionName(1), "flee");
}

TEST(AiWild, FearOutlastsTheWolf) {
    AiWorld w = forest();
    w.hour = 12.0f;
    ASSERT_TRUE(w.addAgent(1, "deer", { 0.0f, 0.0f, 0.0f }));
    run(w, 2.0f);
    EXPECT_LT(w.agent(1)->emotions.get(Emotion::Fear), 0.05f);
    ASSERT_TRUE(w.addActor(2, "wolf", { 12.0f, 0.0f, 0.0f }));
    run(w, 3.0f);
    EXPECT_GT(w.agent(1)->emotions.get(Emotion::Fear), 0.5f);
    EXPECT_STREQ(w.agent(1)->emotions.label(), "afraid");
    w.remove(2);
    run(w, 10.0f);
    const float after10 = w.agent(1)->emotions.get(Emotion::Fear);
    EXPECT_GT(after10, 0.3f); // still jumpy
    run(w, 120.0f);
    EXPECT_LT(w.agent(1)->emotions.get(Emotion::Fear), 0.05f);
    EXPECT_STREQ(w.agent(1)->emotions.label(), "content");
}

TEST(AiWild, PainAngersABear) {
    AiWorld w = forest();
    w.hour = 19.0f;
    ASSERT_TRUE(w.addAgent(1, "bear", { 0.0f, 0.0f, 0.0f }));
    run(w, 1.0f);
    ASSERT_TRUE(w.hurt(1, 0.8f));
    run(w, 0.5f);
    EXPECT_STREQ(w.agent(1)->emotions.label(), "angry");
    run(w, 60.0f);
    EXPECT_STRNE(w.agent(1)->emotions.label(), "angry");
}

TEST(AiWild, WolvesHowlAtDuskAndAnswer) {
    AiWorld w = forest();
    w.hour = 19.5f;
    // Two of the pack 300 m apart: in earshot of a howl, out of sight.
    ASSERT_TRUE(w.addAgent(1, "wolf", { 0.0f, 0.0f, 0.0f }));
    ASSERT_TRUE(w.addAgent(2, "wolf", { 300.0f, 0.0f, 0.0f }));
    std::vector<AiEvent> events;
    run(w, 30.0f, &events);
    EXPECT_GE(count(events, AiEvent::Kind::Called), 2);
    EXPECT_GE(count(events, AiEvent::Kind::Called, "dusk") + count(events, AiEvent::Kind::Called, "lonely"), 1);
    EXPECT_GE(count(events, AiEvent::Kind::Called, "answer"), 1);
    // At noon they keep quiet (and don't call again within 40 s anyway).
    AiWorld noon = forest();
    noon.hour = 13.0f;
    ASSERT_TRUE(noon.addAgent(1, "wolf", { 0.0f, 0.0f, 0.0f }));
    ASSERT_TRUE(noon.addAgent(2, "wolf", { 4.0f, 0.0f, 0.0f }));
    events.clear();
    run(noon, 30.0f, &events);
    EXPECT_EQ(count(events, AiEvent::Kind::Called), 0);
}

TEST(AiWild, ContentCubsPlay) {
    AiWorld w = forest(3);
    w.hour = 19.0f;
    for (AgentId i = 1; i <= 3; ++i) {
        ASSERT_TRUE(w.addAgent(i, "wolf", { float(i) * 2.0f, 0.0f, 0.0f }));
        for (const char* n : { "hunger", "thirst", "tiredness" }) w.setNeed(i, n, 0.0f);
    }
    int playing = 0;
    for (int k = 0; k < 120; ++k) {
        run(w, 0.5f);
        for (AgentId i = 1; i <= 3; ++i) {
            for (const char* n : { "hunger", "thirst", "tiredness" }) w.setNeed(i, n, 0.0f);
            if (w.actionName(i) == "play") ++playing;
        }
    }
    EXPECT_GT(playing, 0);
}

TEST(AiWild, SameSeedSameForest) {
    auto day = [](uint64_t seed) {
        AiWorld w = forest(seed);
        w.addPlace("deer_den", { 20.0f, 0.0f, 20.0f }, 3.0f);
        w.addPlace("water", { -20.0f, 0.0f, 5.0f }, 3.0f);
        for (AgentId i = 1; i <= 6; ++i) w.addAgent(i, "deer", { float(i), 0.0f, 0.0f });
        w.addAgent(10, "wolf", { 60.0f, 0.0f, 0.0f });
        w.addAgent(11, "wolf", { 62.0f, 0.0f, 0.0f });
        for (int h = 0; h < 12; ++h) {
            w.hour = 17.0f + float(h) * 0.25f;
            run(w, 5.0f);
        }
        std::string out;
        for (const Agent& a : w.agents()) out += a.anim + std::to_string(int(a.position.x * 100.0f)) + w.agents().front().emotions.label() + ";";
        return out;
    };
    EXPECT_EQ(day(5), day(5));
}

TEST(AiWild, NewKeysRoundTrip) {
    Species s;
    nlohmann::json j = { { "id", "owl" }, { "activity", "nocturnal" }, { "sleepsAt", { "hollow" } }, { "plays", false },
                         { "callLoudness", 200 }, { "callsAtDusk", true } };
    std::string error;
    ASSERT_TRUE(speciesFromJson(j, s, &error)) << error;
    EXPECT_EQ(s.activity, Activity::Night);
    EXPECT_EQ(s.sleepsAt, std::vector<std::string>{ "hollow" });
    EXPECT_FLOAT_EQ(s.callLoudness, 200.0f);
    EXPECT_TRUE(s.callsAtDusk);
    const nlohmann::json back = speciesToJson(s);
    EXPECT_EQ(back["activity"], "night");
    EXPECT_FALSE(speciesFromJson({ { "id", "x" }, { "activity", "sometimes" } }, s, &error));
    // Every forest species makes sense to defineSpecies and gets its day's actions.
    AiWorld w = forest();
    for (const char* id : { "deer", "wolf", "bear", "fox", "rabbit", "raccoon", "cougar", "moose", "boar", "squirrel", "beaver", "person" })
        ASSERT_TRUE(w.species(id)) << id;
    bool sleeps = false, howls = false;
    for (const UtilityAction& a : w.species("wolf")->actions) {
        sleeps = sleeps || a.name == "sleep";
        howls = howls || a.name == "call";
    }
    EXPECT_TRUE(sleeps);
    EXPECT_TRUE(howls);
}
