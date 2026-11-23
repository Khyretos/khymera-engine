// The path-traced reference view's switch and settings (task 68b, kke/PathTrace.h). The trace itself runs on the GPU
// (PathTracePass); tools/editor/path_trace_shots.sh takes its pictures.
#include "kke/PathTrace.h"

#include <gtest/gtest.h>

using namespace kke;

TEST(PathTrace, TurningItOnOrOffStartsThePictureAgain) {
    const bool was = pathtrace::on();
    pathtrace::setOn(false);
    const uint64_t g = pathtrace::generation();
    pathtrace::setOn(false); // no change: the picture keeps its samples
    EXPECT_EQ(pathtrace::generation(), g);
    pathtrace::setOn(true);
    EXPECT_TRUE(pathtrace::on());
    EXPECT_GT(pathtrace::generation(), g);
    const uint64_t g2 = pathtrace::generation();
    pathtrace::restart();
    EXPECT_GT(pathtrace::generation(), g2);
    pathtrace::setOn(was);
}

TEST(PathTrace, SettingsAreKeptInRangeAndStartAgain) {
    const pathtrace::Settings before = pathtrace::settings();
    const uint64_t g = pathtrace::generation();
    pathtrace::Settings s;
    s.bounces = 99;
    s.maxSamples = 0;
    s.sunScale = -2.0f;
    s.skyScale = 50.0f;
    pathtrace::setSettings(s);
    const pathtrace::Settings got = pathtrace::settings();
    EXPECT_EQ(got.bounces, 16);
    EXPECT_EQ(got.maxSamples, 1);
    EXPECT_EQ(got.sunScale, 0.0f);
    EXPECT_EQ(got.skyScale, 10.0f);
    EXPECT_GT(pathtrace::generation(), g);
    pathtrace::setSettings(before);
}

TEST(PathTrace, TheRendererReportIsWhatStatsReturns) {
    pathtrace::Stats s;
    s.samples = 37;
    s.available = false;
    s.reason = "no ray query";
    pathtrace::report(s);
    const pathtrace::Stats got = pathtrace::stats();
    EXPECT_EQ(got.samples, 37);
    EXPECT_FALSE(got.available);
    EXPECT_EQ(got.reason, "no ray query");
    pathtrace::report(pathtrace::Stats{});
}
