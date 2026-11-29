// The little helpers the clang-tidy round brought in: khy::concat/append,
// khy::toIndex, khy::tickDown/tickUp, khy::bytes/int8Value, and the tests'
// own KHY_ASSERT_HAS_VALUE and khy::test::must.
#include "khy/Bytes.h"
#include "khy/Concat.h"
#include "khy/Index.h"
#include "khy/Timers.h"

#include <gtest/gtest.h>
#include <gtest/gtest-spi.h>

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

#include "TestOptional.h"

TEST(Concat, JoinsStringsViewsAndCStringsInOrder) {
    const std::string where = "scene.json";
    const std::string_view why = "no such asset";
    const char* asset = "crate.glb";
    EXPECT_EQ(khy::concat(where, ": ", asset, ": ", why), "scene.json: crate.glb: no such asset");
    EXPECT_EQ(khy::concat(), "");
    EXPECT_EQ(khy::concat(std::string()), "");
}

TEST(Concat, SizesTheResultOnce) {
    const std::string a(100, 'a'), b(50, 'b');
    const std::string s = khy::concat(a, "-", b);
    EXPECT_EQ(s.size(), 151u);
    EXPECT_GE(s.capacity(), 151u);
    EXPECT_EQ(s.substr(99, 3), "a-b");
}

TEST(Timers, TickDownRunsOutAtZero) {
    float t = 0.25f;
    EXPECT_FALSE(khy::tickDown(t, 0.125f));
    EXPECT_FLOAT_EQ(t, 0.125f);
    EXPECT_TRUE(khy::tickDown(t, 0.125f)) << "exactly zero has run out";
    EXPECT_TRUE(khy::tickDown(t, 0.125f)) << "and stays run out";
    EXPECT_FLOAT_EQ(t, -0.125f);
}

TEST(Timers, TickUpPassesItsLimit) {
    float t = 0.0f;
    EXPECT_FALSE(khy::tickUp(t, 0.5f, 0.5f)) << "at the limit is not past it";
    EXPECT_TRUE(khy::tickUp(t, 0.25f, 0.5f));
    EXPECT_FLOAT_EQ(t, 0.75f);
}

TEST(Bytes, Int8ValueReadsTwosComplement) {
    EXPECT_EQ(khy::int8Value(static_cast<unsigned char>(0)), 0);
    EXPECT_EQ(khy::int8Value(static_cast<unsigned char>(200)), -56);
    EXPECT_EQ(khy::int8Value(static_cast<signed char>(-3)), -3);
    const std::string text = "\xff";
    EXPECT_EQ(khy::bytes(text)[0], 255);
}

TEST(Concat, AppendAddsToWhatIsThere) {
    std::string out = "row ";
    const std::string_view id = "7";
    khy::append(out, id, ": ", std::string("ok"));
    EXPECT_EQ(out, "row 7: ok");
    khy::append(out);
    EXPECT_EQ(out, "row 7: ok");
}

TEST(Index, AnIntSumBecomesASizeT) {
    constexpr int width = 64, x = 5, y = 3;
    static_assert(khy::toIndex(y * width + x) == 197u);
    EXPECT_EQ(khy::toIndex(0), 0u);
    EXPECT_EQ(khy::toIndex(uint32_t{ 4000000000u }), size_t{ 4000000000u });
}

TEST(TestOptional, MustGivesTheValueOrThrows) {
    EXPECT_EQ(khy::test::must(std::optional<int>(4)), 4);
    EXPECT_THROW(khy::test::must(std::optional<int>()), std::runtime_error);
}

namespace {
void assertsOnEmpty() {
    const std::optional<int> none;
    KHY_ASSERT_HAS_VALUE(none);
}
} // namespace

TEST(TestOptional, AssertHasValuePassesOnAValueAndFailsOnNone) {
    const std::optional<int> some = 2;
    KHY_ASSERT_HAS_VALUE(some);
    EXPECT_EQ(*some, 2);
    EXPECT_FATAL_FAILURE(assertsOnEmpty(), "none has no value");
}
