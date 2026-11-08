// The little helpers the clang-tidy round brought in: kke::concat/append,
// kke::toIndex, kke::tickDown/tickUp, kke::bytes/int8Value, the RHI handle
// casts, and the tests' own KKE_ASSERT_HAS_VALUE and kke::test::must.
#include "kke/Bytes.h"
#include "kke/Concat.h"
#include "kke/Index.h"
#include "kke/Timers.h"
#include "kke/rhi/VulkanCommandList.h"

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
    EXPECT_EQ(kke::concat(where, ": ", asset, ": ", why), "scene.json: crate.glb: no such asset");
    EXPECT_EQ(kke::concat(), "");
    EXPECT_EQ(kke::concat(std::string()), "");
}

TEST(Concat, SizesTheResultOnce) {
    const std::string a(100, 'a'), b(50, 'b');
    const std::string s = kke::concat(a, "-", b);
    EXPECT_EQ(s.size(), 151u);
    EXPECT_GE(s.capacity(), 151u);
    EXPECT_EQ(s.substr(99, 3), "a-b");
}

TEST(Timers, TickDownRunsOutAtZero) {
    float t = 0.25f;
    EXPECT_FALSE(kke::tickDown(t, 0.125f));
    EXPECT_FLOAT_EQ(t, 0.125f);
    EXPECT_TRUE(kke::tickDown(t, 0.125f)) << "exactly zero has run out";
    EXPECT_TRUE(kke::tickDown(t, 0.125f)) << "and stays run out";
    EXPECT_FLOAT_EQ(t, -0.125f);
}

TEST(Timers, TickUpPassesItsLimit) {
    float t = 0.0f;
    EXPECT_FALSE(kke::tickUp(t, 0.5f, 0.5f)) << "at the limit is not past it";
    EXPECT_TRUE(kke::tickUp(t, 0.25f, 0.5f));
    EXPECT_FLOAT_EQ(t, 0.75f);
}

TEST(Bytes, Int8ValueReadsTwosComplement) {
    EXPECT_EQ(kke::int8Value(static_cast<unsigned char>(0)), 0);
    EXPECT_EQ(kke::int8Value(static_cast<unsigned char>(200)), -56);
    EXPECT_EQ(kke::int8Value(static_cast<signed char>(-3)), -3);
    const std::string text = "\xff";
    EXPECT_EQ(kke::bytes(text)[0], 255);
}

TEST(RhiHandles, AHandleSurvivesTheRoundTrip) {
    const auto set = kke::rhi::VulkanCommandList::fromHandle<VkDescriptorSet>(0x1234);
    EXPECT_EQ(kke::rhi::VulkanCommandList::toHandle(set), 0x1234u);
    EXPECT_EQ(kke::rhi::VulkanCommandList::toHandle(kke::rhi::VulkanCommandList::fromHandle<VkDescriptorSet>(0)), 0u);
}

TEST(Concat, AppendAddsToWhatIsThere) {
    std::string out = "row ";
    const std::string_view id = "7";
    kke::append(out, id, ": ", std::string("ok"));
    EXPECT_EQ(out, "row 7: ok");
    kke::append(out);
    EXPECT_EQ(out, "row 7: ok");
}

TEST(Index, AnIntSumBecomesASizeT) {
    constexpr int width = 64, x = 5, y = 3;
    static_assert(kke::toIndex(y * width + x) == 197u);
    EXPECT_EQ(kke::toIndex(0), 0u);
    EXPECT_EQ(kke::toIndex(uint32_t{ 4000000000u }), size_t{ 4000000000u });
}

TEST(TestOptional, MustGivesTheValueOrThrows) {
    EXPECT_EQ(kke::test::must(std::optional<int>(4)), 4);
    EXPECT_THROW(kke::test::must(std::optional<int>()), std::runtime_error);
}

namespace {
void assertsOnEmpty() {
    const std::optional<int> none;
    KKE_ASSERT_HAS_VALUE(none);
}
} // namespace

TEST(TestOptional, AssertHasValuePassesOnAValueAndFailsOnNone) {
    const std::optional<int> some = 2;
    KKE_ASSERT_HAS_VALUE(some);
    EXPECT_EQ(*some, 2);
    EXPECT_FATAL_FAILURE(assertsOnEmpty(), "none has no value");
}
