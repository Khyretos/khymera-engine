// SoundGraph (task 158-38): a sound built from nodes, rendered offline.
#include "khy/SoundGraph.h"

#include <gtest/gtest.h>

#include <cmath>

using nlohmann::json;
using namespace khy::sound;

namespace {
json graph(json nodes, float duration = 0.5f) { return { { "duration", duration }, { "nodes", std::move(nodes) } }; }
json out(const char* in, float gain = 1.0f) { return { { "id", "out" }, { "type", "output" }, { "in", in }, { "gain", gain } }; }
float peak(const std::vector<float>& s) {
    float p = 0;
    for (float x : s) p = std::max(p, std::fabs(x));
    return p;
}
float rms(const std::vector<float>& s, size_t from = 0, size_t to = 0) {
    if (to == 0 || to > s.size()) to = s.size();
    double sum = 0;
    for (size_t i = from; i < to; ++i) sum += double(s[i]) * double(s[i]);
    return float(std::sqrt(sum / double(std::max<size_t>(1, to - from))));
}
size_t crossings(const std::vector<float>& s) {
    size_t c = 0;
    for (size_t i = 1; i < s.size(); ++i)
        if ((s[i - 1] < 0) != (s[i] < 0)) ++c;
    return c;
}
} // namespace

TEST(SoundGraph, ASineHasTheFrequencyItWasGiven) {
    const json g = graph(json::array({ { { "id", "o" }, { "type", "osc" }, { "freq", 440 } }, out("o") }), 1.0f);
    std::string error;
    const khy::SoundBuffer b = render(g, 48000, 0, &error);
    ASSERT_EQ(error, "");
    EXPECT_EQ(b.samples.size(), 48000u);
    EXPECT_NEAR(double(crossings(b.samples)), 880.0, 4.0); // two crossings a cycle
    EXPECT_LE(peak(b.samples), 1.0f);
}

TEST(SoundGraph, TheSameGraphGivesTheSameSoundIncludingNoise) {
    const json g = graph(json::array({ { { "id", "n" }, { "type", "noise" }, { "color", "pink" }, { "seed", 7 } }, out("n", 0.5f) }));
    EXPECT_EQ(render(g).samples, render(g).samples);
    json other = g;
    other["nodes"][0]["seed"] = 8;
    EXPECT_NE(render(g).samples, render(other).samples);
}

TEST(SoundGraph, AnEnvelopeShapesTheGain) {
    const json g = graph(json::array({ { { "id", "o" }, { "type", "osc" }, { "freq", 200 } },
                                       { { "id", "e" }, { "type", "env" }, { "attack", 0.1 }, { "decay", 0.0 }, { "sustain", 1.0 }, { "hold", 0.2 }, { "release", 0.1 } },
                                       { { "id", "a" }, { "type", "gain" }, { "in", "o" }, { "gain", { { "from", "e" } } } }, out("a") }),
                         0.6f);
    const khy::SoundBuffer b = render(g);
    ASSERT_FALSE(b.samples.empty());
    EXPECT_LT(rms(b.samples, 0, 2400), 0.3f);                 // rising
    EXPECT_GT(rms(b.samples, 7200, 12000), 0.6f);              // holding
    EXPECT_LT(rms(b.samples, 24000, 28800), 0.0001f);          // over after attack + hold + release (0.4 s)
}

TEST(SoundGraph, ALowpassRemovesWhatIsAboveItsCutoff) {
    auto level = [](const char* mode, float cutoff) {
        const json g = graph(json::array({ { { "id", "o" }, { "type", "osc" }, { "freq", 8000 } },
                                           { { "id", "f" }, { "type", "filter" }, { "in", "o" }, { "mode", mode }, { "cutoff", cutoff } }, out("f") }));
        const khy::SoundBuffer b = render(g);
        return rms(b.samples, 4800);
    };
    EXPECT_LT(level("lowpass", 500), 0.02f);
    EXPECT_GT(level("lowpass", 16000), 0.5f);
    EXPECT_GT(level("highpass", 2000), 0.5f);
    EXPECT_LT(level("highpass", 40), 0.9f + 0.1f);
}

TEST(SoundGraph, ALinkCanSweepAPitch) {
    const json g = graph(json::array({ { { "id", "e" }, { "type", "env" }, { "attack", 0.0 }, { "decay", 0.5 }, { "sustain", 0.0 }, { "hold", 0.0 }, { "release", 0.0 } },
                                       { { "id", "p" }, { "type", "scale" }, { "in", "e" }, { "mul", 1800 }, { "add", 200 } },
                                       { { "id", "o" }, { "type", "osc" }, { "freq", { { "from", "p" } } } }, out("o") }),
                         0.5f);
    const khy::SoundBuffer b = render(g);
    const std::vector<float> head(b.samples.begin(), b.samples.begin() + 4800), tail(b.samples.end() - 4800, b.samples.end());
    EXPECT_GT(crossings(head), crossings(tail) * 3); // it starts high (2000 Hz) and ends low (200 Hz)
}

TEST(SoundGraph, AMixerAddsAndADelayEchoes) {
    const json mixed = graph(json::array({ { { "id", "a" }, { "type", "const" }, { "value", 0.25 } }, { { "id", "b" }, { "type", "const" }, { "value", 0.25 } },
                                           { { "id", "m" }, { "type", "mix" }, { "in", json::array({ "a", "b" }) } }, out("m") }));
    EXPECT_NEAR(render(mixed).samples[100], 0.5f, 1e-5);
    const json echo = graph(json::array({ { { "id", "e" }, { "type", "env" }, { "attack", 0.0 }, { "decay", 0.0 }, { "sustain", 1.0 }, { "hold", 0.05 }, { "release", 0.0 } },
                                          { { "id", "d" }, { "type", "delay" }, { "in", "e" }, { "time", 0.2 }, { "feedback", 0.0 }, { "mix", 1.0 } }, out("d") }),
                            0.6f);
    const khy::SoundBuffer b = render(echo);
    EXPECT_LT(rms(b.samples, 3000, 9000), 0.0001f);   // silence between the sound and its echo
    EXPECT_GT(rms(b.samples, 9700, 11000), 0.5f);     // the echo at 0.2 s
}

TEST(SoundGraph, TheOutputIsSoftLimited) {
    const json g = graph(json::array({ { { "id", "c" }, { "type", "const" }, { "value", 50 } }, out("c") }));
    EXPECT_LE(peak(render(g).samples), 1.0f);
    EXPECT_GT(peak(render(g).samples), 0.9f);
}

TEST(SoundGraph, ProblemsAreNamedAndNothingIsRendered) {
    EXPECT_EQ(check(newGraph("ok")), "");
    EXPECT_NE(check(graph(json::array({ { { "id", "o" }, { "type", "osc" } } }))).find("no output"), std::string::npos);
    EXPECT_NE(check(graph(json::array({ { { "id", "g" }, { "type", "gain" }, { "in", "nope" } }, out("g") }))).find("nope"), std::string::npos);
    EXPECT_NE(check(graph(json::array({ { { "id", "a" }, { "type", "gain" }, { "in", "b" } }, { { "id", "b" }, { "type", "gain" }, { "in", "a" } }, out("a") }))).find("loop"), std::string::npos);
    EXPECT_NE(check(graph(json::array({ { { "id", "o" }, { "type", "osc" }, { "frek", 3 } }, out("o") }))).find("frek"), std::string::npos);
    EXPECT_NE(check(graph(json::array({ { { "id", "o" }, { "type", "osc" }, { "wave", "blob" } }, out("o") }))).find("wave"), std::string::npos);
    EXPECT_NE(check(graph(json::array({ { { "id", "o" }, { "type", "banana" } }, out("o") }))).find("banana"), std::string::npos);
    EXPECT_NE(check(graph(json::array({ { { "id", "o" }, { "type", "osc" }, { "freq", -5 } }, out("o") }))).find("freq"), std::string::npos);
    std::string error;
    EXPECT_TRUE(render(graph(json::array({ { { "id", "o" }, { "type", "osc" } } })), 48000, 0, &error).samples.empty());
    EXPECT_FALSE(error.empty());
}

TEST(SoundGraph, EveryNodeTypeHasATipAndItsParametersCheck) {
    for (const NodeType& t : nodeTypes()) {
        EXPECT_NE(std::string(t.tip), "") << t.type;
        for (const NodeParam& p : t.params) {
            EXPECT_GE(p.fallback, p.min) << t.type << "." << p.key;
            EXPECT_LE(p.fallback, p.max) << t.type << "." << p.key;
        }
    }
    EXPECT_NE(nodeType("osc"), nullptr);
    EXPECT_EQ(nodeType("nothing"), nullptr);
}
